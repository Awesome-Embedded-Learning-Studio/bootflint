---
title: "25 · 裸二进制、ELF 与 EFI 可执行文件：怎么确定装载范围和入口"
description: "跟着 go、bootelf 与 bootefi 读三条装载路径，看裸二进制、ELF 头与 PE 头各自怎么给出范围和入口，三种入口形态在结尾对照。"
chapter: 5
order: 25
platform: u-boot
difficulty: advanced
language: c
tags:
  - u-boot
  - elf
  - efi
  - raw-binary
---

# 裸二进制、ELF 与 EFI 可执行文件：怎么确定装载范围和入口

上一篇咱们停在[镜像从串口或网络来时，怎样把传输和装载分开](24-loading-over-serial-or-network.md)的那一篇里，收在 `bootm` 认过格式、传输侧的字节已经躺进内存的地方。本篇假设咱们会 C 的基本语法，也读过编五开头的篇目，手边要有 U-Boot 的工作副本。本篇只读了源码，构建咱们没有做，QEMU 与真正的开发板上咱们也没有观察过，下面的行号全部对着咱们取的提交。

本篇读的还是 U-Boot，咱们取的提交是 `40bafcab3bea`，走的是可执行格式的三条路。镜像进了内存，剩下的问题是装到哪、占到多大、从哪个地址开始执行，三种格式各有一个答案的来源。裸二进制（没有任何格式头的可执行镜像）的答案最短，敲给 `go` 的地址本身就是入口，`go` 命令一道检查都不做就把控制权递了过去，arm64 内核的 Image 是裸二进制加一个 64 字节内核头的中间形态，范围与位置是 `booti_setup` 算出来的，这一半咱们在本篇补全。ELF（Linux 世界的通用可执行格式，头里写明每一段装到哪个地址、入口在哪）走的是 `bootelf`，答案逐段写进了 Program Header，它是 ELF 规定装载布局的表项，咱们用白话说，它就是哪一段放到哪个物理地址的清单行。UEFI 那边走的是 `bootefi`，UEFI 是 EFI 规范的现代叫法，它的全名是统一可扩展固件接口，说的是主板上的那一段程序，下文咱们统称 UEFI，它认的格式是 PE/COFF（Windows 与 UEFI 使用的可执行容器格式，UEFI 应用是它的一个子类），下文咱们简称 PE，范围是按段算的，地址靠的是分配器现挑，入口是可选头（PE 头里带运行信息的那一段）里的 `AddressOfEntryPoint` 偏移加上挑出的基址，搬完了还要跑一遍重定位（把按老基址编译的绝对地址修正到新基址的动作）。

咱们的读法是沿命令走，`go`、`booti`、`bootelf`、`bootefi` 四个命令咱们各走了一遍，直到入口交了出去，或者范围算完了为止。走到头咱们把裸地址、绝对地址、基址加偏移三种入口形态摆在一起对照，对应的是三种关于代码在哪执行的约定。

## 三个问题，三种答案

三个问题咱们摆在开头问：装到哪、占多大、从哪进。`go` 的答案是用户给的，敲进去的地址就是入口，范围多大也是调用者自己认的，U-Boot 要做的只是把控制权递过去。`booti` 的答案在 64 字节的内核头里，`image_size` 给的是范围，`text_offset` 加 2 兆对齐给的是位置约束，入口是搬迁后的地址本身。ELF 的答案逐段给，每个 Program Header 自带目的地址与长度，入口在 ELF 头的 `e_entry` 字段里。PE 的答案算得最深，范围取各段虚拟占位的最大值，装载地址由分配器现挑，入口是可选头里的 `AddressOfEntryPoint` 偏移加上挑出的基址，搬完了还要跑一遍重定位。

> 开关咱们记在这里，`go` 吃的是 `CONFIG_CMD_GO`（`cmd/Kconfig` 第 600 到 605 行、默认打开），`bootelf` 吃的是 `CONFIG_CMD_ELF`（第 561 到 567 行、默认打开、顺带选中了 `LIB_ELF`），`bootefi` 吃的是 `CONFIG_CMD_BOOTEFI` 加 `CONFIG_CMD_BOOTEFI_BINARY`（第 488 到 503 行、后者默认打开），直接执行内存里的二进制由它放行。

