---
title: "09 · 汇编怎样进第一个 C 函数：栈何时可用，调用要满足什么条件"
description: "从 bootflint 的向量表和 `bl main` 读起，再走 U-Boot 的 `_main` 到 `board_init_f`，看清进第一个 C 函数以前，栈指针、参数寄存器、返回地址和对齐各由谁备好。"
chapter: 3
order: 9
platform: u-boot
difficulty: intermediate
language: asm
tags:
  - calling-convention
  - stack
  - arm
  - u-boot
---

# 汇编怎样进第一个 C 函数：栈何时可用，调用要满足什么条件

本篇接着读的是[看懂早期内存图：程序、栈和外设寄存器各在哪](../02-reset-and-early-memory/08-early-memory-map.md)，那一篇把程序和栈还有外设寄存器的地址摆在了同一张表上，留下了一个没答完的问题，栈从哪一刻起真的可用。本篇假设咱们会 C 的基本语法，咱们在命令行上跑过编译和链接，手边有 bootflint（咱们自己在写的启动程序）和 U-Boot 的工作副本，下面写的行号都对着两份工作副本，bootflint 的提交是 `0e4010541b8c`，U-Boot 的提交是 `40bafcab3bea`。

本篇读的是一条从汇编进入 C 的短路径。bootflint 这一侧咱们从 `Reset_Handler` 第 19 行走起，到第 37 行的 `bl main` 收住，落点是 `main` 的第一行。U-Boot 这一侧从 `_main` 第 92 行走到了第 125 行的 `bl board_init_f`，落点是 `board_init_f` 的函数体第一行。两边的落点都定在第一个 C 函数已经开始跑的那一刻，函数体里面的事属于别的篇。

证据的事得说在头里。笔者只读了源码，两个项目笔者都没有构建，QEMU 那一步咱们也跳过了，正文里碰到的硬件行为和调用约定（ARM 的过程调用标准，ABI 是它的另一个叫法），笔者在源码注释里只读到一半，剩下的留到最后一节里说。

## 起点：栈指针在进入 `Reset_Handler` 以前就有了值

bootflint 这一侧的起点是 [`src/startup.S`](../../../../src/startup.S) 第 19 行的 `Reset_Handler`，咱们进去的时候，栈指针已经由硬件装好了。启动代码里没有一条写栈指针的指令，这件事的文件依据是开头的注释，硬件那一半的依据要查 ARMv7-M 架构参考手册，笔者只核到注释这一半。

向量表的开头在第 12 到 14 行，咱们看到里面放的是两个字。

```asm
.section .vectors, "a"
.word _estack          /* 第 0 字:MSP 初值,由链接脚本给到 RAM 顶 */
.word Reset_Handler    /* 第 1 字:复位向量,.thumb_func 保证 bit0 为 1(Thumb 态) */
```

咱们读到第 0 字上是 `_estack`，第 1 字上是 `Reset_Handler` 的地址。第 1 字后面的注释交代了 `.thumb_func` 的作用，它让地址的最低位是 1，处理器取指的时候按 Thumb 指令集走。栈指针的初值就这样跟着镜像一起放好了，只要不碰它的值，栈就一直是可用的。

咱们跟着 `_estack` 这个名字找到链接脚本，[`src/linker.ld`](../../../../src/linker.ld) 第 11 到 15 行把 RAM 的起点定在 `0x20000000`，长度写的是 64K，第 48 行的加法给出的是 `0x20010000`。

```ld
  _estack = ORIGIN(RAM) + LENGTH(RAM);
```

算下来的结果是 `0x20010000`，栈从 RAM 的最高处往下长。脚本里没有 `ALIGN(8)` 这样的显式要求，但 64K 本身是 8 的倍数，算出来的初值也对齐到 8 字节。栈指针对齐的理由，咱们在讲 U-Boot 的那一段拿它的注释对照着看。

## `Reset_Handler` 在 `bl main` 以前把 .data 和 .bss 收拾好

`Reset_Handler` 的全部内容是第 19 到 39 行，咱们分成两块读，前面写的是两个循环，后面写的是 `bl main`。

