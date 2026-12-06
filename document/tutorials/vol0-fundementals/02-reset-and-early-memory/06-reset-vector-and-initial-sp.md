---
title: "06 · Cortex-M 的复位向量、入口地址和初始栈指针"
description: "从 bootflint 的向量表和链接脚本读起，看地址 0 处的两个字怎样定下初始栈指针和复位向量，再到 QEMU 探针里核对进 `Reset_Handler` 那一刻的 `sp`。"
chapter: 2
order: 6
platform: cortex-m
difficulty: beginner
language: asm
tags:
  - reset-vector
  - vector-table
  - cortex-m3
  - linker-script
---

# Cortex-M 的复位向量、入口地址和初始栈指针

本篇接着咱们读过的[上电、软件复位与看门狗复位：哪些状态需要重新查](05-reset-causes.md)往下走，那一篇把复位原因的文字读了出来，本篇退回到复位发生的那一刻。手边要有 bootflint（咱们自己在写的启动程序）的工作副本，仓库根停住的提交是 `0e4010541b8c`，而本篇引到的 `src/startup.S`、`src/linker.ld` 和 `CMakeLists.txt` 在 git 里还没有被跟踪，所以提交号只能定位仓库，管不到这几个文件的版本。

咱们走的路径从地址 0 处的两个字开始，到处理器跳进 `Reset_Handler` 的那一刻为止。笔者在 QEMU 里搭了一个探针程序，探针是为量地址 0 的两个字另写的一份最小固件，用的链接脚本和仓库根的 `src/linker.ld` 相同，量的对象有两个，一个是编出来的 ELF（带地址信息的可执行文件格式），另一个是运行时的栈指针。中间能核的部分量了一遍，没核到的部分留到最后一节去说。

## 起点：地址 0 处的两个字

咱们从 ARMv7-M 架构参考手册的约定说起。Cortex-M3 复位时硬件从向量表（程序最前面按固定顺序排地址的一张表，每格放一个 32 位的字）取的东西只有两个，地址 0 处的第 0 字和第 1 字，第 0 字装进了 `MSP`，而第 1 字本身就是复位向量，硬件把它装进了程序计数器（`PC`），处理器就从它指向的位置取第一条指令了。`MSP` 是 Cortex-M 里主栈指针寄存器的名字，汇编里写它的时候用 `sp`，复位后它存的就是栈指针的初值。这两步的出处是 ARMv7-M 架构参考手册，笔者在 bootflint 的源码里核不到，源码能证明的只是它往两个字里放了什么。

咱们在本册里都从 0 开始数，所以下面说的第 0 字、第 1 字，指的就是表里最前面的两格。

标题里的入口地址说的是 `Reset_Handler` 的地址，`nm` 给它的是 0x8。笔者在表里读到的第 1 字是 0x9，硬件装进 `PC` 的是这个 0x9，两者差在 0x9 最低位的那个 1 上。按 ARMv7-M 架构参考手册的说法，那个 1 表示的只是从 Thumb 态开始，取第一条指令的位置才是 0x8。

栈指针是函数调用时临时数据存放的位置，笔者得让它有个能用的值，不然第一条指令跑起来的时候，压栈就没有地方去了。bootflint 把初值定在了 RAM 的高地址一头，栈是从那里往低地址长的，所以链接脚本里给栈指针初值起的名字 `_estack` 指的就是栈顶。

ARMv7-M 架构参考手册里写着的约定是复位时向量表偏移寄存器（`VTOR`，告诉处理器向量表放在哪个地址的寄存器）的值是 0，所以处理器按 0 找表，这一步咱们没有直接量到。bootflint 把 FLASH 区定在了 0x00000000。链接脚本开头的注释写着原因，Cortex-M3 复位时取的是 0x00000000 处的栈指针初值和复位向量，所以 FLASH 区从那里开始。

## `src/startup.S` 开头的两个字

bootflint 的向量表没有别的来源，咱们打开 [`src/startup.S`](../../../../src/startup.S) 就能看到，文件第 12 到 14 行就是它的全部。汇编器在第 12 行开了名叫 `.vectors` 的输入节，输入节是源文件里用 `.section` 开出来的节，第 13 行和第 14 行各放一个 32 位的字。链接脚本把输入节收进了输出节，输出节指的是链接脚本里最终排进 ELF 的节，而一个输出节可以装下多个输入节。

