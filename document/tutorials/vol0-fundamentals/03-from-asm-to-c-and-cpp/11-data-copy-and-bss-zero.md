---
title: "11 · 启动代码怎样复制 .data 和清零 .bss，何时能用全局变量"
description: "从 bootflint 启动代码里搬运 `.data` 和清零 `.bss` 的两个循环读起，对照 U-Boot 的 `CLEAR_BSS` 宏与 RT-Thread 的同款循环，看清全局变量的读写从哪一步起才安全。"
chapter: 3
order: 11
platform: u-boot
difficulty: intermediate
language: asm
tags:
  - startup-code
  - data-section
  - bss
  - arm
---

# 启动代码怎样复制 .data 和清零 .bss，何时能用全局变量

本篇假设咱们会 C 的基本语法，咱们在命令行上跑过编译和链接。bootflint（咱们自己在写的启动程序）、U-Boot、RT-Thread（一个开源的实时操作系统）这三样工作副本，咱们都备在手边了。行号各自对着各自的提交，bootflint 对的是 `0e4010541b8c`，RT-Thread 对的是 `b3e0697cd21d`，U-Boot 对的是 `40bafcab3bea`。有一处咱们要说在头里，bootflint 的 `src/startup.S` 和 `src/linker.ld` 在 git 里是未跟踪的文件，提交号能定位到的只有仓库，定位不到文件的版本。

上一篇的[从链接脚本找入口、装载地址和运行地址](10-linker-script-entry-and-addresses.md)里，咱们把 `.data` 和 `.bss` 的四个符号加装载地址 `_sidata` 核齐了，本篇读的就是拿它们干活的启动代码（复位以后、`main` 以前跑的那一小段）。bootflint 这一侧从 [src/startup.S](../../../../src/startup.S) 第 20 行搬 `.data` 的开头走起，到第 37 行的 `bl main` 为止，路上拿 U-Boot 和 RT-Thread 的同款循环来对照。装载地址和运行地址沿用上一篇的叫法，初值在镜像里的位置叫装载地址，CPU 运行时它所在的地址叫运行地址。

本篇要答的问题其实就一个，全局变量的读写从哪一刻起才安全。bootflint 这边的源码只读了，带非空 `.data` 的运行证据来自讲复位向量的[Cortex-M 的复位向量、入口地址和初始栈指针](../02-reset-and-early-memory/06-reset-vector-and-initial-sp.md)那一篇造出来的探针，它把启动前后的内存值打印出来，输出是那次在 QEMU 里的板子 `mps2-an385` 上跑出来的，这一趟咱们没有重跑。

## 起点：栈指针已就位，RAM 里还是旧内容

进入 `Reset_Handler` 的时候，手头有什么咱们清点一遍。栈指针已经装好了，讲复位向量那一篇的探针读到过 `sp = 0x20010000`，跟 `_estack`（链接脚本定的栈顶符号）的值正好相等。程序计数器落在 `src/startup.S` 第 19 行的 `Reset_Handler` 标号上，向量表（硬件从这里取栈指针初值和头一条指令地址的表）的第 1 字写的是 `0x00000009`，取指的过程讲复位向量的那一篇在 QEMU 里核过，这个落点咱们直接拿来用。

RAM 那边的状态咱们也得摆清楚，`.data` 和 `.bss` 占的位置上还是旧内容，里面是什么咱们不能假定。Flash 那边倒是现成的，`.data` 的初值已经躺在 `_sidata` 指的位置上等着被搬。所以启动代码要干的事就是把 RAM 跟 Flash 对上，搬的搬一遍，清零的清零一遍，两样都干完了才放 `main` 进来。

## 链接脚本留给启动代码五个符号

链接脚本是告诉链接器哪段代码放哪个地址的文件，五个符号就藏在它的里面。这类由链接脚本定义、启动代码用 `ldr rX, =` 取值的名字，咱们叫它链接脚本定义的符号，链接器把它的值定成某个地址。位置还是上一篇读过的 [src/linker.ld](../../../../src/linker.ld)，写 `.data` 的是第 28 到 36 行，咱们整块贴出来。

