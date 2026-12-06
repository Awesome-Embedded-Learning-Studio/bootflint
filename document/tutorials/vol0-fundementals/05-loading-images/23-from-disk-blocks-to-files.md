---
title: "23 · 从磁盘块到文件：设备、分区和文件系统分别做什么"
description: "跟着 U-Boot 的 load 命令从一行命令行字符串走到文件字节进了内存，三层各认各的，读请求收成块请求为止。"
chapter: 5
order: 23
platform: u-boot
difficulty: advanced
language: c
tags:
  - u-boot
  - filesystem
  - partition
  - block-device
---

# 从磁盘块到文件：设备、分区和文件系统分别做什么

上一篇咱们停在[裸 Flash 怎么找镜像：固定地址、分区和存放镜像的槽位](22-finding-images-on-flash.md)，那一篇收在 U-Boot 的 `part_get_info` 报出分区位置、文件系统探测接手的地方，接手以后的这段路就归本篇走完。本篇假设咱们会 C 的基本语法，也读过编五开头的篇目，手边要有 U-Boot 的工作副本。本篇只读了源码，构建咱们没有做，QEMU 与真正的开发板上也没有观察过，下面的行号全部对着咱们取的提交。

本篇读的是 U-Boot，咱们取的提交是 `40bafcab3bea`，主线走 `load` 命令的通用文件系统路，命令的注册由 `CONFIG_CMD_FS_GENERIC` 开关带进来。起点是 shell 里的一行 `load mmc 0:1 82000000 boot.scr`，终点是文件的内容进了内存，环境变量 `fileaddr` 与 `filesize` 也写好了，沿路最深的一次读停在 `drivers/block/blk-uclass.c` 的第 460 行，再往下就是介质驱动的内部，本篇就不展开了。

进门前咱们把三个词对齐。块设备是按固定大小的块编号寻址的设备，U-Boot 给了它一个叫 `struct blk_desc` 的描述符，声明的起点在 `include/blk.h` 的第 55 行。咱们用到的字段，设备类 `uclass_id` 与设备号 `devnum` 打了头，硬件分区号 `hwpart` 跟在了后面，总块数 `lba` 与块大小 `blksz` 收了尾，集中在第 60 到 74 行的是它们。硬件分区号 `hwpart` 咱们多说半句，它记的是 eMMC 芯片内部自带的分区编号，跟介质上 MBR 与 GPT 写的分区表是两层不同的东西，细节咱们留到了还原 `mmc 0:1` 的小节里说。分区是介质上一段带起点的区域，`struct disk_partition` 里的三个数字，起点块的名字是 `start`，块数的名字是 `size`，块大小的名字是 `blksz`，声明在 `include/part.h` 的第 65 到 69 行。文件系统层的函数指针表叫 `fstypes[]`，起点在 `fs/fs.c` 的第 194 行，每种文件系统交一份探测与读文件的实现。咱们把三个层叠着看，块设备答读第几块的问题，分区答起点算在哪一块的问题，文件系统答字节怎么组织成文件的问题。

## 命令入口：wrapper 转交参数，do_load 补默认值

命令的注册在 `cmd/fs.c` 的第 25 到 41 行，咱们把 wrapper 连同注册贴出来。wrapper 干的活只有转交，它把 `load` 命令统一转成了认任何文件系统的调用（第 28 行的 `FS_TYPE_ANY`）。`fatload` 与 `ext4load` 走的也是同一个 `do_load`，差别只在传入的类型，`cmd/fat.c` 的第 32 行传 `FS_TYPE_FAT`，`cmd/ext4.c` 的第 50 行传 `FS_TYPE_EXT`。

```c
static int do_load_wrapper(struct cmd_tbl *cmdtp, int flag, int argc,
			   char *const argv[])
{
	return do_load(cmdtp, flag, argc, argv, FS_TYPE_ANY);
}

U_BOOT_CMD(
	load,	7,	0,	do_load_wrapper,
	"load binary file from a filesystem",
	"<interface> [<dev[:part]> [<addr> [<filename> [bytes [pos]]]]]\n"
	"    - Load binary file 'filename' from partition 'part' on device\n"
	"       type 'interface' instance 'dev' to address 'addr' in memory.\n"
	"      'bytes' gives the size to load in bytes.\n"
	"      If 'bytes' is 0 or omitted, the file is read until the end.\n"
	"      'pos' gives the file byte position to start reading from.\n"
	"      If 'pos' is 0 or omitted, the file is read from the start."
);
```

