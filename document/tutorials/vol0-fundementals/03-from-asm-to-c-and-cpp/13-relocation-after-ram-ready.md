---
title: "13 · 外部内存就绪以后，栈、全局数据和程序本身什么时候要搬"
description: "从 U-Boot 把目标地址算出来的头一个初始化项读起，走到 `crt0.S` 跳进 `board_init_r`，看清栈、全局数据和程序本身在什么时候换位置，改写写死地址的表又从哪里来。"
chapter: 3
order: 13
platform: u-boot
difficulty: intermediate
language: asm
tags:
  - u-boot
  - relocation
  - arm
  - qemu
---

# 外部内存就绪以后，栈、全局数据和程序本身什么时候要搬

本篇假设咱们会 C 的基本语法，命令行上的编译和链接咱们都跑过，U-Boot（嵌入式板子上常用的启动程序，常用来把 Linux 内核启动起来）不要求咱们用过它，汇编咱们碰到的时候就地解释。行号咱们都对着 U-Boot 的提交 `40bafcab3bea` 读，配置用的是 `configs/qemu_arm_defconfig`，它面向的处理器是 32 位 ARM，板子是 QEMU 里的 `virt`。提交是固定的，咱们写的行号就跟着不动。

编三的上一篇咱们收在构造函数从登记走到调用的地方，bootflint（咱们自己在写的启动程序）缺少 C++ 运行时支持的现状也摆了出来，出处是[裸机 C++ 的全局对象何时构造，需要哪些运行时支持](12-cpp-global-constructors.md)的那一篇里。本篇咱们换到 U-Boot，读它的重定位（U-Boot 把自己从现在的运行地址搬到内存顶的过程），运行地址指程序此刻实际所在的地址，链接地址指链接器给程序排定的位置，而两者不一定重合。

本篇的路咱们交代清楚，起点咱们定在 `common/board_f.c` 第 934 行 `initcall_run_f()` 里的 `INITCALL(setup_dest_addr)`，`initcall_run_f()` 把初始化表挨个跑了一遍，`INITCALL` 是登记表项的宏，`setup_dest_addr` 是表里算目标地址的那一项，终点咱们定在 `arch/arm/lib/crt0.S` 第 198 行的 `ldr pc, =board_init_r`，`board_init_r` 是重定位之后接手的后半段入口。路上要看的目标地址、偏移量和改写地址的表，咱们一处一处走到。`gd` 咱们在这里交代，它是 U-Boot 存全局数据的结构体，C 语言的代码拿 `gd` 这个指针找到它，汇编手里的 `r9` 寄存器存着它。

## 外部内存就绪，栈和全局数据还在临时位置

进入本篇的时候咱们清点手上有什么。`dram_init` 咱们看到已经跑过了，`gd->ram_base` 和 `gd->ram_size` 都有值了，安排它的位置在 `common/board_f.c` 的第 1003 行，数值本身是 `board/emulation/qemu-arm/qemu-arm.c` 里第 125 到 143 行的代码从设备树（device tree，描述板上硬件的数据结构）读出来的。外部 DRAM（内存颗粒）到这一步咱们就可以放心用了。

栈和 `gd` 此刻还停在 `SYS_INIT_SP_ADDR` 给的临时位置上，汇编摆下它的地方在 `arch/arm/lib/crt0.S` 第 106 到 114 行，本配置里它的值来自 defconfig 第 6 行的 `CONFIG_CUSTOM_SYS_INIT_SP_ADDR=0x40200000`，这是还没备齐的头一样。BSS（放未初始化全局变量的区域）要到 `crt0.S` 第 179 行才清，眼下咱们还没动它，算另一处没备齐的。

配置的分支也有一笔要交代，咱们查过 `configs/qemu_arm_defconfig`，它没有打开 `CONFIG_SKIP_RELOCATE_CODE` 与 `CONFIG_POSITION_INDEPENDENT` 的定义，咱们也没看到 `CONFIG_RELOC_ADDR_TOP` 被打开，`arch/arm/Kconfig` 第 1099 到 1111 行的 `ARCH_QEMU` 同样不替咱们选中它们，所以本篇走的路是默认的路线，整份的程序要搬走，汇编的路要进 `relocate_code`（把整份程序拷到新地址、再改写写死地址的那段汇编），偏移量按现在的起始地址算。