> bootflint 这边的出处咱们归拢一下，仓库 HEAD 对的是 `0e4010541b8c`，让脚本生效的是 `CMakeLists.txt` 第 27 行的 `-T` 选项，这些上一篇都核过了。

```ld
  .data : AT (_etext)
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM
  _sidata = LOADADDR(.data);
```

这几行咱们分开念。`.data` 的运行地址归了 `RAM` 区，起点存成了 `_sdata`，终点存成了 `_edata`。装载地址由 `AT (_etext)` 定在代码结束的位置，`_etext` 就是上一篇核出的那个符号，当时它的值是 `0xc8`。第 36 行的 `LOADADDR(.data)` 把装载地址取出来，存成了 `_sidata`。往后第 38 到 46 行的 `.bss (NOLOAD)` 用同样的夹法定出 `_sbss` 和 `_ebss`，`NOLOAD` 让镜像文件里不带这一段的字节。

为什么 `.data` 占镜像的字节而 `.bss` 不占，咱们把道理说清楚。带初值的全局变量，初值得存在不会掉电的存储里，镜像文件正好是这样的存储，所以 `.data` 在镜像里有字节，启动的时候再复制到 RAM。不带初值的变量反正要读出 0，存什么都多余，镜像里就不给它留字节了，运行的时候直接写 0。启动代码后面要用的就是五个符号，初值在 Flash 的哪里（`_sidata`），要搬进 RAM 的哪一段（`_sdata` 到 `_edata`），`.bss` 的范围又是从哪到哪（`_sbss` 到 `_ebss`）。链接脚本改了地址，咱们一行启动代码都不用改。

## 两个循环一步一步走，走完 `bl main` 进 C

搬 `.data` 和清零 `.bss` 的两段代码在 `Reset_Handler` 里挨着，咱们从第 20 到 28 行的搬运循环读起。

```asm
    /* 拷贝 .data 初值:从 Flash 里的映像(_sidata)搬到 RAM(_sdata.._edata) */
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
1:  cmp r1, r2
    bcs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
```

第 20 行的注释把要干的事写明了，把 `.data` 的初值从 Flash 搬到 RAM。装值的三行咱们细看，第 21 到 23 行用 `ldr rX, =符号` 把三个符号的值装进寄存器，`r0` 装进了源地址，`r1` 装进了目的地址，`r2` 装进了终点。有一个容易拐弯的地方，`ldr r0, =_sidata` 装进去的是符号的数值，要读那个地址上的内容的话，还得再写一条不带等号的 `ldr`。接着的第 24 到 25 行拿 `r1` 跟 `r2` 比，`r1` 追到了 `r2` 就跳去标号 `2`，`2f` 的 `f` 是让汇编器往前找标号。第 26 到 27 行方括号后面的 `#4` 表示地址用完自动加 4，所以每跑一趟就从 Flash 搬 4 个字节到 RAM，两个指针也就各自往前走了 4。第 28 行的 `b 1b` 跳回标号 `1`，`1b` 的 `b` 是往后找标号，`1:` 到 `4:` 都是源码里的局部标号。

循环的空转条件咱们单独说一句。`.data` 为空的时候 `_sdata` 和 `_edata` 相等，头一次比较就跳出去了，一趟都省了。对齐的检查循环里没有，范围是不是 4 的倍数，靠链接脚本第 30 行和第 33 行的 `ALIGN(4)` 保证。

清零 `.bss` 的循环紧跟在后面，第 29 到 37 行咱们接着贴。

```asm
2:  /* 清零 .bss(_sbss.._ebss),C 标准要求未初始化全局变量读出为 0 */
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
3:  cmp r1, r2
    bcs 4f
    str r3, [r1], #4
    b 3b
4:  bl main
```

骨架跟搬运循环是同款的，`r1` 和 `r2` 装进 `.bss` 的起止，`movs r3, #0` 把 0 装进了 `r3`。循环里干的事就一件，把 0 写到 `[r1]` 指的地址上，指针加 4 字节的步长，一直到 `r1` 追上了 `r2` 才出去。清零这边没有什么可读的，`NOLOAD` 段在镜像里没有自己的字节，Flash 那边也就没有东西可搬了。第 29 行的注释说清零是 C 标准的要求，未初始化的全局变量要能读出 0，注释的说法咱们照录在这里，标准条文本身笔者没有去核。第 37 行的 `bl main` 把返回地址存进了 `lr`，然后跳进了 C 代码。

