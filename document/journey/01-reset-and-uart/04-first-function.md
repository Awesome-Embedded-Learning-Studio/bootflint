---
title: "第一个 C++ 函数与第一次链接"
description: "写出入口函数 boot_strap_main 的空壳和 help.h，弄清 C++ 为什么会给函数改名，再不靠 CMake，手工汇编、编译、链接出第一个 ELF。"
chapter: 1
order: 4
platform: qemu
difficulty: beginner
language: c++23
tags:
  - qemu
  - cplusplus
  - linker
  - symbols
---

# 第一个 C++ 函数与第一次链接

咱们接着[链接脚本与启动代码](03-vectors-and-startup.md)那一页往下走，前提跟整章的一样：你会 C 或 C++ 的基本语法，你用过命令行，你不需要会汇编、链接脚本和 CMake。这一页咱们把启动代码末尾要跳进去的那个函数写出来，然后咱们不用 CMake、手工把汇编、编译和链接各做一遍，拿到这一章的第一个 ELF 文件，它就是链接器交出来的固件。

## 启动代码是怎么跳进 C++ 的

启动代码咱们已经写完了，文件是内核目录里的 `bootstrap.s`，它的末尾是这样的：

```asm
BootStrap:
    bl boot_strap_main // Good, Go Main, As the entry

FailedFromMain:
    b FailedFromMain // Dead here
```

`bl` 的意思是有去有回的跳转，跳走以前它把回来的地址存进 `lr` 寄存器，这个寄存器是内核里专门放返回地址的。那句 `Good, Go Main, As the entry` 是我写给自己的旁白，意思是启动代码的活儿到此为止，接下来该入口函数接手了，也就是启动代码跳进来的头一个 C++ 函数。再往下的 `b FailedFromMain` 是一句跳回自己的死循环，入口函数要是不该回来的时候回来了，程序就掉进去打转了，这件事等到填函数体的时候再说。

对汇编器来说 `boot_strap_main` 只是个还没对上号的名字，它不管这个函数是谁定义的，只在目标文件里记下一个还没填的地址，意思是这里要用一个叫 `boot_strap_main` 的符号。汇编器交出来的东西就叫目标文件，咱们待会儿要得到的 `build/bootstrap.o` 就是一个，机器码在它里面已经生成了，但是每个符号最后的地址还没定。

符号没什么神秘的，它就是一个名字配一个地址。函数和变量在目标文件里都有专门的名字，链接器眼里这样的名字就是符号，回头链接器就是拿着 `boot_strap_main` 这个名字去找定义的，咱们要做的就是把定义的名字对上。所以 C++ 那边的函数名得跟 `bl` 后面那几个字一模一样，链接器是靠名字把两边接上的。

## C++ 会给函数改名

我第一版没想那么多，函数头前面我什么都没加，写的是 `void boot_strap_main() {}`。编译居然过了，到链接器这里才报了错。我拿 `arm-none-eabi-nm` 去看 `build/main.o`，它给我的输出只有一行：

```text
00000000 T _Z15boot_strap_mainv
```

函数名成了 `_Z15boot_strap_mainv`。开头的 `_Z` 是这套工具链上改过名的 C++ 函数都带的记号，中间的 `15` 是函数名的字符数，你数一数 `boot_strap_main` 正好 15 个，末尾的 `v` 表示这个函数没有参数。

C++ 为什么要给函数改名？因为 C++ 里允许重载，同一个函数名可以配好几套不同的参数，编译器就把参数类型也编进了名字，链接器看了名字才知道该连哪一个。这个做法的英文名叫 name mangling，后面那个宏的名字 `NO_MANGLING` 就是从它来的，正文里我一直用的是改名这个说法。

接下来轮到链接器了，我用的是下面手工走一遍时要用到的链接命令，这里我就不重复贴了。链接器要找的名字是 `boot_strap_main`，它把两个目标文件找了一遍，结果一个都没有，它报的是这么几句：