## 内存顶往下划，六样东西各得其所

目标地址从哪里算起，咱们从内存顶说起。`setup_ram_config`（`common/board_f.c` 第 359 行起）算出了内存顶，它把 `gd->ram_top` 定在了内存最高处，`CONFIG_RELOC_ADDR_TOP` 关闭时走的是第 376 到 377 行的 else 路，第 378 行的 `board_get_usable_ram_top` 两路都要走，原文对到了下面。

```c
		gd->ram_top = gd->ram_base + get_effective_memsize();
	}
	gd->ram_top = board_get_usable_ram_top(gd->mon_len);
```

`board_get_usable_ram_top` 再把顶过了一遍，`gd->mon_len` 是整份程序的长度，它的值出自 `setup_mon_len`（第 280 到 301 行），ARM 上取的是 `__bss_end - _start`，这一行咱们对到第 285 行。`CONFIG_RELOC_ADDR_TOP` 开着的话（第 363 到 375 行）会按多个内存块取最高的顶，咱们手上的配置不走它。`setup_dest_addr` 的本体在第 400 到 413 行，动作咱们一个个念。头一步的落点在第 404 行，顶上的值放进了 `gd->relocaddr`。跟着的第 407 行调了 `arch_setup_dest_addr()`。最后一步咱们看到第 411 行，当时的值另存进了 `gd->initial_relocaddr`。后面的每一项留位置的时候，减的都是顶上的值。`arch_setup_dest_addr()` 的默认实现是 `__weak` 空函数（第 346 到 349 行），有的板子会改写它，返回了非零会被 `INITCALL` 宏接住，走不通的小节咱们再回头说。

主循环按从顶往下减的次序跑，排单子的地方在 `initcall_run_f()`，它在 `common/board_f.c` 第 1030 到 1057 行把要跑的项排好，咱们挑跟重定位有关的列在下面，排在它们中间的还有 `fix_fdt`、`reserve_video` 一类按条件进场的项，本配置里哪些真被编了进去，笔者没有核到，证据与没核到的事一节里记了一笔。

- `setup_ram_config` 定出内存顶。
- `setup_dest_addr` 把目标地址放在顶上。
- `reserve_uboot` 给程序本身留位置。
- `reserve_malloc` 给堆留位置。
- `reserve_board` 给板信息留位置。
- `reserve_global_data` 给新的 `gd` 留位置。
- `reserve_fdt` 给设备树留位置。
- `reserve_stacks` 给栈留位置。

`reserve_uboot` 的开头一上来就在减程序长度，位置咱们对到 `common/board_f.c` 的第 518 到 528 行，生效条件是 `GD_FLG_SKIP_RELOC` 没置位而且 `CONFIG_SKIP_RELOCATE_CODE` 关着。咱们把原文贴出来。

```c
	if (!(gd->flags & GD_FLG_SKIP_RELOC) && !CONFIG_IS_ENABLED(SKIP_RELOCATE_CODE)) {
		/*
		 * reserve memory for U-Boot code, data & bss
		 * round down to next 4 kB limit
		 */
		gd->relocaddr -= gd->mon_len;
		gd->relocaddr &= ~(4096 - 1);
	#if defined(CONFIG_E500) || defined(CONFIG_MIPS)
		/* round down to next 64 kB limit so that IVPR stays aligned */
		gd->relocaddr &= ~(65536 - 1);
	#endif
```

减长度的两行到底干了什么，咱们念明白。`gd->relocaddr -= gd->mon_len` 把整份程序的长度从顶上扣掉，`&= ~(4096 - 1)` 再把结果对齐到 4 KB 的边界，`#if` 包住的两行是 E500（飞思卡尔的 PowerPC 处理器核）与 MIPS 的对齐要求，ARM 的板子用不上。减完以后第 534 行的赋值把新值同时写进了 `gd->start_addr_sp`，所以程序的底下紧接着就是栈区的顶，这一行就是下面的样子。

```c
	gd->start_addr_sp = gd->relocaddr;
```

