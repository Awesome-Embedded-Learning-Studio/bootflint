---
title: "47 · 用 ELF、链接映射和反汇编核对入口与地址"
description: "从链接脚本的入口声明与内存地图出发，构建 bootflint，再用 objdump 的段表与反汇编、nm 的符号表、readelf 的头与程序头、链接映射文件这五份材料互相印证，把入口地址与每个符号的落点核对清楚。"
chapter: 9
order: 47
platform: cortex-m
difficulty: intermediate
language: c
tags:
  - objdump
  - readelf
  - linker-script
  - elf
---

# 用 ELF、链接映射和反汇编核对入口与地址

本篇接上一篇[怎样查清哪些代码真的编进了所选镜像](46-what-got-built-in.md)读过来，那篇把名单的问题收了尾，留下的是一对产物，也就是 `bootflint.elf` 与 `bootflint.map` 的组合。bootflint 是咱们自己在写的启动程序，`bootflint.elf` 用的是 ELF 格式，ELF 的全名是可执行与链接格式，写全了是 Executable and Linkable Format，它的符号与段信息都写在了里面。名单确认过了，咱们手里还欠一层核对，镜像的入口对不对，每个符号落在哪个地址，装载镜像里到底放了什么，本篇读的就是核对的路子。

受众咱们照全册的口径交代，会 C 的基本语法，命令行用过了，读过旅程第一章或者写过等价 Cortex-M 最小固件的读者，读本篇就不用再备别的背景。binutils 给了咱们三个工具，咱们手里的 `objdump` 与 `readelf` 和 `nm` 都会在后面的节里出场，用到哪个咱们就在哪里交代它是干什么的。本篇读 bootflint 的两份文件，管链接脚本的是 [`src/linker.ld`](../../../../src/linker.ld)，管构建配置的是 [`CMakeLists.txt`](../../../../CMakeLists.txt)。本仓的这些文件在笔者落笔时还没有进提交，行号锚定的是 2026-12-01 的工作副本状态，加上 2026-12-01 在 `/tmp/vol0-47/` 下的一次构建，本篇的每个数字都对着它们，换了工具链或者改了源码的话，数字就会跟着变了。路线咱们照声明的方向走，链接脚本把入口与内存地图写定了，构建接着把声明变成了产物，然后咱们把五份材料一份一份对号。向量表咱们在这里交代一句，它是硬件复位以后取栈指针与第一条指令地址的表，复位向量是向量表第 1 字指向的入口，全册的数法从 0 起头，第 0 字放的是栈指针的初值。

## 入口和内存地图都在链接脚本里声明

核对的依据是链接脚本的声明，笔者从入口行读起。bootflint 的工作副本停在 2026-12-01，`src/linker.ld` 的第 9 行写着 `ENTRY(Reset_Handler)`，它让链接器把 `Reset_Handler` 的地址填进 ELF 头的入口地址字段。内存地图写在第 11 到 15 行的 `MEMORY` 块里，咱们把原文抄在这里：

```ld
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
```

`FLASH` 与 `RAM` 的名字都在这里起好了，咱们把两块地念一遍，`FLASH` 的起点是 `0x00000000`，长度给了 4M，属性写的是 rx，`RAM` 的起点是 `0x20000000`，长度给了 64K，属性写的是 rwx。构建产物里报出的每个地址都要回到这里对号，`bootflint.map` 把这两行换算成了十六进制报出，属性也原样报成了 `xr` 与 `xrw`。

## 段的排布与七个标记符号

入口定了，段的排布写在同一份脚本的 `SECTIONS` 块里，笔者接着往下读。bootflint 的工作副本停在 2026-12-01，`src/linker.ld` 的第 19 到 26 行是 `.text` 输出段（第 17、18 行是 `SECTIONS` 与开括号），开头第 21 行的 `KEEP(*(.vectors))` 把 8 字节的向量表保了下来，然后收的是 `.text*` 与 `.rodata*`，末尾第 25 行对齐之后把位置计数器存成了 `_etext`。`.data` 块与它的装载符号在第 28 到 36 行，咱们把原文抄在这里：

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

