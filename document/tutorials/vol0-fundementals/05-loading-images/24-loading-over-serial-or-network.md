---
title: "24 · 镜像从串口或网络来时，怎样把传输和装载分开"
description: "跟着 tftpboot 与 loady 把文件收进内存，再跟着 bootm 读头验格式，看传输与装载怎么靠一个地址与两个环境变量分开交接。"
chapter: 5
order: 24
platform: u-boot
difficulty: advanced
language: c
tags:
  - u-boot
  - tftp
  - ymodem
  - bootm
---

# 镜像从串口或网络来时，怎样把传输和装载分开

上一篇咱们停在[从磁盘块到文件：设备、分区和文件系统分别做什么](23-from-disk-blocks-to-files.md)，收在 `load` 命令把分区上的文件读进内存，`fileaddr` 记的是传到了哪，`filesize` 记的是传了多少字节，两个环境变量刚写好的地方。本篇假设咱们会 C 的基本语法，也读过编五开头的篇目，手边要有 U-Boot 的工作副本。本篇只读了源码，构建咱们没有做，QEMU 与真正的开发板上咱们也没有观察过，下面的行号全部对着咱们取的提交。

本篇读的还是 U-Boot，咱们取的提交是 `40bafcab3bea`。镜像走网络的话就用 `tftpboot` 命令，TFTP 是靠 UDP 搬文件的一个小协议，UDP 是不保证每个包都送到的网际传送方式。镜像走串口的话就用 `loady` 命令，ymodem 是串口线上传文件的一个协议，xmodem 是它更早的简化版，U-Boot 把两个协议的实现合在 `common/xyzModem.c` 一份代码里。最后的收尾归 `bootm` 命令管，它从内存里读的是镜像头，格式认过了，校验也做完了，咱们把两条传输路与一条装载路分开走一遍。

进门前咱们把两个词分清。传输是把字节从网络或串口搬进内存的动作，搬运的一方不认识字节的内容。装载读的是内存里的镜像头，格式验过了，必要时解压搬迁了再往下走，把处理器交给入口地址的动作。U-Boot 里这两件事由不同的命令分担，中间靠一个全局地址与两个环境变量交接，本篇的主线就是把这个界线在源码里走一遍。

## 一个地址两头用：image_load_addr 从哪里来

交接的头一样东西是全局变量 `image_load_addr`，咱们把它叫作装载地址，它记的是传输命令写到哪与装载命令从哪读的那个地址。定义在 `boot/image-board.c` 的第 91 行，咱们贴出来。

```c
ulong image_load_addr = CONFIG_SYS_LOAD_ADDR;	/* Default Load Address */
```

初值来自的是板级配置 `CONFIG_SYS_LOAD_ADDR`，Kconfig 的菜单里每类平台各有一个默认，sunxi 平台的默认是 `0x42000000`，i.MX6 的一部分型号是 `0x12000000`（`Kconfig` 第 620 到 636 行）。启动序列里还安排了一次覆盖，咱们在 `common/board_r.c` 的第 466 到 468 行核到，注释写的是 Initialize from environment，`image_load_addr = env_get_ulong("loadaddr", 16, image_load_addr)` 一行用环境变量 `loadaddr` 覆盖了它，环境变量缺了或者解析不动就保留配置给的初值。所以内存里哪一块被当作默认装载位置，配置定的是初值，环境变量定的是现值，全 U-Boot 读写的是同一个变量。之后的传输命令与装载命令都读写它。`tftpboot` 不带参数的时候把文件装到这里，`loady` 成功后把它回写成本次的地址，`bootm` 与 `booti` 不带参数时从这里读的也是它，咱们在后文逐个对上。

> 咱们把开关的出处记在这，网络路吃的是 `CONFIG_CMD_TFTPBOOT`（`cmd/Kconfig` 第 2312 行起）与 `CONFIG_CMD_DHCP`，DHCP 是自动向服务器要 IP 地址这类网络配置的协议，串口路吃的是 `CONFIG_CMD_LOADB`（第 1430 行起）与 `CONFIG_CMD_LOADS`，装载路吃的是 `CONFIG_CMD_BOOTM`，legacy 镜像（U-Boot 自己的老格式）的支持由 `CONFIG_LEGACY_IMAGE_FORMAT` 带进来。

## 网络路：netboot_common 进门，net_loop 收尾写下两个变量