往下的每一项都调 `reserve_stack_aligned`，它的样子在 `common/board_f.c` 第 545 到 548 行，咱们写在下面。

```c
static unsigned long reserve_stack_aligned(size_t size)
{
	return ALIGN_DOWN(gd->start_addr_sp - size, 16);
```

留位往下数的时候，咱们一笔一笔来。堆的一笔在第 575 行，把大小定成了 `TOTAL_MALLOC_LEN` 的值。板信息的一笔在第 589 行，它的大小是 `sizeof(struct bd_info)`。新的 `gd` 占第 601 到 602 行，除了大小还把地址记进了 `gd->new_gd`。设备树的留位在第 618 到 623 行，`fdt_totalsize` 对齐到 32 的边界以后，地址记进了 `gd->boardf->new_fdt`。栈垫在了最底下，因为它往低地址长。`GD_FLG_SKIP_RELOC` 置位或者 `CONFIG_SKIP_RELOCATE_CODE` 打开的时候，减长度的两行跳过了，`gd->start_addr_sp = gd->relocaddr` 照做（第 515 到 516 行是置位的出处）。`CONFIG_OF_EMBED` 开着的话 `reserve_fdt` 什么都不留（第 610 行），因为设备树的地址跟着 `.data` 一起搬。

## 偏移量记进全局数据，新的一份复制出来

偏移量的算式咱们放在这里看。`setup_reloc` 排在搬设备树的 `reloc_fdt` 与另外两个搬数据的项（`common/board_f.c` 第 1065 到 1068 行）之后，排在 `clear_bss`（第 1074 行）的前面，`clear_bss` 在 ARM 上是第 907 到 910 行的 `__weak` 空函数，真正的清零在汇编里。算式的本体在第 763 行，`gd->reloc_off = gd->relocaddr - (unsigned long)__image_copy_start`，咱们念成白话，拿目标地址减去程序现在的起始地址 `__image_copy_start`，得到的数就是重定位偏移（`gd->reloc_off`），搬完以后每条写死的地址都加上它。第 760 行的 `if` 是运行时的判断，标志置位的时候算式不执行，复制的步骤照做，算式外面包着的第 761 行 `CONFIG_TEXT_BASE` 与第 762 行 `ARM` 两层条件编译，决定着算式的形式。

新 `gd` 的复制动作在第 775 到 778 行收尾，下面的三行咱们一行一行读。

```c
#endif
	}

	memcpy(gd->new_gd, (char *)gd, sizeof(gd_t));
```

复制的一步只有一行，咱们念一遍。当前的 `gd` 整个被搬进了留好的 `gd->new_gd` 里，汇编那边的代码马上就要换用它。

异常栈的位置咱们补在这里说，`arch/arm/lib/stack.c` 第 18 到 34 行的 `arch_reserve_stacks` 在 ARM32 而且不在 SPL（U-Boot 分两级时被启动 ROM 带起的小份，它再去带完整的 U-Boot）里的时候，把 `irq_sp` 记成当前的 `gd->start_addr_sp`（第 25 行），再让 `start_addr_sp` 往低的地方挪 16 字节（第 29 行），注释给的理由是给 abort 栈留 3 个字外加对齐用的 1 个字。咱们手上的配置没有 SPL，这个分支咱们顺带认一下就行。

## 换栈换指针，跳进重定位的循环

`board_init_f`（管前半段初始化的 C 函数）一返回，汇编的一半就开了场，落点在 `arch/arm/lib/crt0.S` 的第 135 到 140 行。`CONFIG_XPL_BUILD`、`CONFIG_POSITION_INDEPENDENT` 与 `CONFIG_SKIP_RELOCATE_CODE` 关着的开关一个不缺，咱们核对过，引文才是下面贴出来的样子。

```asm
	ldr	r0, [r9, #GD_START_ADDR_SP]	/* sp = gd->start_addr_sp */
	bic	r0, r0, #7	/* 8-byte alignment for ABI compliance */
	mov	sp, r0
	ldr	r9, [r9, #GD_NEW_GD]		/* r9 <- gd->new_gd */

	adr	lr, here
```