## 本仓库两段为空，探针量到循环真干了活

两个循环在本仓库眼下都是空转的。讲链接脚本的那一篇把仓库拷到 `/tmp/vol0-10/` 下构建过一回，`size` 报出来的数咱们借来一用。

```text
   text	   data	    bss	    dec	    hex	filename
    200	      0	      0	    200	     c8	/tmp/vol0-10/build/bootflint.elf
```

`data` 和 `bss` 两列的值都是 0，`readelf -S` 里 `.data` 和 `.bss` 的地址也都是 `0x20000000`，所以四个符号 `_sdata`、`_edata`、`_sbss`、`_ebss` 全落在一个地址上，两个循环头一次 `cmp r1, r2` 比出来就是相等的，`bcs` 就直接跳走了，一趟都省了。两个 0 咱们得说清楚，它们描述当前源码的状态，不是循环给出的保证，往 `src/` 里加一个带初值的全局变量，`data` 那一列立刻就不是 0 了。

要看两个循环真干活的话，就得靠探针了。探针把自己的启动代码抄了一遍，又在 `Reset_Handler` 的开头加了两条指令，加了什么咱们贴出来看，位置在探针 `startup.S` 的第 19 到 20 行。

```asm
    ldr r4, =g_probe
    ldr r4, [r4] /* 搬运之前 RAM 里的值,寄存器 r4 留到后面再存 */
```

`g_probe` 的地址装进 `r4`，再把那个地址上的内容读进 `r4`，这一下读的是搬运以前的 RAM 原值，`r4` 替咱们存着。探针副本的第 19 到 20 行是插进去的两条指令，仓库第 20 行的注释在探针里没有，所以第 21 到 28 行跟仓库根 `src/startup.S` 的第 21 到 28 行逐字相同，就是上一节贴过的搬运循环。到了第 36 到 37 行，`r4` 才存进了 `g_before_ram`，而且是在 `.bss` 清零以后才存的，存得这么靠后是有缘故的，`g_before_ram` 自己就住在 `.bss` 的范围里，清零以前存进去的话，马上就会被循环写成 0 了。

三个变量在 `probe.c` 的第 22 到 24 行，注释把归属标了出来，咱们贴出来对一对。

```c
volatile uint32_t g_probe = 0x11223344u; /* 带初值的全局变量,住 .data */
volatile uint32_t g_before_ram;          /* 搬运之前 RAM 里那个位置的值,住 .bss */
volatile uint32_t g_initial_sp;          /* 进 main 之前的栈指针,住 .bss */
```

`g_probe` 带着 `0x11223344` 的初值，编译器把它放进了 `.data`，另外两个不带初值的，住进了 `.bss`，注释跟结果是对得上的。为什么带初值的进 `.data`，不带初值的进 `.bss`，这是编译器的分段规则，归在通用知识的范围里，本篇拿 `nm` 的输出核了结果，规则本身笔者没有核。三个变量都标了 `volatile`，编译器就不会把后面的读优化掉。

输出咱们挑相关的几行贴出来，那次运行跑在 QEMU 里的 `mps2-an385` 上。

```text
  _sidata (.data LMA) = 0x000003C8
  _sdata .. _edata (VMA) = 0x00000004
  g_probe value after copy = 0x11223344
  g_probe address = 0x20000000
  RAM at g_probe BEFORE copy = 0x00000000
  flash at _sidata (LMA copy) = 0x11223344
```

输出里的两个缩写咱们对上开头的叫法，LMA 说的就是装载地址，VMA 说的就是运行地址。搬运以前的 `0x20000000` 上是 `0x00000000`，循环跑完了再读 `g_probe`，读出来的就是初值 `0x11223344`，Flash 那边从 `_sidata` 读出来的一直是 `0x11223344`。两个循环各跑几趟咱们也算得出来，搬运循环跑了 1 趟，`_edata - _sdata` 的差正好是 4，清零循环跑了 3 趟，`_ebss - _sbss` 的差是 12。有一行是容易读歪的，`_sdata .. _edata (VMA) = 0x00000004` 是 `probe.c` 第 49 行把两个地址拼进一个数打出来的，咱们别把它当成范围读，范围以符号表的输出为准。

