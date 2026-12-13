---
title: "串口与第一行 hello world"
description: "把入口函数填满，让固件在 QEMU 的终端里打出 hello world，弄明白内存映射 IO 和 volatile 各管什么。"
chapter: 1
order: 6
platform: qemu
difficulty: beginner
language: c++23
tags:
  - uart
  - mmio
  - volatile
---

# 串口与第一行 hello world

这一页写给你的前提跟前面一样：你会 C 或 C++ 的基本语法，你在命令行里敲过命令，汇编、链接脚本和 CMake 你不需要会。咱们要动手的地方只有一个文件，就是入口函数所在的 `src/arch/arm-cortex-m3/main.cpp`。

上一页的 [CMake 怎么分层](05-build-system.md) 走完的时候，`cmake --build build` 已经能链出一个固件了，但是入口函数里面还空着，放进 QEMU 跑起来了也什么都不发生。这一页我把入口函数填满，咱们让固件从串口打出 `hello world`，然后咱们一起看着它跑起来。

## 为什么别的都还没动，就得有串口

我做别的以前都要把串口打通，这是我固定的头一件事。固件坏了就一声不吭，没有屏幕给你看，也没有文件给你写，它要是停在了半路，终端里就什么都没有，我连它停在哪一步都说不出来。串口是它跟外面唯一的联系，这一页咱们就让固件靠它发出第一行字。

串口的英文名叫 UART，中文的名字是通用异步收发器，名字你不用记，你只要知道它是一种外设。它干的事很朴素，就是用一根线把字节一个接一个地送出去，而线的另一头接着咱们跑 QEMU 的那个终端。

## UART0 的三个寄存器

咱们要跟串口说话，就得知道它的寄存器在哪。寄存器是外设里的小格子，每个格子有一个地址，你往里写一个数就是在给外设下命令，你读它就是在问外设现在的状态。

这块板子是 QEMU 里的 `mps2-an385`，它的 UART 寄存器从 `0x40004000` 起，每个 UART 占 `0x1000` 个地址。咱们在 [内存地图与复位那一刻](02-memory-map.md) 那一页里用 QEMU 监视器看过内存地图，这里我只取跟 UART 有关的头两行。

```text
      0000000040004000-0000000040004fff (prio 0, i/o): uart
      0000000040005000-0000000040005fff (prio 0, i/o): uart
```

头一行说的就是 UART0，它的范围从 `0x40004000` 到 `0x40004fff`，我把两头相减再加 1，得到的正好是 `0x1000` 个地址。紧跟着的一行是下一个 UART，大小也是一样的。行尾的 `i/o` 是 QEMU 给这一段地址打的标记，意思是背后住着的是外设。内存那些段在同一份清单里标的是 `ram`，我这里没有截进来。这一页咱们只碰头一行。

这块 UART 的型号是 ARM 的 CMSDK APB UART，咱们照它的寄存器布局来，这一页只碰最开头的三个。

| 寄存器 | 离 `0x40004000` 的偏移 | 这一页用到的位 |
|--------|------------------------|----------------|
| `DATA` | `0x00` | 往里写一个字节，UART 就把它发出去 |
| `STATE` | `0x04` | bit0 是发送缓冲满，1 表示缓冲里还压着一个字节没发走 |
| `CTRL` | `0x08` | bit0 是发送使能，写 1 才允许发送 |

表里我只列了发送要用到的位，接收和中断有关的位咱们用不上，所以没有列。

## 写一个地址就是写一个寄存器

寄存器有地址，CPU 读写这个地址就是在读写寄存器，这个做法的名字叫内存映射 IO，后面的 IO 就是输入输出的意思。咱们用不着哪条专门留给外设的指令，一句普通的赋值就够了。

麻烦在于地址在 C++ 里只是一个整数，你得把它变成指针，你才能在它前面写 `*` 去读写。入口函数里做这件事的是指着 `DATA` 的那一句，我把它单独拿出来，零件我一样一样讲清楚。

```cpp
    auto* const kData = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x00);
```