网络侧的入口咱们从 `tftpboot` 看起。命令定义在 `cmd/net.c` 的第 61 到 65 行，处理函数 `do_tftpb`（第 42 到 50 行）打完了两个性能打点就把活转出去，打点用的 `bootstage` 是 U-Boot 记每步耗时的设施，是不碰数据的。转去的函数是 `netboot_common`（第 353 行起），`dhcp` 命令走的也是它，协议换成了 DHCP，网络装载命令全是在同一个函数汇合的。进门的一段咱们贴在下面（`cmd/net.c` 第 360 到 366 行），函数把记录文件名的开关清掉，再拿环境变量 `loadaddr` 预设装载地址。

```c
	net_boot_file_name_explicit = false;
	*net_boot_file_name = '\0';

	/* pre-set image_load_addr */
	s = env_get("loadaddr");
	if (s != NULL)
		image_load_addr = hextoul(s, NULL);
```

参数的解析在 `parse_args`（第 289 到 351 行），咱们把分支数了数。不带参数的话就用环境变量 `bootfile` 当文件名，给一个参数时按像不像十六进制数来猜是地址还是文件名，源码注释自己把两种形态写明了（第 313 到 323 行），给两个参数就是地址加文件名（第 331 到 334 行）。参数齐了就调 `net_loop(proto)`，控制权交给了网络状态机，状态机是拿一个状态变量记进度的，按状态决定下一步的写法。

`net_loop` 在 `net/net.c` 的第 417 行起，进门清了状态，网卡也初始化了，`eth_init` 失败的话就直接返回（第 442 到 450 行）。`net_check_prereq` 查网络的前置条件，过了以后 `TFTPGET` 分支在第 493 行调 `tftp_start(protocol)`，随后函数进一个没有退出条件的收包循环，循环里的每一圈让出处理器、查超时、收包。收包回调把状态变量置成了成功以后，循环就进了收尾段，成功的分支咱们贴出来（`net/net.c` 第 680 到 687 行）。

```c
		case NETLOOP_SUCCESS:
			net_cleanup_loop();
			if (net_boot_file_size > 0) {
				printf("Bytes transferred = %u (%x hex)\n",
				       net_boot_file_size, net_boot_file_size);
				env_set_hex("filesize", net_boot_file_size);
				env_set_hex("fileaddr", image_load_addr);
			}
```

`filesize` 记本次传了多少字节，`fileaddr` 记传到了哪，加上开头的 `image_load_addr`，传输侧交给装载侧的就是这三样，咱们数齐了。函数随后关掉了网卡，返回值按收没收到字节折成了 1 或 0，再往下就归命令层走了。

## 搬运的落点：store_block 算偏移加复制，不看内容

TFTP 的包进来以后，写内存的活归 `store_block`，位置在 `net/tftp.c` 的第 149 到 174 行，咱们按前半与后半贴。

```c
static inline int store_block(int block, uchar *src, unsigned int len)
{
	ulong offset = block * tftp_block_size + tftp_block_wrap_offset -
			tftp_block_size;
	ulong newsize = offset + len;
	ulong store_addr = tftp_load_addr + offset;
	void *ptr;

	if (CONFIG_IS_ENABLED(LMB)) {
		if (store_addr < tftp_load_addr ||
		    lmb_read_check(store_addr, len)) {
			puts("\nTFTP error: ");
			puts("trying to overwrite reserved memory...\n");
			return -1;
		}
	}
```

前半算地址加查边界。偏移是按块号乘块尺寸得出来的，块号是 16 位的，传大文件的时候从 65535 绕回 0，`tftp_block_wrap_offset` 补的就是回绕的量，大文件因此能跨过块号一圈的地址边界。LMB 是 U-Boot 记着哪段内存不能碰的一张表，开着 `CONFIG_LMB` 的时候写以前查一遍，地址下溢到装载地址以前，或者是盖进了保留区，都当场拒绝了，打出 `trying to overwrite reserved memory` 的提示。后半咱们接着贴（第 166 到 174 行）。

```c
	ptr = map_sysmem(store_addr, len);
	memcpy(ptr, src, len);
	unmap_sysmem(ptr);

	if (net_boot_file_size < newsize)
		net_boot_file_size = newsize;

	return 0;
}
```

复制就在中间的三行，`memcpy` 把包里的字节搬进算好的地址，总长度顺手往上顶了。参数里的 `src` 指着包的载荷，分拣时已经跳过了两字节操作码与两字节块号。咱们对着函数从头看到尾，它没有一行判断字节像什么，写的是内核还是图片，对它来说都是没有区别的，知道的只有装到哪、多少字节、从哪台服务器的哪个文件搬来。