三条路共用的交接变量咱们接上一篇的数。命令行不给地址时，`bootelf` 回落到的就是 `image_load_addr`（`cmd/elf.c` 第 68 行），`booti` 的取法也一样（`cmd/booti.c` 第 42 行），这个全局装载地址是上一篇核过的。`bootefi` 走的是另一条路，它多认一个信道：传输命令收完文件时调 `efi_set_bootdev` 把地址与尺寸登记进 `lib/efi_loader/efi_bootbin.c` 的两个静态变量，`bootefi` 不带尺寸参数的时候取的是登记里的数，这串登记动作咱们到后面跟着走一遍。

## go：地址即入口，一道检查都不做

`go` 命令注册在 `cmd/boot.c` 的第 50 行，干活的函数是 `do_go`，咱们把主体贴出来（`cmd/boot.c` 第 29 到 45 行）。

```c
	if (argc < 2)
		return CMD_RET_USAGE;

	addr = hextoul(argv[1], NULL);

	printf ("## Starting application at 0x%08lX ...\n", addr);
	flush();

	/*
	 * pass address parameter as argv[0] (aka command name),
	 * and all remaining args
	 */
	rc = do_go_exec ((void *)addr, argc - 1, argv + 1);
	if (rc != 0) rcode = 1;

	printf ("## Application terminated, rc = 0x%lX\n", rc);
	return rcode;
```

几步咱们对着行号走。第 32 行把头一个参数按十六进制解析成了地址，提示行打印完了，第 35 行把控制台的输出冲干净，第 41 行就把这个地址当函数指针调了进去，剩下的参数原样跟着应用（`argc - 1`、`argv + 1`，地址参数挪走了，应用收到的是自己的参数表）。应用要是返回了，第 44 行打印的是返回值，不返回的话咱们也就见不到它。没有做的咱们也数了一遍，头是不存在的，所以没有头可认，范围也是没查的，要跳的这段多大只有调用者自己知道，内存搬迁的动作也没有做，应用跑的还是原来的地址。

跳转的动作咱们再看一眼。`do_go_exec` 是个弱符号（给了一个默认实现、架构代码可以用自己的版本覆盖的函数），默认版放在 `cmd/boot.c` 的第 17 到 22 行，函数体里的内容只有一句，返回值就是 `entry(argc, argv)` 的结果。arm 用自己的版本覆盖了它，版本在 `arch/arm/lib/cmd_boot.c` 的第 33 行起，覆盖改的只有一处，入口地址的位 0 被置成了 1（第 36 行）。ARMv7-M 这类只跑 Thumb 指令集（ARM 处理器的一种紧凑指令编码，Cortex-M 这类核只认它）的核，跳转指令按地址位 0 判断目标代码的指令状态，所以位 0 得是 1，否则触发的就是异常，函数上方的注释引的是 ARMv7-M 手册的原文，讲的就是这件事。地址本身是偶对齐的，被置 1 的那个位在跳转指令里解释成状态位，不进真实的地址。同一个 `go` 命令在 arm 上就多了这一次“或 1”，mips、riscv、x86 也各有一份覆盖（咱们 grep 到了 `arch/mips/lib/boot.c`、`arch/riscv/lib/boot.c`、`arch/x86/lib/cmd_boot.c`，内容咱们没有逐行展开）。

## booti_setup 的后半段：目标地址怎么算出来

`booti` 的前半段上一篇走过，64 字节的内核头、魔数 `0x644d5241`、`image_size` 为 0 时的 16 兆字节兜底都核过了（`arch/arm/lib/image.c` 第 42 到 55 行），本篇补的是后半段。管事的三个字段咱们重报一遍名字，都列在 `include/image.h` 第 18 到 29 行的内核头结构里，`text_offset` 记的是镜像期望相对对齐基址偏移多少，`image_size` 给的是镜像实际多大，`flags` 的位 3 表示放在哪都行。范围这一问的答案就在 `image_size`，头里写了值就照读，旧内核没有这个字段的就按 16 兆字节估，`arch/arm/lib/image.c` 的第 61 行把范围写进 `*size` 带了出去。

位置的计算咱们贴出来（`arch/arm/lib/image.c` 第 63 到 74 行）。

```c
	/*
	 * If bit 3 of the flags field is set, the 2MB aligned base of the
	 * kernel image can be anywhere in physical memory, so respect
	 * images->ep.  Otherwise, relocate the image to the base of RAM
	 * since memory below it is not accessible via the linear mapping.
	 */
	if (!force_reloc && (le64_to_cpu(ih->flags) & BIT(3)))
		dst = image - text_offset;
	else
		dst = gd->dram[0].start;

	*relocated_addr = ALIGN(dst, SZ_2M) + text_offset;
```