`.data` 的运行地址在 RAM（第 35 行的 `> RAM`），装载地址却用第 28 行的 `AT (_etext)` 挂到了 `.text` 末尾，第 36 行的 `_sidata = LOADADDR(.data)` 把装载地址存成了符号。运行地址与装载地址咱们在这里分开交代，运行地址说的是上电以后段在哪里，装载地址说的是装载镜像里段放在哪，binutils 给它们起的名字是 VMA 与 LMA，本篇的后文就照这对缩写写。`.bss` 块的第 38 行带着 `NOLOAD`，占地址却不占装载镜像，`_estack` 的定义写在第 48 行，取的是 `ORIGIN(RAM) + LENGTH(RAM)`。脚本顺手插下了七个地址标签，`_etext` 定的是文本段的末尾，`_estack` 给的是 RAM 区的顶，`_sdata` 与 `_edata` 圈的是 `.data` 的起止，`_sbss` 与 `_ebss` 圈的是 `.bss` 的起止，`_sidata` 记的是 `.data` 的装载地址，[`src/startup.S`](../../../../src/startup.S) 的第 21 到 36 行用它们搬 `.data` 的初值、清 `.bss` 的零，向量表首字用的就是 `_estack`。`KEEP` 的用途咱们也说一句，它是保住所在段不被 `--gc-sections` 回收的写法，`.vectors` 在全部指令里没有引用它的地方，全靠它的保护活着，去掉它的实测放在走不通的一节里。本固件的 `.data` 与 `.bss` 都是空段，因为源码里没有初始化与未初始化的全局变量，所以 `nm -n` 的输出里 `_sdata` 的值与 `_edata` 的相等，`_sbss` 与 `_ebss` 也是相等的，启动代码的两个搬运循环起止相等，一趟都不用搬了。

## 构建一次，五份核对材料各看一个侧面

声明读完了，咱们来看构建。链接选项写在 bootflint 的 `CMakeLists.txt`（工作副本 2026-12-01）第 25 到 30 行，咱们把三个关键的选项说开。第 27 行的 `-T` 把链接脚本指进了链接命令，第 28 行的 `--gc-sections` 让链接器丢掉没有引用的段，第 29 行的 `-Wl,-Map` 顺带产出了链接映射文件 `bootflint.map`，前文见过的 `.map` 指的就是它。

编译选项那边咱们也看了一眼，第 20 行放的是 `-O2 -g3`，第 22 行放的是 `-ffunction-sections -fdata-sections`，它们把每个函数与每段数据放进独立的段里，后面的段表与丢弃清单会是什么形状，由上面的开关决定。笔者在开发电脑上把 bootflint 构建了一次，日子挑的是 2026-12-01，目录选在了 `/tmp/vol0-47/`，工具是 binutils 2.47.20260726 的 `arm-none-eabi-objdump`。构建完成了以后，核对材料用下面的五条命令各出一份，`-h` 报的是段表，`-d` 报的是带地址的反汇编，`nm -n` 报的是按地址排序的符号表，`readelf -h` 给的是 ELF 头（入口地址字段在里面），`readelf -l` 给的是程序头的清单，链接映射文件不用额外的命令，链接时就写好了。readelf 的两样是咱们补进主路径的，因为入口的字段恰好只有 readelf 给得出，而 `objdump` 与 `nm` 都给不出。命令与输出咱们分开看：

```bash
arm-none-eabi-objdump -h /tmp/vol0-47/build/bootflint.elf
arm-none-eabi-objdump -d /tmp/vol0-47/build/bootflint.elf
arm-none-eabi-nm -n /tmp/vol0-47/build/bootflint.elf
arm-none-eabi-readelf -h /tmp/vol0-47/build/bootflint.elf
arm-none-eabi-readelf -l /tmp/vol0-47/build/bootflint.elf
```

