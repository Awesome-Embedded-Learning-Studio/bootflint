---
title: "21 · 哪些设备由自己初始化，哪些可以沿用固件提供的读写服务"
description: "跟着 efidisk 走 GRUB 调用 UEFI 固件的磁盘路：开机枚举、问 UEFI 固件要几何、一次协议调用完成一次读写，再对照自带的 ahci 怎么接管控制器自己发命令。"
chapter: 4
order: 21
platform: grub
difficulty: intermediate
language: c
tags:
  - grub
  - efi
  - efidisk
  - disk
---

# 哪些设备由自己初始化，哪些可以沿用固件提供的读写服务

本篇假设咱们会 C 的基本语法，也读过同一编前面的篇目，手边要有 GRUB 提交 `b07cc37ca64f` 的工作副本，平台取它的 EFI 一侧。上一篇咱们停在[U-Boot 驱动绑定与探测：选到驱动以后，何时真正初始化设备](20-u-boot-bind-and-probe.md)的那一篇里，U-Boot 把每个设备都探完了，寄存器层面的初始化落在驱动的 probe 钩子里。本篇只看了源码，构建笔者没有做，QEMU 与真正的开发板也没有跑过，下面的行号全部对着咱们取的提交 `b07cc37ca64f`。

本篇咱们读 GRUB 在 EFI 平台下怎么管磁盘。上一篇收尾时留下的问题是设备由谁初始化，GRUB 的回答分两半，盘默认就交给了 UEFI 固件，装载了自带驱动才反过来。路径的起点是 `grub_efidisk_init`（GRUB 的提交 `b07cc37ca64f`，`grub-core/disk/efi/efidisk.c` 的第 666 到 673 行），终点落在读写各自的一次 UEFI 固件协议调用上，外加错误码的翻译（`efidisk.c` 第 582 到 640 行），对照面是 GRUB 自带的 AHCI 驱动，SATA 是硬盘与光驱常用的一种接口，咱们看它怎么接管控制器，怎么发它的命令。本篇只读 GRUB 一侧的代码，bootflint（咱们自己在写的启动程序）不参与。

## 起点：UEFI 固件把按块读写的服务备好了

咱们接手时的状态，笔者照上一篇收尾留下的问题摆出来：设备到底由谁初始化？GRUB 在 EFI 平台下的回答分两半，盘默认就交到了 UEFI 固件手里，只有装载了自带驱动才反过来。UEFI 固件还没交出控制权的时候，就已经把启动服务备好了，能按块读写的设备都以 Block IO 协议句柄的形式挂在系统表上，枚举到的就是它们（`grub-core/disk/efi/efidisk.c` 第 55 到 56 行）。GRUB 磁盘层也留好了统一的插槽，插槽的登记结构叫 `grub_disk_dev`（GRUB 磁盘设备，所有磁盘来源共用的登记结构，写在 `include/grub/disk.h` 的第 73 行），后面的两条路都走进同一个插槽。

路线笔者也交代清楚，起点的函数是 `grub_efidisk_init`，出处是 `grub-core/disk/efi/efidisk.c` 的第 666 到 673 行，终点落在读与写各自的一次 UEFI 固件协议调用上，外加错误码的翻译，对照面是 GRUB 自带的 AHCI 驱动，咱们看它怎么接管控制器，怎么发它的命令。efidisk 这个名字指的是 GRUB 的 EFI 磁盘驱动，它不是可选的模块，配置的证据在 `grub-core/Makefile.core.def` 里，第 213 行写的是 `efi = disk/efi/efidisk.c`，它编进 EFI 平台的内核本体，同块第 216 行的 `efi = kern/efi/init.c` 说明调用点无条件在场，所以初始化的时机比用到才初始化更早。对照面的 ahci 在同文件第 1343 到 1347 行，是按需装载的独立模块，两条路装载的时机不一样。咱们手里的 def 文件要经 `autogen` 生成 `Makefile`，生成物不在咱们取的浅克隆里，证据停在 def 文件的行，咱们照实记。

## 开机枚举：UEFI 固件报什么，咱们收什么

