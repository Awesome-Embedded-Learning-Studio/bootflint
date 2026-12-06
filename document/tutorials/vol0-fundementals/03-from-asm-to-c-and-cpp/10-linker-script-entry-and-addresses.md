---
title: "10 · 从链接脚本找入口、装载地址和运行地址"
description: "从 bootflint 链接脚本的 `ENTRY` 读到映射文件里 `.data` 的两个地址，路上对照 RT-Thread 的 `AT>` 写法和 U-Boot 的 `-Ttext`，看清装载地址和运行地址各由谁定、在哪些构建产物里核对。"
chapter: 3
order: 10
platform: u-boot
difficulty: intermediate
language: asm
tags:
  - linker-script
  - entry-point
  - arm
  - u-boot
---

# 从链接脚本找入口、装载地址和运行地址

本篇假设咱们会 C 的基本语法，咱们在命令行上跑过编译和链接，咱们手边要备好三份工作副本，bootflint（咱们自己在写的启动程序）的、RT-Thread（一个开源的实时操作系统）的，外加 U-Boot 的。行号各自对着各自的提交，bootflint 对的是 `0e4010541b8c`，RT-Thread 对的是 `b3e0697cd21d`，U-Boot 对的是 `40bafcab3bea`。装载地址和运行地址是本篇的两个主词，装载地址说的是一段内容在镜像文件里所在的位置，运行地址说的是 CPU 执行时它所在的地址。

上一篇的[汇编怎样进第一个 C 函数：栈何时可用，调用要满足什么条件](09-entering-the-first-c-function.md)的那一篇里，咱们停在了头一个 C 函数的第一行，程序本身被链接到了哪个地址，这个问题留的是空的。本篇读的就是能把它填上的路径，bootflint 这一侧从 `src/linker.ld` 的 `ENTRY` 走起，到构建产物里 `.data` 那一段的两个地址为止，路上把 RT-Thread 和 U-Boot 的写法拿过来对照。核对的方式笔者说在头里，笔者把仓库的 `CMakeLists.txt`、`cmake/`、`src/`、`include/` 拷到 `/tmp/vol0-10/` 下构建了一遍，重做三遍的输出一致，读的是构建出来的 ELF（带段表和入口点的可执行文件格式）和映射文件，RT-Thread 和 U-Boot 只看了源码，QEMU 和真正的开发板上跑过的次数是零。

## 起点：脚本由 `-T` 交给链接器，入口点在 `ENTRY` 一行

进入本篇的时候，构建要用的东西已经齐了，咱们看齐在哪。工具链、语言和源文件清单都写在 [CMakeLists.txt](../../../../CMakeLists.txt) 的第 4 到 15 行，而本篇只盯链接选项这一块，别的交给前面几篇，它们分成了两处，第 22 行的是拆段选项，第 25 到 30 行的是一块，咱们把后一块整块读下来。

```cmake
target_link_options(bootflint.elf PRIVATE
  -mcpu=cortex-m3 -mthumb -nostdlib
  -T ${CMAKE_CURRENT_SOURCE_DIR}/src/linker.ld
  -Wl,--gc-sections
  -Wl,-Map,${CMAKE_BINARY_DIR}/bootflint.map
)
```

咱们按行号顺序看这些选项。第 22 行的 `-ffunction-sections -fdata-sections` 把每个函数和数据拆成单独的段，这是拆段的前一半。第 27 行的 `-T` 把 [src/linker.ld](../../../../src/linker.ld) 交给了链接器，它替换掉了默认的脚本。第 28 行的 `-Wl,--gc-sections` 会让链接器丢掉没人引用的段，它是拆段的后一半，少了哪一半都起不了作用，所以两行得配成一组。第 29 行的 `-Wl,-Map` 让链接器把映射文件写到构建目录，文件名给的是 `bootflint.map`。映射文件是链接器写出的清单，它记下每个段落的地址，也记下每个符号的值，本篇的核对靠它。链接脚本是构建时的东西，运行以前它算出的结果已经写进了 ELF 文件，所以本篇看到的每一处都是构建定下来的。