咱们在 `fs/fs.c` 的第 861 行找到了 `do_load` 的本体，而 `cmd/` 目录里留下的只有转交参数的 wrapper。参数个数的检查在函数的开头，少于两个或多于七个的写法都按用法报错（第 874 到 877 行）。接口名与设备分区串在第 879 行交给了 `fs_set_blk_dev`，失败了就打 `Can't set block device` 返回。

目标地址的来源咱们数出了三级，命令行给了就用命令行的（第 885 行起），没给的就查环境变量 `loadaddr`（第 889 行），两级都落空了就取 `CONFIG_SYS_LOAD_ADDR`（第 893 行）。文件名的解析在没贴出来的第 895 到 903 行，取的是 `argv[4]`，缺了就用环境变量 `bootfile` 兜底，两个都缺了就打 `** No boot file defined **` 返回。

读多少与从哪读的默认值也在这里补了，`bytes` 为 0 的意思是读到文件尾，`pos` 为 0 的意思是从头读（第 904 到 911 行），两个语义都留到读分发的小节里兑现。真正的读发生在第 914 行的 `_fs_read`，它的第五个参数带了 1，意思是读以前要做保留内存的检查。`_fs_read` 成功了，第 933 到 934 行把实际地址与字节数写进了环境变量 `fileaddr` 与 `filesize`，第 921 到 923 行还在 EFI 层记了一笔启动设备，`efi_set_bootdev` 咱们只核到了调用点。

## 探测循环：每种文件系统来认领

文件系统层的心脏是一张表，表的名字叫 `fstypes[]`，咱们在 `fs/fs.c` 的第 194 行找到了它的开头。表项的类型是 `struct fstype_info`，装的是一组函数指针，从探测到收摊的每步操作都有对应的指针（第 163 到 172 行）。FAT 的表项从第 195 行起，`.probe` 指到了 `fat_set_blk_dev`，`.read` 指到了 `fat_read_file`。ext4 的表项从第 228 行起，`.probe` 指到了 `ext4fs_probe`，两边之外的成员咱们就不逐个念了，表里有没有 FAT 与 ext4 的项，由 `CONFIG_FS_FAT` 与 `CONFIG_FS_EXT4` 在编译期定下来了。

裁剪的事咱们也记了一笔，它按配置在编译期做完了，没编进来的文件系统在表里就没有项。表尾还留着一个兜底的哨兵项（第 425 到 442 行），它的类型是 `FS_TYPE_ANY`，名字写的是 unsupported，全部指针都指向了桩函数，桩函数是只报不支持的空实现。`fs_get_info`（第 445 到 457 行）按类型查了表，查不到的时候它返回哨兵，后续的调用都得到不支持的结果。

设置块设备的入口是 `fs_set_blk_dev`（`fs/fs.c` 第 516 行起），咱们把普通路的半段贴出来。函数的头一步在第 521 行查的是虚拟文件系统，说的是不落在介质上的文件系统表项，`null_dev_desc_ok` 为真的表项不需要块设备，probe 收到的描述符是 NULL，命中的话函数当场就返回了。普通的路从第 536 行起，解析层把接口名与设备分区串换成了两个结构，然后按表的顺序逐个 probe，谁返回了 0，谁就把自己的类型记进全局的 `fs_type`，函数也跟着返回了。

```c
	part = part_get_info_by_dev_and_name_or_num(ifname, dev_part_str, &fs_dev_desc,
						    &fs_partition, 1);
	if (part < 0)
		return -1;

	for (i = 0, info = fstypes; i < ARRAY_SIZE(fstypes); i++, info++) {
		if (fstype != FS_TYPE_ANY && info->fstype != FS_TYPE_ANY &&
				fstype != info->fstype)
			continue;

		if (!fs_dev_desc && !info->null_dev_desc_ok)
			continue;

		if (!info->probe(fs_dev_desc, &fs_partition)) {
			fs_type = info->fstype;
			fs_dev_part = part;
			return 0;
		}
	}

	return -1;
}
```