括号里的 `0x40004000U + 0x00` 是一个整数，基址加上 `DATA` 的偏移，末尾的 `U` 说明它是无符号的。外面的 `reinterpret_cast<volatile std::uint32_t*>` 意思是把这个整数当成一个地址，并且认定那个地址上住着一个 32 位的无符号整数。`reinterpret` 这个词的本意就是重新解释，编译器什么也不替你查，你说那里是什么它就信是什么。

类型里的 `volatile` 是我跟编译器说的一句话：这个位置的值会在它看不见的地方变，它每一次都得给我真的去读、真的去写，读到的不许攒着留到下回用。`std::uint32_t` 是 32 位的无符号整数，占的是 4 个字节，宽度正好跟寄存器的一样。最前面的 `auto* const` 说的是指针本身不许改，它初始化以后就只能指着这个寄存器了。

## 入口函数的全文

下面是 `src/arch/arm-cortex-m3/main.cpp` 现在的全文。代码里的注释是英文，我在正文里用中文讲它们的意思。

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
NO_MANGLING void boot_strap_main() {

    auto* const kData = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x00);
    auto* const kstate = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x04);
    auto* const kctrl = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x08);

    *kctrl = 0x1U; // enable the transmitter

    for (const char* p = "hello world\r\n"; *p != '\0'; ++p) {
        while ((*kstate & 0x1U) != 0U) {
            // transmit buffer is full, keep polling
        }
        *kData = static_cast<std::uint8_t>(*p);
    }

    while (true) {
        ;
    }
}
```

咱们从上往下看。文件开头的那段是注释块，再往下的两行是 `#include`，头一行指向的是 `bootflint/base/macro/help.h`，那是我在 [第一个 C++ 函数与第一次链接](04-first-function.md) 里建的，里面带着的 `NO_MANGLING` 宏，用处就是让入口函数的名字不被 C++ 改掉。后一行指向的是 `<cstdint>`，`std::uint32_t` 这些类型就是从它来的。

第 14 行的注释 `// Jumped from the bootstrap, specified no name mangling as` 到 `as` 就断了，后面没了。这是我写漏的一句，我一直没回来补。它想说的在前半句：这个函数是从启动代码跳进来的。

再往下是我写的三个指针，我让 `kData`、`kstate`、`kctrl` 分别指着 `DATA`、`STATE`、`CTRL`，括号里的偏移跟上面的表一行对一个。三个名字的大小写我起得并不统一，`kData` 的 `D` 大写，另外的两个全小写，我留着没改。三个指针我都给了 `volatile`，理由我留到后面拿反汇编讲。

`*kctrl = 0x1U; // enable the transmitter`，注释说的是打开发送器。这一句把 `CTRL` 整个寄存器写成了 1，所以 bit0 就是 1，其余的位全是 0。这一页咱们只发送，接收我用不着，所以我没有去管别的位。

`for` 那一行我是这样写的：`for (const char* p = "hello world\r\n"; *p != '\0'; ++p)`。要发的字我直接写在引号里，结尾的 `\0` 是字符串结束的标记，所以我只发到它前面为止。指针 `p` 是我从字符串的头一个字符上起步的，每发完一个我就让它往前走一格，走到 `\0` 也就停了。

每一轮循环里我做的是等发送缓冲空出来，然后我再把当前字符写进 `DATA`。等的那部分是 `while` 那一圈，`*kstate` 读出的是 `STATE`，`& 0x1U` 做的是按位与，我只留最低位，别的位我一概不看，我靠剩下的读数是不是 0 来判断缓冲满没满。缓冲满的时候循环体里只有一句注释，我在里面什么也没写，我只是叫它回头再读。像这样一遍一遍去查一个状态的做法，通行的叫法是忙等。

写的部分是 `*kData = static_cast<std::uint8_t>(*p);`，我把 `p` 指着的字符转成一个 0 到 255 的字节，写进了 `DATA`。按寄存器的定义，我这边把字节一写进去，发出去的活就归 UART 了。

