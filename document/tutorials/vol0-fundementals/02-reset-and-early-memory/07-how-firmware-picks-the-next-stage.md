---
title: "07 · 片内启动 ROM、传统 BIOS 与 UEFI 固件怎样选下一段"
description: "从 U-Boot 的 SPL 读启动模式寄存器、按介质号查装载器读起，再看 GRUB 在 BIOS 和 UEFI 两条路上接过芯片固件递来的东西。"
chapter: 2
order: 7
platform: u-boot
difficulty: beginner
language: c
tags:
  - spl
  - uefi
  - bios
  - grub
---

# 片内启动 ROM、传统 BIOS 与 UEFI 固件怎样选下一段

本篇接着读的是[Cortex-M 的复位向量、入口地址和初始栈指针](06-reset-vector-and-initial-sp.md)，那一篇停在了处理器跳进 `Reset_Handler` 的那一刻。现在咱们换一块板子，处理器已经不是自己从地址 0 取指了，芯片固件把一份镜像放进了内存，再把处理器交了过去。本篇假设咱们会 C 的基本语法，也在命令行上跑过东西了，手边有 U-Boot 提交 `40bafcab3bea` 和 GRUB 提交 `b07cc37ca64f` 的工作副本，下面的行号都对着前面写下的提交。笔者没有构建过 U-Boot 和 GRUB，也没有在 QEMU 或者真正的开发板上跑过，本篇的说法都来自源码和手册。

本篇要回答的是同一个问题在芯片固件和源码两侧的答法：上一段把处理器交下来的时候，手边留下了什么，下一段接着走的依据是什么。芯片固件那一侧的源码都不在工作副本里，片内启动 ROM 是芯片里改不了的那一段，上电以后头一个跑的就是它，UEFI 固件的全名是统一可扩展固件接口，也就是主板上的那一段程序，它们的做法都得从手册里查，所以正文写到寄存器里已经有了值、镜像已经放好了为止，笔者能核到的只到这一步。

SPL 就是 U-Boot 分两级的板子上被启动 ROM 带起来的那一小份，它再去带完整的 U-Boot。本篇读起的入口是 SPL 的 `board_init_r()`，读到的尽头是 `jump_to_image()` 取走 `spl_image->entry_point` 跳过去那一步，`spl_image` 的四样东西都填好的时候，SPL 这一侧的终点就是那里。GRUB 的两条入口一条从 BIOS 的 0x7c00 起，一条从 UEFI 的 `start` 起，咱们从这里跟着 GRUB 走。

## 起点：芯片固件交下来的时候，两侧各留了什么

芯片固件这一侧留下的是两样东西。BIOS 是 PC 主板上出厂就带着的那一段程序，磁盘读写走的是 INT 13h，它把 512 字节的启动扇区搬到了 0x7c00，以 `CS:IP` 0:0x7c00 跳进来的时候，`%dl` 里带着启动驱动器的编号，这两件事按 IBM PC BIOS 的约定都由 BIOS 做。`grub-core/boot/i386/pc/boot.S` 第 122 到 124 行的注释写的是 `_start` 被装在 0x7c00，第 227 行的 `ljmp` 是为了防某些 BIOS 用 07C0:0000 跳进来，第 244 到 250 行把 `%dl` 收了进去，注释写的是 save drive reference，笔者只核到这些注释。UEFI 固件递过来的是两个指针，`%rcx` 装的是镜像句柄，`%rdx` 装的是系统表指针，入口头两条指令就把它们存进了全局变量（`grub-core/kern/x86_64/efi/startup.S` 第 30 到 31 行）。

SPL 的 C 入口在 `common/spl/spl.c` 第 681 行，函数的身份是 `board_init_r()`。它排的是 `board_init_f()` 后面的位置，后者管的是搬内存和早期初始化，前者管的是设备起来以后的活。`board_init_f()` 那一段可能已经调过了 `spl_common_init()`，`gd` 是 U-Boot 的全局数据结构，各阶段共用的状态都挂在上面，它的 `flags` 里因此多了 `GD_FLG_SPL_EARLY_INIT`。这个标志表示 SPL 的早期初始化已经跑过，第 703 行的判断看的就是它。启动模式寄存器在 Zynq 上的名字是 `slcr_base->boot_mode`，`arch/arm/mach-zynq/slcr.c` 第 157 到 161 行的读函数全部内容是一句 `return readl(&slcr_base->boot_mode);`。谁把这个值写进去的，笔者在源码里找不到写它的那段代码，能照的只有 Zynq-7000 技术参考手册（`UG585`）的 Boot Mode 章节，那里说的是启动 ROM 按启动引脚挑完介质以后留下来的。