循环里的跳过有三处。指定了类型的时候，类型对不上的表项在第 542 到 544 行跳了过去。解析完了还拿不到块设备描述符，而表项又声明了必须有块设备的，在第 546 到 547 行也跳了过去。probe 失败了不算错，循环换了下一个接着试，全部失败了第 556 行返回 -1，`do_load` 打的就是 `Can't set block device`。探测的顺序就是表项的顺序，FAT 排在了 ext4 的前面，所以一块 FAT 的分区轮不到 ext4 来认领。这个顺序咱们核的是数组的源码顺序，运行期的顺序没有验证，证据的小节里照实记了。白话咱们收一句，认领指的是读分区的头部或固定偏移处比对特征，谁比对中了谁接管。

## 把 mmc 0:1 还原成两个结构

`mmc 0:1` 这串字符是三段信息的打包，接口名挑了设备类，0 挑了同类的第几个设备，冒号后面的 1 挑了分区表里的第几项。解析的入口叫 `part_get_info_by_dev_and_name_or_num`（`disk/part.c` 第 793 到 816 行），它开头试了按 `编号#分区名` 的写法找分区（第 802 到 803 行的委托，往里咱们没核），找不成再走 `blk_get_device_part_str` 的常规解析。

常规解析里咱们挑三处说。设备分区串整个没给的时候，`blk_get_device_part_str`（`disk/part.c` 第 516 行起）就拿环境变量 `bootdevice` 兜了底（第 517 到 521 行），连它也没有了才报 `** No device specified **`。`0:1` 在第 530 到 539 行按冒号切成了设备号串与分区号串，设备号串在第 542 行交给了 `blk_get_device_by_str` 换块设备的描述符。

分区号的写法咱们数出三种。没写的时候第 606 到 607 行补成了 1，写了 auto 的话走第 619 到 661 行的循环，逐个查分区挑第一个带 bootable 标志的，一个都没有就回落到第一个有效的分区（这段咱们转述，没有逐行地贴）。写了数字的话第 557 行转了数直接用，数字后面跟着别的字符，或者写了 0 而调用方不允许整设备的，第 562 行拦了下来。

介质上没有分区表的时候，或者用户写的就是分区号 0（整设备）的时候，第 574 行的分支接了手，设备大小是合法的，又允许整设备访问的话，第 596 行的 `part_get_info_whole_disk` 造了一个盖住整个设备的伪分区项，它的起点是 0 块，块数等于设备的总块数（第 377 到 390 行），文件系统探测拿到的就是它。`allow_whole_dev` 的值由调用方传入，咱们核到 `fs_set_blk_dev` 在第 537 行传了 1，所以 `load mmc 0 addr file` 的读整设备写法在介质没有分区表时是成立的。

块设备怎么定位的问题，咱们跟着设备号串走。`blk_get_device_by_str` 的主体在 `disk/part.c` 的第 400 到 444 行，它处理了带点的写法，点是 eMMC 的硬件分区，第 400 到 409 行按点切了开来，硬件分区是 eMMC 这类芯片内部自带的分区，跟介质上的 MBR 与 GPT 分区是两层不同的东西，MBR 是传统 PC 的分区格式，GPT 是它的后继。设备号在第 411 行按十六进制转了数。

咱们把描述符的查找也跟了下去，它落在了 `blk_get_devnum_by_uclass_idname` 的主体上（`drivers/block/blk-uclass.c` 第 134 到 158 行），规则是遍历设备类 `UCLASS_BLK` 下登记的全部块设备，块设备自己记的 `devnum` 要相等（第 139 到 140 行），它的父设备是 MMC 控制器或 USB 存储这类介质设备，设备类要跟接口名换出来的设备类一致（第 142 到 147 行），两个条件都过了的设备当场就 probe（第 149 行），描述符随之交了上去。

两步的封装在 `get_dev_hwpart`（`disk/part.c` 第 123 到 144 行），它按接口名与设备号拿到了描述符，再经 `blk_dselect_hwpart` 选了硬件分区。接口名到设备类的映射靠两张表（第 118 与 124 行的调用），映射表的本体咱们没逐行核，mmc 映射到 `UCLASS_MMC` 的说法是推定，所以正文只写到按接口名映射为止。MMC 的设备每次取描述符都会调 `part_init` 重读一次介质上的分区表（第 442 到 443 行），注释说的是防止硬件分区切换后拿到旧的表。