## `volatile` 在管什么

我在讲零件的时候说过 `volatile` 是对编译器说的话，下面拿证据给你看。我用的工具是交叉工具链里的 `arm-none-eabi-objdump -d`，它把固件里的机器码翻回汇编指令，这个动作的名字叫反汇编。命令后面接的 `sed` 是个按行筛文本的小工具，我让它从 `boot_strap_main` 那一行起打，碰上头一个空行的时候才停。下面是带 `volatile` 的版本，也就是工程里现在的写法。

```bash
arm-none-eabi-objdump -d build/bootflint.elf | sed -n '/<boot_strap_main>:/,/^$/p'
```

```text
00000048 <boot_strap_main>:
  48:	f04f 2240 	mov.w	r2, #1073758208	@ 0x40004000
  4c:	2301      	movs	r3, #1
  4e:	2068      	movs	r0, #104	@ 0x68
  50:	4906      	ldr	r1, [pc, #24]	@ (6c <boot_strap_main+0x24>)
  52:	6093      	str	r3, [r2, #8]
  54:	f101 0c0d 	add.w	ip, r1, #13
  58:	6853      	ldr	r3, [r2, #4]
  5a:	07db      	lsls	r3, r3, #31
  5c:	d4fc      	bmi.n	58 <boot_strap_main+0x10>
  5e:	6010      	str	r0, [r2, #0]
  60:	f811 0f01 	ldrb.w	r0, [r1, #1]!
  64:	4561      	cmp	r1, ip
  66:	d1f7      	bne.n	58 <boot_strap_main+0x10>
  68:	e7fe      	b.n	68 <boot_strap_main+0x20>
  6a:	bf00      	nop
  6c:	00000070 	.word	0x00000070
  70:	6c6c6568 	.word	0x6c6c6568
  74:	6f77206f 	.word	0x6f77206f
  78:	0d646c72 	.word	0x0d646c72
  7c:	0000000a 	.word	0x0000000a
```

头一行是 objdump 报的函数名和它的起始地址，我这次是 `0x48`，你的多半不一样。往下的一行是一条指令，最左边一列是地址，中间的是机器码，右边才是人读的指令，`@` 后面是 objdump 替咱们加的备注。

咱们从上往下看。`48:` 那一行把 `1073758208` 装进了 `r2`，它的真身就是 `0x40004000`，备注里已经标出来了，`r2` 从这里起当的就是 UART 的基址。`52:` 的 `str r3, [r2, #8]` 是往基址加 8 的地方存一个数，对应的是 `*kctrl = 0x1U`，存进去的 `r3` 在 `4c:` 被设成了 1。

`58:` 到 `5c:` 的三行是那个 `while` 循环，`volatile` 管着的就是这里，我一行一行讲：

- `ldr r3, [r2, #4]`：读基址加 4 的那个地址，也就是读 `STATE`。
- `lsls r3, r3, #31`：把读到的值整个左移 31 位，最低位被挪到了最高位上。
- `bmi.n 58 <boot_strap_main+0x10>`：最高位是 1 的话，就跳回 `58`。

我把三行连起来读，看到的就是去读 `STATE`，再看它的 bit0，结果是 1 的话就回去重读一遍。源码里我跟 1 做按位与的那一步，在指令里找不到对应的一行，编译器拿左移 31 位顶替了它，我头一回看的时候也愣了一下。

`5e:` 的 `str r0, [r2, #0]` 是往基址加 0 的地址写，我拿它对着源码里的 `*kData = ...` 看，`r0` 里装着的正是当前要发的字符，开头 `4e:` 那一行装的 `104` 就是字母 `h` 的编码 `0x68`。

反汇编里还冒出来一个我没讲过的名字 `ip`，它也是内核里的一个寄存器，是 `r12` 的别名，编译器拿它存放的是临时值。开头 `54:` 那一行已经把结尾的地址算好放在了 `ip` 里，再往下的 `60:` 到 `66:` 是取下一个字符、比一比 `r1` 到没到 `ip`，没到的话就跳回 `58:`，所以每个字符发出去以前都要过一遍那三行等待。循环的形状跟源码不完全一样，编译器把取下一个字符挪到了循环的末尾，你对反汇编的时候别指望一行对一行。