```asm
.section .vectors, "a"
.word _estack          /* 第 0 字:MSP 初值,由链接脚本给到 RAM 顶 */
.word Reset_Handler    /* 第 1 字:复位向量,.thumb_func 保证 bit0 为 1(Thumb 态) */

.section .text
.thumb_func
.global Reset_Handler
Reset_Handler:
```

汇编器让 `.word _estack`（第 13 行）把符号 `_estack` 的值写进去，`.word Reset_Handler`（第 14 行）把标签 `Reset_Handler` 的地址写进去，笔者对着表核过两个格子。两个值的来历要等链接脚本算完才定下来，汇编器在这里只留下了两个占位。

`.thumb_func` 标在了 `Reset_Handler` 前面，汇编器因此给标签的地址记上 Thumb 位（bit0），也就是最低位上的 1。笔者拿 `nm` 读到的 `Reset_Handler` 地址 0x8 和表里存的 0x9 相减，差正好是 1 的那个比特，咱们把它归到 `.thumb_func` 头上。

汇编文件靠 `.section .text`（第 16 行）把后面的代码放进代码节，靠第 18 行的 `.global` 让 `Reset_Handler` 这个符号在链接时变得可见。汇编文件里的标签默认只在文件内可见，咱们加了 `.global` 才能让链接脚本的 `ENTRY` 和向量表引用到它。

## 链接脚本把 `.vectors` 放在地址 0，把 `_estack` 定在 RAM 末尾

链接脚本 [`src/linker.ld`](../../../../src/linker.ld) 用 `MEMORY` 定下了每个节落到哪块内存，也算出几个符号的值。它在第 13 行和第 14 行划出了两块内存，笔者读出来的是 FLASH 的起点 0x00000000、长度 4M，RAM 的起点 0x20000000、长度 64K。

```ld
ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}

SECTIONS
{
  .text :
  {
    KEEP(*(.vectors))
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
    _etext = .;
  } > FLASH
```

链接脚本在 `src/linker.ld` 第 19 到 26 行定义了输出节 `.text`，把 `KEEP(*(.vectors))` 排在节里的头一项，后面跟着的是 `.text*` 和 `.rodata*`，整个 `.text` 又由第 26 行的 `> FLASH` 放进 FLASH 区。咱们把两层顺序叠起来算一下：`.text` 是 FLASH 里的头一个输出节，起点是 0x00000000 的那块，`.vectors` 又是 `.text` 里的头一项，偏移是 0 的那一项，两个 0 加在了一起，`.vectors` 的起始地址就落在了 0x00000000。

咱们再往下想一步，万一 `.text` 前面插进了别的输出节，地址 0 处就不是向量表了，链接脚本里是没有别的安排能保住这个顺序的。

`KEEP` 的意思是这个节就算没人引用也别丢掉，和链接选项里的 `-Wl,--gc-sections` 配在一起才保得住向量表。`ENTRY(Reset_Handler)` 的位置在 `src/linker.ld` 第 9 行，它写的只是 ELF 头里的入口字段，改不了向量表里的第 1 字。`KEEP` 和 `ENTRY` 的含义都出自 ld 手册，笔者读的 `src/linker.ld` 注释里没有写 `KEEP` 保住的节和 `ENTRY` 写的入口字段之间的关系。

```ld
_estack = ORIGIN(RAM) + LENGTH(RAM);
```

`src/linker.ld` 第 48 行的赋值把 `_estack` 定成 RAM 的起点加长度，笔者算出来的值是 0x20010000。`_estack` 是链接器算出来的符号，本身没有对应的存储单元，表里放的是它的值。复位时硬件把表里放 `_estack` 的格子装进了 `MSP`，栈是从 0x20010000 往低地址长的。

## CMake 把启动汇编编进去，并定下 Cortex-M3

咱们看 [`CMakeLists.txt`](../../../../CMakeLists.txt)，它第 12 行把 `src/startup.S` 列进了 `bootflint.elf` 的源文件，第 9 行的 `project(bootflint C ASM)` 声明了这个工程要编汇编。缺了它，CMake 不会拿汇编器去处理扩展名是 `.S` 的文件。