## 分区表查表：第 N 项翻译成三个数字

分区表的事咱们从上一篇留下的口子接起。上一篇核 `part_get_info`（`disk/part.c` 第 371 到 375 行）的时候只核到委托关系，它把读第 N 个分区的请求转给了按类型分发的函数，实现就在本篇贴的 `part_get_info_by_type`。类型未知的时候第 349 行走 `part_driver_lookup_type`，逐个调分区驱动的 test 函数去探，各自的 test 去读介质上的特征数据（`part_driver_lookup_type` 上一篇核过第 50 到 73 行），类型已知的时候第 351 行直接按类型取。

```c
int part_get_info_by_type(struct blk_desc *desc, int part, int part_type,
			  struct disk_partition *info)
{
	struct part_driver *drv;
	int ret = -ENOENT;

	if (blk_enabled()) {
		if (part_type == PART_TYPE_UNKNOWN) {
			drv = part_driver_lookup_type(desc);
		} else {
			drv = part_driver_get_type(part_type);
		}

		if (!drv) {
			debug("## Unknown partition table type %x\n",
			      desc->part_type);
			return -EPROTONOSUPPORT;
		}
```

查到了驱动以后，咱们跟着查表的路走，第 360 行把活交给了 `part_driver_get_info`，这个函数头一件事就是把输出的结构清了零，再调具体表驱动的 `get_info`，把第 N 项的起点块号加块数填进了 `struct disk_partition`，块大小与名字也一并写进了同份的结构。驱动没有 `get_info` 方法的返回 `-ENOSYS`，其余的失败在第 361 到 362 行折成了 `-ENOENT`。驱动模型不开的时候，整个函数在结尾返回的是开头定好的初值 `-ENOENT`（第 368 行）。文件系统层拿到的就这些，它不知道也不关心表是 MBR 还是 GPT 写的。

## 两种探测：三个字节与一个魔数

FAT 的探测写在 `fs/fat/fat.c` 的 `fat_set_blk_dev` 里，开关的名字是 `CONFIG_FS_FAT`，咱们把比对特征的后半段贴出来（第 211 行起）。三个偏移常量列在了文件的开头（第 50 到 52 行），块尾签名用的 0x1fe 来自 `DOS_BOOT_MAGIC_OFFSET`，`DOS_FS_TYPE_OFFSET` 给了 FAT 字样要的 0x36，`DOS_FS32_TYPE_OFFSET` 给了 FAT32 要比的 0x52。开头的几行做的是记状态，块大小对齐的缓冲也开好了，第 208 与 209 行把设备与分区记进了文件级的静态变量，后面的 FAT 操作全靠它们，第 212 行从分区的起点读了 1 块进来，比对从读到的内容开始。

```c
	/* Make sure it has a valid FAT header */
	if (blk_dread(cur_dev, cur_part_info.start, 1, buffer) != 1) {
		cur_dev = NULL;
		return -1;
	}

	/* Check if it's actually a DOS volume */
	if (memcmp(buffer + DOS_BOOT_MAGIC_OFFSET, "\x55\xAA", 2)) {
		cur_dev = NULL;
		return -1;
	}

	/* Check for FAT12/FAT16/FAT32 filesystem */
	if (!memcmp(buffer + DOS_FS_TYPE_OFFSET, "FAT", 3))
		return 0;
	if (!memcmp(buffer + DOS_FS32_TYPE_OFFSET, "FAT32", 5))
		return 0;

	cur_dev = NULL;
	return -1;
}
```

三个特征咱们挨个数。头一道是块内偏移 0x1FE 处的两字节 0x55AA 签名（第 218 行），然后偏移 0x36 的三字节 FAT 字样管 FAT12 与 FAT16（第 224 行），偏移 0x52 的五字节字样给 FAT32 用（第 226 行）。哪一步不匹配了，就把全局的 `cur_dev` 清空返回 -1，失败的原因下层不用错误码区分，所以失败了也不报错，换了下一个文件系统接着试。

ext4 的探测入口是 `ext4fs_probe`（`fs/ext4/ext4fs.c` 第 379 到 390 行），咱们跟着它数出了三步。`ext4fs_set_blk_dev`（`fs/ext4/dev.c` 第 38 到 47 行）记下了设备与分区，分区起点块号存进了全局的 `part_offset`（第 44 行），分区的总字节数也按块数乘块大小算好了（第 45 到 46 行）。