脚本的头一个有效句在第 9 行，写的是 `ENTRY(Reset_Handler)`。入口点是 ELF 文件头里的一个字段，链接器把 `Reset_Handler` 这个符号的地址填了进去，构建出来以后咱们在 `readelf` 的输出里读到的入口点是 `0x9`。不过 Cortex-M 复位的时候硬件并不看它，取头一条指令走的是向量表的第 1 字，向量表是复位时硬件取栈指针初值和头一条指令地址的表，取指的过程在[Cortex-M 的复位向量、入口地址和初始栈指针](../02-reset-and-early-memory/06-reset-vector-and-initial-sp.md)里讲过了，本篇只记它在哪一行定的、构建出来是几。

## 两个地址范围与一段代码的顺序

地址的范围由 `MEMORY` 声明，`src/linker.ld` 第 11 到 15 行写的就是它，咱们看到的是两个区。

```ld
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
```

咱们把两个区念出来，`FLASH` 区的起点是 `0x00000000`，长度标的是 4M，`RAM` 区的起点是 `0x20000000`，长度标的是 64K。后面脚本里的 `> FLASH` 和 `> RAM` 指的就是刚才声明的两个名字。两个地址的选法，第 1 到 7 行的注释里写了缘故，板子是 QEMU 里的 `mps2-an385`，两个地址是它内存映射的一部分，板子那边的事笔者不展开。各内存和外设的位置，[看懂早期内存图：程序、栈和外设寄存器各在哪](../02-reset-and-early-memory/08-early-memory-map.md)那一篇里摆着一张对照的表。

段的排法在 `SECTIONS` 里，咱们读第 19 到 26 行，头一个输出段写的是这些。

```ld
  .text :
  {
    KEEP(*(.vectors))
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
    _etext = .;
  } > FLASH
```

这几行的安排咱们照着念，`KEEP(*(.vectors))` 把名为 `.vectors` 的输入段排在了 `.text` 输出段的最前面，向量表住的就是那个段，[src/startup.S](../../../../src/startup.S) 第 12 行的 `.section .vectors, "a"` 定义了它。再往下的两行是通配的写法，`*(.text*)` 收的是全部代码，`*(.rodata*)` 收的是只读数据，收完了再对齐到 4 字节，`_etext = .` 把当时的地址存成了符号。末尾的 `> FLASH` 把整个输出段放进了 `FLASH` 区。

`_etext` 这个符号笔者要单独说一声，它是一个位置符号（只记一个地址、自己在镜像里不占字节的符号），值就是代码和只读数据结束的位置，后面的 `.data` 马上要用到它。`KEEP` 在这里挡的是 `CMakeLists.txt` 第 28 行的 `--gc-sections`，引用向量表的代码一条也没有，`src/startup.S` 第 12 到 14 行只定义了它，指令里没有一条去读它的，没有 `KEEP` 的话，垃圾回收会把它当成没人要的段丢掉。RT-Thread 的脚本第 5 行有一句注释，写的是把入口标成 used 来躲过垃圾回收，说的是同一件事。

## `.data` 拿 `AT()` 分出两个地址，`.bss` 不往镜像里放字节

两种地址的分界出现在 `.data` 上，`src/linker.ld` 第 28 到 36 行是本篇的主段，咱们整块贴出来。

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

两个地址咱们分开念，`> RAM` 定的是运行地址，段落进了 `RAM` 区，起点存的是 `_sdata`，终点存的是 `_edata`。`AT (_etext)` 定的是装载地址，初值在镜像里跟在 `.text` 的后面，第 36 行的 `LOADADDR(.data)` 把装载地址取出来，存成了 `_sidata`。道理咱们摆明了说，有初值的全局变量运行时住在 RAM 里，初值本身得存在不会掉电的存储里，所以镜像里存一份初值，启动的时候再复制到 RAM。`AT()` 和 `LOADADDR()` 的语义出自 GNU ld 的手册，笔者没有核手册原文，值的核对靠映射文件，这件事笔者到最后一节还要提。

咱们接着贴 `.bss` 那一段，第 38 到 48 行写的是它。

```ld
  .bss (NOLOAD) :
  {
    . = ALIGN(4);
    _sbss = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } > RAM

  _estack = ORIGIN(RAM) + LENGTH(RAM);
```