```cmake
target_compile_options(bootflint.elf PRIVATE
  -mcpu=cortex-m3 -mthumb -std=c17 -O2 -g3
  -Wall -Wextra -ffreestanding
  -ffunction-sections -fdata-sections
)

target_link_options(bootflint.elf PRIVATE
  -mcpu=cortex-m3 -mthumb -nostdlib
  -T ${CMAKE_CURRENT_SOURCE_DIR}/src/linker.ld
  -Wl,--gc-sections
```

CMake 在 `CMakeLists.txt` 第 20 行和第 26 行都把 `-mcpu=cortex-m3 -mthumb` 传了下去，笔者把两处对了一遍，编译和链接两头因此都按 Cortex-M3 的指令集走。第 27 行的 `-T ${CMAKE_CURRENT_SOURCE_DIR}/src/linker.ld` 指定的是链接脚本，向量表本身是写在 `src/startup.S` 里的，链接脚本只负责把它的 `.vectors` 节排进 `.text`。

编译选项定下来了以后，链接选项里笔者还读到一条 `-nostdlib`（`CMakeLists.txt` 第 26 行），笔者读到它的意思是不链 C 运行时（工具链自带的一小段初始化代码），`Reset_Handler` 里也就没有现成的初始化代码可用，向量表、栈指针的初值和 `.data` 的搬运都得自己写。

`${CMAKE_CURRENT_SOURCE_DIR}` 是 CMake 里指当前 `CMakeLists.txt` 所在目录的变量，链接脚本的路径因此不依赖构建时所在的目录。笔者没有跑过仓库根的构建，变量展开的结果没核到。

## 在 QEMU 里核对地址 0 的两个字

代码贴出来只是纸面上的安排，字到底写成了什么样，要看编出来的 ELF。笔者在 `/tmp` 下搭了一个探针程序，它的链接脚本和仓库根的 `src/linker.ld` 用 `diff` 比过，比出来的结果是两边字节相同，探针自己的启动文件开头也和仓库里的版本一致。

`arm-none-eabi-objdump -s -j .text --stop-address=8 /tmp/vol0-06/review/probe/build/probe.elf` 命令读的是 ELF 开头八个字节，输出里的 `00000120 09000000` 分成前后两组，而每一组都是四个字节。小端的存法是把低字节放在低地址，笔者把前四个字节按小端读回来是 0x20010000，后四个字节读回来的是 0x00000009。两个数放在一起说明表里的两个字就是 `_estack` 的值和 `Reset_Handler` 加 1。

`arm-none-eabi-nm -n` 把 ELF 里的符号按地址从小到大排了一遍，笔者要用的是排出来的第一行 `Reset_Handler` 和末尾几行的链接符号。

```text
00000008 T Reset_Handler
00000060 T probe_tx_waits
0000006c T uart_init
0000007c T uart_putc
000000a0 T uart_puts
000000f0 t show
00000138 T main
000003c8 T _etext
000003c8 A _sidata
20000000 D _sdata
20000000 D g_probe
20000004 D _edata
20000004 B _sbss
20000004 B g_tx_waits
20000008 B g_initial_sp
2000000c B g_before_ram
20000010 B _ebss
20010000 B _estack
```

开头几行是探针和串口的函数。笔者从输出里核到 `_estack` 的值是 0x20010000，`Reset_Handler` 的地址读到在 0x8，`_etext` 和 `_sidata` 的值读到都在 0x3c8，`_sdata` 的值读到在 0x20000000。`_etext` 是 `.text` 结束处的符号，`.data` 的初值就装载在这里，`_sidata` 是 `.data` 的初值在 Flash 里的起始地址，`_sdata` 是它搬进 RAM 以后的落点，`.data` 和 `.bss` 是链接脚本里分别放有初值和没初值的全局变量的两个输出节。把两个数和表对了一下，咱们算出第 0 字就是 `_estack` 的值，第 1 字等于 `Reset_Handler` 的地址 0x8 加 1，也就是 0x9 的那个字。`Reset_Handler` 排在 `.text` 里 0x8 的位置，正好在八个字节的向量表后面，最低位上的 1 是 Thumb 位，它的出处是 ARMv7-M 架构参考手册，最后一节笔者列着。