超级块的读取在 `ext4_read_superblock`（`fs/ext4/dev.c` 第 56 到 64 行），它把固定的字节位置换算成了块号与块内偏移，交给了 `ext4fs_devread`（第 62 到 63 行），换算的细节咱们对着行号核过了。超级块里记的是文件系统自身的参数，ext 系把它固定在分区起点之后的 1024 字节处，取它的时候不查分区表，位置是写死的。

> 咱们把三处常量的出处也抄在这里，`SUPERBLOCK_START` 的值写的是 2 乘 512（`fs/ext4/ext4_common.h` 第 41 行），长度常量是 `SUPERBLOCK_SIZE` 的 1024（第 42 行），魔数常量 `EXT2_MAGIC` 在 `include/ext_common.h` 的第 32 行。

挂载的检查在 `ext4fs_mount`（`fs/ext4/ext4_common.c` 第 2344 行起），咱们把查魔数的头段贴出来。判据咱们数下来只有一个数字，超级块里的魔数要等于 0xEF53。这套代码自己报的名是 ext2，第 2359 行的注释写的是 `Make sure this is an ext2 filesystem.`，函数名用的却是 ext4，两种叫法就并存了，正文跟着源码的叫法走并点明了。魔数不对走的是 `fail_noerr`，任何的错误信息都不打印（第 2360 到 2361 行），跟 FAT 把 `cur_dev` 清空的做法是同一个意思，都是安静地不认领。

```c
	/* Read the superblock. */
	status = ext4_read_superblock((char *)&data->sblock);

	if (status == 0)
		goto fail;

	/* Make sure this is an ext2 filesystem. */
	if (le16_to_cpu(data->sblock.magic) != EXT2_MAGIC)
		goto fail_noerr;
```

过了魔数的检查，咱们看 `ext4fs_mount` 接着去读根目录的 inode（第 2401 行的 inode 号 2），inode 是文件在文件系统里的登记项，挂载的状态记进了全局的 `ext4fs_root`（第 2405 行），真错误走的是 `fail` 打调试信息，跟安静的 `fail_noerr` 分开了。

## 读分发与保留内存的检查

读文件的统一入口是 `_fs_read`（`fs/fs.c` 第 675 行起），咱们把检查之后的主体贴出来。入口拿着当前的 `fs_type` 查了表（第 678 行），查到的表项是探测阶段选中的函数指针，第 694 行的 `map_sysmem` 把目标地址换成了本地可解引用的指针，第 695 行的 `info->read` 就是分发，读的是 `fat_read_file` 或 `ext4_read_file`。第一节里答应的两个语义在这里对上了号，贴出的注释写明 `len` 为 0 就读整个文件，`pos` 原样交给了文件系统层，为 0 的时候就是从头读。贴出的段里 `fs_close` 把探测的状态清了，所以每次 `load` 之后要重新探测才能再读别的文件。

```c
#if CONFIG_IS_ENABLED(LMB)
	if (do_lmb_check) {
		ret = fs_read_lmb_check(filename, addr, offset, len, info);
		if (ret)
			return ret;
	}
#endif

	/*
	 * We don't actually know how many bytes are being read, since len==0
	 * means read the whole file.
	 */
	buf = map_sysmem(addr, len);
	ret = info->read(filename, buf, offset, len, actread);
	unmap_sysmem(buf);

	/* If we requested a specific number of bytes, check we got it */
	if (ret == 0 && len && *actread != len)
		log_debug("** %s shorter than offset + len **\n", filename);
	fs_close();

	return ret;
}
```

lmb 的检查是 `load` 命令多出来的一道，第一节里传的 1 让它生效了。咱们跟着 `fs_read_lmb_check`（`fs/fs.c` 第 641 行起）走，`lmb_alloc_mem` 是这一步里真正分内存的那个调用，它的第一步是问文件系统要文件的大小（第 650 行），把拟写入的区间算了出来，第 666 到 668 行把区间交给了 LMB 的分配器试分配，LMB 是 U-Boot 记录哪些内存不能碰的表，试分配通过了读操作才往下走。区间不安全的话，第 670 行打出了 `** Reading file would overwrite reserved memory **`，返回的值是 `-ENOSPC`，介质上的字节一个都没动过。