`.bss` 咱们念完了，它收的是初值为零的全局变量，镜像里不需要为它存任何的字节，`(NOLOAD)` 标的就是这件事，起止存成了 `_sbss` 和 `_ebss`。`_estack` 定成了 `RAM` 区的末端，`ORIGIN(RAM)` 加 `LENGTH(RAM)` 算出来的是 `0x20010000`，`src/startup.S` 第 13 行把它填进了向量表的第 0 字。`.bss` 和 `.data` 的起止符号是成对的，启动代码清零和复制用的就是它们，下一篇咱们接着读。

## 启动代码拿三个符号当起止点，探针把非空的 `.data` 补上

符号定出来了，用它们的是启动代码（复位以后、`main` 以前跑的那一小段），咱们看 `src/startup.S` 第 20 到 23 行，三个符号在这里装进了寄存器。

```asm
    /* 拷贝 .data 初值:从 Flash 里的映像(_sidata)搬到 RAM(_sdata.._edata) */
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
```

咱们对着读，装载地址进了 `r0`，运行地址的起点进了 `r1`，终点进了 `r2`，搬的时候从 `r0` 读出来，写到 `r1` 指的地址上去，比到 `r2` 给的终点为止。本提交的 `.data` 是空的，`size` 报出来的 data 和 bss 都是 0，三个符号的值是 `_sidata` 为 `0x000000c8`、`_sdata` 和 `_edata` 都为 `0x20000000`，起点和终点落在了同一个地址上，所以循环一次都不会进。循环体怎么一步一步走，下一篇咱们接着拆，本篇停在谁取了哪几个值。

空 `.data` 有个看不清的地方。`objdump -h` 的输出里有两列地址，VMA 是运行地址，LMA 是装载地址，空段的 LMA 列显示的是 `0x20000000`，跟 VMA 列的一样，映射文件里写的却是 `load address 0x000000c8`，所以空段的装载地址咱们看映射文件。要看出 `AT()` 干了什么，笔者把讲复位向量那篇用过的探针拿了出来，`probe.c` 第 22 行定义了一个带初值的全局变量，写的是 `volatile uint32_t g_probe = 0x11223344u;`，编译命令抄的是 `run.sh` 第 16 到 18 行，链接脚本跟仓库根的 `src/linker.ld` 逐字节相同，笔者 diff 过，输出是空的。探针的 `.data` 不再是空的，`objdump -h` 的输出咱们贴一段。

```text
  1 .data         00000004  20000000  000003c8  00002000  2**2
                  CONTENTS, ALLOC, LOAD, DATA
```

咱们读这一行，段的大小变成了 4 字节，VMA 列写的是 `0x20000000`，LMA 列写的是 `0x000003c8`，两种地址在同一行并排出现了，`0x000003c8` 正好是 `_etext` 的值，初值果然跟在了代码后面。`readelf -l` 里多出了一个 `RW` 的 `LOAD` 段，咱们把它的两行也贴出来。

```text
  LOAD           0x001000 0x00000000 0x00000000 0x003c8 0x003c8 R E 0x1000
  LOAD           0x002000 0x20000000 0x000003c8 0x00004 0x00010 RW  0x1000
```

同一段在程序头里拆成了两个地址，`readelf -l` 的 VirtAddr 列是运行地址 `0x20000000`，PhysAddr 列是装载地址 `0x000003c8`，映射文件里 `_sidata = LOADADDR (.data)` 的取值跟 PhysAddr 对上了。段的内容笔者用 `objdump -s -j .data` 看过，出来的是 `44332211`，按小端序读出来的是 `0x11223344`，跟 `probe.c` 里写的初值一致。到了 `.bss` 那边，笔者数到探针里没初值的全局变量有三个，`probe.c` 第 23 到 24 行的 `g_before_ram` 和 `g_initial_sp`，再加上讲探针的那一篇 `nm` 输出里见过的 `g_tx_waits`，三个变量占了 12 字节，`_sbss` 的值是 `0x20000004`，`_ebss` 的值是 `0x20000010`。

## RT-Thread 用 `AT>` 写同一件事，符号名一个没换

同一件事 RT-Thread 在 Blue Pill（一块用 STM32F103 芯片的小开发板）的板级包里也写了一遍，脚本在 `bsp/stm32/stm32f103-blue-pill/` 下面的 `board/linker_scripts/link.lds`，配置 `rtconfig.py` 第 49 行用 `-T` 把它传给了链接器。咱们读第 76 到 80 行的 `.data`。