注释把两种摆法讲明了，咱们按代码走。位 3 置了位的时候，目标基址取的是 `image - text_offset`（第 70 行），意思是用户给的地址本身就得是对齐合适的装载点，镜像要做的只是从它往回退一个偏移。位 3 没置时取的是 `gd->dram[0].start`（第 72 行），那是全局数据里登记的第一块 DRAM 的起点，注释补的原因是更低的地址线性映射够不着，镜像得搬到内存开头的对齐位置去。算式就是第 74 行的那一句，目标基址是按 2 兆对齐取整的，加上了 `text_offset`，`*relocated_addr` 装的就是算出来的运行地址。`force_reloc` 参数消费侧传的是 `false`（`cmd/booti.c` 第 77 行），位 3 的检查因此实际有效。

消费侧在 `cmd/booti.c` 的第 77 到 90 行，这一段上一篇是采过的，咱们只对出口。`booti_setup` 交回来的是两个数，算出的地址与原地址不同就 `memmove` 搬了一次（第 85 行），入口 `images->ep` 定成了搬迁后的地址，范围记进了 `images->os.start` 与 `images->os.end`（第 88 到 90 行）。入口不是头里的字段，头里根本没有入口这样的字段，裸内核的约定是从镜像的第一个字节开始执行。

## bootelf 命令层：选视图、定地址、问要不要跳

ELF 的命令层咱们从 `bootelf` 看起，它注册在 `cmd/elf.c` 的第 317 行，干活的函数 `do_bootelf`（第 27 行起）按顺序吃三类参数。`-p` 或者 `-s` 选的是装载方式（第 42 到 50 行），`-p` 按的是 Program Header 装载，也就是 ELF 的装载视图，不给这个选项的话，默认按的就是 Section Header 装载，节头表是 ELF 的链接视图，`flags.phdr` 里的值保持为 0。地址参数用 `strict_strtoul` 按十六进制解析（第 64 行），没给或者解析不动的时候，回落到的就是 `image_load_addr`（第 63 到 68 行，`else` 一支管的就是这件事）。

跳不跳这件事咱们说了不算，看的是环境变量 `autostart`（第 82 行，咱们在上一篇核过 `env_get_autostart` 这个查询函数，它认的是 1、y、yes、t、true 这些肯定回答）。选项与地址定完，`do_bootelf` 把地址与两个标志装进 `Bootelf_flags`（`include/elf.h` 第 15 到 19 行的两个位字段，`phdr` 记的是装载视图，`autostart` 记的是要不要跳），调的是 `bootelf()`（第 92 行）。错误传播走的是全局 `errno`，镜像无效时 `bootelf` 把它置成了 `ENOEXEC`，命令层把它翻成 `Invalid ELF image` 的时机，是 autostart 开着的时候（第 96 到 102 行）。

`-d fdt_addr_r` 选项只在 `CONFIG_CMD_ELF_FDT_SETUP` 开着的时候才编译进（第 52 到 61 行），它的作用是跳转以前对设备树做一次修补（第 70 到 80 行），这两段咱们没有逐行展开，正文按咱们的转述写。

## bootelf()：两道薄校验与两条装载路径

库层的 `bootelf()` 在 `lib/elf.c` 的第 45 行起，进门就清了 `errno`，校验过了才装载，咱们把主体贴出来（`lib/elf.c` 第 51 到 69 行）。

```c
	errno = 0;

	if (!valid_elf_image(addr)) {
		errno = ENOEXEC;
		return 1;
	}

	entry_addr = flags.phdr ? load_elf_image_phdr(addr)
					    : load_elf_image_shdr(addr);

	if (!flags.autostart)
		return 0;

	if (!argc && !argv) {
		argc = 1;
		argv = args;
	}

	return bootelf_exec((void *)entry_addr, argc, argv);
```