```text
/usr/bin/arm-none-eabi-ld: build/bootstrap.o: in function `BootStrap':
(.text+0x24): undefined reference to `boot_strap_main'
/usr/bin/arm-none-eabi-ld: (boot_strap_main): Unknown destination type (ARM/Thumb) in build/bootstrap.o
(.text+0x24): dangerous relocation: unsupported relocation
```

头一句把事情说完了：启动代码要找的是 `boot_strap_main`，而 `build/main.o` 里那个函数的名字已经变了，它叫的是 `_Z15boot_strap_mainv`。后面两句我的理解是连带的：在名字找不到的情况下，链接器也就不知道那一跳的目标是 ARM 指令还是 Thumb 指令，那一句跳转它就没法编码了。这个理解是我自己的，我没有另外做实验去确认。每行开头那串是链接器在我电脑上的路径，你那边的写法可能不一样。

## `extern "C"` 和 `help.h`

我用的办法是 `extern "C"`，它的意思是这个函数按 C 的方式命名，链接器看到的名字就是函数本名。我把它写进了一个头文件，`include/bootflint/base/macro/help.h`，包成了一个宏：

```cpp
/**
 * @file help.h
 * @author CharlieChen114514 (725610365@qq.com)
 * @brief helpful Macros for bootflint
 * @version 0.1
 * @date 2026-12-11
 *
 * @copyright Copyright (c) 2026
 *
 */
#pragma once

#define NO_MANGLING extern "C"
```

开头的那块注释是文件头，`@file` 写的是文件名，`@author` 写的是谁写的，`@brief` 是一句话的简介，这里写的是对 bootflint 有用的宏，`@version`、`@date`、`@copyright` 你照着字面读就行。`#pragma once` 的意思是这个文件在一次编译里只被包含一次，要是同一个 `.cpp` 把它包了两回，第二回就被跳过了。最后一句把 `NO_MANGLING` 定义成了 `extern "C"`，我建这个文件就是为了它。宏的名字是我起的，mangling 是改名在英文里的叫法，前面的那个 `NO` 就是别改。

## 入口函数的空壳

接下来咱们写入口函数，它的家在 `src/arch/arm-cortex-m3/main.cpp`，跟启动代码是住一个目录的邻居。这时候我只写到空壳：

```cpp
/**
 * @file main.cpp
 * @author CharlieChen114514 (725610365@qq.com)
 * @brief KChipMain of the Cortex M3
 * @version 0.1
 * @date 2026-12-11
 *
 * @copyright Copyright (c) 2026
 *
 */
#include "bootflint/base/macro/help.h"
#include <cstdint>

// Jumped from the bootstrap, specified no name mangling as
NO_MANGLING void boot_strap_main() {}
```

文件头的那块注释跟 `help.h` 是同一个格式，我就不逐行念了。跟着的是两行 `#include`。头一行把 `help.h` 包了进来，宏就是从这儿来的。引号里的路径是从 `include/` 往下数的，后面的 `-Iinclude` 开关负责告诉编译器去那儿找。第二行的 `<cstdint>` 现在还用不上，等到填函数体的时候，里面定长的整数类型 `std::uint32_t` 要用。函数头上面那句注释是我写的，说的是这个函数从启动代码跳进来，而且名字不改。

剩下的就是函数本身了。`NO_MANGLING` 是我刚才定义的那个宏，写在这儿就等于写了 `extern "C"`，所以链接器拿到的名字就是 `boot_strap_main`。函数返回的类型是 `void`，括号里是空的，花括号也是空的，函数体我留到[串口与第一行 hello world](06-uart.md)那一页再填，因为里面要写的全是串口的代码。名字里多写了一个字母，或者少写了一个下划线，链接器报的头一句都是 `undefined reference to`。

## 我犯过的两个小错

宏建好以后我犯了两个小错，都是 `main.cpp` 这个文件里的。

头一个是我用了宏却忘了包含 `help.h`。函数头前面我写了 `NO_MANGLING`，文件里却少了那行 `#include`，编译器报的是：