```ld
    .data :
    {
        . = ALIGN(4);
        /* This is used by the startup in order to initialize the .data secion */
        _sdata = . ;
```

咱们看它的收尾，`link.lds` 第 91 到 94 行把 `_edata` 记了下来以后，第 94 行落的是 `} >RAM AT> ROM`。运行地址归了 `RAM` 区，装载地址由 `ROM` 区顺排给出来，跟 bootflint 的 `.data : AT (_etext)` 是同一件事的两种脚本语法。`ROM` 区的起点是 `0x08000000`，长度用的哪个值咱们往下看。第 6 到 7 行的 `DEFINED()` 判断给了默认值，命令行没传的时候就是 128k。`rtconfig.py` 第 60 行的 `--defsym` 只在 `SOC_STM32F103C6` 的配置下才传，而 `rtconfig.h` 第 4 行定义的是 `SOC_STM32F103C8`，所以 128k 就是实际用的值。`RAM` 区跟 bootflint 的一样从 `0x20000000` 起。

两边的差异咱们再对几处，向量表的段名不一样，这边的段名是 `.isr_vector`，第 23 行也用了 `KEEP`，bootflint 那边的叫法是 `.vectors`。栈的安排也不同，这边的栈单独占了一个 `NOLOAD` 的 `.stack` 段（第 96 到 103 行），`_estack` 落在了它的末尾，bootflint 的栈顶只是一个符号。符号名倒是没换，`_sidata`、`_sdata`、`_edata`、`_sbss`、`_ebss` 两边用的都是同一批，第 72 行写的是同款的 `_sidata = LOADADDR(.data);`。

## U-Boot 的脚本写 0，真地址由 `-Ttext` 从配置传进来

U-Boot 的完整程序用的脚本是 `arch/arm/cpu/u-boot.lds`，咱们读第 35 到 43 行。

```ld
	. = 0x00000000;

	. = ALIGN(4);
	__image_copy_start = ADDR(.text);
	.text :
	{
		*(.vectors)
		CPUDIR/start.o (.text*)
	}
```

咱们看出不同的根源了，脚本里的起点写的是写死的 `0x00000000`，真正生效的地址要等构建选项来搬。入口的定法在 `u-boot.lds` 第 14 行，写的是 `ENTRY(_start)`，`_start` 的定义在 `arch/arm/lib/vectors.S` 第 85 行，同一文件第 57 行的 `.section ".vectors", "ax"` 声明了它所在的输入段叫 `.vectors`。把向量段排在 `.text` 最前头这一招（脚本第 41 行的 `*(.vectors)`），跟 bootflint 的排法是一个思路。

咱们把脚本的来路查一查，`Makefile` 第 862 到 881 行管的是这件事，`CONFIG_SYS_LDSCRIPT` 有定义的时候就用它，第 871 到 879 行的查找顺序咱们看到了，按 `board`、`CPUDIR`、`arch` 的顺序依次找，找到了 `arch/arm/cpu/u-boot.lds` 才停。脚本里找不到真地址，它的来处是配置，`configs/stm32f429-discovery_defconfig` 第 3 行写的是 `CONFIG_TEXT_BASE=0x08000000`，`Makefile` 第 1308 到 1309 行把它变成了链接选项。

```make
ifeq ($(CONFIG_ARC)$(CONFIG_NIOS2)$(CONFIG_X86)$(CONFIG_XTENSA),)
LDFLAGS_u-boot += -Ttext $(CONFIG_TEXT_BASE)
```

真地址的最后一步咱们跟上。按 ld 手册的说法，`-Ttext` 把整个 `.text` 段的地址平移到 `CONFIG_TEXT_BASE`，笔者没有核手册原文。四种架构被 `Makefile` 第 1308 行的 `ifeq` 排除在外头，顶层 `Kconfig` 第 704 到 718 行给各架构备了默认值，板子自己的 defconfig 写了 `0x08000000`。因为真地址不在脚本里，咱们要找它就得看 defconfig，这是 U-Boot 跟 bootflint 最大的不同。

## U-Boot 把整块镜像搬走，偏移为零就原地不动

