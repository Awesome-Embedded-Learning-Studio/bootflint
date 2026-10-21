---
title: 03 · 链接脚本与启动代码
description: "用 linker.ld 把向量表和代码摆进 0x0,用三十行汇编把 C 的世界搭起来:.data 从 Flash 搬进 RAM、.bss 清零、跳进 main。"
chapter: 1
order: 3
platform: qemu
difficulty: beginner
language: c11
tags:
  - linker-script
  - startup
  - assembly
---

# 链接脚本与启动代码

## 链接脚本:告诉链接器内存长什么样

咱们写普通程序时从不操心"变量住在哪个地址",因为链接脚本被工具链默认包办了。裸机世界没人替咱们包办,内存地图得自己交给链接器。`src/linker.ld` 全文如下,咱们逐段读:

```ld
ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
```

`MEMORY` 就是上一节那张地图的机器可读版。`ENTRY(Reset_Handler)` 声明整个程序的入口符号,QEMU 加载 ELF 时会用到它。

```ld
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

`.text` 段住 FLASH,而且第一个塞进去的是 `.vectors` 输入段——`KEEP` 的意思是:就算链接器开着"裁掉没被引用的段"(`--gc-sections`,`CMakeLists.txt` 里能见到),向量表也不许被裁。道理很直白:向量表不被任何代码"引用",但复位硬件要读它,链接器看不出来这层关系,咱们得替它担保。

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

`.data` 是本章最有讲头的一段。您写的 `int counter = 42;` 这种带初值的全局变量就住这,注意 `AT (_etext)`:它声明了这个段有两个地址,运行地址(VMA)在 RAM,可它那份"42"的初值先存在 Flash 里紧挨着代码(加载地址 LMA)。为什么要这么绕?因为 RAM 掉电即忘,初值必须烧在掉电不丢的 Flash 里,而上电之后变量又必须真的住在 RAM 里才能被修改——于是"初值住 Flash、运行在 RAM"这对矛盾,就交给启动代码在上电的头几个周期里搬一次家。`_sidata` 记下初值在 Flash 里的位置,下一节启动代码照着它搬。

> `.bss` 是另一类全局变量:只声明不赋初值(或显式赋零)。它们没有初值可存,所以 Flash 里根本没有它们的位置,C 标准只要求"读出来必须是 0",这个 0 由启动代码现场写出来。`.data` 要搬、`.bss` 要清,这两件事就是"C 运行时替普通程序包办"里最核心的两件。

## 启动代码:三十行汇编搭起 C 的世界

`src/startup.S` 全文在仓库里,咱们看骨架:

```asm
.section .vectors, "a"
.word _estack          /* 第 0 字:MSP 初值 */
.word Reset_Handler    /* 第 1 字:复位向量 */

.section .text
.thumb_func
.global Reset_Handler
Reset_Handler:
    ldr r0, =_sidata      /* 初值在 Flash 里的地址 */
    ldr r1, =_sdata       /* 目标起点 */
    ldr r2, =_edata       /* 目标终点 */
1:  cmp r1, r2
    bcs 2f
    ldr r3, [r0], #4      /* 读 Flash,写 RAM,两边指针各进 4 字节 */
    str r3, [r1], #4
    b 1b
```

向量表那两行,正是上一节那张 8 字节表格的落地:`_estack` 由链接脚本算好(RAM 的末尾,栈从那里向下长),`Reset_Handler` 前面的 `.thumb_func` 负责 Thumb 位。搬运循环读的就是 `linker.ld` 里那三个下划线符号——链接脚本和启动代码是一对搭子,脚本里放的每个地址标记,启动代码里都有人接。

后面的 `.bss` 清零和 `bl main` 就朴素了:用 0 把 `_sbss` 到 `_ebss` 填满,然后跳进 C 的世界。`bl` 之后那句死循环 `b .` 不是废话——`main` 的语义是不返回的,但万一它真返回了,与其让 CPU 拿着无效的返回地址乱跑,不如原地站好。

> 至此,03 节开头那句话可以兑现了:C 的世界是搭出来的,不是天上掉下来的。您以后在任何一块 Cortex-M 芯片上看到 `startup_*.s`,扒开看都是这三步:搬 .data、清 .bss、跳 main。厂商库把它写得花里胡哨,骨头就这么几根。