校验函数 `valid_elf_image` 咱们也看了（第 288 到 305 行），数出来的答案是两道。头一道 `IS_ELF` 认的是开头四个字节，宏在 `include/elf.h` 的第 91 到 94 行，拿 `0x7f` 加上字符串 ELF 的三个字符挨个比对。第二道查的是 `e_type` 必须等于 `ET_EXEC`（可执行文件的类型值，共享库那样的 `ET_DYN` 会被拒），拒它的原因咱们补一句，U-Boot 不做 ELF 级别的重定位，位置无关的镜像它接不了。报错文本 `Not a 32-bit elf image` 说的是位数，查的其实是类型，咱们的转述用的词是“可执行类型检查”，不跟报错文本的字面走。还有一处咱们记下，这道检查拦不住的是 64 位镜像，`e_type` 在两种宽度的头里偏移相同，宽度的分流装在装载函数的进门处。

装载的动作分两条，咱们走 `-p` 选中的一条，它也是 ELF 装载的规范路径。函数进门看的是 `e_ident[EI_CLASS]` 是不是 `ELFCLASS64`，是的话就转专用的 64 位版本（第 201 到 202 行），32 位版咱们贴出来（`lib/elf.c` 第 204 到 218 行）。

```c
	phdr = (Elf32_Phdr *)(addr + ehdr->e_phoff);

	/* Load each program header */
	for (i = 0; i < ehdr->e_phnum; ++i, ++phdr) {
		void *dst = (void *)(uintptr_t)phdr->p_paddr;
		void *src = (void *)addr + phdr->p_offset;

		/* Only load PT_LOAD program header */
		if (phdr->p_type != PT_LOAD)
			continue;

		debug("Loading phdr %i to 0x%p (%i bytes)\n",
		      i, dst, phdr->p_filesz);
		if (phdr->p_filesz)
			memcpy(dst, src, phdr->p_filesz);
```

逐项咱们对一遍。表的位置在 ELF 头的 `e_phoff` 字段里（第 204 行），循环把每一项都过了一遍，只装载 `PT_LOAD` 类型的段（第 212 行），别的类型跳过去了。目的地址取的是段的 `p_paddr`（第 208 行的物理地址字段），虚拟地址的 `p_vaddr` 没用上，两种地址分开的镜像在这里是代码写死了用物理地址，没有咱们能换的选项。

拷贝的源是镜像内 `p_offset` 偏移处的 `p_filesz` 字节（第 209、218 行），`p_memsz` 比 `p_filesz` 大的部分文件里没有、内存里要有，典型是 BSS（没有初值的静态数据区），补零的动作在第 219 到 221 行，每段拷完咱们按对齐边界调 `flush_cache`（第 222 到 223 行），`ARCH_DMA_MINALIGN` 的对齐是为了盖住高速缓存的行边界。函数交回来的返回值是 ELF 头里的 `e_entry`（第 226 行），入口从这里交了出去。

`-s` 选中的一路按节头表走（第 229 到 281 行），挑节的条件在 `lib/elf.c` 的第 253 到 256 行，咱们念一遍，挑中的节是带着 `SHF_ALLOC` 标记的（节要占内存时的那个标记，装载时真的要占内存的节才带它），`sh_addr`（节要装到的地址）与 `sh_size`（节的长度）为 0 的也不要。挑中的节按类型分两路，`SHT_NOBITS` 类型的（文件里没有内容、也是 BSS 一类的）按 `sh_addr` 清零，其余的从 `sh_offset`（节在文件里的位置）拷到 `sh_addr`（第 266 到 273 行），拷完了同样做 `flush_cache`（第 274 到 277 行），返回值一样是 ELF 头里的 `e_entry`（第 280 行）。这一路不处理的是段与段之间的依赖，按节头表的顺序独立拷贝。64 位的 phdr 版还有一个特例咱们记在这里，PowerPC64 的 ELF V1 ABI（PowerPC64 上 ELF 的一版调用约定）里 `e_entry` 装的是函数描述符的指针（装着函数真入口地址的一个小结构），装载时咱们要多解一层引用（第 108 到 118 行）。

## bootefi：尺寸从命令行后缀或登记里来

UEFI 这边的命令是 `bootefi`，注册在 `cmd/bootefi.c` 的第 259 行，处理函数 `do_bootefi`（第 131 行起）解析完地址与尺寸，`efi_binary_run`（第 229 行）把调用转到了 `efi_run_image`，它的定义在 `lib/efi_loader/efi_bootbin.c` 的第 169 行。地址是命令行给的十六进制数（第 204 行），尺寸这件事咱们得单独说，PE 的可选头里其实有 `SizeOfImage`（镜像总大小的字段，声明的位置在 `include/pe.h` 第 73 与 119 行），U-Boot 这边是没有读过它的，`bootefi` 从两个地方拿：命令行的冒号后缀，或者传输命令留下的登记。带冒号与走登记的两个分支咱们贴出来（`cmd/bootefi.c` 第 210 到 226 行）。