## SPL 的 C 入口排一张候选表，查表的是同一份文件

`board_init_r()` 一进来就把 `spl_boot_list` 五项都填成了 `BOOT_DEVICE_NONE`。`common/spl/spl.c` 第 760 行把 `spl_image` 清了零，第 764 行调的是 `board_boot_order()`，板级想填的候选就写进 `spl_boot_list`。这个函数的默认实体在第 587 到 590 行，它填的只有第 0 项，填进去的值是 `spl_boot_device()` 的返回值，笔者对着第 760 到 764 行核过。

```c
__weak void board_boot_order(u32 *spl_boot_list)
{
	spl_boot_list[0] = spl_boot_device();
}
```

默认实现里只写了一条语句，板子想多试几块介质的时候，盖掉它的办法是写一个同名的强函数。表的上限是五项，所以候选的份数最多是五。笔者在 `arch/arm/mach-zynq/` 下只找到 `spl_boot_device()` 的强定义，`board_boot_order()` 的覆盖没有找到，`board/` 下面的子目录，笔者没有逐个查，这件事笔者留在最后面说。

`boot_from_devices()` 在第 635 到 679 行按顺序试了一遍候选表，碰到 `BOOT_DEVICE_NONE` 就停了下来。第 636 到 642 行用 `ll_entry_start()` 和 `ll_entry_count()` 圈出的是一张表，表里的每一项都是一个装载器（`struct spl_image_loader`，介质号到装载函数的一条登记），各介质驱动用 `SPL_LOAD_IMAGE_METHOD` 宏把自己登记了进去，咱们读到的表就是这些登记。

```c
	for (i = 0; i < count && spl_boot_list[i] != BOOT_DEVICE_NONE; i++) {
		struct spl_image_loader *loader;
		int bootdev = spl_boot_list[i];

		if (CONFIG_IS_ENABLED(SHOW_ERRORS))
			ret = -ENXIO;
		for (loader = drv; loader != drv + n_ents; loader++) {
			if (loader && bootdev != loader->boot_device)
				continue;
			if (!CONFIG_IS_ENABLED(SILENT_CONSOLE)) {
				printf("Trying to boot from %s\n",
				       spl_loader_name(loader));
			}

			ret = spl_load_image(spl_image, loader);
			if (!ret) {
				spl_image->boot_device = bootdev;
				return 0;
			}
```

内层循环的位置是 `common/spl/spl.c` 第 651 到 657 行，它把介质号和 `loader->boot_device` 比了一遍，相等的时候才打印 `Trying to boot from ...`，然后调的是 `spl_load_image()`。候选号说的就是这个介质号，两个名字指的是同一个 `BOOT_DEVICE_*` 值。`spl_load_image()` 的位置是第 598 到 623 行，它调了 `loader->load_image`，成功以后查板级兼容性的是 `spl_check_board_image()`，它的位置是第 619 到 620 行。记介质号和返回 0 的是 `boot_from_devices()`，第 660 到 662 行把介质号记进了 `spl_image->boot_device` 并返回 0，咱们只看结构，`spl_load()` 里面的事不归本篇。

装载器失败的时候，第 664 行打出的是 `Error: %d`，内层循环接着试的是表里的下一个装载器。内层试完还没有成功的时候，第 667 到 675 行打印的是 `Unsupported Boot Device`，换下一个候选的是外层循环。所以匹配了却装载失败的时候，日志里 `Error: N` 和 `Unsupported Boot Device` 是前后脚出现的。`SPL_LOAD_IMAGE_METHOD` 的展开在 `include/spl.h` 第 868 到 873 行，`.name`、`.boot_device`、`.load_image` 三个字段就是从这里来的，咱们读表的时候认的就是这三样。