咱们回到 U-Boot 的运行时，地址定下来只是链接时的事，它自己跑起来以后的搬运还得亲手做。收尾符号笔者在 `arch/arm/cpu/u-boot.lds` 第 156 到 157 行找到了，`. = ALIGN(8)` 以后 `__image_copy_end = .` 收了尾，跟第 38 行的 `__image_copy_start` 凑成了一对。第 163 到 171 行收的是重定位表，重定位表记的是镜像里哪些地方写死了绝对地址，搬完以后要按偏移逐个修的，`.rel.dyn` 段的起止存成了 `__rel_dyn_start` 和 `__rel_dyn_end`，跟着的 `_end` 和 `_image_binary_end` 给整份镜像收尾。`.bss` 的起头在第 178 行，写法咱们没见过，咱们把它贴出来看。

```ld
	.bss ADDR(.rel.dyn) (OVERLAY): {
		__bss_start = .;
		*(.bss*)
		. = ALIGN(4);
		__bss_end = .;
	}
```

这个写法咱们念完了，`ADDR(.rel.dyn)` 加 `OVERLAY` 让它跟重定位表占的是同一块地址，脚本注释写的缘故是两段的生存期不重叠，重定位处理完了、`.rel.dyn` 用完了，才轮到清 `.bss` 的那一步。

搬运的入口在 `arch/arm/lib/crt0.S`，咱们读第 159 到 165 行。

```asm
	ldr	r0, [r9, #GD_RELOCADDR]		/* r0 = gd->relocaddr */
#if defined(CONFIG_SKIP_RELOCATE_CODE)
	bl	relocate_code
#else
	b	relocate_code
#endif
here:
```

咱们把这几行读下来。`board_init_f` 算出来的目标地址存在 `gd->relocaddr` 里，`crt0.S` 第 159 行把它取进了 `r0`。第 160 到 164 行写的是一个条件。定义了 `CONFIG_SKIP_RELOCATE_CODE` 就用 `bl`，搬完了还要回来。否则用的是 `b`，去了就不回来，靠返回地址加上偏移落到搬完以后的 `here` 标号上。第 127 行的 `#if ! defined(CONFIG_XPL_BUILD)` 把这一段包住了，SPL（U-Boot 分两级的板子上被启动 ROM 带起来的一小份，它再去带完整的一份 U-Boot）因此被挡在外头。

搬运的循环在 `arch/arm/lib/relocate.S` 第 91 到 101 行，咱们贴出来。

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

咱们读出搬的范围是 `__image_copy_start` 到 `__image_copy_end` 整块，整块的意思是代码、只读数据、`.data` 全都在内。`subs` 算出的偏移是零就跳 `relocate_done`，一个字节都省了。bootflint 只搬 `.data` 的一小段，U-Boot 把自己的全部都搬走了，两边搬的东西差了一个量级。搬完了还要修重定位表。修表用的 `fixloop` 在 `relocate.S` 第 111 到 133 行，归讲外部内存就绪以后怎么搬的那一篇，本篇只记了脚本里四组起止符号的位置。

## 走不通的两种样子与一次省掉的搬运

头一种走不通咱们没跑出来过，推的是向量表被丢掉，`KEEP` 的存在就是依据。条件笔者数出两个：一个是 `CMakeLists.txt` 第 22 行的拆段选项加第 28 行的 `--gc-sections` 都在，另一个是 `linker.ld` 第 21 行的 `KEEP` 被删了。这样垃圾回收阶段的链接器找不到引用 `.vectors` 段的代码，向量表就进不了镜像，偏移 0 的地方连栈指针初值都没有。笔者没有去掉 `KEEP` 重建过，能引的证据是 RT-Thread 脚本第 5 行那句躲 gc 的注释，它跟 `KEEP` 的用意对得上。

另一种走不通的场面要等 `.data` 非空才出现，咱们设想有人改了 `linker.ld`，把第 36 行的 `_sidata = LOADADDR(.data)` 改成了别的值，或者把第 28 行的 `AT (_etext)` 删掉，`src/startup.S` 第 26 行的 `ldr r3, [r0], #4` 就从错误的装载地址读，`.data` 里全是读来的随机内容。本提交的 `.data` 是空的，这个分支在现在是跑不到的，映射文件里 `_sidata` 的值等于 `_etext`，证明的是现在没有指错。反推出来的走不通笔者都只写到这里，跑没跑过也照实说了。