包的分拣在 `tftp_handler`（第 632 到 687 行），DATA 包要过序号的检查。状态刚从请求转成数据的时候块号必须是 1，这是第 647 行的断言，重复的块在第 657 到 660 行被丢弃，块号回绕是 `update_block_number` 补记的（第 268 到 273 行），这一段是咱们转述的。检查过了之后，写内存的活交给 `store_block`。

结尾的信号是包长，这一点咱们记在这里。长度不足一个块尺寸的包按 TFTP 的规则当末块，RFC 1350 约定的是不足整块即末块，函数随即调的是 `tftp_complete`（第 673 到 677 行），随后打的是传输速率，给 UEFI 层记了一条装载记录（第 298 到 301 行），来源标的是 Net。UEFI 是统一可扩展固件接口的简称，说的是主板上的那一段程序，后面的来源记录都记在它的名下。随后的动作是把状态置成了成功（第 302 行），收包循环看到状态就收摊了。ERROR 包是分两路的，文件不存在或者没权限的话就放弃，其余的错误码从头再来（第 689 到 710 行）。

还有一处咱们记下，`tftp_start` 开工时把全局的 `image_load_addr` 复制进本文件的 `tftp_load_addr`（第 732 行），往后写内存用的都是副本，全局变量本身是不动的。开工这一段（第 925 到 930 行）定的是装载地址，打印 Load address 这样的提示，随后注册了两个回调，UDP 的收包归 `tftp_handler`，超时归的是 `tftp_timeout_handler`（第 934 到 935 行）。这一点与串口侧是不同的，串口传完是要改写全局变量的，咱们到串口的小节再对。

## 衔接只有一处：autostart 开着才自动进 bootm

传输完成了以后要不要顺势装载，U-Boot 只留了一个衔接点。`netboot_common` 在第 418 行调用了 `bootm_maybe_autostart`，咱们把函数贴出来（`cmd/bootm.c` 第 172 到 184 行）。

```c
int bootm_maybe_autostart(struct cmd_tbl *cmdtp, const char *cmd)
{
	if (env_get_autostart()) {
		char *local_args[2];
		local_args[0] = (char *)cmd;
		local_args[1] = NULL;
		printf("Automatic boot of image at addr 0x%08lX ...\n",
		       image_load_addr);
		return do_bootm(cmdtp, 0, 1, local_args);
	}

	return 0;
}
```

管开关的是环境变量 `autostart`，咱们在 `env/common.c` 的第 348 到 351 行找到查询函数，认 y 与 yes 一类的肯定回答，函数体就是下面的一行。

```c
bool env_get_autostart(void)
{
	return env_get_yesno("autostart") == 1;
}
```

变量没设或者设成 0 的时候函数原样返回，传输命令就此收了场，镜像留在内存里等的是下一道命令。变量开着时它构造一个只有命令名的参数表去调 `do_bootm`，镜像地址用的正是 `image_load_addr`。所以默认的路是传完就停在提示符，想让传输直接带出装载的话，这就得咱们自己去设 `autostart` 了。

名字相近的还有 `autoload`，它管的是另一段，咱们把两个变量分开。`dhcp` 与 `bootp` 拿到了网络配置以后，BOOTP 是 DHCP 的前身，同样是自动向服务器要 IP 地址的协议，`net_auto_load`（`net/net.c` 第 287 到 337 行）看 `autoload` 的值决定要不要顺势拉 `bootfile`，这一侧的衔接点在 `net/bootp.c` 第 396 到 399 行，设成 0 的话就只配网络不拉文件，不设它反而会自动走一次 TFTP。两个变量一个管的是启动，一个管的是拉文件，正文里咱们不混着叫。

## 串口路：loady 回写地址，ymodem 只留 filesize

咱们转到串口侧，这边是没有状态机的，`loady` 是一个普通的命令函数。命令注册在 `cmd/load.c` 的第 1175 到 1181 行，说明写的是 `load binary file over serial line (ymodem mode)`。`loadb` 与 `loadx` 跟它共用的是一个处理函数 `do_load_serial_bin`（第 448 行起），靠 `argv[0]` 里的命令名分流。