```asm
.section .text
.thumb_func
.global Reset_Handler
Reset_Handler:
    /* 拷贝 .data 初值:从 Flash 里的映像(_sidata)搬到 RAM(_sdata.._edata) */
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
1:  cmp r1, r2
    bcs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
2:  /* 清零 .bss(_sbss.._ebss),C 标准要求未初始化全局变量读出为 0 */
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
3:  cmp r1, r2
    bcs 4f
    str r3, [r1], #4
    b 3b
4:  bl main
    /* main 不该返回。真返回了就停在这里,免得 CPU 继续执行后面的无关内容 */
    b .
```

咱们读第一个循环，它做的是把 `_sidata` 的数取出来，写进去的位置在 `_sdata` 和 `_edata` 之间，搬的是有初值的全局变量。第二个循环做的是把 `_sbss` 到 `_ebss` 写零，管的是没初值的全局变量。判断有没有到尾用的是 `cmp` 加 `bcs`，到尾就跳到源码里本来就有的局部标号 `2:`。

循环走完以后咱们看到第 37 行的 `bl main`，这一句跳过了条件判断，`r0` 里放参数这一步也省了。万一 `main` 返回了，第 39 行的 `b .` 让处理器停在原地，打印和复位都没有出现的迹象。

咱们读到第 37 行的 `bl main`，栈指针一直没有动过的迹象，动过的是 `r0` 到 `r3` 四个寄存器。所以进 `main` 的时候，栈是可用的，搬运和清零的题留在[启动代码怎样复制 .data 和清零 .bss，何时能用全局变量](11-data-copy-and-bss-zero.md)的那一篇里，有初值的全局变量已经就位，没初值的全局变量是 0。循环的写法和边界的算法，这些细节留给了讲复制 `.data` 和清零 `.bss` 的那一篇。

## U-Boot 的 `_main` 自己把 `sp` 设到一个写死的地址

咱们读 U-Boot 这一侧的入口，位置是 `arch/arm/lib/crt0.S` 第 92 行的 `_main`，工作副本的提交号是 `40bafcab3bea`，把它编进去的是 `arch/arm/lib/Makefile` 第 19 行的 `obj-y += vectors.o crt0.o`，配置取的是 `configs/qemu_arm_defconfig`。

咱们把 `_main` 的头一段读下来（`sp` 是栈指针寄存器的汇编写法，和第 06 篇讲复位时用的 `MSP` 是同一件事在两个阶段的名字），它和 bootflint 的差别集中在自己写 `sp` 上，硬件从向量表取的那一步被它跳过了。

```asm
ENTRY(_main)

/* Call arch_very_early_init before initializing C runtime environment. */
#if CONFIG_IS_ENABLED(ARCH_VERY_EARLY_INIT)
	bl	arch_very_early_init
#endif

/*
 * Set up initial C runtime environment and call board_init_f(0).
 */

#if CONFIG_IS_ENABLED(HAVE_INIT_STACK)
	ldr	r0, =CONFIG_VAL(STACK)
#else
	ldr	r0, =(SYS_INIT_SP_ADDR)
#endif
	bic	r0, r0, #7	/* 8-byte alignment for ABI compliance */
	mov	sp, r0
	bl	board_init_f_alloc_reserve
	mov	sp, r0
	/* set up gd here, outside any C code */
	mov	r9, r0
	bl	board_init_f_init_reserve
```

咱们对着第 106 到 109 行看得出，代码这几行做的是两件事：`SYS_INIT_SP_ADDR` 被装进了 `r0`，低 3 位又被 `bic r0, r0, #7` 清掉了，装好的值交给了 `sp`。第 110 行调的是进 C 后跑的头一个函数 `board_init_f_alloc_reserve`（第 20 行说的“第一个 C 函数”指 `board_init_f` 的第一行，两个叫法其实落在同一段衔接上），它返回的值装在 `r0` 里，第 111 行把 `r0` 里的值装进 `sp`，第 113 行装进 `r9` 的也是同一个值，注释写的是在这里设 GD（`gd` 是 U-Boot 的全局数据结构，对应代码里的 `struct global_data`）。第 114 行调的是第二个 C 函数 `board_init_f_init_reserve`。