还有一种样子其实是正常分支，U-Boot 的 `gd->relocaddr` 等于 `__image_copy_start` 的运行时地址时，`relocate.S` 第 93 到 94 行的 `subs` 算出了零，咱们看到 `beq relocate_done` 跳过了搬运循环，这一步咱们对着 `relocate.S` 第 133 到 135 行核过。再往后咱们就顺着 `relocate_done` 走，一路跟到了第 133 到 135 行这一段。笔者把它记在这里，是因为它和循环里的 `blo` 是一对分工：`blo` 把指针拨回循环头，`beq` 把处理器送去搬完之后的流程，偏移为零说明镜像本来就在目标地址上，搬这一步就省了。

## 终点：三个值在映射文件里核齐了

本篇的落点是构建目录的 `bootflint.map`，映射文件里 `.data` 那一段咱们贴出来，这是笔者构建出来的原文。

```text
.data           0x20000000        0x0 load address 0x000000c8
                0x20000000                        . = ALIGN (0x4)
                0x20000000                        _sdata = .
 *(.data*)
                0x20000000                        . = ALIGN (0x4)
                0x20000000                        _edata = .
                0x000000c8                        _sidata = LOADADDR (.data)
```

三个值咱们挨个念，段行开头的 `0x20000000` 是运行地址，跟在后面的 `load address 0x000000c8` 是装载地址，末行的 `_sidata = LOADADDR (.data)` 取值 `0x000000c8`，跟装载地址对上了。符号表里跟本篇有关的七个符号都齐了，`nm -n` 的输出咱们按地址截了后半段，`Reset_Handler` 落在前半段的范围内，下面没有贴它的那几行。

```text
000000c8 T _etext
000000c8 A _sidata
20000000 B _ebss
20000000 D _edata
20000000 B _sbss
20000000 D _sdata
20010000 T _estack
```

咱们把构建目录里的变化清点一遍，多出来的是 `bootflint.elf`、`bootflint.map`、`bootflint.bin`，ELF 头里的入口点是 `0x9`，`.text` 段的地址是 `0x00000000`，大小给的是 `0xc8`，符号表里的 `Reset_Handler` 落在 `0x00000008`，向量表的第 0 字写的是 `0x20010000`，第 1 字里放的是 `0x00000009`，跟编二里读过的取指过程对上了。入口点、装载地址、运行地址三样东西到这里都在构建产物里核过了，启动代码拿符号去搬是下一篇的事。

本篇的证据等级是只看了源码，bootflint 另外构建了一次，笔者读的是 ELF 和映射文件，QEMU 和真正的开发板上跑过的次数是零。有几件事笔者没核到，照实列在了下面。

- `AT()`、`AT>`、`LOADADDR()`、`NOLOAD`、`ENTRY()` 的语义出自 GNU ld 的手册，笔者没有核手册原文，本篇只记了构建产物里核到的值。
- `objdump -h` 的 VMA 列对应运行地址、LMA 列对应装载地址，这个对应出自 binutils 的手册，笔者靠探针那次的输出做的对照，两列的值都核到了。
- 空 `.data` 的 LMA 列为什么显示 `0x20000000`，binutils 层面的缘故笔者没有核到，空段的装载地址咱们看映射文件。
- `objdump -h` 和映射文件给 `.bss (NOLOAD)` 标的装载地址都是 `0x000003cc`，`readelf -l` 把它归进了第二个 `LOAD` 段，文件大小不含 `.bss` 的字节，三份输出为什么各说各的，笔者没有核到，只把现象记了下来。
- `-Ttext` 把 `.text` 平移到 `CONFIG_TEXT_BASE` 是 ld 手册的说法，笔者没有核手册原文。
- 笔者没有构建 U-Boot，`-Ttext` 配合脚本实际链接出的地址没有映射文件可看，笔者只核了选项的写法和 defconfig 里的值。
- RT-Thread Blue Pill 用 `_sidata` 搬运的启动汇编在这个工作副本里没有找到，浅克隆的工作副本没有拉子模块，笔者没有核。
- 走不通的前两种样子是从代码反推的，笔者没有复现过。

复制和清零的两个循环怎么一步一步走，答案写在讲搬运和清零的[启动代码怎样复制 .data 和清零 .bss，何时能用全局变量](11-data-copy-and-bss-zero.md)的那一篇里，用的正是本篇核出的 `_sidata`、`_sdata`、`_edata` 和 `_sbss`、`_ebss`，咱们下一篇就到那儿。