接连落下的几条指令，咱们一条一条念。头一条 `ldr r0, [r9, #GD_START_ADDR_SP]` 从旧 `gd` 里取出栈顶的值，写进了 `sp`，`bic` 清掉了低 3 位，好凑够 8 字节的对齐，`ldr r9, [r9, #GD_NEW_GD]` 把 `r9` 换成新的 `gd`。往后栈和全局数据就都站在新地址上了。`GD_START_ADDR_SP` 一类记号是汇编读 `gd` 成员用的偏移常数，它们的生成文件笔者没有找到，证据一节里记了这笔。

返回地址的算式落进了 `lr`，咱们看它怎么加工，第 140 行的 `adr lr, here` 在前一块里已经把 `here` 标号当时的地址取了进去，第 154 到 165 行再把它加工成搬完以后的地址。

```asm
	ldr	r0, [r9, #GD_RELOC_OFF]		/* r0 = gd->reloc_off */
	add	lr, lr, r0
#if defined(CONFIG_CPU_V7M_V8M)
	orr	lr, #1				/* As required by Thumb-only */
#endif
	ldr	r0, [r9, #GD_RELOCADDR]		/* r0 = gd->relocaddr */
#if defined(CONFIG_SKIP_RELOCATE_CODE)
	bl	relocate_code
#else
	b	relocate_code
#endif
here:
```

`pc` 落在了 `here`，后面的加工跟着开始，`ldr r0, [r9, #GD_RELOC_OFF]` 取出偏移的值，`add lr, lr, r0` 把它加到返回地址上，搬完以后 `ret lr` 就落在一份新的程序里的 `here`。`CONFIG_CPU_V7M_V8M` 包着的两行给只支持 Thumb 的处理器把地址最低位或上 1，咱们手上的配置不编它。末尾用 `b` 而不用 `bl`，因为 `CONFIG_SKIP_RELOCATE_CODE` 关闭的时候重定位代码不打算回来，返回靠的就是 `lr` 里算好的地址，要是它开着咱们就得用 `bl`，因为旧的代码还要继续跑。

重定位的主体到了 `arch/arm/lib/relocate.S`，提交还是开头说的 `40bafcab3bea`，`ENTRY` 与标号 `relocate_base` 占的是第 79 到 80 的头两行。第 81 行与第 90 到 102 行抄在了下面，83 到 89 的行装着 `CONFIG_SKIP_RELOCATE_CODE` 分支，咱们手上的配置用不上它，省去的部分没有贴出来。

```asm
	adr	r3, relocate_base

#else
	ldr	r1, _image_copy_start_ofs
	add	r1, r3			/* r1 <- Run &__image_copy_start */
	subs	r4, r0, r1		/* r4 <- Run to copy offset      */
	beq	relocate_done		/* skip relocation               */
	ldr	r2, _image_copy_end_ofs
	add	r2, r3			/* r2 <- Run &__image_copy_end   */
copy_loop:
	ldmia	r1!, {r10-r11}		/* copy from source address [r1] */
	stmia	r0!, {r10-r11}		/* copy to   target address [r0] */
	cmp	r1, r2			/* until source end address [r2] */
	blo	copy_loop
#endif
```

第 81 行的 `adr r3, relocate_base` 把自己此刻的运行地址取到了 `r3`。循环末尾要跳的四个 `.word` 符号定义落在第 140 到 147 行，咱们贴引文的时候把这几行省掉了，它们存着符号相对 `relocate_code` 的偏移，加回 `r3` 就得到 `__image_copy_start` 的运行地址。`subs r4, r0, r1` 算出目标减源的偏移，等于零的话就直接跳到了 `relocate_done`，走不通的小节咱们还会碰到它。拷贝循环从低地址往高地址走，`ldmia` 与 `stmia` 每趟搬两个字的数据，到 `__image_copy_end` 就停下了。文件头的注释（第 72 到 77 行）解释了为什么用 `.word 符号 - relocate_code` 而不直接写符号，防止重定位代码自己身上也带出要改写的条目。

改写地址的循环在第 104 到 136 行，第 104 到 106 行的注释写着 `fix .rel.dyn relocations`，`.rel.dyn` 是链接器排好的一张要改写地址的表，咱们接着读第 107 到 136 行。