整段的检查包在 `CONFIG_IS_ENABLED(LMB)` 里，配置关掉了参数就没有效果，咱们把边界也记下了。库函数 `fs_read`（第 706 到 710 行）传的永远是 0，检查是命令路才有的，这个差别是命令路与库函数路的分界。

## 两条读路，收在块读

两种文件系统实现的是同一个签名，读哪个文件的哪些字节，读到了多少，都在参数里说定了，咱们拿 FAT 与 ext4 各看一遍。FAT 的读是三步，`fat_read_file`（`fs/fat/fat.c` 第 1453 行起）从第 1463 行的 `fat_itr_root` 起了根目录的迭代器，迭代器是顺着目录一项项走的游标，第 1467 行的 `fat_itr_resolve` 按路径一级级找目录项，目录项是记着文件名与数据起点的一小条记录，第 1476 行的 `get_contents` 按簇链把数据搬进了缓冲，簇是 FAT 分配数据的最小单位，一串簇号连成了簇链。

三个内部函数咱们只核到了注释与签名，`fat_itr_root` 的注释与签名在第 941 到 948 行，`fat_itr_resolve` 的在第 1251 到 1265 行，`get_contents` 的在第 454 到 470 行，函数体咱们没有展开。`fat_read_file` 的尾部还有两级释放的标号（第 1478 到 1481 行），失败落在了哪一步，跳转就落到哪一级的标号上，两条路又都依赖探测时留下的全局状态，探测失败了 `fs_set_blk_dev` 早就返回了 -1，读也就不会发生了。

ext4 的读是两步，咱们看 `ext4_read_file`（`fs/ext4/ext4fs.c` 第 392 到 408 行）在第 398 行调 `ext4fs_open` 按路径打开了文件，拿回了文件的长度，第 404 到 405 行把 `len` 为 0 的情形处理成了读整个文件，第 407 行转给了 `ext4fs_read`，再往里是按 inode 的块指针读的实现。

再往下的一段路落在了块层，咱们跟着 `fs_devread`（`fs/fs_internal.c` 第 16 到 94 行）看转换的过程，它是文件系统层到块层的转换器，输入的是分区内的字节偏移，它在第 29 到 33 行查了分区的边界，越界了就报 `** Read outside partition **` 返回，然后把字节偏移换算成了块号，分区的起点也加了上去，不对齐的头部零头用单块的缓冲复制（第 41 到 55 行），中部的整块直读，尾部零头的处理在函数后半的第 84 到 92 行，本篇没有逐行地贴。

`blk_dread`（`drivers/block/blk-uclass.c` 第 517 到 521 行）把描述符换回了设备对象转发，`blk_read`（第 432 行起）是块层的统一入口，没有读方法的设备返回的是 `-ENOSYS`（第 438 到 439 行），读以前查的是块缓存（第 441 到 443 行），块缓存是按设备加硬件分区加起点块加块数做键的读缓存，命中的话直接返回，容量与失效的策略咱们没核。

```c
		blks_read = ops->read(dev, start, blkcnt, bbstate.state.bounce_buffer);

		bounce_buffer_stop(&bbstate.state);
	} else {
		blks_read = ops->read(dev, start, blkcnt, buf);
	}

	if (blks_read == blkcnt)
		blkcache_fill(desc->uclass_id, desc->devnum, desc->hwpart,
			      start, blkcnt, desc->blksz, buf);

	return blks_read;
}
```

第 460 行的 `ops->read` 是沿路最深的一次读，块请求到这里就交到了介质驱动的手里，驱动内部本篇就不展开了。读满了的话第 463 到 465 行把内容回填进了块缓存。第 456 行的另一支走的是 bounce buffer，配置 `CONFIG_BOUNCE_BUFFER` 且设备声明需要的时候才启用，咱们只核到了它存在。

## 走不通的几种情形

咱们摆的头一种情形是设备号不存在，敲的是 `load mmc 1 82000000 boot.scr`，系统里只有编号 0 的一块 MMC 设备。`blk_get_devnum_by_uclass_idname` 找遍了设备类也没有命中，第 155 到 157 行返回了 NULL，NULL 一路折成了 `-ENODEV`，命令打的是 `** Bad device specification mmc 1 **`，`fs_set_blk_dev` 在第 538 到 539 行返回了 -1，`do_load` 打出 `Can't set block device` 就收了，结果介质一个字节都没读。