控制候选循环的开关是 `CONFIG_SPL_FRAMEWORK`，`common/spl/Kconfig` 第 22 到 24 行把它默认成了 y，`common/spl/Makefile` 第 10 行的 `obj-$(CONFIG_$(PHASE_)FRAMEWORK) += spl.o` 把它编了进来。`PHASE_` 是构建系统拼配置名用的阶段前缀，SPL 阶段拼出来的是 `CONFIG_SPL_FRAMEWORK`，和源码里的 `PHASE_PROMPT` 不是一回事。`xilinx_zynq_virt_defconfig` 第 21 行写的是 `CONFIG_SPL=y`，笔者没有在这个 defconfig 里找到 `CONFIG_SPL_FRAMEWORK`，它走的是默认值。

## Zynq 把启动模式寄存器的三位翻译成介质号

`arch/arm/mach-zynq/spl.c` 第 45 到 75 行的 `spl_boot_device()` 负责回答板级的问题，配置开的是 `CONFIG_SPL=y`，SPL 这一类板子要的是 `select SUPPORT_SPL`，这一步笔者在 `arch/arm/Kconfig` 里没有逐行核到。

```c
u32 spl_boot_device(void)
{
	u32 mode;

	switch ((zynq_slcr_get_boot_mode()) & ZYNQ_BM_MASK) {
#ifdef CONFIG_SPL_SPI
	case ZYNQ_BM_QSPI:
		mode = BOOT_DEVICE_SPI;
		break;
#endif
	case ZYNQ_BM_NAND:
		mode = BOOT_DEVICE_NAND;
		break;
	case ZYNQ_BM_NOR:
		mode = BOOT_DEVICE_NOR;
		break;
#ifdef CONFIG_SPL_MMC
	case ZYNQ_BM_SD:
		mode = BOOT_DEVICE_MMC1;
		break;
#endif
	case ZYNQ_BM_JTAG:
		mode = BOOT_DEVICE_RAM;
		break;
	default:
		puts("Unsupported boot mode selected\n");
		hang();
	}

	return mode;
}
```

取寄存器值只用了三步，读的是 `boot_mode`，再与上 `ZYNQ_BM_MASK` 的 0x7，最后交给了 `switch`，三步的位置在第 49 行。常量表的位置是 `arch/arm/mach-zynq/include/mach/hardware.h` 第 16 到 22 行，QSPI 的值是 0x1，NOR 的值是 0x2，NAND 的值是 0x4，SD 的值是 0x5，JTAG 的值是 0x0，笔者把这几个数对着 `hardware.h` 核过。

QSPI 和 SD 两支的 `case` 各自被 `CONFIG_SPL_SPI` 和 `CONFIG_SPL_MMC` 包住，配置没开的时候，负责它的 `case` 就不编译，哪怕引脚给出的值正好对得上，流程也落到了 `default`。`xilinx_zynq_virt_defconfig` 第 66 行只开了 `CONFIG_CMD_MMC`，笔者没有在里面找到 `CONFIG_SPL_MMC`，可是 `arch/arm/mach-zynq/Kconfig` 第 15 到 16 行给它写了一条 `default y if MMC_SDHCI_ZYNQ`，而 defconfig 第 112 行写的是 `CONFIG_MMC_SDHCI_ZYNQ=y`，所以 SD 的 `case` 也编译了进去。

同一份 Kconfig 第 21 到 25 行还给 `SPL_SPI_FLASH_SUPPORT` 和 `SPL_SPI` 各写了一条 `default y if ZYNQ_QSPI`，defconfig 第 145 行写的是 `CONFIG_ZYNQ_QSPI=y`，所以 QSPI 的 `case` 也在，笔者在这里停了一下。这个配置下走哪一支是 defconfig 答不上来的，说话的是启动引脚留在 `boot_mode` 里的三位。

`default` 分支打出的是一行 `Unsupported boot mode selected`，然后调用的是 `hang()`，处理器就停在那里了。启动 ROM 挑完介质以后把值留了下来，出处是前面讲 `UG585` 的那一段，笔者只记到这一层。

## SPI 那一支的装载函数：探 Flash、算偏移、读下一级

介质号落在 `BOOT_DEVICE_SPI` 上的时候，`common/spl/spl_spi.c` 第 81 行的 `spl_spi_load_image()` 接了过来，它向板级要了总线号和片选号，接着把 Flash 探了一遍，咱们从这里开始看装载这一层。

```c
static int spl_spi_load_image(struct spl_image_info *spl_image,
			      struct spl_boot_device *bootdev)
{
	int err = 0;
	unsigned int payload_offs;
	struct spi_flash *flash;
	unsigned int sf_bus = spl_spi_boot_bus();
	unsigned int sf_cs = spl_spi_boot_cs();
	struct spl_load_info load;
```