```c
		p  = strchr(argv[1], ':');
		if (p) {
			size = strtoul(++p, NULL, 16);
			if (!size)
				return CMD_RET_USAGE;
			efi_clear_bootdev();
		} else {
			/* Image should be already loaded */
			efi_get_image_parameters(&image_addr, &image_size);

			if (image_buf != image_addr) {
				log_err("No UEFI binary known at %s\n",
					argv[1]);
				return CMD_RET_FAILURE;
			}
			size = image_size;
		}
```

带了 `:size` 后缀，咱们就一切自足，尺寸从后缀里解析了出来，为 0 的话按不是数值处理，顺手把旧的登记清掉了（第 215 行的 `efi_clear_bootdev()`）。没带后缀走的是登记回落，`efi_get_image_parameters` 读的是 `efi_bootbin.c` 里的两个静态变量（第 24 到 25 行的 `image_addr` 与 `image_size`，读的接口在第 33 行起），读出来的地址与命令行的地址对不上就报 `No UEFI binary known` 退出（第 220 到 224 行），对得上就用的登记尺寸。

`hello` 子命令是个例外的存在，镜像内嵌在咱们编译的 U-Boot 里，地址与尺寸由起止符号给出（第 199 到 200 行，咱们按转述记）。四样东西齐了，一起交给 `efi_binary_run`（第 229 行）：源地址、尺寸、设备树，外加 initrd（随内核一起传入的初始内存盘）。

登记的写入侧咱们到 `efi_set_bootdev`（`lib/efi_loader/efi_bootbin.c` 第 116 行起）看一眼，上一篇里咱们见过它被 TFTP 调用（`net/tftp.c` 第 299 行，来源标的是 Net）、被 ymodem 调用（`cmd/load.c` 第 1053 行，来源标的是 Uart）。写进登记的动作咱们贴出来（第 146 到 150 行）。

```c
	/* efi_set_bootdev() is typically called repeatedly, recover memory */
	efi_clear_bootdev();

	image_addr = buffer;
	image_size = buffer_size;
```

进门还有一段咱们按转述带过，新传输的区间与已登记的区间重叠的时候，旧的登记就当场清掉了（第 124 到 127 行），防的是同地址覆盖之后尺寸失配。资格检查是贴出片段前面的那一段（第 129 到 144 行），头一道查的是 `efi_check_pe` 认不认得出 PE，认不出的话再试 FIT（U-Boot 把内核、设备树这类启动数据打包在一起的镜像格式），两类都不是的话就不登记，直接返回了。FIT 分支的特殊处在注释里，EFI_OS 类型的 FIT 镜像走的是 `bootm`，不借的是这里的设备路径（UEFI 里描述设备与文件来源的一串数据），所以地址与尺寸清了零，路径还是继续算的。通过了的话，设备路径也算了出来（第 152 到 153 行），贴出的片段里每次进来都调一遍 `efi_clear_bootdev`，回收的是旧设备路径占的内存。

## PE 的身份与装载：两层魔数与一次分配

PE 的身份判定咱们从 `efi_check_pe`（`lib/efi_loader/efi_image_loader.c` 第 835 行起）看起，PE 的身份要过的就是两道魔数。DOS 头是文件最开头的兼容结构（历史原因是让 DOS 下也能打印一句“这不是 DOS 程序”这样的话），它的 `e_magic` 必须是 `0x5a4d`，也就是 ASCII 的 `MZ`（第 844 到 845 行）。宏的名字是 `IMAGE_DOS_SIGNATURE`，住在 `include/asm-generic/pe.h` 的第 45 到 46 行。真正的偏移在 DOS 头的 `e_lfanew` 字段里，两道之间还插了一道长度检查，`e_lfanew` 加上一个 NT 头的长度不得超出缓冲区（第 852 到 853 行），防的是 `e_lfanew` 本身是个乱数、把指针指到缓冲区外。NT 头（PE 的主头）按 `e_lfanew` 偏移取了出来（第 854 行），它的 Signature 必须是 `0x00004550`（第 857 到 858 行、宏名是 `IMAGE_NT_SIGNATURE`），念成字符就是 `PE\0\0` 这样的四个字符。注释里的 “DOS magix” 是源码原样的拼写错误，咱们照录了。长度检查是按 64 位 NT 头的长度算的，注释说明了原因，64 位的头更长，装得下 32 位的，32 位镜像的检查因此偏保守。认出之后 NT 头的指针交给了调用者（第 860 到 861 行），任何一层不认的话，登记与装载就都到此为止了。