再往下的 `68:` 我放到末尾那个循环那里讲。`6c:` 开始的几行已经不属于指令了，它们其实是数据。`0x70` 是字符串开头所在的地址，`50:` 那一行从 `6c:` 把它读进了 `r1`。

从 `0x70` 起 4 个字节 4 个字节地看，内存地图与复位那一刻那一页里讲过小端的读法，我照着它倒过来，`6c6c6568` 读出来的就是 `68 65 6c 6c`，而这 4 个字节正好是 `hell`，后面的依次是 `o wo`、`rld\r`，最后一个字里的 `0a` 是换行，剩下的 0 是字符串结尾和补齐。这段字符串是住在代码区的，原因是我让链接脚本把只读数据跟代码放进了同一个段，链接脚本的讲法在 [链接脚本与启动代码](03-vectors-and-startup.md)。

现在我把三个指针声明里的 `volatile` 去掉，别的一个字不动，重新编译了一遍，同一段就变成了下面这样：

```text
00000048 <boot_strap_main>:
  48:	f04f 2140 	mov.w	r1, #1073758208	@ 0x40004000
  4c:	f04f 0c01 	mov.w	ip, #1
  50:	2268      	movs	r2, #104	@ 0x68
  52:	4b05      	ldr	r3, [pc, #20]	@ (68 <boot_strap_main+0x20>)
  54:	f8c1 c008 	str.w	ip, [r1, #8]
  58:	f103 000d 	add.w	r0, r3, #13
  5c:	600a      	str	r2, [r1, #0]
  5e:	f813 2f01 	ldrb.w	r2, [r3, #1]!
  62:	4283      	cmp	r3, r0
  64:	d1fa      	bne.n	5c <boot_strap_main+0x14>
  66:	e7fe      	b.n	66 <boot_strap_main+0x1e>
```

寄存器的分工换了名字，基址这一回放在了 `r1`，当前字符放在了 `r2`，你别被这个绕到。看 `5c:` 到 `64:` 的循环，里面剩的只有往 `DATA` 写、取下一个字符和比结尾。读 `STATE`、左移、跳回去重读的那三行整段没了，连读一次的指令都没剩下。

在编译器的眼里，这个循环体是空的，我的代码里也没有任何一句去改 `*kstate`，所以它认为读多少回都是同一个结果，那一段等待就被它整个拿掉了。等我加上 `volatile`，编译器就不再把 `*kstate` 当成不会变的东西了，它这才把那三行留了下来。

`volatile` 管的只是编译器有没有照我的意思去访问，它不保证读到的值是什么，等的逻辑还得我自己写。

怪的地方在这里。两个版本我都敲了一遍 `cmake --build build --target run`，终端里出来的就都是这一行了：

```text
hello world
```

把等待整段拿掉了，13 个字节照样全发了出来。我的解释是 QEMU 里的这块 UART 模型一被写入 `DATA` 就把字节取走了，所以发送缓冲从来没满过，那三行等待虽然是我每回都要执行的，可真正跳回去重读的回数是零。QEMU 里这个模型内部怎么写的，我没读过它的源码，我没有另放计数器去数循环到底转了几回，所以这句是我推出来的。能直接看到的只有一件事：在 QEMU 里跑的时候，咱们等不等，输出都是一样的。

换到真正的开发板上，我预期情况会不一样。字节是按波特率一位一位发出去的，波特率说的是串口每秒发多少位，发完一个字节是要花时间的，这段时间里你接着往 `DATA` 写，发送缓冲就是满的，那三行等待到那时候就真正有活干了。这一点我没在真正的开发板上试过，这一页说的全是 QEMU 里的事。

## 回车和换行