两处 `#if` 里咱们需要交代的只有一处。`CONFIG_IS_ENABLED(HAVE_INIT_STACK)` 成立的时候，栈地址换成了 `CONFIG_VAL(STACK)`，但 `config STACK` 在主程序这一侧的定义笔者没有找到，`common/spl/Kconfig` 第 412 行只给了 SPL 版的 `SPL_HAVE_INIT_STACK`。SPL 是 U-Boot 分两级时被启动 ROM 带起来的那一小份，它再去带完整的一整份 U-Boot。qemu_arm 的配置里没有 SPL，所以编进来的是 `#else` 分支里的 `SYS_INIT_SP_ADDR`。

另一处 `#if` 管的是 `arch_very_early_init`，咱们看到 `arch/arm/Kconfig` 第 445 到 446 行把它定义成的类型是 `bool`，默认值一项是空的，`qemu_arm_defconfig` 把它漏掉了，这一行的编译因此跳过了。

这一段和 bootflint 最大的差别，咱们读到两条，一条是自己写 `sp` 的 `mov`，另一条是清掉地址低 3 位的 `bic`。第 108 行的注释写的是 8 字节对齐，给出的理由是 ABI。ABI 的正式名字是二进制接口，它管的是调用函数时寄存器和栈怎么分。规范原文的要求不在源码里，笔者能核到的只有清位这个动作和注释里的那句话。

## `SYS_INIT_SP_ADDR` 在 qemu_arm 上是一个写死的地址

咱们读到的定义在 `include/system-constants.h` 第 13 到 22 行，三个分支里只有一个是成立的。qemu_arm 的配置里有 `CONFIG_HAS_CUSTOM_SYS_INIT_SP_ADDR`，走的是第一条，取的值直接来自 `CONFIG_CUSTOM_SYS_INIT_SP_ADDR`。

```c
#ifdef CONFIG_HAS_CUSTOM_SYS_INIT_SP_ADDR
#define SYS_INIT_SP_ADDR	CONFIG_CUSTOM_SYS_INIT_SP_ADDR
#else
#ifdef CONFIG_MIPS
#define SYS_INIT_SP_ADDR	(CFG_SYS_SDRAM_BASE + CFG_SYS_INIT_SP_OFFSET)
#else
#define SYS_INIT_SP_ADDR	\
	(CFG_SYS_INIT_RAM_ADDR + CFG_SYS_INIT_RAM_SIZE - GENERATED_GBL_DATA_SIZE)
#endif
#endif
```

写它的位置是 `configs/qemu_arm_defconfig` 第 6 行，咱们在那儿读到的是 `0x40200000`。选中 `CONFIG_HAS_CUSTOM_SYS_INIT_SP_ADDR` 的是 `board/emulation/qemu-arm/Kconfig` 第 8 行的 `select`，同一份 `board/emulation/qemu-arm/Kconfig` 第 262 到 274 行的帮助文字写的也是三条路。

咱们看第三条分支，它给的是别的板子的算法，它的做法是拿 `CFG_SYS_INIT_RAM_ADDR` 加上 `CFG_SYS_INIT_RAM_SIZE`，减掉的另一项是 `GENERATED_GBL_DATA_SIZE`。`GENERATED_GBL_DATA_SIZE` 的定义在 `lib/asm-offsets.c` 第 23 到 24 行，写出来的样子是 `(sizeof(struct global_data) + 15) & ~15`，取整到 16 字节靠的就是它。

咱们看第二条分支，它是给 MIPS 的，因为它的早期内存用的是另一组名字。

## 第一个 C 函数从栈顶往下扣出 GD 和早期 malloc 池

`board_init_f_alloc_reserve` 的位置是 `common/init/board_init.c` 第 81 到 93 行，它用到的配置是 `CONFIG_SYS_MALLOC_F`。笔者在 `common/board_f.c` 里找过它，找的结果是空的，函数实际落下的位置是 `common/init/board_init.c`。