装载的本体是 `efi_load_pe`，`efi_run_image` 经 LoadImage 服务（UEFI 提供的“把文件加载成镜像”的服务）把活交到了它手上（调用链在 `lib/efi_loader/efi_boottime.c` 第 2111 到 2127 行，命令行给的源地址原样当源缓冲，这一段是咱们转述的），咱们按动作分段走。进门调的是 `efi_check_pe` 来认身份（第 913 行），不认的话报 `Not a PE-COFF file` 返回。机器号的检查在 `efi_load_pe` 的第 919 到 929 行，表是按 U-Boot 自己编译的目标架构填的，aarch64 认的是 `IMAGE_FILE_MACHINE_ARM64`（0xaa64，定义在 `include/asm-generic/pe.h` 的第 38 行），riscv64 认的是 0x5064（第 40 行），x86_64 认的是 0x8664，表里没有的机器号是当场拒收的，打的是 `Machine type 0x%04x is not supported`，返回的是 `EFI_LOAD_ERROR`。

段表的位置在可选头的结尾（第 931 到 933 行），段数的合法性是按缓冲区长度查的（第 935 到 939 行）。范围这一问咱们看第 949 到 955 行的循环，段的内存占位是 `VirtualAddress` 加段尺寸，段尺寸用的是 `section_size`（同文件第 875 到 881 行，它取的是 `Misc.VirtualSize`，没有的话就退到 `SizeOfRawData`），全部段里的最大值就是 `virt_size`。

```c
	/* Calculate upper virtual address boundary */
	for (i = num_sections - 1; i >= 0; i--) {
		IMAGE_SECTION_HEADER *sec = &sections[i];

		virt_size = max_t(unsigned long, virt_size,
				  sec->VirtualAddress + section_size(sec));
	}
```

装载地址这一问的答案在可选头的分支里，分支进门看的是可选头的魔数（第 958 行），PE32 与 PE32+（PE 的 32 位与 64 位两种可选头布局）两支做的事相同，咱们把 PE32+ 的分配与入口贴出来，用的是第 967 到 974 行。

```c
		if (!efi_reloc) {
			log_err("Out of memory\n");
			ret = EFI_OUT_OF_RESOURCES;
			goto err;
		}
		handle->entry = efi_reloc + opt->AddressOfEntryPoint;
		rel_size = opt->DataDirectory[rel_idx].Size;
		rel = efi_reloc + opt->DataDirectory[rel_idx].VirtualAddress;
```

三样东西这个分支里都定了。`image_base` 记的是头里要求的基址，`efi_reloc` 是 EFI 的页分配器（就是前面说的运行时分配那一步），分配来的地址，调用的是 `efi_alloc_aligned_pages(virt_size, code_type, SectionAlignment)`（函数本体在 `lib/efi_loader/efi_memory.c` 第 556 到 598 行，做的事是按段对齐从 EFI 页分配器要一块新内存，多要一些页再对齐、把多余的首尾页释放，这是咱们转述的），分配不到的话就报 `Out of memory` 进 `err`。入口的算式是 `handle->entry = efi_reloc + opt->AddressOfEntryPoint`，PE32 一支写的是同款（第 977 到 990 行）。重定位表的尺寸与位置也从可选头的数据目录里拿了出来（`DataDirectory[rel_idx]`）。

搬入的循环在 `efi_load_pe` 的第 1018 到 1031 行，各段的目的偏移是 `VirtualAddress`，源是文件内的 `PointerToRawData`（第 1028 到 1030 行），`VirtualSize` 大于 `SizeOfRawData` 的尾部，咱们把清零放在拷贝前头（第 1023 到 1027 行），跟 ELF 的 BSS 补零是同一个道理。头整体在这之前已经拷了过去（第 1011 到 1016 行）。