咱们算出 `_etext` 和 `_sidata` 的值都落在 0x3c8，再去 `src/linker.ld` 第 28 行找到了原因，`.data : AT (_etext)` 把两者接在了一起。本篇只用到这个地址，`.data` 怎么搬归[启动代码怎样复制 .data 和清零 .bss，何时能用全局变量](../03-from-asm-to-c-and-cpp/11-data-copy-and-bss-zero.md)的那一篇讲。

咱们把地址 0 的两个字对上以后还不够，硬件到底把第 0 字装进了 `MSP` 没有，得在运行的时候看。探针的 `probe/startup.S` 在 `Reset_Handler` 里加了几行（第 36 到 42 行，下面块首的 `4:` 是汇编里的本地标号，行号笔者写在块外），把当时的 `sp` 存进一个全局变量，等进了 `main` 再打出来。

```asm
4:  ldr r0, =g_before_ram
    str r4, [r0]
    ldr r0, =g_initial_sp
    mov r1, sp
    str r1, [r0]
    bl main
    b .
```

探针在进 `main` 以前抄了一份栈指针，`probe/startup.S` 第 39 行的 `mov r1, sp` 把栈指针寄存器复制给了 `r1`，第 40 行把 `r1` 存进了 `g_initial_sp`，到第 41 行才用 `bl main` 进了 C。笔者顺着这三行指令数下去，`sp` 的值从进 `Reset_Handler` 到进 `main` 之间只被抄了一份，没有哪一行改动了它。`sp` 是 CPU 里存着栈现在用到哪的寄存器，也就是前面说过的 `MSP`，`mov` 只是把它的值抄了一份出来，没有改动它的值。

抄下来的值要打出来才能看，探针的 `probe/probe.c` 里 `main` 把两个数打出来，第 46 行打印链接符号 `_estack` 的值，第 47 行打印存下来的 `g_initial_sp`。笔者在 QEMU 里跑出来的两行都是 `0x20010000`，跑的命令是 `sh /tmp/vol0-06/review/probe/run.sh run`。

```text
  _estack (linker symbol) = 0x20010000
  initial sp before main = 0x20010000
```

探针的 `probe/startup.S` 第 19 到 40 行里没有一条写入或改动 `sp` 的指令，笔者只读到 `ldr`、`str`、`cmp`、`bcs`、`b`、`mov` 和 `movs` 这几类。仓库根的 `src/startup.S` 第 19 到 39 行也是同样的几类指令加一个 `bl`，笔者逐条数了一遍，里面没有写入或改动 `sp` 的指令，所以进 `Reset_Handler` 那一刻的栈指针就是 0x20010000。

笔者让探针量的是进 `main` 以前的 `sp`，复位到 `Reset_Handler` 之间的几步是没有直接量过的。因为从 `Reset_Handler` 到 `main` 这一段里没有咱们写的指令写入或改动 `sp`，这个值在进 `Reset_Handler` 时就已经有了。硬件从地址 0 取第 0 字装进 `MSP` 的动作，探针是量不到的，这个动作的出处还是 ARMv7-M 架构参考手册。

`run.sh` 第 16 到 19 行写的是构建命令，笔者读到它用的是 `arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb`，链接脚本用的还是 `src/linker.ld`。编出来的 ELF 放在 `/tmp` 下，仓库里是没有新建或者改动过任何文件的。

## 走不通的时候：`main` 返回和一条没有代码分支的路

带着不该发生意味的分支只有一处，它落在 `Reset_Handler` 之后、本篇终点以外的地方，咱们找到它的位置在 `src/startup.S` 第 37 到 39 行。`bl main` 返回了以后，第 39 行的 `b .` 跳回自己，处理器就停在了那里。

```asm
4:  bl main
    /* main 不该返回。真返回了就停在这里,免得 CPU 继续执行后面的无关内容 */
    b .
```

`main` 返回以后的走法笔者按代码推了一遍，返回以后落到的是第 39 行的 `b .`，它跳回的是自己这一行，处理器就停在了那里。