```c
ulong board_init_f_alloc_reserve(ulong top)
{
	/* Reserve early malloc arena */
#ifndef CFG_MALLOC_F_ADDR
#if CONFIG_IS_ENABLED(SYS_MALLOC_F)
	top -= CONFIG_VAL(SYS_MALLOC_F_LEN);
#endif
#endif
	/* LAST : reserve GD (rounded up to a multiple of 16 bytes) */
	top = rounddown(top-sizeof(struct global_data), 16);

	return top;
}
```

传进来的 `top` 是 `_main` 里对齐过的栈顶，咱们看到函数减掉的是早期 malloc 池的长度，跟着减掉的是 `sizeof(struct global_data)`，对齐的时候向下取到 16 的倍数，返回的地址就是 `top` 的新值。它做的只有算术，改 `sp` 的那一步不在这里，因为改 C 的栈指针需要调用者来做，第 57 到 79 行的注释写的正是这一点。

扣掉的长度由配置决定，`CFG_MALLOC_F_ADDR` 没有定义并且 `CONFIG_SYS_MALLOC_F` 开着的时候，池子的那一段才会被扣掉，池子的长度取 `CONFIG_VAL(SYS_MALLOC_F_LEN)`，这个符号的定义在 `common/spl/Kconfig`，Kconfig 第 295 到 309 行的默认值是按板子给的，最后一条写的是 `0x2000`。咱们能确认第一个 C 函数跑起来，靠的是 `_main` 已经把 `sp` 设好了，它自己动到的只有栈，全局变量上没有它碰过的痕迹，所以 GD 还没清零也不妨碍它算地址。

```c
void board_init_f_init_reserve(ulong base)
{
	struct global_data *gd_ptr;

	/*
	 * clear GD entirely and set it up.
	 * Use gd_ptr, as gd may not be properly set yet.
	 */

	gd_ptr = (struct global_data *)base;
	/* zero the area */
	memset(gd_ptr, '\0', sizeof(*gd));
	/* set GD unless architecture did it already */
#if !defined(CONFIG_ARM)
	arch_setup_gd(gd_ptr);
#endif

	if (CONFIG_IS_ENABLED(SYS_REPORT_STACK_F_USAGE))
		board_init_f_init_stack_protection_addr(base);

	/* next alloc will be higher by one GD plus 16-byte alignment */
	base += roundup(sizeof(struct global_data), 16);
```

咱们读到的位置是 `common/init/board_init.c` 第 137 到 158 行，`base` 就是上一个函数返回的地址，`_main` 里同时把它放进了 `r9`。

咱们对着第 146 到 148 行看到做的是把 `base` 当成 GD 指针，清零用的是 `memset`。第 150 到 152 行排除掉的正是 `arch_setup_gd`，因为 `_main` 里的 `mov r9, r0` 已经把 GD 的地址放好了。第 158 行加的是 GD 的 16 字节对齐大小，写进 `gd->malloc_base` 的是加上去以后的结果。

GD 是 U-Boot 存早期全局信息的结构体，汇编把它的地址放进 `r9`，C 代码读 `r9` 的时候靠的是 `DECLARE_GLOBAL_DATA_PTR` 宏。咱们在 `r9` 里看到的就是它的地址，早期没有 .bss 可用的时候，它是唯一能写的全局变量。编译器对 `r9` 的保护手段，笔者没有查编译选项。

## 参数与寄存器备齐，`bl board_init_f` 才发得出去

咱们再到 `arch/arm/lib/crt0.S` 第 116 到 125 行找 `_main` 的后半段，这些 `#if` 里真与 qemu_arm 无关的，只剩第 120 行包着 SPL 早期 `.bss` 的那一对条件。

```asm
#if defined(CONFIG_DEBUG_UART) && CONFIG_IS_ENABLED(SERIAL)
	bl	debug_uart_init
#endif

#if defined(CONFIG_XPL_BUILD) && defined(CONFIG_SPL_EARLY_BSS)
	CLEAR_BSS
#endif

	mov	r0, #0
	bl	board_init_f
```