装载地址的定法咱们数出三级兜底，配置常数 `CONFIG_SYS_LOAD_ADDR` 做的是底，环境变量 `loadaddr` 盖了中间一层，命令行参数再盖的是最上一层（`cmd/load.c` 第 458 到 469 行）。第三个参数给了波特率就现场切，切完了要等用户敲回车才开始传，传完了再切回去（第 541 到 553 行），这一段是咱们转述的。轮到 `loady` 自己的分支，咱们贴出来（第 492 到 508 行）。

```c
	if (strcmp(argv[0],"loady")==0) {
		printf("## Ready for binary (ymodem) download "
			"to 0x%08lX at %d bps...\n",
			offset,
			load_baudrate);

		addr = load_serial_ymodem(offset, xyzModem_ymodem);

		if (addr == ~0) {
			image_load_addr = 0;
			printf("## Binary (ymodem) download aborted\n");
			rcode = 1;
		} else {
			printf("## Start Addr      = 0x%08lX\n", addr);
			image_load_addr = addr;
		}
	} else if (strcmp(argv[0],"loadx")==0) {
```

成功的路上返回的地址被打印成 Start Addr，还回写进了全局的 `image_load_addr`，失败时返回的是 `~0`，全局变量就清零了，命令报了失败。这里咱们跟 TFTP 对一下，TFTP 传完了全局变量不动，`loady` 传完把它改成本次的地址，两边对交接变量的写法不对称。装载侧不带参数时读的就是它，所以串口传完接着敲 `bootm`，地址是现成的。

收包的循环咱们到 `load_serial_ymodem`（`cmd/load.c` 第 1003 到 1070 行）里走一圈，每回从协议层拿的字节最多 1024，目标地址按起点加已收的长度算出来。地址要是登记过的 NOR flash 扇区，NOR flash 是能按地址直接读的一种闪存，就走的是 `flash_write` 擦写，没登记的就当普通内存复制。协议的本体在 `common/xyzModem.c`，读侧的 `xyzModem_stream_read`（第 520 行起）维护一个期望块号，帧的块号对上才收，对上一次的块号就补一个确认催发送方前进（转述），都不是的话就报序列错。ymodem 的文件长度在头帧里带来，末块不足的部分用 EOF 字符填满，读侧按文件长度把填充剪掉了再交上来，xmodem 就没有文件长度了，只能看到连续的填充字符才起疑，扣住了不发，等下一帧到了再定（第 556 到 575 行）。收尾的一段在下面（`cmd/load.c` 第 1056 到 1070 行）。

```c
	} else {
		printf("\n%s\n", xyzModem_error(err));
		return (~0); /* Download aborted */
	}

	xyzModem_stream_terminate(false, &getcxmodem);
	xyzModem_stream_close(&err);

	flush_cache(offset, ALIGN(size, ARCH_DMA_MINALIGN));

	printf("## Total Size      = 0x%08x = %d Bytes\n", size, size);
	env_set_hex("filesize", size);

	return offset;
}
```

头三行是打开失败的支路，返回的是 `~0`。正常收完走下面的收尾，协议层关掉了，高速缓存是处理器攒读写用的快速存储，`flush_cache` 把改过还没写回内存的脏行刷下去（第 1064 行），总长度打进了终端，`filesize` 把字节数记下了，还往 UEFI 层记了一条装载记录，来源标的是 Uart（第 1052 到 1054 行）。跟 TFTP 对着看的话，这边多了显式的 `flush_cache`，环境变量只写了 `filesize` 没写 `fileaddr`，TFTP 收包后的一致性靠什么补上，咱们没有核到，证据的小节里照实记。

## 装载侧：bootm 认出格式才往下走

装载的入口是 `do_bootm`（`cmd/bootm.c` 第 132 行），它干的事是把头一个参数按形态分流，能整体解析成十六进制数的，或者带 FIT 后缀的写法，就按正常启动的路走。FIT 是把内核与设备树打包在一起的新格式，开头是一张合法的设备树头。别的形态交给子命令处理，那边咱们没有展开。正常启动把参数装进了一个结构，交给的是 `bootm_run`（第 1377 行），bootm 把装载拆成一串带名字的步骤，从 START、FINDOS、PRE_LOAD、FINDOTHER、LOADOS 这样的名字起头，再加上通用的测量与跳转（第 1363 到 1389 行）。

FINDOS 那一步是解释动作的起点，`bootm_find_os` 在这里调的是 `boot_get_kernel`（`boot/bootm.c` 第 127 行），失败就打出 `can't get kernel image` 的报错返回（`boot/bootm.c` 第 350 到 359 行）。镜像地址的取法在 `bootm_data_addr`，咱们把它贴出来（第 297 到 307 行）。