`common/spl/spl_spi.c` 第 96 到 102 行的 `spi_flash_probe()` 返回空指针的时候，函数打印的是 `SPI probe failed.`，返回的是 `-ENODEV`，失败的出口就在这里。第 104 行的 `spl_load_init()` 把读函数 `spl_spi_fit_read` 和 Flash 指针一起包进了 `struct spl_load_info`，装载这一层只认 `struct spl_load_info` 了，咱们在这一段只看这一次封装。

偏移是 `spl_spi_get_uboot_offs()` 算出来的，它的位置是第 120 行，设备树（device tree）就是描述板上有什么硬件的那棵数据结构。设备树里写了 `u-boot,spl-payload-offset` 的时候，第 121 到 124 行用里面的值盖掉了它。第 126 行的 `spl_load()` 用这个偏移把下一级读进了 `spl_image->load_addr`，返回值直接交给了上层，咱们到这里停一下。

编进 SPL 的 SPI 装载器靠的是 `CONFIG_SPL_SPI_LOAD`，defconfig 第 48 行写的是 y，`common/spl/Makefile` 第 38 行把它编了进去。`common/spl/spl_spi.c` 末尾第 139 到 140 行用了 `SPL_LOAD_IMAGE_METHOD("SPI", 1, BOOT_DEVICE_SPI, spl_spi_load_image)` 把函数登记进装载器表，第二个参数写的是 1，注释里写的是为什么排 1，想盖掉它的板子，把位置排得更靠前就行了，咱们这块板子没有改。

## boot.img 的头几十个字节是给 BIOS 看的磁盘信息

GRUB 这边要读的第一段是 `boot.img`，一个 512 字节的扇区。按 IBM PC BIOS 的约定，BIOS 把这个扇区读到了 0x7c00，`grub-core/boot/i386/pc/boot.S` 第 117 到 131 行的开头写的是 `.code16` 和 `_start`，注释里写的是它被装在 0x7c00，跳进来的时候 `CS:IP` 是 0:0x7c00，笔者对着注释核过。

```asm
	.code16

.globl _start, start;
_start:
start:
	/*
	 * _start is loaded at 0x7c00 and is jumped to with CS:IP 0:0x7c00
	 */

	/*
	 * Beginning of the sector is compatible with the FAT/HPFS BIOS
	 * parameter block.
	 */

	jmp	LOCAL(after_BPB)
```

第 126 到 129 行的注释里说的是扇区开头要和 FAT/HPFS 的 BIOS 参数块（BPB）兼容，BPB 是 BIOS 认磁盘格式用的表，所以第 131 行的 `jmp` 要跳过这片区域。第 168 到 175 行用 `.org` 一个接一个把数据放到了固定偏移上，编译器按这些偏移排布好了，运行的时候不用再算，咱们只需要知道这些偏移是定死的。

`kernel_address` 放的是一个 16 位的字，值的来源是 `GRUB_BOOT_MACHINE_KERNEL_ADDR` 算出来的结果，它的位置是 `grub-core/boot/i386/pc/boot.S` 第 182 到 183 行，前面第 177 行的 `.org GRUB_BOOT_MACHINE_BPB_END` 把位置挪到了 0x5a。这个宏的位置是 `include/grub/i386/pc/boot.h` 第 63 行，展开的结果是 `GRUB_BOOT_MACHINE_KERNEL_SEG << 4`，`GRUB_BOOT_I386_PC_KERNEL_SEG` 在 `include/grub/offsets.h` 第 39 行给的是 0x800，左移四位就得到了 0x8000，笔者把这一步算过一遍。

第 186 到 190 行把 `kernel_sector` 放在了 0x5c，两个 32 位的字合起来是 64 位的起始扇区号，默认值写的是 1。第 193 到 196 行把 `boot_drive` 放在了 0x64，值写的是 0xff，注释的意思是，这表示用 BIOS 交进来的驱动器。`boot.h` 第 28 行、第 31 行、第 34 行、第 37 行把四个偏移定成了 0x3、0x5a、0x5c、0x64，笔者对着这些宏核过一遍。