```asm
	ldr	r1, _rel_dyn_start_ofs
	add	r2, r1, r3		/* r2 <- Run &__rel_dyn_start */
	ldr	r1, _rel_dyn_end_ofs
	add	r3, r1, r3		/* r3 <- Run &__rel_dyn_end */
fixloop:
	ldmia	r2!, {r0-r1}		/* (r0,r1) <- (SRC location,fixup) */
	and	r1, r1, #0xff
	cmp	r1, #R_ARM_RELATIVE
	bne	fixnext

	/* relative fix: increase location by offset */
	add	r0, r0, r4
	ldr	r1, [r0]

#ifdef CONFIG_SKIP_RELOCATE_CODE
	/* Test whether this is data, if not, do not relocate. */
	cmp	r1, r5
	blt	fixnext
	cmp	r1, r6
	bgt	fixnext
#endif

	add	r1, r1, r4
	str	r1, [r0]
fixnext:
	cmp	r2, r3
	blo	fixloop

relocate_done:
	ret	lr
```

改写循环的每一趟咱们一行一行念，`__rel_dyn_start` 到 `__rel_dyn_end` 之间每条占的字节数是 8，前 4 字节记录要改的位置，后 4 字节的低 8 位是类型。类型等于 `R_ARM_RELATIVE`（`include/elf.h` 在第 697 行把它定义为 23）的条目才动手，`add r0, r0, r4` 把位置本身加上了偏移，`ldr r1, [r0]` 读出那里的旧值，再加上同一个偏移写了回去。别的类型的条目跳过不改，`CONFIG_SKIP_RELOCATE_CODE` 开了还多一层判断，只改落在 `.data` 范围里的条目，咱们手上的配置关着它。

64 位的对照咱们放一小段，`arch/arm/lib/relocate_64.S` 第 43 到 44 行的两条指令算偏移，`ldr x1, _TEXT_BASE` 取来链接地址，`subs x9, x0, x1` 把差减了出来，注释写明这是链接地址到拷贝地址的差，`copy_loop`、`fixloop`、`fixnext` 与 `relocate_done` 这些标号的名字跟 32 位一样。差别咱们数出三处，条目占 24 字节而且加数存在条目自己身上（第 66 行的 `ldr x4, [x2], #8`），改写把加数加上偏移直接写进了目标位置，类型换成了 `R_AARCH64_RELATIVE`。`arch/arm/lib/crt0_64.S` 第 112 行多一个 `GD_FLG_SKIP_RELOC` 的检查，清 BSS 在它的第 161 到 168 行里做，靠的是汇编自己的循环。

## 回到新地址，向量表更新，BSS 清零，然后进 board_init_r

`ret lr` 跳回 `here` 的时候 `pc` 已经站在新地址上了，回来的头一件事咱们对 `arch/arm/lib/crt0.S` 第 170 行，`bl relocate_vectors` 把向量表的更新排进了流程。向量表的分支咱们看 `relocate.S` 第 27 到 65 行的 `relocate_vectors`，它按宏分出了三条路，命中 `CPU_V7M_V8M` 的写 `VTOR`（向量表偏移寄存器），命中 `HAS_VBAR` 的写协处理器寄存器 `VBAR`，都没有的话，就按 `V` 位把 16 个字拷了出去，落在了 0 或者 0xFFFF0000 上。`V` 位决定的是向量表放低地址还是高地址，寄存器的含义同样出自 ARM 文档，咱们本篇没有核它，这里能说的是它把向量表的新地址告诉了处理器。

BSS 的清零靠 `CLEAR_BSS` 宏，摆进流程的位置在 `crt0.S` 第 178 到 179 行，展开的全文在第 68 到 86 行，[从复位到首个任务或内核入口：一条启动链怎么划段](../01-boot-map/01-splitting-the-boot-chain.md)贴过它的样子，这里咱们只说它拿改写过的 `__bss_start` 与 `__bss_end` 逐字写零。到了 `crt0.S` 第 190 到 199 行，`mov r0, r9` 把新的 `gd` 放进 `r0`，`ldr r1, [r9, #GD_RELOCADDR]` 把目标地址放进 `r1`，跳进 `board_init_r` 的路按 `SYS_THUMB_BUILD` 分两条，第 194 到 198 行里开着走的是 `ldr lr` 加 `bx lr`，不然第 198 行的 `ldr pc, =board_init_r` 直接跳，注释给的话是 `this is auto-relocated!`，意思是这个地址已经改写过了。`CONFIG_XPL_BUILD` 包着的第 182 到 188 行是 SPL 专用的，咱们手上的配置关着它，路过的时候不进去。