枚举其实分两层，内层把设备建出来的本体是 `make_devices`，这段在 `grub-core/disk/efi/efidisk.c` 的第 46 到 117 行，咱们看它开头的一段。它调的是 `grub_efi_locate_handle`，按 Block IO 的 GUID 找句柄，GUID 是标识一个协议的固定编号，它的定义在第 40 行，找的动作落在第 55 到 56 行。找到的句柄逐个取设备路径与协议实例（第 68 行与第 77 到 78 行），设备路径是 UEFI 描述设备位置的一串节点，协议实例是 UEFI 固件填好的接口表。取回来的都包成 `grub_efidisk_data`，结构的定义在第 30 到 37 行，包好了挂进链表（第 92 到 111 行）。协议实例的取用咱们贴出原文（第 77 到 90 行）。

```c
      bio = grub_efi_open_protocol (*handle, &block_io_guid,
				    GRUB_EFI_OPEN_PROTOCOL_GET_PROTOCOL);
      if (! bio)
	/* This should not happen... Why?  */
	continue;

      /* iPXE adds stub Block IO protocol to loaded image device handle. It is
         completely non-functional and simply returns an error for every method.
        So attempt to detect and skip it. Magic number is literal "iPXE" and
        check block size as well */
      /* FIXME: shoud we close it? We do not do it elsewhere */
      if (bio->media && bio->media->media_id == 0x69505845U &&
         bio->media->block_size == 1)
         continue;
```

对着贴出的段咱们念规则。缺协议实例的句柄直接跳过（第 79 到 81 行），iPXE 是一款常用的网络启动固件，它加的假 Block IO 也要跳过，判据咱们对到第 83 到 90 行，media_id 等于 iPXE 四个字母的 ASCII，而块大小是 1。其余的分叉咱们也记下，句柄列表拿不到的时候就返回空（第 57 到 58 行），中途内存不够用了，已经建好的链表整个释放（第 96 到 103 行）。

白话咱们说一遍：GRUB 找盘的时候并不挑接口（SATA 口和 USB 盘都不找），它问的是 UEFI 固件哪些东西能按块读写，UEFI 固件报什么它就收什么。外层的流程 `enumerate_disks`（第 386 到 397 行）把枚举的活儿跑完。接着分链表的是 `name_devices`（第 211 到 371 行），它按设备路径与介质的信息分成三张链表（第 42 到 44 行），软盘进了第一张，硬盘进了第二张，光驱进了第三张。对外报盘名的是 `grub_efidisk_iterate`（第 399 到 440 行），硬盘的名字叫 hd0，软盘的叫 fd0，光驱的叫 cd0。`name_devices` 的前半段（第 216 到 303 行）咱们只核到流程，没有逐行地贴，分名的细节写到流程为止。

## 打开盘：几何参数全部问 UEFI 固件

盘名的下一步是打开，open 的本体是 `grub_efidisk_open`，在 `efidisk.c` 的第 475 到 532 行。盘名按首字母分到三张链表里找对应的设备（第 488 到 502 行），找不到的盘就报 `GRUB_ERR_UNKNOWN_DEVICE`（第 504 到 505 行）。找到了设备，几何数据全部来自 Block IO 的 `media` 结构，`media` 结构是 UEFI 固件填好的介质信息，咱们在它里面能读到总扇区数、扇区大小与对齐要求。设置几何的段咱们贴出原文（第 516 到 527 行）。

```c
  /* Ensure required buffer alignment is a power of two (or is zero). */
  if (m->io_align & (m->io_align - 1))
    return grub_error (GRUB_ERR_IO, "invalid buffer alignment %d", m->io_align);

  disk->total_sectors = m->last_block + 1;
  /* Don't increase this value due to bug in some EFI.  */
  disk->max_agglomerate = 0xa0000 >> (GRUB_DISK_CACHE_BITS + GRUB_DISK_SECTOR_BITS);
  if (m->block_size & (m->block_size - 1) || !m->block_size)
    return grub_error (GRUB_ERR_IO, "invalid sector size %d",
		       m->block_size);
  disk->log_sector_size = grub_log2ull (m->block_size);
  disk->data = d;
```