咱们看的第二种情形是分区号超出了表，敲的是 `load mmc 0:3 82000000 boot.scr`，介质上的表里只有两个分区。`blk_get_device_part_str` 在第 614 行（`disk/part.c`）调了 `part_get_info` 查表，表驱动的 `get_info` 返回了失败，第 616 行打出了 `** Invalid partition 3 **`，错误码往上穿的时候，`part_get_info_by_dev_and_name_or_num` 又补了一句 `Couldn't find partition`（`disk/part.c` 第 810 到 814 行），`fs_set_blk_dev` 返回了 -1，命令跟着失败了，写错的分区号与表的内容都打印了出来，定位倒是容易了。

咱们数的第三种情形是分区上的文件系统 U-Boot 认不了，比如分区是整块的裸数据。FAT 侧的三次比对都对不上（贴出的段里看得全），ext4 侧的魔数 0xEF53 对不上走了 `fail_noerr`（第 2360 行），循环走完了第 556 行返回 -1，`do_load` 打的还是 `Can't set block device`。两边的失败路径都不打印文件系统侧的错误，所以探测失败的具体原因在命令输出里看不到，原因咱们照实记了。

咱们摆的最后一种情形是目标地址压到了保留内存，地址落在了 LMB 表记着的区间里，或者文件大到盖进了保留区。`_fs_read` 在第 684 行进了检查，第 666 到 668 行的试分配失败了，第 670 行打出了 `** Reading file would overwrite reserved memory **`，`do_load` 打出了 `Failed to load` 加文件名的错误，读的分发一次都没发生，介质上的字节没动，内存里的字节也没写，检查管到的范围只有命令路，库函数的那一路没有它。

## 终点与交接

终点咱们分开数。接到的东西是命令行的字符串，地址与文件名的空位靠 `loadaddr` 与 `bootfile` 兜了底，块设备的描述符与分区的信息由解析层现场构造了出来。改了的东西都在内存与环境变量里，文件的内容从 `addr` 起写了进去，字节数记在了 `*actread`，环境变量多了 `fileaddr` 与 `filesize`（第 933 到 934 行），EFI 层记了一笔启动设备（第 921 到 923 行），第 701 行的 `fs_close` 把探测留下的静态状态清掉了，半开的状态没有留下来，读的路全程只读，而介质本身一个字节都没动。

留给下一段的东西咱们也数了出来，`filesize` 与 `fileaddr` 是给下一级命令用的，镜像头的校验与跳转地址的换算归编五后面讲镜像头与装载入口的篇目，块层的路走到了 `ops->read` 为止，再往下是介质驱动的内部，交接到这里就算完成了。

证据咱们照实报，本篇只读了源码，构建咱们没有做，QEMU 与真正的开发板上咱们也没有观察过。探测顺序核的是数组的源码顺序，运行期的顺序咱们没有验证。有几件事咱们核不到，列成了下面的清单：

- 接口名到设备类的映射表本体咱们没逐行核，mmc 映射到 `UCLASS_MMC` 的说法是推定，正文写到按接口名映射为止。
- FAT 按簇链读数据的实现没有展开，`fat_itr_root` 与 `fat_itr_resolve`，加上 `get_contents`，都只核到了注释与签名。
- ext4 的打开与按 inode 块指针读的实现没有展开，`ext4fs_open` 咱们只核到了入口的行号。
- 块缓存的容量与失效的策略没有核，`blkcache` 的文件咱们没有读。
- `efi_set_bootdev` 与 `lmb_alloc_mem`，加上 `part_init` 与 `blk_dselect_hwpart`，都只核到了调用点。
- `fs_devread` 的尾部零头与 bounce buffer 的支路只核到了存在，细节没有走。

编五的路到这里走到了文件系统，`load` 命令把分区指的位置上的文件读进了内存。镜像不从分区来的话，改从串口或网络进来的时候，传输与装载怎么分开的问题，咱们要到[镜像从串口或网络来时，怎样把传输和装载分开](24-loading-over-serial-or-network.md)的那一篇里去找答案，咱们在那里见。