从地址 0 读两个字到开始执行 `Reset_Handler` 的中间，没有咱们写的指令，咱们也找不到 `if` 或者返回值，所以整段没有代码一级的失败分支。第 1 字填错了会怎样，比如 Thumb 位是 0 或者指向一个不存在的地址，那是处理器层面的后果，源码里是看不到的，笔者没有量过，只能把它记成待核的项。

## 对照：RT-Thread 的栈起点放在单独一节

咱们在 RT-Thread（一个开源的实时操作系统）的链接脚本里，和前面 bootflint 的链接脚本一样，也把向量表节排在了 `.text` 开头。Blue Pill 是一块用 STM32F103 芯片的小开发板，它的板级文件里写着 `ENTRY(Reset_Handler)` 和 `KEEP(*(.isr_vector))`。文件位置是提交 `b3e0697cd21d` 下的 `bsp/stm32/stm32f103-blue-pill/board/linker_scripts/link.lds` 第 6 到 15 行和第 23 行。内存大小默认取 `link.lds` 第 6 到 7 行的 128k 和 20k，`bsp/stm32/stm32f103-blue-pill/rtconfig.py` 第 60 行那段 `--defsym=_ROM_SIZE=32k,--defsym=_RAM_SIZE=10k` 只在 `SOC_STM32F103C6` 的配置下生效，而 Blue Pill 的 `rtconfig.h` 第 4 行写的是 `SOC_STM32F103C8`，所以笔者按默认值读。

```ld
_ROM_SIZE = DEFINED(_ROM_SIZE) ? _ROM_SIZE : 128k;
_RAM_SIZE = DEFINED(_RAM_SIZE) ? _RAM_SIZE : 20k;

MEMORY
{
    ROM (rx) : ORIGIN = 0x08000000, LENGTH = _ROM_SIZE
    RAM (rw) : ORIGIN = 0x20000000, LENGTH = _RAM_SIZE
}
ENTRY(Reset_Handler)
_system_stack_size = 0x400;
```

`link.lds` 第 14 行的 `ENTRY(Reset_Handler)` 和 bootflint 写的是同一句，咱们再把第 11 行的 ROM 起点读出来是 0x08000000，和地址 0 之间隔着一段距离。第 23 行的 `KEEP(*(.isr_vector))` 把向量表节放进了 `.text` 开头，节名从 `.vectors` 换成了 `.isr_vector`。

```ld
    .stack (NOLOAD) :
    {
        . = ALIGN(8);
        _sstack = .;
        . = . + _system_stack_size;
        . = ALIGN(8);
        _estack = .;
    } >RAM
```

RT-Thread 的 `_estack` 不是 RAM 的末尾，`link.lds` 第 96 到 103 行专门开了一个 `.stack` 输出节，咱们拿两头的 `_sstack` 和 `_estack` 一减，在 RAM 里留出的是 0x400 字节，节的末尾才是 `_estack`。`_system_stack_size` 的值写在 `link.lds` 第 15 行，bootflint 里没有单独的一节，栈的起点直接取 RAM 末尾。

`.isr_vector` 节里的 `.word` 定义在这个工作副本里没有找到，STM32 的启动文件由芯片厂商的代码生成工具产出，不在 RT-Thread 的仓库里。向量表内容笔者没核到，能核的只是链接脚本把节名和位置安排好了。

咱们把两个链接脚本摆在一起看，向量表都放在 `.text` 的开头，`_estack` 的算法却不同。bootflint 里栈的起点就是 RAM 末尾，RT-Thread 留了 0x400 字节的 `.stack` 节，栈的起点离 RAM 末尾还差一段。

## 终点与交接：进 `Reset_Handler` 那一刻

咱们走到 `Reset_Handler` 第 19 行开始执行，处理器已经能从地址 0 拿到栈指针，接下来要取的第一条指令在第 21 行。那一刻能核到的状态有四样。`sp` 的值等于 0x20010000。笔者用 `objdump` 从 ELF 里读到的地址 0 处开头八字节是 `00000120 09000000`，而运行时没有哪条指令去改过它们。`Reset_Handler` 的位置在 0x8。