咱们对着贴出的段念。总扇区数取的是 `last_block + 1`（第 520 行），扇区的大小换算成对数，存进的是 `disk->log_sector_size`（第 526 行）。缓冲对齐要求 `io_align` 是 2 的幂或者 0，检查的落点在第 516 到 518 行，设备记录存进了 `disk->data`（第 527 行），后面的读写全靠它。`max_agglomerate` 是 open 时设的聚合上限值，第 521 行的注释提醒总数别再加一，个别 EFI 的实现有 bug。条件咱们也记下，`io_align` 非法的时候返回 `GRUB_ERR_IO`（第 518 行），`block_size` 不是 2 的幂或者为 0，返回的同样是 `GRUB_ERR_IO`（第 523 到 525 行）。

白话咱们摆出来，传统的驱动打开盘要碰硬件，或者去读盘上的数据，efidisk 的 open 只读 UEFI 固件填好的协议字段，寄存器倒是一个都没有碰。几何是 UEFI 固件按协议报上来的，GRUB 拿来了就用，报来的字段它全盘信任，谈不上有什么兜底与修正。协议条文里写过的字段义务，咱们没有核，规范文本不在咱们手边，能说的停在 UEFI 固件按协议报几何。

## 读写本体：一次协议调用加一次翻译

读与写共用的是同一个函数体，本体是 `grub_efidisk_readwrite`（`efidisk.c` 的第 541 到 595 行），方向由 `wr` 参数的取值来区分。对齐的准备咱们贴出原文（第 562 到 592 行），要紧的正事就在其中。

```c
  if (bio->media->io_align < bio->media->block_size)
    io_align = bio->media->block_size;
  else
    io_align = bio->media->io_align;

  num_bytes = size << disk->log_sector_size;

  if ((grub_addr_t) buf & (io_align - 1))
    {
      aligned_buf = grub_memalign (io_align, num_bytes);
      if (! aligned_buf)
	return GRUB_EFI_OUT_OF_RESOURCES;
      if (wr)
	grub_memcpy (aligned_buf, buf, num_bytes);
    }
  else
    {
      aligned_buf = buf;
    }

  status =  (wr ? bio->write_blocks : bio->read_blocks) (bio, bio->media->media_id,
							 (grub_efi_uint64_t) sector,
							 (grub_efi_uintn_t) num_bytes,
							 aligned_buf);

  if ((grub_addr_t) buf & (io_align - 1))
    {
      if (!wr)
	grub_memcpy (buf, aligned_buf, num_bytes);
      grub_free (aligned_buf);
    }
```

对齐不够的时候，函数会临时分一段对齐的缓冲，写之前把数据拷了进去（第 569 到 580 行），读之后再把数据拷了回来（第 587 到 592 行）。真正的调用只有第 582 到 585 行一处，咱们看见它按方向调 UEFI 固件的 `write_blocks` 或者 `read_blocks`，把介质号、扇区号、字节数与缓冲四个参数原样递了过去。read 与 write 两个薄壳（第 597 到 640 行）负责把 EFI 的状态码翻成 GRUB 的错误码，翻译的规则咱们接着数。无介质的翻成 `GRUB_ERR_OUT_OF_RANGE`，咱们对到第 609 到 610 行。其余的失败，读的翻成 `GRUB_ERR_READ_ERROR`（第 611 到 615 行），写的翻成 `GRUB_ERR_WRITE_ERROR`，第 634 到 637 行咱们也记下了。

对齐值取 `io_align` 与块大小当中较大的（第 562 到 565 行），函数注释说有的 UEFI 固件把 IoAlign 报成 2，意思是要求 2 的 2 次方对齐，取较大的就两种都照顾到了。协议函数指针的结构定义在 `include/grub/efi/api.h`，`read_blocks` 的定义在第 1784 行，`write_blocks` 的定义在第 1789 行。调用里传的 `media_id` 参数，是 efidisk 把 UEFI 固件报来的 `bio->media->media_id`，原样传了回去。它的含义在源码里只有字段名，咱们没查到出处，就不展开了。

白话咱们再说一遍，搬一个扇区的动作，UEFI 固件路就是一次协议函数的调用，外加一次错误的翻译。

## 注册与启动：EFI 平台出厂插好的插槽

接线咱们分三段看，设备结构 `grub_efidisk_dev` 在 `efidisk.c` 的第 642 到 652 行，初始化函数 `grub_efidisk_init` 在同文件的第 666 到 673 行，调用点在 `grub-core/kern/efi/init.c` 的第 115 到 122 行。`grub_disk_dev` 就是起点提过的插槽，登记结构里的五个函数指针各管一件事。三段咱们都贴出来，行号各写各的。