重定位这一步咱们只报名字，`efi_loader_relocate`（定义在同文件第 114 行）按表把按 `ImageBase` 编译的绝对地址修正到新基址（第 1034 到 1041 行调用），逐条目的算法咱们没有展开。收尾是 `flush_cache` 加非 x86 架构的 `invalidate_icache_all`（第 1044 到 1052 行），最后把 `image_base` 与 `image_size`（就是 `virt_size`）填进了 Loaded Image 协议（UEFI 记被装载镜像信息的接口）的结构里（第 1055 到 1056 行），UEFI 应用往后就能查到自己被放在哪里了。

## 走不通的几种情形

`go` 的情形咱们摆的是跳进了不是代码的地址。咱们敲 `go 0x1000000`，那块内存里是数据、是没搬完的镜像、或者根本没人写过，`do_go` 在第 32 行解析完了就没有下一道检查，第 41 行把地址照当函数指针调了进去，CPU 取到的是什么就执行的是什么，命中非法指令的话就进了异常向量，或者干脆跑飞了。第 44 行的 `Application terminated` 打印只在应用正常返回的时候出现，绝大多数失败是看不到它的，这段路的防线是零，安全性完全是调用者自己的事。

`bootelf` 的情形咱们摆的是镜像无效。内存里装的不是 ELF，或者 `e_type` 不是 `ET_EXEC`（比如拿了个共享库来 bootelf），两道校验当场就拦下了，头一道打出的报文是 `## No elf image at address 0x%08lx`（第 294 到 297 行），第二道打出的报文是 `## Not a 32-bit elf image at address 0x%08lx`（第 299 到 302 行）。`bootelf()` 置了 `errno = ENOEXEC` 返回 1（第 53 到 56 行），autostart 开着时命令层翻的是 `Invalid ELF image`。内存是没有动的，段是原封没动的，控制权回到了命令行。autostart 没开的时候命令还返回 0（第 61 到 62 行），装载本身是没有失败的，缺的只是跳，这一点咱们特意记一笔。

`bootefi` 的情形咱们摆的是登记对不上。咱们敲 `bootefi ${loadaddr}` 而不带 `:size`，静态登记里的地址与命令行的对不上，`cmd/bootefi.c` 第 218 行读出来的登记过不了第 220 到 224 行的比对，打出的是 `No UEFI binary known at ...`，命令返回的是失败，装载是没有发生的。成因咱们分成几种说，一种是登记压根没建的情形，`loadb` 这类不调 `efi_set_bootdev` 的传输搬来的文件就属于这一类，另一种是登记被清了，同一个地址被新的传输覆盖且区间重叠的时候，第 124 到 127 行清掉的就是旧的登记，还有一种常见的是传输之后手工改了 `loadaddr`，三种成因的报错是同一句。

PE 的拒收咱们摆的是三连拒。`efi_check_pe` 不认的，第 914 到 916 行报的是 `Not a PE-COFF file`，机器号不在 `machines[]` 表里的，第 925 到 928 行报的是 `Machine type 0x%04x is not supported`，比如 aarch64 的 U-Boot 想装一个 i386 的 UEFI 应用，可选头魔数不在 PE32 与 PE32+ 两个值里的，第 991 到 995 行报的是 `Invalid optional header magic`。三种拒收返回的都是 `EFI_LOAD_ERROR`。

`efi_load_pe` 是从 `err` 标号出来的，`efi_run_image` 打的是 `Loading image failed`（`efi_bootbin.c` 第 186 行的报错），命令以失败收了场。前三道拒收是发生在分配之前的，没有东西是要回收的，重定位失败的那一路不一样，已经分配的迁移目标，咱们在 `efi_image_loader.c` 的第 1037 到 1038 行把它释放掉了。

## 终点与交接

到了终点咱们分开数。接到的东西是内存里一份传输完的镜像，交接的变量是地址与尺寸这两样，地址来自的是 `image_load_addr` 或者命令行参数，尺寸是 PE 特殊的，要么是命令行给的，要么是登记里来的。PE 侧还多接了一样，传输时登记的设备路径（`efi_bootbin.c` 第 152 到 153 行），UEFI 应用看到的“自己从哪来”是由它决定的。

每条路改了什么咱们对一遍。`go` 什么都不改的，直接就跳了（`cmd/boot.c` 第 41 行）。`booti` 改的是三处，`memmove` 搬了一次（`cmd/booti.c` 第 85 行），改动落进了 `images->ep`、`images->os.start`、`images->os.end` 三个字段（第 88 到 90 行）。