咱们沿着整条路读下来，硬件读了地址 0 的两个字，把一个装进了 `MSP`，按另一个跳到了 `Reset_Handler`。内存里的内容没有变，`.data` 的初值还留在 Flash 里，`nm` 给出的 `_sidata` 在 0x3c8，`_sdata` 的位置是 0x20000000，`.bss` 也还是没有清零的状态。

笔者数了数，这里留下的东西不多，`sp` 已经有了值，`.data` 和 `.bss` 还是原来的样子，下一条要执行的指令是第 21 行的 `ldr r0, =_sidata`。搬运和清零笔者归到讲 `.data` 复制和 `.bss` 清零的那一篇讲，本篇读到了第 19 行。

ELF 是链接器排好的文件，里面带着每个字节的地址说明，咱们知道真正跑起来的时候，处理器复位时从向量表第 1 字取 `Reset_Handler` 的地址并跳过去，之后只按地址取指令。只要向量表里的值和内存里的字节一致，处理器就不需要知道 ELF 头或者符号表的存在，链接脚本和汇编器做出来的结果，在处理器那里只是两个 32 位的字。

探针还读到了 `RAM at g_probe BEFORE copy = 0x00000000`，这是 QEMU 里笔者读到的 `g_probe` 那几个字节的初值。真正的开发板上电以后 RAM 里的内容是什么，笔者没有核过，不能把它当成到处都成立的说法。搬运代码在真正的开发板上会不会碰到非零的初值，这个问题的答案也在讲 `.data` 复制和 `.bss` 清零的那一篇里，笔者在本篇只把状态停在这里。

## 证据等级与待验证项

本篇的证据等级是只看了源码，运行方面的结果是在 QEMU 里观察到，QEMU 里的板子是 `mps2-an385`，CPU 型号传的是 `-cpu cortex-m3`。笔者没有在开发板上观察到，也没有构建过仓库根的 `bootflint.elf`，探针编出来的 ELF 与仓库根文件的关系靠 `diff` 和开头几行的比对推出来。

- ARMv7-M 架构参考手册规定复位时硬件把第 0 字装进 `MSP`、把第 1 字装进 `PC`，本篇只量到进 `main` 以前的 `sp`，从地址 0 取值的动作没有直接量到。
- Thumb 位（bit0）的出处是 ARMv7-M 架构参考手册对 `BX` 指令的说明，`.thumb_func` 的作用出自 GNU as 手册，`src/startup.S` 里的注释只写了 `.thumb_func` 让 bit0 为 1。
- 向量表落在地址 0 靠的是复位时 `VTOR` 的值为 0，出处是 ARMv7-M 架构参考手册，QEMU 把 0x00000000 映射到哪块存储，笔者没核到。
- `ENTRY` 与 `KEEP` 的含义出自 ld 手册，`src/linker.ld` 的注释只写了内存布局。
- bootflint 的 `src/startup.S`、`src/linker.ld`、`CMakeLists.txt` 在 git 里没有被跟踪，提交号定不住它们的版本。
- 探针的 `run.sh` 第 24 行用 `timeout 3` 包住 QEMU，固件在 `main` 的死循环里不出来，退出码 124 是超时收掉进程的结果，不是出错。
- 第 1 字填错（Thumb 位为 0、指向一个不存在的地址）的后果没有验证，本篇没有量过。
- RT-Thread 的 `.isr_vector` 节内容不在工作副本里，STM32 的启动文件由芯片厂商的工具生成，向量表本身笔者没核到。

咱们下一篇的题目是[片内启动 ROM、传统 BIOS 与 UEFI 固件怎样选下一段](07-how-firmware-picks-the-next-stage.md)，那一篇从芯片固件（芯片或主板出厂时已经在里面的头一段程序，片内启动 ROM、传统 BIOS、UEFI 固件都算）一侧接着问的是下一个问题，芯片里改不了的启动 ROM 和主板上的 BIOS、UEFI 固件，选中下一段程序的依据是什么。本篇停在处理器刚开始执行 `Reset_Handler` 的那一刻，下一篇要回答的是第 1 字这个值由谁安排。

芯片固件一侧没有源码可读的地方，能读的只有手册，笔者把这个限制留到下一篇去说。bootflint 的路径停在了 `Reset_Handler`，咱们看到它和芯片固件的连接处就在地址 0 的两个字上。