## 改写的依据在链接脚本里

改写循环要走的表从哪来，咱们到 `arch/arm/cpu/u-boot.lds` 里找，第 163 到 168 行把 `.rel.dyn` 段排了出来，咱们逐行看。

```ld
	.rel.dyn ALIGN(8) : {
		__rel_dyn_start = .;
		*(.rel*)
		__rel_dyn_end = .;
		. = ALIGN(8);
	}
```

脚本里的两行赋值有了答案，咱们认出来了，`__rel_dyn_start` 与 `__rel_dyn_end` 正是改写循环的两头，`*(.rel*)` 把所有的重定位输入段收了进来，排在表的中间位置。链接地址的来历咱们接着查，`Makefile` 第 1308 到 1310 行的命令把 `-Ttext $(CONFIG_TEXT_BASE)` 加了进去，`board/emulation/qemu-arm/Kconfig` 第 3 到 4 行给它的默认值定为 0，仓库根目录的 `Kconfig` 第 704 到 722 行装着 `TEXT_BASE` 的完整定义，它咱们只转述不贴原文，其余两处的原文收在了下面。

```make
ifeq ($(CONFIG_ARC)$(CONFIG_NIOS2)$(CONFIG_X86)$(CONFIG_XTENSA),)
LDFLAGS_u-boot += -Ttext $(CONFIG_TEXT_BASE)
endif
```

```kconfig
config TEXT_BASE
	default 0x00000000
```

0 这个链接地址的含义咱们借仓库根目录 `Kconfig` 第 704 到 722 行的说明讲，它写的是 U-Boot 最初被拷到并且执行的位置。`-Ttext` 设的就是链接地址，源码里能对上的只有 `Makefile` 这三行与 `u-boot.lds` 第 35 行的 `. = 0x00000000`，位置无关代码的原理在 ELF 与 ARM ABI 文档里，咱们本篇没有读它，一句带过吧。

拷贝的范围在脚本里也有答案，咱们对上了，`__image_copy_start` 到 `__image_copy_end`（第 157 行）之间装的是 `.text`、`.rodata`、`.data` 与 `__u_boot_list`，第 35 到 38 行的 `. = 0x00000000;` 加 `__image_copy_start = ADDR(.text);` 把起点定了下来。`.bss` 的安排咱们单独说，第 173 到 183 行用 `OVERLAY` 把它压在 `.rel.dyn` 的同一地址上，注释给的理由是清 BSS 排在改写以后，那时 `.rel.dyn` 已经没用了。

## 走不通的时候

头一种走不通的路出在初始化表上，`initcall_run_f()` 里的任何一项返回非零都会被 `INITCALL` 宏接住，展开的全文在 `include/initcall.h` 第 15 到 22 行，咱们贴出来。

```c
#define INITCALL(_call) \
	do { \
		if (_call()) { \
			printf("%s(): initcall %s() failed\n", __func__, \
			       #_call); \
			hang(); \
		} \
	} while (0)
```

本篇路上的例子是 `dram_init`。`board/emulation/qemu-arm/qemu-arm.c` 第 125 到 143 行的代码在 `fdtdec_setup_mem_size_base()` 返回非零时就 `return -EINVAL`，这时候的 `setup_dest_addr` 还没有跑。失败以后的活交给 `hang()`，实现在 `lib/hang.c` 的第 23 到 35 行。串口上打出 `### ERROR ### Please RESET the board ###` 的位置在第 28 行，第 33 到 34 行的 `for (;;)` 负责空转。咱们看到的是两行文字加一次停住，重定位的事不会发生，也进不了 `board_init_r`。