## 段表把每个段的大小与两个地址摆出来

咱们看的头一份材料是段表。`objdump -h` 对 `/tmp/vol0-47/build/bootflint.elf` 的输出一共报了 15 个段，编号是从 0 到 14 的，输出的全文录于 2026-12-01 的 binutils 2.47，咱们把前三段抄在这里：

```text
Idx Name          Size      VMA       LMA       File off  Algn
  0 .text         000000c8  00000000  00000000  00001000  2**2
                  CONTENTS, ALLOC, LOAD, READONLY, CODE
  1 .data         00000000  20000000  20000000  000010c8  2**0
                  CONTENTS, ALLOC, LOAD, DATA
  2 .bss          00000000  20000000  20000000  00000000  2**0
                  ALLOC
```

`.text` 的大小是 `0xc8`，VMA 与 LMA 是相同的 `0x0`，属性里带着 `CODE` 的标记，跟上一篇 `size` 报的 200 字节正好相等。`.bss` 的一行只有 `ALLOC`，而 `CONTENTS` 与 `LOAD` 都没有，对应的是脚本第 38 行的 `NOLOAD`。编号 3 到 14 的段是 `.ARM.attributes` 与 `.comment`，外加的是十个 `.debug_*`，它们是 `-g3` 带出来的，VMA 与 LMA 记的都是 0，属性里不含 `ALLOC` 的字样，所以不占运行地址，内部格式咱们没有展开。`.text` 的文件偏移是 `0x1000`，它前面的位置还排着 ELF 头与程序头，这个偏移咱们到程序头的一节里还会见到。有一处数咱们要当场按住，`.data` 行的 LMA 列写着 `0x20000000`，可是链接映射文件报的装载地址是 `0x000000c8`，两边就对不上了。因为装载镜像里其实没有 `.data` 的位置，段表的 LMA 列对空段怎么取值，笔者没有核到 binutils 的规则，所以核对装载地址以链接映射文件为准，走不通的地方咱们再把这个数提一次。

## 符号表把七个标记逐一对上

咱们看的第二份材料是符号表，`nm -n` 的输出（同一次的构建实测）一共列了 11 个符号，咱们把全部 11 行抄在这里：

```text
00000008 T Reset_Handler
00000048 T uart_init
00000058 T uart_puts
00000088 T main
000000c8 T _etext
000000c8 A _sidata
20000000 B _ebss
20000000 D _edata
20000000 B _sbss
20000000 D _sdata
20010000 T _estack
```

`-n` 让符号按地址从小到大排好了，前面的四个是函数，地址从 `0x8` 排到了 `0x88`，`main` 落在了 `0x88`。后面七个是链接脚本亲手定的标记，段的排布与七个标记符号那一小节数过的七个，咱们逐个查过，每个都查到了值。类型字母咱们按观察记，`T` 的归属在代码里，`A` 记的是绝对地址，`_sidata` 的来源是 `LOADADDR`（`src/linker.ld` 第 36 行），`B` 归的是 bss，`D` 归的是数据段。`_estack` 排在了最后，类型标的也是 `T`，它装的是栈顶而不是代码，nm 的归类规则笔者没有核，写下的就只有观察值。这 11 行咱们还跟上一篇的 nm 记录对了一遍，符号与地址逐行都对上了，两次构建的锚没有漂移。表里没有 `uart_putc` 的行，它的去向是走不通的地方的头一个场景。nm 的默认行为只列全局符号，本地符号加了 `-a` 才带得出来，所以表里的 11 个不能当成全部符号来读。

## 反汇编把向量表与指令摊开来看

第三份材料的信息量最大。`objdump -d` 把 `.text` 全段 `0xc8` 字节都反了出来，咱们看它的开头，向量表两个字加 `Reset_Handler` 的前三条指令都在里面：