```text
<工程根目录>/src/arch/arm-cortex-m3/main.cpp:14:1: error: 'NO_MANGLING' does not name a type
   14 | NO_MANGLING void boot_strap_main() {
      | ^~~~~~~~~~~
```

报错的意思其实很直白：编译器没见过 `NO_MANGLING` 这个词，它把这个词当成了一个类型名，结果又对不上。问题出在我这儿：定义宏的那一行在 `help.h` 里，我忘了把它包进来。

路径开头的 `<工程根目录>` 是我留的占位，你看到的是自己电脑上工程所在的路径，这段路径的写法跟着机器和构建方式变。行号里的 14 是删掉那行 `#include` 以后的函数头，空壳里的它本来在第 15 行，少了一行就上移成 14。报错块的第二行是我那个文件里的原样，末尾带着的是 `{`，你照这一页的空壳去复现的话，末尾就会是 `{}` 了。最后那行波浪线指的是出错的那个词。

另一个是我把一行 `#pragma once` 留在了 `.cpp` 里，它当时待的位置是文件头注释的下面。编译器提了这么一句，但是没有拦我：

```text
<工程根目录>/src/arch/arm-cortex-m3/main.cpp:11:9: warning: '#pragma once' in main file [-Wpragma-once-outside-header]
   11 | #pragma once
      |         ^~~~
```

级别是警告而不是错误，编译照样往下走了。`in main file` 的意思是，`#pragma once` 出现在正在编译的那个主文件里。这个指令是给头文件用的，防的是同一个头文件被包含两回，而 `.cpp` 文件是编译的起点，不会被别的文件包含，所以它在这里防不到任何东西，编译器才提了这么一句。我后来把这一行删了。

## 手工汇编、编译、链接

两个错都改完了，咱们手工把构建走一遍。走这一遍的理由很实在：构建的全部动作其实就三条命令，咱们挨个把汇编、编译、链接做过去，CMake 做的也是这三件事，所以值得亲眼看一回它们各自长什么样。三条命令写的文件都在构建目录 `build/` 里，工具链不会替咱们建这个目录，所以动手以前你用 `mkdir -p build` 把它建出来。

咱们头一条做的是汇编，把启动代码变成 `build/bootstrap.o` 的是这一句：

```bash
arm-none-eabi-gcc -c -mcpu=cortex-m3 -mthumb -Iinclude -o build/bootstrap.o src/arch/arm-cortex-m3/bootstrap.s
```

这句什么都没打就是成功了。`-c` 的意思是只汇编、不链接。`-mcpu=cortex-m3` 指定的是 Cortex-M3 内核，`-mthumb` 的意思是按 Thumb 指令集去生成代码。`-Iinclude` 是一条找头文件用的路径，这一步其实用不上它。汇编一个 `.s` 文件用的却是 `gcc`，因为 `.s` 后缀是 `gcc` 认识的，它会替咱们去调汇编器。这句命令用的工具以 `arm-none-eabi-` 开头，它们是在开发电脑上运行的，编出来的机器码却是给 Cortex-M3 内核执行的，这样的一套工具叫交叉工具链。

```bash
arm-none-eabi-objdump -h build/bootstrap.o
```

```text
build/bootstrap.o:     file format elf32-littlearm

Sections:
Idx Name          Size      VMA       LMA       File off  Algn
  0 .text         00000040  00000000  00000000  00000034  2**2
                  CONTENTS, ALLOC, LOAD, RELOC, READONLY, CODE
  1 .data         00000000  00000000  00000000  00000074  2**0
                  CONTENTS, ALLOC, LOAD, DATA
  2 .bss          00000000  00000000  00000000  00000074  2**0
                  ALLOC
  3 .vectors      00000008  00000000  00000000  00000074  2**0
                  CONTENTS, ALLOC, LOAD, RELOC, READONLY, DATA
  4 .ARM.attributes 00000021  00000000  00000000  0000007c  2**0
                  CONTENTS, READONLY
```