```c
static struct grub_disk_dev grub_efidisk_dev =
  {
    .name = "efidisk",
    .id = GRUB_DISK_DEVICE_EFIDISK_ID,
    .disk_iterate = grub_efidisk_iterate,
    .disk_open = grub_efidisk_open,
    .disk_close = grub_efidisk_close,
    .disk_read = grub_efidisk_read,
    .disk_write = grub_efidisk_write,
    .next = 0
  };
```

```c
void
grub_efidisk_init (void)
{
  grub_disk_firmware_fini = grub_efidisk_fini;

  enumerate_disks ();
  grub_disk_dev_register (&grub_efidisk_dev);
}
```

```c
      grub_shim_lock_verifier_setup ();
    }

  grub_efi_system_table->boot_services->set_watchdog_timer (0, 0, 0, NULL);

  grub_efidisk_init ();

  grub_efi_register_debug_commands ();
```

五个钩子咱们挨个认，iterate 管的是枚举这件事，open 管打开的动作，close 管关闭的收尾，读写的事归 read 与 write。`grub_efidisk_init` 做的事咱们数成三件，头一件事是把 `grub_disk_firmware_fini`（GRUB 磁盘层留的 UEFI 固件盘关闭函数指针）指到了 `grub_efidisk_fini`（第 669 行，开关留给了自带驱动），第二件是 UEFI 固件盘的枚举（第 671 行），第三件是设备的注册（第 672 行）。调用点在 `grub_efi_init` 的尾部第 120 行，EFI 内核一起来就完成了枚举加注册，前一行第 118 行顺手关掉了 UEFI 固件的看门狗定时器。

分支咱们也看了，枚举不到盘的时候三张链表为空，注册倒是照做，iterate 钩子报不出盘名而已。GRUB 磁盘层的统一入口是 `grub_disk_read`（`grub-core/kern/disk.c` 第 421 行起），咱们跟着它走，第 352 行与第 500 行调的都是 `disk->dev->disk_read`，落到前面贴出的读写本体。注册表用的是头插法（同文件第 154 到 158 行），后注册的设备轮在前面试，efidisk 在 EFI 平台出厂就注册了，它的注册是 EFI 平台里最早的，在头插法的链表里反倒排在末尾，轮到它的时候，别的设备都已经问过一轮了。

白话咱们收一句，GRUB 给所有磁盘来源留了同一个插槽，efidisk 是 EFI 平台出厂就插好的设备，开机即用的就是它，装载的动作都省了。

## 对照面：装载 ahci 时接管控制器

对照面咱们从 ahci 起头，它是 GRUB 自带的 SATA 控制器驱动，SATA 是硬盘与光驱常用的一种接口。模块的配置在 `grub-core/Makefile.core.def` 的第 1343 到 1347 行，name 取的是 ahci，依赖的是 pci，与编进内核的 efidisk 不同，它是按需装载的独立模块。主函数是 `grub_ahci_pciinit`（`grub-core/disk/ahci.c` 的第 181 到 659 行），`grub_ahci_initialize` 的正文在第 661 到 666 行，模块入口 `GRUB_MOD_INIT(ahci)` 的位置在第 1140 到 1153 行。所有权移交的正文在第 246 到 258 行，模块入口的正文在第 1140 到 1148 行，两段咱们都贴出来，所有权移交（BIOS handoff）说的，是控制权从 UEFI 固件手里转到程序手里的过程。

```c
      grub_dprintf ("ahci", "Requesting AHCI ownership\n");
      hba->bios_handoff = (hba->bios_handoff & ~GRUB_AHCI_BIOS_HANDOFF_RWC)
	| GRUB_AHCI_BIOS_HANDOFF_OS_OWNED;
      grub_dprintf ("ahci", "Waiting for BIOS to give up ownership\n");
      endtime = grub_get_time_ms () + 1000;
      while ((hba->bios_handoff & GRUB_AHCI_BIOS_HANDOFF_BIOS_OWNED)
	     && grub_get_time_ms () < endtime);
      if (hba->bios_handoff & GRUB_AHCI_BIOS_HANDOFF_BIOS_OWNED)
	{
	  grub_dprintf ("ahci", "Forcibly taking ownership\n");
	  hba->bios_handoff = GRUB_AHCI_BIOS_HANDOFF_OS_OWNED;
	  hba->bios_handoff |= GRUB_AHCI_BIOS_HANDOFF_OS_OWNERSHIP_CHANGED;
	}
```