```asm
00000000 <Reset_Handler-0x8>:
   0:	20010000 	.word	0x20010000
   4:	00000009 	.word	0x00000009

00000008 <Reset_Handler>:
   8:	480a      	ldr	r0, [pc, #40]	@ (34 <Reset_Handler+0x2c>)
   a:	490b      	ldr	r1, [pc, #44]	@ (38 <Reset_Handler+0x30>)
   c:	4a0b      	ldr	r2, [pc, #44]	@ (3c <Reset_Handler+0x34>)
```

开头的地址标的是 `<Reset_Handler-0x8>`，块里的两行 `.word` 就是向量表的第 0 字与第 1 字。第 0 字放的是 `0x20010000`，等于符号表里 `_estack` 的值，栈指针的初值就在这里。第 1 字放的是 `0x00000009`，它装的是复位向量，`Reset_Handler` 的地址 `0x8` 加上了 Thumb 态标记 bit0，所以成了 `0x9`。objdump 把两个字标成了 `.word` 而不是指令，反汇编也认得了这里是数据，咱们读的时候一眼就能分出来。`Reset_Handler` 的本体从 `0x8` 起，前三条的 `ldr` 从字面量池取数。字面量池咱们交代一句，它是编译器放在代码旁边的常数小块，`ldr` 用的相对取址从那里拿数，每条指令后面的 `@ (34 ...)` 注释就是取数位置的标注。池的位置在 `0x34` 到 `0x44`，咱们把尾部抄在这里，调用与死循环和池里的五个常数一起看：

```asm
  2c:	f000 f82c 	bl	88 <main>
  30:	e7fe      	b.n	30 <Reset_Handler+0x28>
  32:	0000      	.short	0x0000
  34:	000000c8 	.word	0x000000c8
  38:	20000000 	.word	0x20000000
  3c:	20000000 	.word	0x20000000
  40:	20000000 	.word	0x20000000
  44:	20000000 	.word	0x20000000
```

`0x2c` 的 `bl 88 <main>` 落到了符号表里 `main` 的地址，`0x30` 的 `e7fe` 是跳回自身的死循环，对应 `src/startup.S` 第 39 行的 `b .`。池里的五个值是 `0xc8` 与四个 `0x20000000`，跟符号表里的 `_sidata` 到 `_ebss` 五个标记逐个相等，咱们是对着核的。`main` 的身体从 `0x88` 起，`0x8a` 的调用落在 `uart_init`，`0x90` 调的是 `uart_puts`，`0x94` 的 `b.n 94` 对应 [`src/main.c`](../../../../src/main.c) 第 7 行的 `while (1)`，第 9 行的 `return 0` 够不着，被优化掉了。`0x9c` 起的 44 字节是问候语的地盘，段名咱们到链接映射文件的一节里补。反汇编里没有 `<uart_putc>` 的独立条目，等待与发送的指令长在了 `uart_puts` 内部的 `0x6c` 到 `0x72`。反汇编的样式咱们带一个限定，笔者手头还有一份更早录的 `-d` 输出，指令与地址跟这次的逐条相同，开头却少了向量表的字块，objdump 的版式随版本变过，池标注 `@ (34 ...)` 也是版式的一部分，所以本篇的样式按 binutils 2.47 的输出写。

## 链接映射文件记下每个输入段的去处

咱们看的第四份材料是链接映射文件 `bootflint.map`，由 `CMakeLists.txt` 第 29 行的 `-Wl,-Map` 产出，本次的实测全文是 167 行。链接映射文件是链接器的完整工作记录，咱们从它的内存地图一节看起：

```text
Memory Configuration

Name             Origin             Length             Attributes
FLASH            0x00000000         0x00400000         xr
RAM              0x20000000         0x00010000         xrw
*default*        0x00000000         0xffffffff
```

`MEMORY` 块的两行在这里原样报了出来，长度换算成了十六进制，属性报成了 `xr` 与 `xrw`，咱们对着脚本核过。带星号的行是链接器自带的默认内存区，它不在脚本的定义里，是链接器自己补的。主体从 `.text` 的分配开始，每个输入段一行地排开，咱们抄到 `_etext` 定下来为止：