```c
static ulong bootm_data_addr(const char *addr_str)
{
	ulong addr;

	if (addr_str)
		addr = hextoul(addr_str, NULL);
	else
		addr = image_load_addr;

	return addr;
}
```

命令行给了地址字符串就解析它，没给就用的是 `image_load_addr`，这正是装载侧消费交接变量的那个点，传输侧写进去的数，在这里被读了出来。格式判定集中在 `boot_get_kernel` 调用的 `genimg_get_format`（`boot/image-board.c` 第 252 到 270 行），函数咱们贴在下面。

```c
int genimg_get_format(const void *img_addr)
{
	if (CONFIG_IS_ENABLED(LEGACY_IMAGE_FORMAT)) {
		const struct legacy_img_hdr *hdr;

		hdr = (const struct legacy_img_hdr *)img_addr;
		if (image_check_magic(hdr))
			return IMAGE_FORMAT_LEGACY;
	}
	if (CONFIG_IS_ENABLED(FIT) || CONFIG_IS_ENABLED(OF_LIBFDT)) {
		if (!fdt_check_header(img_addr))
			return IMAGE_FORMAT_FIT;
	}
	if (IS_ENABLED(CONFIG_ANDROID_BOOT_IMAGE) &&
	    is_android_boot_image_header(img_addr))
		return IMAGE_FORMAT_ANDROID;

	return IMAGE_FORMAT_INVALID;
}
```

判定咱们按次序捋一遍。legacy 是 U-Boot 自己的老格式，头部带的是魔数与两级校验值，魔数是挑出来认格式的固定常数，legacy 用的是 `IH_MAGIC`，它的值为 `0x27051956`（`include/image.h` 第 316 行），开头对上了就进 legacy 路验头。FIT 靠一张合法的设备树头认出，Android boot image 走的又是另一种头，都对不上的时候就返回无效，`boot_get_kernel` 当场就报错了。

legacy 路的验头在 `image_get_kernel`（`boot/bootm.c` 第 71 到 108 行），四道检查是按次序走的，魔数、头自身的循环冗余校验（CRC，一种按内容算出来的校验值）、数据的 CRC、目标架构。魔数不过当场打出 `Bad Magic Number` 返回（第 75 到 79 行），数据的 CRC 只在环境变量 `verify` 开着时查（`boot/bootm.c` 第 91 到 99 行），任何一道不过都返回 NULL，`boot_get_kernel` 把它翻成了错误码。过检查后按头里的字段取数据段与长度，镜像头还拷了一份进全局的结构，防止解压的时候被覆盖（第 200 到 208 行），这段是咱们转述的。

## 对照腿 booti：交接面不变，解释器换一个

`booti` 是同一套交接变量的另一个消费者，咱们拿它对照。不带参数时镜像地址取的也是 `image_load_addr`（`cmd/booti.c` 第 42 行），它认识的是 arm64 内核的裸 Image，头比 legacy 的薄得多，64 字节里就只有魔数加几个字段了，两级 CRC 是没有的。开工时它探开头是不是压缩镜像（第 51 行的 `image_decomp_type`），是压缩的就要求环境变量给出解压场地，缺了直接报错（第 53 到 58 行），这里是咱们转述的。

`booti_setup`（`arch/arm/lib/image.c` 第 31 到 55 行）读的就是这个头，魔数不对的话打出 `Bad Linux ARM64 Image magic` 返回（第 42 到 45 行），旧内核头里没有 `image_size` 字段的话，是按 16 兆字节估算的（第 52 到 55 行）。算出的重定位地址与原地址不同就 `memmove` 搬一次，入口记进的是 `images->ep`（`cmd/booti.c` 第 77 到 90 行）。这套实现每个架构配了一份，riscv 的实现咱们只核到文件存在，正文按 arm 的版本写。传输侧交的还是地址加长度，装载侧换一个认识裸内核头的解释器，交接面是没有变的。

## 走不通的几种情形

TFTP 的情形咱们摆的是写进保留内存。`image_load_addr` 指到 LMB 表登记的区域附近，算出的地址盖进保留区或者下溢，`store_block` 第 157 到 164 行的检查命中，打出保留内存的报错返回 -1，`tftp_handler` 随后把状态置成了失败（第 666 到 669 行），主循环走的是失败支，命令以失败收了场。传输中止了，镜像残缺地留在内存里，`filesize` 是没有设置的，因为收尾只在成功的时候写它，`CONFIG_LMB` 关掉的时候检查整个不存在，写坏内存这件事是没有防线的。