字符串的末尾我直接写了 `\r\n`。`\r` 指的是回车，让光标回到这一行的开头，`\n` 指的是换行，它负责的是让光标下移一行，我把回车和换行一起发，终端才会落到下一行的开头。只发 `\n` 的话，光标下移了却停在原来那一列，后面的字接着上一行结束的地方往右排。

固件里确实是带着回车的，反汇编里 `78:` 那一行的 `0d646c72` 倒过来读是 `rld\r`，末尾的 `\r` 就是它。可终端收到回车以后直接把光标挪了，回车本身它是不画的，所以你看到的只是干干净净的 `hello world`。

你想亲眼看到它的话，你可以把输出交给 `cat -A`，这个工具会把看不见的字符都画出来。我用的命令跟构建文件里 `run` 目标背后的 QEMU 命令是同一条，固件的路径我写成了相对的，末尾又多接了一节 `cat -A`：

```bash
qemu-system-arm -M mps2-an385 -cpu cortex-m3 -nographic -kernel build/bootflint.elf | cat -A
```

```text
hello world^M$
```

`^M` 是 `cat -A` 给回车画的记号，行尾的 `$` 标的是换行所在的地方，你数一数就能对上字符串末尾的 `\r\n`。QEMU 在这个命令里同样是不自己退出的。

## 我犯过的错：改名没改全

这段代码里的三个指针是我敲的，名字里的 k 是我给常量用的前缀。改名的时候我有一处没改到：声明那一行已经叫 `kData` 了，循环体里往 `DATA` 写的那一句还留着老名字 `data`。我拿改漏以后的那一版敲了构建命令，输出里编译器报的是这几行。

```bash
cmake --build build
```

```text
<工程根目录>/src/arch/arm-cortex-m3/main.cpp: In function 'void boot_strap_main()':
<工程根目录>/src/arch/arm-cortex-m3/main.cpp:27:10: error: 'data' was not declared in this scope
   27 |         *data = static_cast<std::uint8_t>(*p);
      |          ^~~~
<工程根目录>/src/arch/arm-cortex-m3/main.cpp:17:17: warning: unused variable 'kData' [-Wunused-variable]
   17 |     auto* const kData = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x00);
      |                 ^~~~~
```

最前面的路径开头是 `<工程根目录>`，这是我替你写的占位，它站的位置是你自己电脑上的工程根目录，也就是 `CMakeLists.txt` 所在的那一层，你看到的会是你的路径。输出我只截了编译器报的几行。每条报错底下带 `^` 的那一行是编译器画的记号，指着它说到的那个名字。

编译器其实一口气给了我两条线索。`27:10` 给的是错误，意思是第 27 行用到了 `data`，可这个名字我从来没有声明过。`17:17` 给的是提醒，意思是 `kData` 声明了却没有人用。我把两条放在一起，问题自己就浮出来了：该改的地方没有改。方括号里的 `-Wunused-variable` 是 `17:17` 那个提醒的名字，它是 `-Wall` 带进来的，上一页挂上的 `bootflint::warnings` 里就有 `-Wall`。把第 27 行的 `data` 改成 `kData`，两条就一起消失了，构建也就能往下走了。

## 末尾那个不返回的循环

入口函数的最后是 `while (true) { ; }`，循环体里我只放了一个分号，别的什么都没有。我留着它是有意的。启动代码 `bootstrap.s` 的末尾是 `bl boot_strap_main`，跳进入口函数的同时，它把回来的地址记在了 `lr` 寄存器里。入口函数要是执行到了最后一行，返回是 C++ 替它生成的，回到 `bl` 的下一句，那是一个叫 `FailedFromMain` 的标号，底下我只写了一句 `b FailedFromMain`，它的意思就是跳回自己。

所以入口函数真返回了，固件倒是不会停，只是挪进了一个看不见的循环，读代码的人找不到它停在哪。我宁愿让它停在明处，停在入口函数自己的最后。反汇编里 `68:` 那一行的 `b.n 68` 跳回它自己，说的就是它，我拿着反汇编一眼就能看到程序停在哪一句。