`nm -n` 的输出咱们截了相关的六行。

```text
000003c8 A _sidata
20000000 D _sdata
20000000 D g_probe
20000004 D _edata
20000004 B _sbss
20000010 B _ebss
```

地址跟输出对上了，`.data` 的范围是 `0x20000000` 到 `0x20000004`，`.bss` 的范围是 `0x20000004` 到 `0x20000010`，`g_probe` 就住在 `.data` 的头上。复位以后 RAM 里存的是不是 0，咱们还得交代一句，QEMU 里量出来的值是 0，真正的开发板上手册不保证，所以启动代码不能依赖这个值，循环该搬的还是得搬。

> 探针的运行是讲复位向量那一篇那次留下的，输出文件的时间戳停在了 2026-11-26，这一趟咱们没有重跑，引用的数值都跟那次一致。

## U-Boot 把清零写成宏，整个镜像一起搬

U-Boot 这边的 `.bss` 也要清零，它把循环包进了叫 `CLEAR_BSS` 的宏里，咱们读 `arch/arm/lib/crt0.S` 第 68 到 86 行。

> U-Boot 的出处咱们一并交代，用的是提交 `40bafcab3bea`，清零走的配置是 `CONFIG_USE_ARCH_MEMSET`，依据在 `arch/arm/Kconfig` 的第 582 到 584 行，写的是 `bool "Use an assembly optimized implementation of memset"` 加 `default y if !ARM64`，照它的默认，32 位 ARM 是开着的，`configs/qemu_arm_defconfig` 里没有关它的一行。

宏的开头在第 69 行，`__bss_start` 被装进了 `r0`。`CONFIG_USE_ARCH_MEMSET` 开着的时候，第 71 到 76 行把长度算了出来，清零的动作直接交给 C 函数 `memset`，这几行咱们读了没贴。贴的是没开 memset 时的汇编循环，第 77 到 86 行咱们贴出来看。

```asm
#else
	ldr	r1, =__bss_end		/* this is auto-relocated! */
	mov	r2, #0x00000000		/* prepare zero to clear BSS */

clbss_l:cmp	r0, r1			/* while not at end of BSS */
	strlo	r2, [r0]		/* clear 32-bit BSS word */
	addlo	r0, r0, #4		/* move to next */
	blo	clbss_l
#endif
.endm
```

循环的骨架跟 bootflint 同款，`r0` 从 `__bss_start` 的地址起步，每趟干的都是写 0、加 4、跳回去，追到了 `__bss_end` 才出去。跟 bootflint 不一样的地方在条件执行，`strlo`、`addlo`、`blo` 都带了 `lo` 的后缀，上一条 `cmp` 比出来的结果是低于才执行，不低于的话就整条落空，跳转就不用再写了。宏的好处咱们看调用处，`crt0.S` 里它被调了两回，第 121 行的那一回给 SPL（U-Boot 分两级的板子上，被启动 ROM 带起来的那一小份，它再去带完整的 U-Boot 本体）用，第 179 行的那一回给主程序用。注释里的 `this is auto-relocated!` 交代符号的值在搬运以后会被改成新地址，改的办法归讲外部内存就绪以后怎么搬的那一篇。

bootflint 搬的只有 `.data` 一个段，U-Boot 走的路子大得多。链接脚本 `arch/arm/cpu/u-boot.lds` 把 `.text`、`.rodata`、`.data` 这些输出段全排在第 38 行的 `__image_copy_start` 和第 157 行的 `__image_copy_end` 之间，搬运的时候整个范围一起走，`.data` 没有单独的循环，它的搬运搭在整份镜像里。至于为什么要搬整个自己的问题，咱们本篇不展开，只看搬的动作和顺序。搬运的循环在 `arch/arm/lib/relocate.S` 第 91 到 101 行，咱们贴出来。

```asm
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
```

