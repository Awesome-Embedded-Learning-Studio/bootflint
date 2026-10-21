---
title: 04 · UART:给固件一张嘴
description: "裸机世界没有 printf:认识 CMSDK APB UART 的三个寄存器,学会发送前先问一句忙不忙,再把 CRLF 的细节补上。"
chapter: 1
order: 4
platform: qemu
difficulty: beginner
language: c11
tags:
  - uart
  - mmio
---

# UART:给固件一张嘴

## 为什么先要 UART

bootloader 的工作是升级固件,可它自己要是坏了,咱们怎么知道?引导代码的世界没有调试器拥抱您,崩溃通常无声无息。所以动手做任何功能之前,先得有办法让固件说话。串口(UART)就是这张嘴:一根线、一个寄存器、写进去一个字节,终端上就冒出一个字符。后面每一章的调试、每一章的验证,都靠它。

## 三个寄存器

硬件外设在 Cortex-M 世界里是这么访问的:一段物理地址,读写它就是读写外设的寄存器,这叫内存映射 IO。UART0 在 0x40004000,本章用到的寄存器有三个:

| 偏移 | 名字  | 干什么                                     |
|------|-------|--------------------------------------------|
| 0x00 | DATA  | 写进一个字节,它就发出去了                  |
| 0x08 | CTRL  | 开关:bit0 是发送使能,bit1 是接收使能       |
| 0x04 | STATE | 状态:bit0 是"发送缓冲满"(TX_BF)          |

`src/uart.c` 里它们长这样:

```c
#define UART0_BASE 0x40004000u
#define UART_DATA  (*(volatile uint32_t *)(UART0_BASE + 0x00))
#define UART_STATE (*(volatile uint32_t *)(UART0_BASE + 0x04))
#define UART_CTRL  (*(volatile uint32_t *)(UART0_BASE + 0x08))
```

那个 `volatile` 不是装饰。没有它,编译器看您连写两次 `UART_STATE` 都没人改它,聪明的编译器会把第二次读优化掉;但 UART 是外设,它的寄存器随时会因为硬件自己的动作而变化,`volatile` 就是告诉编译器"这内存背后的值会自己动,每次都真读"。

## 发送前,先问一句忙不忙

```c
void uart_putc(char c)
{
    while (UART_STATE & UART_STATE_TXF) {
        /* 等 TX_BF 清零;真板上是波特率节拍 */
    }
    UART_DATA = (uint8_t)c;
}
```

发送缓冲一次只装一个字节,装满时(TX_BF 为 1)硬写进去会丢字节,所以先原地等它空。这个"查状态再动手"的循环叫忙等,是裸机驱动的第一课。多说一句在仿真器上会遇到的假象:QEMU 的模型几乎即时把字节取走,这个循环在仿真里永远不转,看起来"不写也行"——可同一个固件搬到真正的开发板上,波特率一慢它就现出原形。仿真器替您兜底的地方,恰是将来最容易翻车的地方,所以握手从第一天就写规范。

`uart_puts` 里还有个一行的小讲究:串口终端的行尾约定是回车加换行(CRLF),C 字符串里的 `\n` 只是换行,所以发 `\n` 之前补一个 `\r`,不然终端上会叠行。这不是 UART 的规矩,是终端的规矩,但没人替您补。

## 让 main 开口

```c
int main(void)
{
    uart_init();
    uart_puts("bootflint v0 · hello from QEMU mps2-an385\n");
    while (1) {
    }
    return 0;
}
```

到此三条链全接上了:复位向量交棒,启动代码搭好 C 的世界,main 通过 UART 说话。下一节,咱们真的让它开口。