## 终端里的 hello world

代码到这里就齐了，咱们可以点火了，头一步是熟悉的构建：

```bash
cmake --build build
```

`cmake --build build` 自己是不动手的，它叫来干活的构建工具叫 `make`，下面这些行都是 make 打的。我这回是从干净的构建目录做的，所以汇编、编译、链接都从头来了一遍。你的构建目录要是不是全新的，头几行会跟我不同。

```text
[ 25%] Building ASM object CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/bootstrap.s.obj
[ 50%] Building CXX object CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/main.cpp.obj
[ 75%] Linking CXX executable bootflint.elf
[ 75%] Built target bootflint.elf
[100%] Generating bootflint.bin
   text	   data	    bss	    dec	    hex	filename
    128	      0	      0	    128	     80	<工程根目录>/build/bootflint.elf
[100%] Built target binary
```

`size` 是交叉工具链里报大小的工具，构建完它跟着自动跑了一遍，报的就是上面那两行。`text` 那一列我这次是 128，上一页入口函数空着的时候是 76，多出来的 52 个字节就是入口函数的指令加上那串字符。`data` 和 `bss` 我这边还是 0。

最后一列是固件的路径，开头的 `<工程根目录>` 就是前面交代过的占位，你看到的会是你电脑上的完整路径。这些数都是这一版代码这一次构建出来的，你的工具链跟我不同的话，数也就不一样了。

`text` 里的 128 个字节，我在文件里也核对过，是对得上的：

```bash
ls -l build/bootflint.bin
```

```text
-rwxr-xr-x 1 charliechen charliechen 128 Dec 11 20:17 build/bootflint.bin
```

`data` 和 `bss` 我这边都是 0，要从 `bootflint.elf` 里抽出来放进代码区的只有 `text` 这些字节。`objcopy` 是负责把纯字节抽出来的工具，它交出来的 `bootflint.bin`，我这次看也是 128 个字节。这一行里的权限、属主和日期跟着机器和构建时间变，你看到的会不一样，我只看字节数和文件名。这个文件最前面的 8 个字节长什么样，我留到紧接着的下一页再带你看。

构建好了以后，咱们就可以运行了：

```bash
cmake --build build --target run
```

```text
[100%] Built target bootflint.elf
hello world
qemu-system-arm: terminating on signal 15 from pid 117 (/usr/sbin/make)
make[2]: *** [CMakeFiles/Makefile2:155: CMakeFiles/run.dir/all] Terminated
make[1]: *** [CMakeFiles/Makefile2:162: CMakeFiles/run.dir/rule] Terminated
make: *** [Makefile:150: run] Terminated
```

第一行是 make 在动身以前确认固件是最新的。第二行 `hello world` 就是固件从串口发出来的，我这一次看到它后面其实还跟着一个回车符和一个换行符。

后面四行我解释一下，它们是 QEMU 被结束掉以后 make 报的，跟固件本身是没有关系的。`signal 15` 的意思是终止信号，`117` 是 make 在我电脑上的进程号，进程号就是系统给正在跑的程序编的号。`Makefile2` 是 CMake 生成在构建目录里的规则文件，它后面的行号也是这一回的数，你那边的这几行多半不长这样。

固件打完这一行就停在了末尾那个循环里，QEMU 是不会自己退出的，终端看上去像卡住了，其实没卡。你要退出的话就按住 Ctrl+A 再松开，松了以后再按一下 X。`run` 目标里的 `-nographic` 默认把串口和 QEMU 监视器复用在同一个终端上，这一组按键是它约定的退出方式，写在了 QEMU 文档讲[多路复用字符设备](https://www.qemu.org/docs/master/system/mux-chardev.html)的那一页。

到这里终端里有了第一行字，可它只是固件自己报的。前面咱们看过那 8 个字节的样子，这一版固件自己开头的那 8 个字节，咱们还没有对着符号和地址核过。下一页咱们去 [亲眼核对那 8 个字节](07-verify.md)。