```c
GRUB_MOD_INIT(ahci)
{
  grub_stop_disk_firmware ();

  /* AHCI initialization.  */
  grub_ahci_initialize ();

  /* AHCI devices are handled by scsi.mod.  */
  grub_ata_dev_register (&grub_ahci_dev);
```

咱们顺着模块入口念。第 1142 行调的是 `grub_stop_disk_firmware()`，把起点注册的 UEFI 固件盘整个注销，第 1145 行才跑自己的初始化，第 1148 行把设备登记进了 ata 层。初始化的活全在碰硬件，`grub_ahci_initialize` 用 `grub_pci_iterate` 扫了一遍 PCI 总线（第 664 行），PCI 是外设挂在主板上的总线，AHCI 控制器按类码 `0x010601` 认了出来（第 193 到 198 行）。认出来的下一步是打开内存空间与总线主控（第 209 到 211 行），第 5 号 BAR 映射成了 HBA 寄存器区（第 200 到 207 行与第 213 到 214 行），BAR 是 PCI 设备报出寄存器位置的窗口，HBA 是主机侧的控制器寄存器区。控制器起来的时候还有一套动作，置的是 `AHCI_EN`（第 297 到 331 行），置五次不成的话就放弃。按 `ports_implemented` 逐口地建设备结构（第 347 到 365 行）。给每口分 DMA 命令表并写进端口的基址寄存器（第 367 到 406 行与第 449 到 472 行），起转与上电也做了，等的是设备就绪（第 493 到 526 行），随后的置 ST 等 CR 在第 597 到 618 行，ST 与 CR 是端口寄存器里的启动位与运行位。DMA 是设备绕开处理器直接搬内存的机制。

条件与分支咱们单独记。`grub_stop_disk_firmware` 的本体是 `include/grub/disk.h` 第 280 到 289 行的内联函数，置上了 `grub_disk_firmware_is_tainted` 以后就调 `grub_disk_firmware_fini` 指针，第 283 行的注释写明了意图，防的是两套驱动同时操作同一批盘。efidisk 侧接指针的是 `grub_efidisk_fini`（`efidisk.c` 第 654 到 664 行），它把三张链表释放了，也把磁盘设备注销了。移交正文里的超时咱们也看到了，UEFI 固件占着的时候就写上 `OS_OWNED` 并等上一秒，等不到的时候就得强夺。识别 ATAPI 设备的端口签名是 `0xeb14`（第 643 到 645 行），ATAPI 指的是光驱一类走包命令的设备。

白话咱们收住，装载 ahci 的当下，GRUB 从用 UEFI 固件的盘切换到用自己的盘，切换的开关就是 `grub_disk_firmware_fini` 指针本身，efidisk 在起点把指针挂好了，ahci 在装载的时候把指针按了下去。

## 对照面：自带路的一条读写命令

自带路的读写本体是 `grub_ahci_readwrite_real`（`ahci.c` 第 915 到 1093 行），GRUB 自己组装的是 ATA 命令。命令表里各字段控制器怎么消费，GRUB 的源码注释没有解释，咱们只能从代码用法读出行为，所以说法写到填表与等完成为止，不往字段的语义里走。轮询与错误处理的一段咱们贴出来（第 1040 到 1056 行）。

```c
  while ((dev->hba->ports[dev->port].command_issue & 1))
    if (grub_get_time_ms () > endtime ||
	(dev->hba->ports[dev->port].intstatus & GRUB_AHCI_HBA_PORT_IS_FATAL_MASK))
      {
	grub_dprintf ("ahci", "AHCI status <%x %x %x %x>\n",
		      dev->hba->ports[dev->port].command_issue,
		      dev->hba->ports[dev->port].sata_active,
		      dev->hba->ports[dev->port].intstatus,
		      dev->hba->ports[dev->port].task_file_data);
	dev->hba->ports[dev->port].command_issue = 0;
	if (dev->hba->ports[dev->port].intstatus & GRUB_AHCI_HBA_PORT_IS_FATAL_MASK)
	  err = grub_error (GRUB_ERR_IO, "AHCI transfer error");
	else
	  err = grub_error (GRUB_ERR_IO, "AHCI transfer timed out");
	if (!reset)
	  grub_ahci_reset_port (dev, 1);
	break;
```