这段循环咱们对着念。`relocate_code` 从 `crt0.S` 的第 163 行跳进来，目标地址由 `board_init_f`（U-Boot 早期跑的函数）算好了放在 `gd->relocaddr` 里，第 159 行取进了 `r0`，这里的 `gd` 咱们交代一下，GD（global data）是 U-Boot 放全局数据的一块结构体。循环一趟搬的是 8 个字节，靠的是 `ldmia` 和 `stmia` 各带的两个寄存器。第 93 到 94 行算出的偏移要是 0，说明程序已经在目标地址上了，`beq` 就直接跳去了 `relocate_done`，一个字节都省了。

搬完了镜像还没完，代码里写死的绝对地址要按偏移逐个修，干这件事的重定位表叫 `.rel.dyn`，修表的细节在 `relocate.S` 第 104 到 133 行，归讲外部内存就绪以后怎么搬的那一篇，咱们本篇不展开。咱们再看 `.bss` 摆在哪，位置在 `u-boot.lds` 的第 178 到 183 行。

```ld
	.bss ADDR(.rel.dyn) (OVERLAY): {
		__bss_start = .;
		*(.bss*)
		. = ALIGN(4);
		__bss_end = .;
	}
```

`.bss` 被摆到了 `.rel.dyn` 占的那块地址上，两个段就这么叠在了一块儿，它的名字刚才交代过了。脚本第 173 到 177 行的注释把理由给咱们讲明了，两段的生存期不重叠，U-Boot 要在重定位应用完了、`.rel.dyn` 用不着了以后才清零 `.bss`，反过来的话，清零会把还要用的表盖掉。所以顺序定成了搬镜像、修地址，然后才是第 179 行的 `CLEAR_BSS`，跟 bootflint 的顺序比，中间多出了修表这一步。

## `board_init_f` 阶段用不了全局变量，文档把约定写明了

U-Boot 麻烦的地方咱们得单独拿一节讲，它在 `.data` 没搬、`.bss` 没清零的时候就要跑一个 C 函数，就是前面交代的 `board_init_f`。文档 `doc/develop/init.rst` 的第 40 到 41 行给它立了标题，第 43 到 48 行列的是它的运行条件，咱们把这几行贴出来。

```rst
- purpose: set up the machine ready for running board_init_r():
  i.e. SDRAM and serial UART
- global_data is available
- stack is in SRAM
- BSS is not available, so you cannot use global/static variables,
  only stack variables and global_data
```

BSS 不可用这一项咱们念明白了，全局和静态变量都用不了，能用的只有栈变量和 `global_data`，`global_data` 就是上面交代的 GD。`crt0.S` 第 21 到 27 行的设计注释说了同一件事，还多交代了一句，GD 的清零要赶在进 `board_init_f` 以前。它的第 47 到 51 行接着写第 5 步，走到 `board_init_r` 的时候 BSS 已经清成了 0，`.data` 已经回到了各自的初值，跟代码的顺序对上了。

代码的顺序咱们对着看，第 125 行的 `bl board_init_f` 排在搬运（第 163 行）和 `CLEAR_BSS`（第 179 行）以前，所以那个函数跑的时候 `.data` 没搬、`.bss` 没清零，它要传给后面的数据只能放 GD 里。

GD 的地盘是 `board_init_f_alloc_reserve` 从栈顶往下扣出来的，清零的活靠 `board_init_f_init_reserve` 调 `memset`，两段代码的行号分别是第 81 到 93 行和第 137 到 148 行，它们住的文件是 `common/init/board_init.c`，咱们在[汇编怎样进第一个 C 函数：栈何时可用，调用要满足什么条件](09-entering-the-first-c-function.md)的那一篇里贴过它们，本篇就不重贴了。

对照 bootflint 咱们就看清了，bootflint 没有这样的步骤，两个循环跑完了直接进 `main`，`main` 里的全局变量随便用。U-Boot 为了在内存还没就绪的时候就能干活，把什么能用、什么不能用写成了文档里的约定，写代码的人得自己守住。

## RT-Thread 的同款循环按字节搬，搬完进 `entry`

三份对照里的最后一份是 RT-Thread。Blue Pill（一块用 STM32F103 芯片的小开发板）的启动汇编在这个工作副本里没有，讲链接脚本的那一篇已经记过一回，所以对照换成了 RT-Thread 这边 `bsp/nxp/lpc/lpc1114/` 下面的 `driver/startup_gcc.s`，它是 GCC 工具链、Cortex-M0 的，两个循环和五个符号跟 bootflint 用的是同一套。配置咱们归到块引用里交代。