`objdump -h` 列的是目标文件里所有的段，摆成了一张表。咱们只用得上 `Name` 和 `Size` 两列。别的列里，`VMA`、`LMA` 是段运行和加载时要放的地址，目标文件里的这两列还全是 0，`File off` 是段在文件里的偏移，`Algn` 是对齐的要求。每段底下那行大写的是段的属性。别的列和底下那行属性，这一页咱们都不去读。

我这次汇编出来，`.vectors` 的 Size 是 `00000008`，正好是向量表里的两个字，`.text` 的 Size 是 `00000040`，也就是启动代码本身的 64 个字节。8 和 64 跟链接脚本与启动代码那一页讲的三句伪指令是对得上的：`.section .text` 那一句是换段，它以前的两个 `.word` 留在了 `.vectors` 里，以后的指令全进了 `.text`。`.data` 和 `.bss` 的 Size 都是 0。剩下的 `.ARM.attributes` 是汇编器自己添的一小段，记着这段代码是按哪种内核汇编的，这一页咱们用不上它。

咱们第二条做的是编译，这回换成了 `g++`：

```bash
arm-none-eabi-g++ -c -mcpu=cortex-m3 -mthumb -ffreestanding -std=c++23 -Iinclude -o build/main.o src/arch/arm-cortex-m3/main.cpp
```

这一句里有两个开关是上一句没有的，我挑出来讲一下。`-std=c++23` 指定的是 C++ 的语言标准，`-ffreestanding` 的意思是这里没有标准库，而且底下也没有操作系统。其余几个开关的意思跟上一条一样。这一句也是什么都不打就过了。

咱们第三条做的是链接：

```bash
arm-none-eabi-ld -T src/machine/mps2-an385/linker.ld -o build/bootflint.elf build/bootstrap.o build/main.o
```

这一句咱们直接调链接器 `ld`，没有借 `g++` 的手。`-T` 后面跟的是链接脚本的路径，也就是命令里的 `linker.ld`，代码的地址、`_etext` 这些标记的值，都由链接脚本说了算。后面跟着的是两个目标文件，链接器在里面找到了 `boot_strap_main` 的定义，把启动代码里那个空着的地址填上了，交出来的就是 `build/bootflint.elf`。它是 ELF 格式的文件，除了机器码还带着符号表和各段的信息，待会儿用的几个工具读的就是这些。这一回 `main.o` 里的名字是对的，所以链接器什么都没说。

```bash
arm-none-eabi-size build/bootflint.elf
```

```text
   text	   data	    bss	    dec	    hex	filename
     92	      0	      0	     92	     5c	build/bootflint.elf
```

`size` 报的是几个段各占多少字节：代码占的算在 `text` 里，带初值的全局变量算在 `data` 里，不带初值的算在 `bss` 里，`dec` 是前三个加起来的十进制数，`hex` 是同一个数的十六进制写法，你看 92 换成十六进制正是 `5c`。我这次手工链接出来 `text` 是 92。用 CMake 构建的时候我这边出来的是 76，其实两边的开关不完全一样，差在哪我没有逐项核过，所以这里不给原因。你自己的数也可能跟 92、76 都不同。输出的最后一列是文件名，我这边写的是 `build/bootflint.elf`，你命令行里写的是什么，它就显示你写的那个。

```bash
arm-none-eabi-objdump -s -j .text --stop-address=8 build/bootflint.elf
```

```text
build/bootflint.elf:     file format elf32-littlearm

Contents of section .text:
 0000 00000120 09000000                    ... ....        
```

objdump 的三个开关我是这么用的：`-s` 把段里的字节原样打了出来，`-j .text` 的意思是只看 `.text` 这一段，`--stop-address=8` 的意思是看到地址 8 就停，所以输出里只有最前面的 8 个字节。