```text
.text           0x00000000       0xc8
 *(.vectors)
 .vectors       0x00000000        0x8 CMakeFiles/bootflint.elf.dir/src/startup.S.obj
 *(.text*)
 .text          0x00000008       0x40 CMakeFiles/bootflint.elf.dir/src/startup.S.obj
                0x00000008                Reset_Handler
 .text.uart_init
                0x00000048       0x10 CMakeFiles/bootflint.elf.dir/src/uart.c.obj
                0x00000048                uart_init
 .text.uart_puts
                0x00000058       0x30 CMakeFiles/bootflint.elf.dir/src/uart.c.obj
                0x00000058                uart_puts
 .text.startup.main
                0x00000088       0x14 CMakeFiles/bootflint.elf.dir/src/main.c.obj
                0x00000088                main
 *(.rodata*)
 .rodata.main.str1.4
                0x0000009c       0x2c CMakeFiles/bootflint.elf.dir/src/main.c.obj
                0x000000c8                        . = ALIGN (0x4)
                0x000000c8                        _etext = .
```

块里的内容咱们逐行对过，四个函数的地址跟符号表逐行相等。`KEEP` 保下来的 `.vectors` 有 8 字节，它的出处是 `startup.S.obj`，它自己的 `.text` 有 0x40 字节，从 `0x8` 起排在了表里。`-ffunction-sections` 给的是每个函数单独一段，段名带着函数的名字，`main` 的段名叫 `.text.startup.main`，那是 gcc 给 `main` 单独起的名字。上一节欠的问候语段名在这里也补上了，段名补的就是 `.rodata.main.str1.4`，44 字节落在了 `0x9c`。`.text` 收尾对齐了之后，`_etext` 定在了 `0xc8`。`.data` 的输出段紧随其后，两个地址在这里都报了，咱们抄下来看：

```text
.data           0x20000000        0x0 load address 0x000000c8
                0x20000000                        . = ALIGN (0x4)
                0x20000000                        _sdata = .
 *(.data*)
                0x20000000                        . = ALIGN (0x4)
                0x20000000                        _edata = .
                0x000000c8                        _sidata = LOADADDR (.data)
```

行首写的运行地址是 `0x20000000`，`load address 0x000000c8` 就是脚本第 28 行 `AT (_etext)` 的落点，末尾一行把 `_sidata` 定在了 `0xc8`。段表里按住的疑案在这里翻案了，`.data` 的装载地址是 `0xc8` 而不是 `0x20000000`，链接映射文件与脚本的口径一致，段表的 LMA 列靠不住。文件的开头一节叫 Discarded input sections，咱们把它说成链接时被丢掉的输入段清单，本次的实测有 13 个条目，大多数的条目是成组信息与空段，真正被丢的代码只有一行，咱们抄在这里：

```text
 .text.uart_putc
                0x00000000       0x10 CMakeFiles/bootflint.elf.dir/src/uart.c.obj
```

清单里没有 `.vectors` 的名字，`KEEP` 起了作用。符号表里查不到的 `uart_putc` 在这里现了形，0x10 字节整段地被丢了，咱们到走不通的地方细说。主体里还有一串 0 字节的链接器中转段（`.glue_7`、`.iplt`、`.rel.iplt`、`.igot.plt` 这些），报了名字但没有内容，末尾的 `_estack = (ORIGIN (RAM) + LENGTH (RAM))` 定在了 `0x20010000`。

## ELF 头与程序头给出入口字段和装载清单

咱们用 readelf 读第五份材料。`readelf -h` 报的是 ELF 头，入口的字段就写在里面，咱们把相关的几行抄在这里（同一次的构建实测）：

```text
  Type:                              EXEC (Executable file)
  Machine:                           ARM
  Version:                           0x1
  Entry point address:               0x9
```