> 同目录的 `rtconfig.h` 咱们核过，第 324 行的定义是 `#define SOC_LPC1114`，第 103 行的定义是 `#define RT_USING_USER_MAIN`，第 98 行还有 `ARCH_ARM_CORTEX_M0` 的标记。

`Reset_Handler` 下面的安排跟 bootflint 是一个路数，第 90 到 124 行是它的全部。`data_init` 段拿 `_sidata`、`_sdata`、`_edata` 三个符号比了一下，段是空的就整个跳去 `bss_init`，`bss_init` 段装的是 0，拿 `_sbss` 和 `_ebss` 的值比，空了就跳去 `start_main`。标号的起名两边也不同，bootflint 用的是数字标号 `1:` 到 `4:`，这边的标号有名字，`data_loop`、`bss_loop` 一类的叫法读着直白。循环体咱们分两段贴，头一段是第 97 到 103 行的 `data_loop`。

```asm
data_loop:
        ldrb    r0, [r1]
        add     r1, r1, #1
        strb    r0, [r2]
        add     r2, r2, #1
        cmp     r2, r3
        bne     data_loop
```

搬运这边的粒度是字节，读一个字节用的是 `ldrb`，写一个字节用的是 `strb`，地址的加法自己用 `add` 做，方括号后面就省了 `#4`。bootflint 靠方括号后面的 `#4`，两条指令就搬了 4 个字节，这边同样的 4 个字节得跑 4 趟。粒度的差别为什么在这边，源码里找不到对应的解释，咱们只把两种写法摆出来。

第 112 到 116 行的 `bss_loop` 咱们接着贴。

```asm
bss_loop:
        str     r0, [r2]
        add     r2, r2, #4
        cmp     r2, r3
        bne     bss_loop
```

清零这边回到了 4 字节，`str` 写 32 位的 0，第 108 行的注释交代 `_sbss` 和 `_ebss` 由 `link.lds` 保证 4 字节对齐，所以按 4 写不会越过结尾。空段的跳法两边不同，这边走的是 `beq` 和 `bne` 两个方向，bootflint 走的是 `bcs` 一个方向，源码里看不出是指令集的限制还是写法的选择，咱们只说两边都能把空段跳过去。

`start_main` 后面的岔路咱们也交代一下，第 118 到 124 行写的是 `#ifdef RT_USING_USER_MAIN`，开着的时候走 `bl entry`，没开的时候走 `bl main`。这块板子的 `rtconfig.h` 定义了它，走的是 `entry`，它是 RT-Thread 的内核入口，进去以后再由它起线程跑用户的 `main`。bootflint 的启动代码没有这一层，`bl main` 进咱们自己写的 `main`。

咱们把五个符号在 `link.lds` 里的夹法也看一眼，`.ARM.exidx` 是 RT-Thread 的 `_sidata` 取法依赖的段，第 56 行的 `_sidata = .;` 就定在它的末尾、`} > CODE` 以前。

```ld
        _sidata = .;
```

第 62 到 75 行的 `.data` 用 `AT (_sidata)` 分出装载地址，`_sdata` 和 `_edata` 照样把输入段夹在了中间，第 84 到 97 行的 `.bss` 用 `_sbss` 和 `_ebss` 夹，这两段咱们读了没贴。跟 bootflint 的差别只在 `_sidata` 的取法，bootflint 的取法是 `LOADADDR(.data)`，这边直接把 `.ARM.exidx` 结束的位置存成了 `_sidata`，`AT (_sidata)` 把它当成了装载地址。

三份启动代码读到这儿咱们合起来看，bootflint、U-Boot、RT-Thread 的这块板子都在做同一件事，按链接脚本留的符号把 `.data` 搬好、把 `.bss` 清零，差别只在搬的粒度和搬完以后进哪个 C 函数。

## 走不通的时候

头一种走不通的样子藏得比较深，失败分支在循环里是找不到的。第 20 到 36 行的 `src/startup.S` 没有检查、没有返回值、也没有错误处理，链接脚本要是把范围给错了，比如 `AT()` 指到一个没有内容的地址，循环照样跑完了，搬过去的是错数据。两个文件咱们都翻到底了，`src/startup.S` 的全文是 39 行，`src/linker.ld` 的全文是 49 行，`ASSERT` 和运行时的检查在里头是找不到的。C 代码拿到的全局变量初值就是错的，启动代码这边是发现不了的。