填表的动作咱们从代码念。`taskfile` 的字节按寄存器映射表（第 853 到 863 行）填了进去，落进的是命令区（第 988 到 991 行）。命令描述块里写的，是数据缓冲的物理地址与长度（第 1004 到 1006 行）。数据缓冲另配的是一段 DMA 内存（第 949 到 952 行），写之前把数据拷了进去（第 1016 到 1017 行），读之后把数据拷了出来（第 1088 到 1089 行）。命令的发布在第 1033 到 1034 行，置上的是 `sata_active` 与 `command_issue`，控制器见到位就开始搬了。轮询的起点在第 1040 行，限时给了 20 秒（第 1039 行）。

贴出的段咱们对着念，`command_issue` 是一直置着的，等的是控制器来清它，时间就这么往超时走，或者致命中断位置了位（宏 `GRUB_AHCI_HBA_PORT_IS_FATAL_MASK` 的定义在 `ahci.c` 的第 93 到 97 行，各中断位的枚举在第 87 到 91 行），两种情形都进了错误分支，分别报的是 `AHCI transfer error` 与 `AHCI transfer timed out`（第 1050 到 1053 行）。紧跟着第 1054 到 1055 行调的是 `grub_ahci_reset_port(dev, 1)`，端口被强制复位了，复位的本体从第 866 行起。入口处还查的，是 ATAPI 的命令长度与缓冲上限（第 943 到 947 行）。白话咱们摆在一起比，读的同样是几个扇区，UEFI 固件路是一行函数的调用，自带路填的是表，DMA 的缓冲也要另配，命令也是自己发布的，等的方式是轮询，超时了还要复位端口，是实打实的一整套。

## 对照面：自带路也要走进同一个插槽

ahci 的盘还要再包一层，包好了才能走进 GRUB 磁盘层。它在 ata 层登记（`ahci.c` 第 1129 到 1134 行的 `grub_ahci_dev`），咱们接着看 ata 层怎么把它包成 GRUB 磁盘设备，咱们贴出的结构是 `grub_atadisk_dev`（`grub-core/disk/ata.c` 第 508 到 514 行），设备编号用的是 `GRUB_DISK_DEVICE_ATA_ID`（`include/grub/disk.h` 第 43 行）。读写在 `ata.c` 的第 346 行转到 `ata->dev->readwrite`，落回自带路的读写本体，注册的动作在第 672 行，ata 模块装载的时候做。

```c
static struct grub_disk_dev grub_atadisk_dev =
  {
    .name = "ATA",
    .id = GRUB_DISK_DEVICE_ATA_ID,
    .disk_iterate = grub_ata_iterate,
    .disk_open = grub_ata_open,
    .disk_close = grub_ata_close,
```

有一处对不上的地方，咱们照实记。`ahci.c` 第 1147 行的注释说设备归 `scsi.mod` 管，工作副本里实际登记的却是 ata 设备（第 1148 行），注释与代码说的不一致。scsi 的一侧咱们核到一处，`GRUB_MOD_INIT(ata)` 在第 675 行把 ATAPI 设备注册成了 scsi 设备（结构 `grub_atapi_dev` 在第 658 到 665 行），管的应该是 ATAPI 链，与 ahci 的盘不重合，ata 与 scsi 两条链的完整分工咱们没有核到，咱们停在读到的字面。

白话咱们也收住，自带驱动要分的是两层，盘接的其实是 ata 这层抽象，ata 再包成统一的 GRUB 磁盘设备，在同一个插槽里与 efidisk 会合了以后，上层读盘的代码分辨不出底下搬数据的是 UEFI 固件还是控制器。

## 走不通的三种情形

头一种情形出在 `open` 的检查上，咱们从 `media` 结构看起。`io_align` 不是 2 的幂也不是 0（第 517 行），或者 `block_size` 不是 2 的幂或者为 0（第 523 行），open 在两处检查上返回的是 `GRUB_ERR_IO`（第 518 行与第 524 行），盘就打不开了。几何字段是 UEFI 固件填写的，GRUB 这一侧是无法修正的，efidisk 对 UEFI 固件给的几何全盘信任，没有兜底的机制，GRUB 里就少了一块可用的盘。