`boot` 这个 image 的构建在 `grub-core/Makefile.core.def` 第 447 到 454 行，名字写的是 `boot`，`i386_pc` 那一行指的是 `boot/i386/pc/boot.S`，链接基址 0x7C00 的位置是第 454 行。`enable` 行一共写了三条，第 470 行写的是 `i386_pc`，第 471 到 472 行写的是 `i386_qemu` 和 `sparc64_ieee1275`，所以 `boot` 这个 image 在三个平台上都启用了，进 `i386-pc` 的只是 `boot/i386/pc/boot.S` 这个文件，限定它的是第 449 行的文件行，咱们读 `enable` 行时要连分组一起看。

## BIOS 替 boot.img 读一个扇区，diskboot 再读剩下的

`real_start` 的位置是 `grub-core/boot/i386/pc/boot.S` 第 229 到 262 行，它把 `%ds` 和 `%ss` 清成了 0，`%sp` 设的是 0x2000，栈的线性地址就是 0x2000，从 0x64 处取出的是 `boot_drive`，值不是 0xff 的时候，盖掉的就是 `%dl`。第 250 行把 `%dx` 压进了栈，这个值是后面要还给 `diskboot` 的启动驱动器号，咱们在 `diskboot` 那一侧还会见到它。

INT 13h 的 AH=41h 问的是 BIOS 支不支持 LBA 寻址，它的行号是第 259 到 261 行，LBA 指的是按扇区号读、不按磁头柱面的寻址方式，第 271 到 276 行检查的是进位、`%bx` 是不是 0xAA55、`%cx` 的最低位是不是 1，有一条不对就走了 `LOCAL(chs_mode)`。AH=41h 改掉的是 `%dl`，第 267 到 268 行弹了回来再压回去，注释说的是有的 BIOS 会犯这个毛病，笔者只读到这里。

磁盘地址包（disk address packet）说的是 BIOS 读哪几个扇区、放到哪，指针的位置是 `%si`，第 287 行填的是扇区数 1，第 290 行填的是包长 0x10，第 293 到 296 行把 `kernel_sector` 的两个 32 位字填进了 64 位起始扇区号，第 299 行填的是目标段基址 0x7000，笔者把五个字段对过一遍。

```asm
	movw	%ax, 2(%si)

	/* the size and the reserved byte */
	movw	$0x0010, (%si)

	/* the absolute address */
	movl	LOCAL(kernel_sector), %ebx
	movl	%ebx, 8(%si)
	movl	LOCAL(kernel_sector_high), %ebx
	movl	%ebx, 12(%si)

	/* the segment of buffer address */
	movw	$GRUB_BOOT_MACHINE_BUFFER_SEG, 6(%si)
```

读扇区的 INT 13h 调用在 `grub-core/boot/i386/pc/boot.S` 第 310 到 311 行，AH 填的是 42h，读成功的时候一个扇区落在 0x7000:0，第 314 到 317 行检查了进位，然后把 0x7000 段基址交给了 `copy_buffer`。第 440 到 455 行把 0x100 个字从 0x7000 段基址搬到了 0x8000，搬完弹回了 `%ds` 和通用寄存器，最后 `jmp *(LOCAL(kernel_address))` 跳进了 0x8000，咱们到这里跟着它离开 boot.img。

`diskboot.img` 的入口在 `grub-core/boot/i386/pc/diskboot.S` 第 36 到 42 行，注释里写的是它被放在了 0x8000，以 `CS:IP` 0:0x8000 跳了进来。第 50 到 51 行把 `%dx` 再压了一次栈，沿用 boot.img 留下来的栈，启动驱动器号就这样一路带了过去，笔者在后面还会遇到它。

它读盘靠的是一张块表，表的位置是文件末尾第 366 到 378 行，笔者数过 `LOCAL(firstlist)` 的一项，占的是 12 字节。头 8 字节放的是起始扇区号，跟着的 2 字节放的是扇区数，末尾的 2 字节放的是目标段基址。第 371 行的起始扇区默认写的是 2，扇区 0 装的是 boot.img，扇区 1 装的是 diskboot.img 自己，第 375 行的扇区数，填的人是 `grub-mkimage`，第 378 行的目标段基址是 0x820。

```asm
LOCAL(firstlist):	/* this label has to be before the first list entry!!! */
        /* fill the first data listing with the default */
blocklist_default_start:
	/* this is the sector start parameter, in logical sectors from
	   the start of the disk, sector 0 */
	.long 2, 0
blocklist_default_len:
	/* this is the number of sectors to read.  grub-mkimage
	   will fill this up */
	.word 0
blocklist_default_seg:
	/* this is the segment of the starting address to load the data into */
	.word (GRUB_BOOT_MACHINE_KERNEL_SEG + 0x20)
```