`0x9` 就是脚本第 9 行 `ENTRY(Reset_Handler)` 填进去的值，比符号表里 `Reset_Handler` 的 `0x8` 多了 `1`，多的 bit0 是 Thumb 态标记，链接器 `ld` 给入口补位的机制笔者没有读 binutils 的实现，两个数值都是实测来的。同一个 `0x9` 也写在向量表的第 1 字里，反汇编的一节里咱们对过，所以 ELF 头的入口字段与复位向量在数值上互相印证。这里咱们把两个入口分开叫，ELF 头里的叫入口字段，是给装载工具读的，向量表里的叫复位向量，是上电真正跳的，本固件的两值恰好相同，可是语义上的含义是两套。`readelf -l` 报的程序头是装载镜像的划分表，咱们看它的开头：

```text
Elf file type is EXEC (Executable file)
Entry point 0x9
There is 1 program header, starting at offset 52

Program Headers:
  Type           Offset   VirtAddr   PhysAddr   FileSiz MemSiz  Flg Align
  LOAD           0x001000 0x00000000 0x00000000 0x000c8 0x000c8 R E 0x1000
```

程序头表的项只有 LOAD 一条，文件里从偏移 `0x1000` 起的 `0xc8` 字节，装到了地址 `0x0`，属性写的是 R E。段表的文件偏移 `0x1000` 在这里对上了，`0xc8` 也跟 `.text` 的大小对上了。空的 `.data` 没有自己的 LOAD 项，装载镜像里没有留给它的位置，段表里的判断在这里落定了。Cortex-M3 上电取向量表的头两字，是 `src/startup.S` 第 3 到 4 行注释自述的，手册层面笔者没有独立核，咱们就照注释转述。

## 走不通的时候

咱们要看的头一个场景出在按符号查函数上。[`src/uart.c`](../../../../src/uart.c) 的第 27 到 33 行定义了 `uart_putc`，全固件的调用者只有 `uart_puts`，位置落在了第 40 行。编译开着 `-O2` 与 `-ffunction-sections` 的组合，`uart_putc` 独立成段又被内联进了 `uart_puts`，内联是 gcc 在 `-O2` 下的通用行为，阈值层面笔者没有查文档。内联以后它没有了引用者，链接的 `--gc-sections` 把只有代码没有引用的段丢掉，所以符号表里查不到它，反汇编里也没有 `<uart_putc>` 的条目，等待与发送的指令长在了 `uart_puts` 内部的 `0x6c` 到 `0x72`。功能是没有少的，可是查空了也别当成代码丢了，去链接映射文件的 Discarded 清单里找 `.text.uart_putc` 的记录，三份的材料互证下来，丢弃与内联都是核得到的。

第二个场景咱们已经铺过两层，段表的 `.data` 行在 LMA 列写着 `0x20000000`，照它读装载地址就读错了。因为脚本第 28 行给 `.data` 挂的装载地址是 `AT (_etext)`，链接映射文件报的是 `load address 0x000000c8`，程序头表里也没有 `.data` 的 LOAD 项，三处的数对下来，链接映射文件是对的。空段在段表里看不出真实的装载地址，objdump 对空段怎么取 LMA 列的值，笔者没有核到，核对装载地址的时候以链接映射文件为准。

咱们做的第三个场景是一次对照实验，笔者把仓库的 `CMakeLists.txt` 与 `cmake/` 与 `src/` 与 `include/` 都复制到了 `/tmp/vol0-47b/`，把副本里 `src/linker.ld` 第 21 行的 `KEEP(*(.vectors))` 改回了 `*(.vectors)`，重新构建了一遍，仓库本身的一个字都没有动，日子挑的也是 2026-12-01。改动就是下面的样子：

```diff
@@ -18,7 +18,7 @@
 {
   .text :
   {
-    KEEP(*(.vectors))
+    *(.vectors)
     *(.text*)
     *(.rodata*)
     . = ALIGN(4);
```