另一种情况其实不算故障，咱们也得记下来，`gd->relocaddr` 跟 `__image_copy_start` 的运行地址相等的时候，`relocate.S` 第 93 到 94 行的 `subs r4, r0, r1` 得出来的结果是零，`beq relocate_done` 就直接跳到了收尾，拷贝与改写的活全省了，重定位偏移的值是 0，回到 `here` 以后照常清了 BSS 再进 `board_init_r`。

真麻烦的一种是目标算错，`gd->relocaddr` 落在没映射或者不可写的内存上，或者跟源区间重叠的时候，拷贝循环（第 97 到 101 行）与改写循环（第 111 到 133 行）做的都只是比较到没到末尾，`reserve_uboot` 减完了 `mon_len` 也没有拿 `relocaddr` 跟 `gd->ram_base` 比一下。源码里咱们找不到对应的错误分支，它会停下的指令是哪一条，看的是处理器对非法地址的处理。重叠的后果也一样，循环按从低到高的次序拷，没做重叠的检查，具体的现象只能靠推，笔者不断言。

## 终点与交接

走到终点咱们清点一遍。`gd->ram_base` 与 `gd->ram_size` 接了过来，`board_f.c` 第 1003 行填的。程序长度 `gd->mon_len` 也在咱们手上，第 285 行取的。栈和 `gd` 开局停在 `SYS_INIT_SP_ADDR` 给的临时位置（`crt0.S` 第 106 到 114 行）。这时候的 BSS 还是原样，程序此刻跑的位置还不是链接地址。

改掉的东西咱们也按物件分着列。`gd->relocaddr` 的变化是从内存顶一路减出来的，减出了程序、堆、板信息、全局数据、设备树与栈的位置。`gd->reloc_off` 记下了偏移，`gd->new_gd` 是复制好的新全局数据。程序本体整份搬到了 `relocaddr`，`.rel.dyn` 里 `R_ARM_RELATIVE` 条目指的位置各加了偏移。汇编的寄存器里，`sp` 与 `r9` 换成了新值，向量表的位置更新，BSS 清成了零。

`board_init_r` 进门的地方留给下一段什么，咱们一样一样摆。新的 `gd` 放进了 `r0`，`gd->relocaddr` 放进了 `r1`，剩下的 `pc`、`sp`、`r9` 也都换好了，向量表与全局变量也都有了新的位置，落在了 DRAM 顶部区域（`crt0.S` 第 190 到 198 行）。`doc/develop/init.rst` 的第 81 到 84 行拿四句话描述这个状态，说的是 `global_data` 可用、SDRAM 可用、BSS 可用、最后进 `main_loop()`，第 88 到 89 行写明了 U-Boot 已重定位到内存顶，运行的地方就在那里。`board_init_r` 内部的事归编四，咱们本篇到门口收步。

## 证据与没核到的事

证据的话咱们照实交代，本篇只看了源码，U-Boot 咱们没有构建过，QEMU 与真正的开发板上都没有跑的痕迹，`.rel.dyn` 里条目的实际数量与内容要看构建产物，笔者给不出来。

- 链接器为什么生成 `R_ARM_RELATIVE` 条目，位置无关代码的原理，出处是 ELF 与 ARM ABI 文档，本篇没有读。
- `get_effective_memsize` 的定义笔者没有读，只看到 `board_f.c` 第 376 行的调用。
- `GD_RELOCADDR`、`GD_START_ADDR_SP`、`GD_NEW_GD`、`GD_RELOC_OFF` 这几个偏移常数的生成文件没有找到，拿 `grep` 查过 `arch/arm/lib/asm-offsets.c` 与 `include/asm-generic/global_data.h`，没有命中。
- `CFG_PRAM`、`CONFIG_BLOBLIST`、`CONFIG_OF_EMBED` 一类的开关在 defconfig 里没出现，默认值没核，留位置的清单里哪些真进了场，咱们只核了函数体。
- QEMU 的 `virt` 机器把 U-Boot 放进内存的哪个位置，笔者没有查 QEMU 的文档，正文里没有写那个位置的数值。

编三到这里走完了，咱们从复位一路读到 `board_init_r` 门口。下一编接手的问题是硬件，说的就是外设怎么从不可访问变成可访问的事，电源、时钟、复位与引脚各有各的次序，到了编四咱们再顺着它走。