串口侧的情形咱们摆中途取消。对端发了取消帧，或者报错的是协议层超时，`load_serial_ymodem` 的错误支返回 `~0`（第 1045 到 1050 行），第 500 到 503 行判出了 `~0` 以后把 `image_load_addr` 清零，打出下载中止的提示，命令返回的是 1。跟 TFTP 不同的是，ymodem 的失败会改写交接变量，之后不带参数的 `bootm` 拿到地址 0，就跟着失败一次了。

装载侧的情形咱们摆魔数对不上。传了个文本文件上去就敲 `bootm`，legacy 路的魔数检查不过，打出了 `Bad Magic Number` 返回（第 75 到 79 行），`boot_get_kernel` 把它翻成了错误码（第 177 到 178 行）。走 `booti` 的话，报的是 `Bad Linux ARM64 Image magic`（第 42 到 45 行）。两处的报错文本不同，指向的校验层也不同，启动就中止了，控制权回到 U-Boot 的命令行，传输侧留下的字节数与 `fileaddr` 都还在，只有解释被拒了。

## 终点与交接

终点咱们分开数。接到的东西是就绪的 U-Boot 命令行，`image_load_addr` 已经按配置初值加环境变量初始化好了（`common/board_r.c` 第 467 行），网络路要求的是网卡可用，串口路要求的是串口可用。传输侧改掉的是一段内存与两个环境变量，从 `image_load_addr` 起的一段被写进镜像字节，`filesize` 与 `fileaddr` 在网络路是成对出现的（`net/net.c` 第 685 到 686 行），串口路留的只有 `filesize`（`cmd/load.c` 第 1067 行），UEFI 层各得了一条来源记录，网络记录标的是 Net，串口记录标的是 Uart。`loady` 还把 `image_load_addr` 回写成本次的地址，TFTP 侧的全局变量不动，副本所在的是 `tftp_load_addr`。

装载侧做的事咱们从头看到尾。从交接地址读的是头，`genimg_get_format` 认的是格式，legacy 路验的是魔数与两级 CRC，`booti` 路验裸内核头的魔数，按头字段定的是数据段与入口，必要时解压搬迁了再走，入口与边界记进全局的镜像结构，跳转交给状态串的最后一步。走到了这里，内存里有一块头验过的镜像，入口地址也定了，往后具体操作系统的启动参数怎么传，归后面的 U-Boot 册去讲，`filesize` 与 `fileaddr` 加 UEFI 记录是留给下一层消费的接口，跑启动脚本的那一路（`bootmeth_script` 一类的脚本方式）与 UEFI 装载器都从这里拿数，本篇就只讲到设置为止了。

证据咱们照实报，本篇只读了源码，构建咱们没有做，QEMU 与真正的开发板上咱们也没有观察过。TFTP 的包序，ymodem 的填充处理，bootm 的格式判定，都只核了静态代码。有几件事咱们核不到，列成了下面的清单：

- TFTP 的选项协商（服务器用 OACK 包回应咱们开出的块尺寸与窗口尺寸）只核到块尺寸封顶的逻辑，选项应答的分支没有逐行展开，写协商到此为限。
- `xyzModem_stream_open` 的 CRC 模式协商与发起的细节没有逐行读，只核了读侧与调用关系。
- `bootm_run_states`（按状态串逐步执行装载的那个函数）里 LOADOS 以后到跳转之间的解压与假跳转没有展开，正文写到调用层为止。
- TFTP 收包后没有显式的 `flush_cache` 而 ymodem 有，这个不对称只核到代码表面，一致性实际靠什么保证没有核。
- `lmb_read_check` 的库本体没有展开，保留内存表怎么建没有核。
- `CMD_LOADXY_TIMEOUT` 配置与 `loadxy_timeout` 环境变量（两处定的是串口传文件的等待超时，设 0 就是无限等）只核到文档，代码里读它的位置没有定位。

传输与装载到这里就分开走完了，镜像头怎么给出装载范围与入口，咱们还没碰，到了下一篇，[裸二进制、ELF 与 EFI 可执行文件：怎么确定装载范围和入口](25-binary-elf-and-pe-images.md)，咱们在那边接着看。