头一行里 `elf32-littlearm` 的 `little` 说的是小端，咱们读的时候字节要倒着来。我这次看到的头一个字，它的字节倒过来是 `0x20010000`，也就是栈顶的地址，第二个字的字节倒过来是 `0x00000009`，是 `Reset_Handler` 的地址 `0x8` 带上 Thumb 位。上面两个数跟[内存地图与复位那一刻](02-memory-map.md)那一页算出来的一模一样，咱们是头一回从自己链接出来的文件里读到它们。

```bash
arm-none-eabi-nm -n build/bootflint.elf
```

```text
00000008 T Reset_Handler
0000000e t CopyBytesOfData
0000001c t CleanBssStart
00000022 t ContinueClean
0000002c t BootStrap
00000030 t FailedFromMain
00000048 T boot_strap_main
00000054 T _etext
00000054 A _sidata
20000000 B _ebss
20000000 D _edata
20000000 B _sbss
20000000 D _sdata
20010000 B _estack
```

`nm` 列的是符号，`-n` 让它按地址从小到大排。我一行一行读的时候，看的是每行中间的字母，它说的是这个符号的性质，比如它是待在代码段里的，还是个没定义的。`T` 是在代码段里、别的文件也能用的符号，小写的 `t` 是同样在代码段里、但只在启动代码内部可见的标号。

`U` 是用到了却还没有定义的符号，而上面的输出里一个 `U` 都没有，说明启动代码要的东西全都找到了。还没链接的 `build/bootstrap.o` 里，`boot_strap_main` 的字母就是 `U`，你可以用 `arm-none-eabi-nm` 自己看一眼。

代码里的 `T`、`t`、`U` 我都对上了，剩下的 `A`、`D`、`B` 又是什么？`A` 表示一个不挂在任何段里的绝对值，这里是链接器给 `LOADADDR(.data)` 算出来的 `_sidata`。`LOADADDR(.data)` 是链接脚本里的一个写法，意思是取出 `.data` 的加载地址。

我这次链接出来，`_etext` 和 `_sidata` 的值是一样的 `00000054`，因为 `.data` 的加载地址就是 `_etext`。`D` 是 `.data` 段里的，`B` 是 `.bss` 段里的，四个标记的值都挤在 `20000000`，因为这两段现在都是空的，开头和结尾是同一个地址。最后 `_estack` 的值是 `20010000`，那是 RAM 的末端。

再回头看我关心的那几行。下面的地址都是我这次手工链接出来的，你那边的数可能不同。`Reset_Handler` 的地址是 `00000008`，紧跟在 8 个字节的向量表后面。中间五个小写的 `t` 是启动代码里的标号。我这次看到 `boot_strap_main` 在 `00000048`，名字是原封不动的 `boot_strap_main`，说明 `NO_MANGLING` 起了作用。`0x8` 加上启动代码的 `0x40` 个字节正好就是 `0x48`，跟刚才 `objdump -h` 里 `.text` 的大小对得上。函数后面紧跟的是 `_etext`，这次给出的地址是 `00000054`，一个空的函数也占了 12 个字节，里面装的是什么我没有去反汇编看。

```bash
arm-none-eabi-readelf -h build/bootflint.elf
```

```text
  Entry point address:               0x9
```

`readelf -h` 看的是 ELF 文件头，它打出来的有好几行，我只留了入口地址这一行。入口的值是 `0x9`，也就是 `Reset_Handler` 的地址带上 Thumb 位，跟向量表的第二个字是同一个数，它来自链接脚本里的 `ENTRY(Reset_Handler)`。这几个工具后面还有更细的用法，我放在了[亲眼核对那 8 个字节](07-verify.md)那一页。

这个 ELF 我也拿去 QEMU 里跑了一回，串口上什么都没有打出来，因为入口函数的函数体还是空的。跑它的命令、从 QEMU 里退出来的办法，是串口与第一行 hello world 那一页的事。

到这儿咱们亲手把构建走完了一遍。下一页咱们把刚才的三条命令交给 CMake，从我写的 [CMake 怎么分层](05-build-system.md)那一页接着走。