循环之外的走不通出在 `main` 身上，`main` 要是返回了，第 37 行的 `bl main` 就带着返回地址回来，落到第 39 行的 `b .`，处理器就在这一行打转了，往下不再执行新的指令了。这样的场面讲复位向量的那一篇也记过一回，咱们对过两边的记录，是一致的。

U-Boot 那边的错法跟着上一节的约定走，`board_init_f` 或者它调的 `init_sequence_f[]` 里的函数要是读写了一个全局或静态变量，搬运和 `CLEAR_BSS` 的顺序都排在它的后面，读 `.bss` 读到 SRAM 里的旧内容，读 `.data` 读到运行地址上的旧值，程序不在运行地址上运行的时候更是如此。咱们要是这么写了，读到的全是错值，而代码这边一声不吭，约定的出处是文档，运行时没有真的去拦的检查。

## 终点：全局变量可以放心读写

咱们看两个循环跑完之后的样子，RAM 里的两段位置换了内容。`_sdata` 到 `_edata` 变成 Flash 里从 `_sidata` 开始的那一段，探针里 `g_probe` 读出了初值 `0x11223344`，`_sbss` 到 `_ebss` 的范围变成了全 0。寄存器这边也付了代价，`r0` 停在 `_sidata` 加 `.data` 大小的位置，`r1` 和 `r2` 都停在了 `_ebss`，`r3` 里的值是 0，`r4` 以上的寄存器和栈指针是没碰的。

第 37 行的 `bl main` 把返回地址存进 `lr`，程序计数器跳到了 `main`，从这一刻起 C 代码读写全局变量都是安全的，带初值的已经由搬运循环摆好，不带初值的已经被清零循环写成了 0。两个循环跑完了才轮到 `bl main`，所以 `main` 里读到的全局变量已经是初值，咱们不用再操心搬运以前的事。

本篇读到的东西分成两路，bootflint、U-Boot、RT-Thread 的源码都只读了，探针的输出是在 QEMU 里观察到的，真正的开发板上跑过的次数是零。没核到的事有几件，咱们照实列在下面。

- C 标准要求未初始化的全局变量读出为 0，这是 `src/startup.S` 第 29 行注释的说法，标准条文笔者没有核，本篇只照录了注释。
- `bcs`、`blo` 和 `lo` 后缀的指令语义出自 ARM 的架构手册，`ldr rX, =符号` 背后的字面量池出自 GNU as 的手册，两类手册的内容笔者都没有核，正文只写了追到就跳出、把符号的值装进寄存器。
- RT-Thread 的 `startup_gcc.s` 进没进这块板子的构建，收源文件的 `SConscript` 里找不到证据，本篇只把它当仓库里的一份同款启动汇编来引。
- U-Boot 这边只核了默认分支，`CONFIG_SKIP_RELOCATE_CODE` 开着时的那个分支没有核，只搬 `.data` 的写法在 `relocate.S` 第 83 到 89 行，SPL 配置下的 `CLEAR_BSS` 调用也没有核。
- 探针的输出是 2026-11-26 跑出来的，这一趟咱们没有重跑，三个探针变量为什么有的进 `.data`，有的进 `.bss`，编译器的分段规则归在通用知识的范围里，本篇只拿 `nm` 的输出核了结果。
- bootflint 的 `src/startup.S` 和 `src/linker.ld` 在 git 里是未跟踪的文件，提交号能定位到的只有仓库，定位不到文件的版本。

带构造函数的全局对象什么时候跑起来，bootflint 眼下还答不了这样的问题，C++ 的支持它这边还没有，两个循环后面没有调 `__libc_init_array` 的安排，它是 C 运行时（编译工具链自带的一小段代码）里负责跑构造函数的函数。C++ 的全局对象要哪些运行时支持、什么时候构造，答案在[裸机 C++ 的全局对象何时构造，需要哪些运行时支持](12-cpp-global-constructors.md)的那一篇里，咱们下一篇就到那儿。