块的循环在 `grub-core/boot/i386/pc/diskboot.S` 第 63 到 296 行的 `LOCAL(bootloop)` 里，按块表反复调的是 INT 13h，第 68 到 71 行拿 `cmpw $0, 8(%di)` 比的是一项的扇区数，比到 0 就说明表尾到了，跳去了 `LOCAL(bootit)`。第 297 到 301 行打印了一个换行，弹回了 `%dl`，然后执行的是 `ljmp $0, $(GRUB_BOOT_MACHINE_KERNEL_ADDR + 0x200)`，落点写的是 0x8200，咱们在下一节接着读那里。

0x8200 是 `core.img` 内核部分的起点，`diskboot.img` 占的只是它的第一扇区（LBA 1），内核部分是 diskboot 之后才装进来的。`grub-core/Makefile.core.def` 第 576 到 582 行给内核部分起的名字是 `lzma_decompress`，源文件写的是 `boot/i386/pc/startup_raw.S`，链接基址写的是 0x8200。0x8200 处的第一条指令是什么，它又怎样走到 `kern/i386/pc/startup.S` 的 32 位入口，笔者没有读 `startup_raw.S`，这两步笔者没核到。

## UEFI 入口收下两个指针

UEFI 这一路省掉了扇区，走上来的是一组寄存器。UEFI 固件把 GRUB 当成一个普通函数叫了起来，参数的位置按调用约定安排，`grub-core/kern/x86_64/efi/startup.S` 第 23 到 35 行的入口内容是几条指令，咱们看的就是这几条。

```asm
        .file   "startup.S"
        .text
        .globl  start, _start
        .code64

start:
_start:
	movq	%rcx, EXT_C(grub_efi_image_handle)(%rip)
	movq	%rdx, EXT_C(grub_efi_system_table)(%rip)

	andq	$~0xf, %rsp
	call	EXT_C(grub_main)
	/* Doesn't return.  */
```

填上两个全局变量的两条指令在第 30 到 31 行，`%rcx` 存进的是 `grub_efi_image_handle`，`%rdx` 存进的是 `grub_efi_system_table`，定义的位置是 `grub-core/kern/efi/efi.c` 第 33 到 36 行。按 x86_64 的调用约定，函数的第一、第二个参数就放在 `%rcx` 和 `%rdx` 里，所以这个入口收下的正是 UEFI 固件递来的两个值，笔者按调用约定核过这一点。

`grub-core/kern/x86_64/efi/startup.S` 第 33 行把 `%rsp` 对齐到了 16 字节，第 34 行调了 `grub_main()`，注释写的是它不返回。`grub-core/kern/efi/init.c` 第 135 行的一句是 `grub_efi_get_loaded_image(grub_efi_image_handle)`，变量名和后续用法把两个值的身份说明了。两个指针的具体类型归 UEFI 规范管，源码里能找到的只有变量声明，笔者没有在源码里找到类型的出处。

文件进哪个平台的答案在 `grub-core/Makefile.core.def` 第 117 到 119 行，`x86_64_efi_startup` 指向的是 `kern/x86_64/efi/startup.S`。`gentpl.py` 第 42 到 43 行把 `x86_64_efi` 单独放成了一组，第 567 到 573 行的 `foreach_platform_value()` 把平台自己的行和所属各组的值收了进来再排序，所以咱们读构建文件时，要同时看的是 `enable` 行和分组行。

## 走不通的时候

启动模式寄存器给出没见过的值，是最直接的一条失败路。`arch/arm/mach-zynq/spl.c` 第 69 到 71 行的 `default` 打印的是 `Unsupported boot mode selected`，调用的是 `hang()`，SPL 就停在那里了，连介质号的翻译都省了，笔者在这里只看到打印和 `hang()`。

另一种是寄存器值认出来了，装载却全部失败了。`boot_from_devices()` 把候选表里的每一项都试完了，内层的每个装载器返回非 0 的时候，第 664 行打出的是一行 `Error: N`，内层试完打出的是 `Unsupported Boot Device`，之后轮到的是下一个候选，笔者把两处打印对过一遍。第 768 到 775 行打印的是 `failed to boot from all boot devices`，接着调用的是 `hang()`。