第 116 行的条件是 `CONFIG_DEBUG_UART` 和 `CONFIG_SERIAL` 同时成立，`configs/qemu_arm_defconfig` 第 17 行写的是 `CONFIG_DEBUG_UART=y`，`config SERIAL` 的 Kconfig 定义笔者没有找到，所以 `debug_uart_init` 的编译与否只核到了一半。第 120 行的 `CLEAR_BSS` 要求 SPL 加 `CONFIG_SPL_EARLY_BSS`，qemu_arm 的配置绕开了 SPL，这一句的编译跳过了。第 124 到 125 行留下的两句是 `mov r0, #0` 和 `bl board_init_f`，参数 0 就是这么来的。

```c
void board_init_f(ulong boot_flags)
{
	struct board_f boardf;

	gd->flags = boot_flags;
	gd->flags &= ~GD_FLG_HAVE_CONSOLE;
	gd->boardf = &boardf;

	initcall_run_f();

#if !defined(CONFIG_ARM) && !defined(CONFIG_SANDBOX) && \
		!defined(CONFIG_EFI_APP) && !CONFIG_IS_ENABLED(X86_64) && \
		!defined(CONFIG_ARC)
	/* NOTREACHED - jump_to_copy() does not return */
	hang();
#endif
}
```

咱们读到的位置是 `common/board_f.c` 第 1090 到 1106 行，函数体开头的三行把进门前备好的东西都用上了。第 1092 行的 `struct board_f boardf` 是局部变量，占的是栈，第 1094 到 1096 行写的是 `gd->flags` 和 `gd->boardf`，用的是 `r9` 指过去的那块 GD。咱们在第 1098 行看到跑的是 `initcall_run_f()`，那一串初始化函数就是从这里开始的。第 1100 到 1105 行的 `hang()` 包在 `!defined(CONFIG_ARM)` 的条件里面，ARM 的配置把它跳过了。

`crt0.S` 第 21 到 27 行的注释把这一段的边界说得很清楚，进 `board_init_f` 以前只有栈和放 GD 的地方两样可用，有初值的全局变量和 .bss 都还不可用，GD 的零值要在调用以前写进去。笔者读到的源码行为和这段注释是对得上的。

## 走不通的时候：两条路停在死循环或提示上，一条连检查都没有

三条失败路里最简单的在 bootflint 这一侧。`main` 的正常跑法不会返回，`src/main.c` 第 7 到 8 行写的是 `while (1)`，但有人改了 `main` 让它 `return` 的时候，`bl main` 的返回就落在第 39 行，`b .` 造成的是一遍遍跳到自己身上。咱们看不到打印，复位信号也没有出现的迹象。

咱们看 U-Boot 这一侧的失败，它的位置在 `board_init_f` 里面。`initcall_run_f()` 里任何一个 `INITCALL(x)` 的 `x()` 返回非零，`INITCALL` 宏就打出了一声 `initcall ... failed`，跟着调的是 `hang()`。

咱们读到的宏在 `include/initcall.h` 第 15 到 22 行，`printf` 打的是哪个函数失败了，`hang()` 的位置是 `lib/hang.c` 第 23 到 35 行，它做的事是打一行 `### ERROR ### Please RESET the board ###`，停下来靠的是 `for (;;)`。

咱们看第三条失败路，它是栈指针对齐留下的，源码里没有检查它的分支。第 108 行的 `bic` 只是单方面把低 3 位清掉，清完的结果一定落在 8 的倍数上，所以真正会出事的是没有这一行的时候。不对齐的后果属于 ARM 规范和硬件行为，源码里核不到的正是这一层，笔者不往这一层写。笔者数过全篇的三条失败路，bootflint 停在自己的 `b .`，U-Boot 停在 `hang()` 的 `for (;;)`，剩下栈对齐那一路连一个像样的检查都没有。

## 终点：进 C 后头一个函数开头能依赖的几样东西

