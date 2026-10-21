---
title: 05 · 点火:cmake 与 QEMU
description: "把构建交给 CMake,200 字节的固件在 QEMU 里打出第一行字,再用 objdump 亲眼看看向量表那 8 个字节。"
chapter: 1
order: 5
platform: qemu
difficulty: beginner
language: c11
tags:
  - make
  - qemu
  - objdump
---

# 点火:cmake 与 QEMU

## 构建

构建系统用的是 CMake,和 Cinux 那边同款肌肉记忆。`CMakeLists.txt` 加 `cmake/arm-none-eabi.cmake` 两个文件做的事用嘴说就是:四个源文件(startup.S、uart.c、main.c 加头文件依赖),用 arm-none-eabi-gcc 按 Cortex-M3 的口味编译,按 `src/linker.ld` 链接,产出 ELF 和裸二进制两种形态。

交叉编译有个新手常见的事故:CMake 默认会在配置期试着编译并运行一小段探测程序,可裸机目标在开发用的电脑上根本跑不起来,探测必炸。工具链文件里那句 `CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY` 就是治它的:只编译,不运行。另外工具链文件必须在 `project()` 之前定下来,所以 `CMakeLists.txt` 开头那几行先把它指好,您敲命令时就不用记 `-DCMAKE_TOOLCHAIN_FILE=...` 那串长参数了。

编译旗子里有三面值得您认识:

- `-ffreestanding -nostdlib`:声明"没有标准库,别想拉 libc 进来"。
- `-ffunction-sections -fdata-sections` 配 `-Wl,--gc-sections`:每个函数各自成段,链接器把没人引用的段裁掉,固件才只有 200 字节。
- `-T src/linker.ld`:内存地图听咱们的,不听默认的。

配置和构建两句话:

```bash
cmake -B build && cmake --build build
```

跑完末尾会看到体积报告:

```text
[100%] Generating bootflint.bin
   text	   data	    bss	    dec	    hex	filename
    200	      0	      0	    200	     c8	/home/charliechen/bootflint/build/bootflint.elf
[100%] Built target binary
```

200 字节,连 1K 的零头都不到。这个数字以后会长大,但它提醒咱们一件事:bootloader 本体的地皮极其宽敞,Flash 预算的大头永远是留给应用的。

## 点火

```bash
cmake --build build --target run
```

QEMU 起来,串口接到您的终端,这一行就是全章的目标:

```text
bootflint v0 · hello from QEMU mps2-an385
```

看到它,三条链就都活了:复位硬件把控制权交给向量表,启动代码搭好了 C 的世界,main 通过 UART 说了话。退出 QEMU 按 Ctrl+A 再按 X。

## 亲眼看看那 8 个字节

教程说向量表住在 0x0,咱们不当甩手掌柜,亲眼看一眼:

```bash
arm-none-eabi-objdump -s -j .text build/bootflint.elf | head -4
```

输出的第一段是地址 00000000 起的十六进制,开头 8 个字节:

```text
0000 00000120 09000000
```

objdump 按内存原始字节打印,咱们按小端(低字节在前)读:第 0 字是 `00 00 01 20`,即 `0x20010000`,正好是 RAM 的末尾(0x20000000 加 64K)——`_estack`,栈从这里向下长。第 1 字是 `09 00 00 00`,即 `0x00000009`,低位的 1 就是上一节说的 Thumb 位,去掉它,复位向量指向 `0x00000008`。您可以拿符号表对照:

```bash
arm-none-eabi-nm build/bootflint.elf | grep -i reset
```

```text
00000008 T Reset_Handler
```

分毫不差。链接脚本许诺的布局、启动代码摆的向量表、复位硬件要读的 8 个字节,现在是您亲眼对上号的。

## 本章收工,您拥有了什么

一个能跑的最小固件骨架:向量表、启动代码、UART 驱动、构建系统,外加一条亲手验证过的复位链。下一章,咱们给固件造一个信封——镜像格式。从此每个固件都会自报家门:我是谁、几号版本、完不完整、能不能信任。bootflint 的正戏,从那一份 header 开始。