`PHASE_PROMPT` 是 `include/spl.h` 第 251 行定义的 C 宏，它的值是 `PHASE_NAME` 加一个冒号和一个空格，SPL 阶段的 `PHASE_NAME` 是 `SPL`，所以它展开出来的是 `SPL: `。带这个前缀的打印是 `Unsupported Boot Device` 和 `failed to boot from all boot devices`，不带它的是 `Trying to boot from` 和 `Error: N`，笔者对着 `include/spl.h` 核过。

BIOS 读盘失败是 GRUB 一侧最常见的一种。boot.img 调的是 AH=42h 或者 CHS 模式的 AH=02h，返回时进位标志置位了，`grub-core/boot/i386/pc/boot.S` 第 468 到 479 行就进 `LOCAL(read_error)` 了。它调 `LOCAL(message)` 打出来的是 `Read`，再走 `LOCAL(general_error)` 打出来的是 ` Error`，合起来拼成的是 `Read Error`，然后 `int $0x18` 告诉 BIOS 这次启动失败了，注释里对这个动作的评价是可能没有效果。最后 `LOCAL(stop)` 是一条 `jmp` 到自己身上的死循环。diskboot.img 读失败走的是同名的 `LOCAL(read_error)`，位置落在 `diskboot.S` 第 314 到 321 行的那一段，它打印完进了 `LOCAL(stop)`，中间少了 `int $0x18` 这一步，笔者把两条失败路对过一遍。

## 终点：填好的结构、0x8200 的 core.img 内核部分和两个全局变量

`board_init_r()` 在 `common/spl/spl.c` 第 766 到 767 行的返回做完以后，`spl_image` 里已经有 `load_addr`、`entry_point`、`size`、`boot_device` 四样东西了，介质号是第 661 行记下的，入口地址是 `spl_load()` 填的，`gd->flags` 上还多了 `GD_FLG_SPL_INIT`，加它的位置是 `common/spl/spl.c` 第 578 行，这个标志说的是 `spl_init()` 已经跑完，和前面讲过的 `GD_FLG_SPL_EARLY_INIT` 不是一回事，那个表示的是早期初始化跑过。`common/spl/spl.c` 第 402 到 410 行的 `jump_to_image()` 取了 `spl_image->entry_point` 跳了过去，咱们走到这里，SPL 这一侧停的位置就是这里，`spl_image` 已经填好了。

芯片固件那一侧的两条入口留到下一段的东西不一样。沿 BIOS 这一路走到 0x8200 的时候，手上留下的是三样，`%dl` 在 `diskboot.S` 第 300 行弹了回来，装的还是启动驱动器号，栈的线性地址还是 0x2000（`%ss` 的值是 0，`%sp` 的值是 0x2000），处理器从 0x8200 接着跑了下去。`boot.img` 自己在 `grub-core/boot/i386/pc/boot.S` 第 235 到 237 行把栈设好了，第 250 行存下了 `%dx`，这些值一路带到了 `diskboot.img`。UEFI 那边的 `grub_main()` 从 `grub-core/kern/x86_64/efi/startup.S` 第 34 行进去，它进去的时候两个全局变量已经填好了，`grub_efi_system_table` 和 `grub_efi_image_handle` 里放的就是 UEFI 固件的表和镜像句柄，笔者核到这里。

本篇只看了源码，构建和运行这两步笔者都没有做。下面几件是笔者没能核到的，咱们可以自己顺着查：

- 启动 ROM 按启动引脚挑介质、把值写进 `boot_mode` 的做法只记在 Zynq-7000 技术参考手册（`UG585`）的 Boot Mode 章节里，源码里找不到对应的代码。
- 0x8200 处的第一条指令是什么，它怎样走到 `kern/i386/pc/startup.S` 的 32 位入口，笔者没有读 `startup_raw.S`。
- Zynq 在 `board/` 下面的覆盖，笔者没有逐个查，所以排除不了。
- `diskboot.S` 第 63 到 296 行的循环只看了结构，笔者没有逐行核 INT 13h 的调用。

下一篇咱们读的是[看懂早期内存图：程序、栈和外设寄存器各在哪](08-early-memory-map.md)，问的是程序、栈和外设寄存器各占哪一块地址，本篇停的地方是填好的 `spl_image`、0x8200 的 core.img 内核部分和 UEFI 的两个全局变量，咱们还没有解释这些落点落在哪片内存里。