bootflint 这一侧停在 `main` 的第一行，咱们看到进门前备好的是栈和全局变量。装好的栈指针来自向量表第 0 字，写进去的值是 `0x20010000`，`.data` 已经搬到了 RAM，`.bss` 的清零也做完了，所以 `main` 一进来就能用有初值的全局变量，也能读到没初值全局变量的 0。`r0` 到 `r3` 里留着的是循环用过的值，源码对它们没有另外的安排。

U-Boot 这一侧停在 `board_init_f` 的第一行，咱们看到备好的是栈和 GD，再加上传进去的第一个参数。`sp` 停在 GD 的地址上，栈帧从那里向低地址长，`sp` 被 `_main` 设过的次数是两次，GD 的地址在 `r9` 里，内容被 `memset` 清零了，传进去的第一个参数是 0，装它的寄存器是 `r0`。有初值的全局变量和 `.bss` 都还不能用，`crt0.S` 第 25 到 26 行的注释写明了这一点。

咱们把进 C 函数的条件并起来看，需要备好的东西有三种。栈指针对齐的时候，32 位 ARM 上清到 8 的倍数，64 位上清到 16 的倍数，`crt0_64.S` 第 85 行的掩码是 `#0xf`。参数寄存器里要放的数是对的，U-Boot 在 `bl board_init_f` 以前把 `r0` 清成了 0，bootflint 的 `bl main` 没有放参数。返回地址由 `bl` 自己留在 `lr` 里，源码里没有另写设 `lr` 的句子，`main` 的返回点落在 `b .`，咱们要找的 `crt0_64.S` 在 `arch/arm/cpu/armv7/` 目录下，这一段讲的行号都对着它。在 ARM 这一侧 `board_init_f` 走到跳转就把处理器交了出去，它为何不返回这一层笔者没核到，答案归后续讲 `board_init_f` 的那一篇。

两边接手的来路不同。bootflint 的 `Reset_Handler` 由硬件从向量表第 1 字跳进来，栈指针在跳进来的那一刻已经有了值。U-Boot 的 `_main` 从 `arch/arm/cpu/armv7/start.S` 第 133 行的 `bl _main` 过来，那时栈指针的值是多少，源码在这里是空的，笔者读到第 124 到 130 行只看到 `cpu_init_cp15` 和 `cpu_init_crit` 两个调用，函数体笔者没有读。

咱们看到给下一段留下的东西，bootflint 是能用的栈和已经就位的全局变量，U-Boot 是能用的栈和清零的 GD。两者的控制台都还没有着落，驱动的影子也没有，`main` 和 `board_init_f` 里接着做的事归后面的篇。

本篇的证据等级是只看了源码，两个项目笔者都没有构建，QEMU 和真正的开发板上跑过的次数是零。下面几件事笔者没有核到，咱们可以自己顺着查。

- Cortex-M3 复位时从地址 0 取第 0 字的做法，依据是 `src/startup.S` 第 3 到 4 行的注释（出处归 ARMv7-M 架构参考手册）和 Cortex-M3 架构手册（即前文的 ARMv7-M 架构参考手册），两个出处笔者都没有在手册里核对。
- ABI 要求的公共栈对齐是 8 字节，前四个参数走的是 `r0` 到 `r3`，被调函数要保存的是 `r4` 到 `r11`，这些出自 ARM 的过程调用标准，`crt0.S` 第 108 行的注释只写了其中 8 字节对齐的一条。
- `config SERIAL` 的 Kconfig 定义笔者没有找到，`debug_uart_init` 的编译与否只核到了 `CONFIG_DEBUG_UART=y` 这半边。
- `bl _main` 以前的栈指针有没有被设过，笔者没有读 `cpu_init_cp15` 和 `cpu_init_crit` 的函数体。
- `bl` 把返回地址放进 `lr` 的语义出自 ARMv7-M 架构参考手册，本篇只按源码里的用法写。

下一篇咱们读的是[从链接脚本找入口、装载地址和运行地址](10-linker-script-entry-and-addresses.md)，问的是 `ENTRY` 和 `AT()` 以及运行地址各写在哪一行。本篇停在第一个 C 函数的第一行，程序本身的落点、`main` 被链接到的位置，两个问题的答案都是空的。