ELF 改的是目标内存本身，每个 `PT_LOAD` 段写进了 `p_paddr`，BSS 清了零，逐段做的是 `flush_cache`（`lib/elf.c` 第 208 到 223 行），U-Boot 自己的全局状态一个也没碰。改得最多的是 PE，咱们跟着它的动作走一遍：新分配了一块（`efi_image_loader.c` 第 964 行），写头、写段、清尾、重定位、`flush_cache` 加 `invalidate_icache_all` 都做了（第 1012 到 1052 行），基址与尺寸填进了 Loaded Image 协议的结构，落在第 1055 到 1056 行的代码里。

给下一段留下的咱们也分开数。`go` 与 autostart 开着的 `bootelf` 直接把控制权交给了应用，约定的是入口地址加 argc/argv 这么一套，应用不返回的话就是终点（`bootelf_exec` 与 `do_go_exec` 都是裸调用）。不跳的是 `booti`，它把入口与范围记进了 `struct bootm_headers` 后回到 `bootm` 的状态串，跳转的动作归后面的状态管，本篇停在范围与入口已定的地方。PE 的跳转前面还有一整套 UEFI 环境要装，系统表、启动服务、设备树、initrd 都是它的活（落在 `lib/efi_loader/efi_bootbin.c` 的 `efi_binary_run_dp` 第 226 到 236 行），然后是经 `do_bootefi_exec`（`lib/efi_loader/efi_helper.c` 第 668 行）进的 `handle->entry`，这层环境的细节归 U-Boot 专题册。

三种入口形态咱们摆在最后对照。裸地址是 `go` 与 `booti` 的形态，地址本身就是它的入口，`booti` 的还得搬迁一次。绝对地址是 ELF 的形态，`e_entry` 是一个写死在头里的数。基址加偏移是 PE 的形态，`AddressOfEntryPoint` 加上分配出来的基址才是真的入口。三种形态对应的是三种对“代码在哪执行”的约定，装载范围与入口是怎么来的，咱们在三条路里都走到了。

证据咱们照实报，本篇只看了源码，构建是没有做的，QEMU 与真正的开发板上咱们也没有观察过任何一次装载与跳转。`go` 的零检查、`booti_setup` 的范围计算、ELF 两条装载路径的逐段拷贝、`efi_load_pe` 的范围与入口计算，都只核了静态代码。ELF 装载后实际跑起来的段布局、PE 重定位后的地址修正结果、`efi_alloc_aligned_pages` 在真实内存布局下的行为，运行的证据也都是没有的。有几件事咱们核不到，列成了下面的清单：

- `efi_loader_relocate` 的逐条目算法咱们没有展开，修正的动作写到“跑重定位表”为止，表项怎么改写没有核到。
- `do_bootefi_exec`（`lib/efi_loader/efi_helper.c` 第 668 行）从拿到 handle 到调入口之间的步骤咱们没有逐行读，PE 跳转前后的交代以 `efi_run_image` 的第 183 到 195 行为限。
- `go` 跳转前后没有 cache 清理与中断关闭的调用，`bootm` 路径的清理做了什么、`go` 少了它实际后果如何，咱们没有核，也没有运行证据，正文里写的只是调用集合不同。
- riscv 版的 `booti_setup`（`arch/riscv/lib/image.c`）咱们只核到文件存在，头字段的读法与 arm 版是否一致没有比对过。
- `efi_alloc_aligned_pages` 多要页再对齐、释放首尾的策略对内存碎片的影响，咱们没有运行证据，正文也没有展开。
- `cmd/load.c` 第 1104 行那处 `efi_set_bootdev` 的调用属于哪个命令分支咱们没有核对，正文只列了 TFTP 与 ymodem 两处。
- `cmd/elf.c` 第 110 到 315 行的 `bootvx` 路径（VxWorks 的 ELF 启动，含 bootline 参数区的构造）咱们没有展开，正文里是一句带过的。

三条路到这里走完了，装载范围与入口的答案各归各的头，`go` 靠的是约定，ELF 靠的是头，PE 靠的是算。下一步咱们去[MCUboot 镜像头与 U-Boot FIT：怎么描述固件和附带的启动数据](26-mcuboot-header-and-fit.md)的那一篇里，MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版，底下要配一个移植层）的镜像头与 U-Boot 的 FIT 怎么把固件与附带的启动数据描述出来，是那边要答的问题。