第二种情形出在读的环节，咱们跟着 `grub_efidisk_read` 走一遍。它调 UEFI 固件的 `read_blocks` 以后，返回的状态码不是 `GRUB_EFI_SUCCESS`（第 607 行与第 609 到 615 行），典型的例子是光驱里没有盘。第 609 到 610 行把 `GRUB_EFI_NO_MEDIA` 翻成了 `GRUB_ERR_OUT_OF_RANGE`，其余的翻成 `GRUB_ERR_READ_ERROR`（第 611 到 615 行），错误消息带上的是盘名与扇区号。GRUB 的磁盘层拿到错误，读文件的调用跟着失败，咱们看到 efidisk 不重试，也不区分故障的原因，翻译完了就往上抛。

第三种情形出在自带路的读写里，咱们跟着它走一遍。`grub_ahci_readwrite_real` 置了 `command_issue`（第 1034 行）以后，代码用轮询的方式等控制器清位，限时给的是 20 秒（第 1039 行）。超时了，或者致命中断位置了位（第 1042 行），就清掉了 `command_issue`，按致命中断位的有无报传输错误或者超时，`reset` 参数为 0 的时候还强制复位端口（`grub_ahci_reset_port` 从第 866 行起）。调用方拿到的是 `GRUB_ERR_IO`，端口已经完成了复位，下一次命令就在复位后的端口上重试。咱们把 UEFI 固件路拿来对照着看，UEFI 固件路连重试的动作都没有，更不用说复位了，自带路这边自己收拾自己的现场，收拾完了把错误交上去。

## 终点与前四编的收束

终点咱们分开数。走 UEFI 固件路的时候，GRUB 接到的是 UEFI 固件备好的按块读写服务，改动落在一次枚举加一次注册的两步上（`init.c` 第 120 行，`efidisk.c` 的第 671 到 672 行），UEFI 固件的每个盘在 GRUB 里有 hd0 这类的名字，此后每个扇区的读写都是一次协议调用，efidisk 只调协议的函数，硬件是全程一个寄存器都没碰过的。装载自带驱动的时候才反转，UEFI 固件盘停了下来（`ahci.c` 第 1142 行），控制器也由 GRUB 接管了，命令改成自己发了。本篇留给编五一套能按盘名读块的磁盘抽象，错误翻译也做好了，编五从介质读镜像的问题就接在它上面。

编四写到这里就收束了，本册前四编各收了什么，笔者对着本册的篇名列一遍。编一收的是启动总图与读法，收了划段（01）怎么划，芯片固件、启动程序和应用各管什么（02），也对照了 Cortex-M、U-Boot 直启 Linux 与 UEFI 启动 GRUB 的三条路（03），把读前怎么选定源码版本、目标机器和构建配置（04）交代了。编二收的是复位、取指和最早可用的内存，咱们记下了复位原因（05）从哪里查，看清了复位向量、入口地址与初始栈指针（06）怎么摆，也核过了 UEFI 固件怎样选下一段（07），画下了早期内存图（08）。编三收的是从汇编入口到 C 与 C++，进了第一个 C 函数（09），讲清了链接脚本（10），走完了 .data 复制与 .bss 清零（11），接上了 C++ 全局构造（12），也把重定位（13）补上了。编四收的是硬件与驱动初始化，收了外设从不可用到可访问（14），把外部 DRAM 带了起来（15），点起了早期串口和计时器（16），看过了轮询中断与看门狗（17），做完了 SD/eMMC 与 SPI Flash 的初始化（18），读了板级代码和设备树（19），也走了 U-Boot 绑定与探测（20），末一篇就是本篇的自己初始化还是沿用固件服务（21）。

下一编接手的问题咱们也照着写，写法是总纲读法里编末指出下一编的约定，下一篇的链接就不挂了。编五的名字是从介质读镜像，再把它装到能运行的位置，盘抽象已经收好了，镜像摆在介质的什么位置，咱们把这一问留给编五。编五头一篇的标题是裸 Flash 怎么找镜像：固定地址、分区和存放镜像的槽位（第 22 篇，对应的文件是 22-finding-images-on-flash.md）。本篇是编四的末篇，编末指下一编的约定咱们照着做了，就写到这里了，咱们编五见。