咱们把 `.vectors` 的下场对了一遍，它在全部指令里没有引用它的地方，失去了 `KEEP` 的保护，链接映射文件的 Discarded 清单里实测出现了它：

```text
 .vectors       0x00000000        0x8 CMakeFiles/bootflint.elf.dir/src/startup.S.obj
```

反汇编的开头直接就是指令了，向量表两个字也消失了，段头的标号变成了下面的样子。符号表里 `Reset_Handler` 从 `0x8` 挪到了 `0x0`，后面的函数与标记全部前移了 8 字节，咱们实测到 `uart_init` 与 `uart_puts` 各前移到了 `0x40` 与 `0x50`，`main` 前移到了 `0x80`，`_etext` 与 `_sidata` 都落在了 `0xc0`。入口字段也跟着动了，`readelf -h` 读回来的是 `0x1`，三个输出的片段按工具的顺序抄在下面：

```text
00000000 <Reset_Handler>:
```

```text
00000000 T Reset_Handler
```

```text
  Entry point address:               0x1
```

咱们看到的 `0x1` 是 `0x0` 加 bit0 的结果，与主构建里 `0x8` 对 `0x9` 的补位行为在第二个样本上一致，所以入口写的是符号名，符号挪了入口就跟着挪的说法，实测验证过了。段表里 `.text` 从 `0xc8` 缩到了 `0xc0`，`size` 报的 text 是 192，构建没有报出任何的警告。向量表不进镜像的后果要到上电才出得来，Cortex-M3 从 `0x0` 取到的不再是栈顶与复位向量而是指令码，硬件的后果按 `startup.S` 第 3 到 4 行的注释推定，QEMU 是没有跑过的。这样的改动连构建都拦不住，恰恰是产物核对能在点亮串口日志以前把它查出来的。

## 终点、交接与证据

核对走完了，咱们接到的还是上一篇留下的 `bootflint.elf` 与 `bootflint.map`，上一篇 `nm` 与 `size` 的数字，也就是 text 200 与 11 个符号的两组数，在本篇的段表与符号表里原样对上了。改动咱们一处也没有做，运行状态是没有动过的，仓库也是原样未动的，构建产物全在 `/tmp/vol0-47/` 的目录里，对照实验的副本与产物在 `/tmp/vol0-47b/`，两边都不进仓库的版本库。留下的成果是一份每个地址都对得上号的镜像，还有五份材料的读法，段表看的是大小与两个地址，符号表看标记的落点，反汇编看的是向量表与指令，链接映射文件看每个输入段的去处与丢弃清单，入口字段就是 `readelf` 的职责。

bootflint 属于本仓自己的固件，咱们在 2026-12-01 把它构建了一次，五份材料是全部实测照录的，对照实验也在同一天实测了，整体的口径是构建产物在本机观察到的，板上的行为是没有观察的。QEMU 是没有跑的，`CMakeLists.txt` 第 47 到 58 行的 run 与 check 目标存在但没有执行，那是下一篇的工具。凭通用知识写下的还有几处，ld 给入口补 bit0 的机制没有读实现（两个数值在两个样本上都实测了），objdump 对空段 LMA 的取值规则没有核，Cortex-M3 复位取向量表头两字照 `startup.S` 的注释转述，gcc 的内联按 `-O2` 通用行为表述，nm 的类型字母是照观察写的。本篇的每个数字只对本篇的构建成立，用到的工具是 binutils 2.47.20260726 与 gcc 16.2.0，换了工具链或者改了源码，数字就会跟着变了。

核对到这里就收工了，咱们接着往[第一行串口日志还没出来，怎样用 GDB 和异常状态定位](48-debug-before-first-log.md)的那一篇里走，咱们让 bootflint 故意制造一次故障，然后在 QEMU 里挂上 GDB 看的是故障状态寄存器，对照的是 U-Boot 的 `debug_uart` 与 `hang()`，产物核对查得出的静默改动，到运行起来以后就要靠现象来抓了。
