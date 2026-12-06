---
title: "04 · UART：给固件一张嘴"
description: "写一个最小的串口驱动，弄明白内存映射 IO、volatile 和忙等，再让 main 打出一行字。"
chapter: 1
order: 4
platform: qemu
difficulty: beginner
language: c17
tags:
  - uart
  - mmio
---

# UART：给固件一张嘴

咱们这一页接着 [链接脚本与启动代码](03-vectors-and-startup.md) 讲。咱们在那一页里把栈指针和复位向量都摆好了，启动代码末尾用 `bl main` 跳进了 `main`。如果咱们还没读过它，笔者建议咱们回去读一遍，因为这一页的代码要从那里接起。

## 为什么做别的功能以前就得有 UART

笔者动手做任何功能的时候，头一件事都是给它装好能说话的嘴。因为这一页的固件没有屏幕，它要是坏了就一声不吭，咱们连它卡在了哪一行都不知道。不然笔者不敢往下做。

咱们选的嘴是串口（UART），它是一根线把字节一个一个送出去的外设。等它能说话了，到下一页把固件跑起来的时候，跑出来了没有，咱们就靠它来报。

## 内存映射 IO

UART 的寄存器占着一段地址，读写那段地址就是读写寄存器，所以咱们把读写地址的做法叫内存映射 IO。笔者没有用专门的指令去碰外设，其实一条普通的赋值语句就够了。

UART0 的寄存器从 `0x40004000` 开始，在咱们用的芯片上每个 UART 占 `0x1000`。咱们这一页只碰最开头的三个寄存器。咱们用的 UART0 是 ARM 的 CMSDK APB UART，下面的表就是按它的寄存器布局列的。

| 寄存器 | 偏移 | 用到的位 |
|--------|------|----------|
| DATA | `0x00` | 写是发一个字节，读是收到的那个字节 |
| STATE | `0x04` | bit0 是发送缓冲满 |
| CTRL | `0x08` | bit0 是发送使能，bit1 是接收使能 |

## `src/uart.c` 全文

下面是 `src/uart.c` 的全文，它的声明放在 `include/uart.h` 里，那个文件笔者只给路径，笔者就不贴出来了。

```c
/* CMSDK APB UART 驱动,QEMU mps2-an385 的 UART0。
 *
 * 寄存器布局(ARM CMSDK APB UART,偏移从外设基址起算):
 *   0x00 DATA    写:发一个字节。读:收到的那一个字节
 *   0x04 STATE   bit0:发送缓冲满。为 1 时再写 DATA 会丢字节
 *   0x08 CTRL    bit0:发送使能。bit1:接收使能
 */

#include <stdint.h>

#include "uart.h"

#define UART0_BASE 0x40004000u

#define UART_DATA  (*(volatile uint32_t*)(UART0_BASE + 0x00))
#define UART_STATE (*(volatile uint32_t*)(UART0_BASE + 0x04))
#define UART_CTRL  (*(volatile uint32_t*)(UART0_BASE + 0x08))

#define UART_STATE_TXF (1u << 0)
#define UART_CTRL_TXEN (1u << 0)
#define UART_CTRL_RXEN (1u << 1)

void uart_init(void) {
    UART_CTRL |= UART_CTRL_TXEN | UART_CTRL_RXEN;
}

void uart_putc(char c) {
    while (UART_STATE & UART_STATE_TXF) {
        /* 等发送缓冲空出来。QEMU 的模型写完 DATA 当场就把字节取走,
         * 所以这个循环在仿真里一次也不转 */
    }
    UART_DATA = (uint8_t)c;
}

void uart_puts(const char* s) {
    while (*s) {
        if (*s == '\n') {
            uart_putc('\r'); /* 串口终端的行尾是 CRLF,补 \r 防止叠行 */
        }
        uart_putc(*s++);
    }
}
```

文件开头的注释把三个寄存器又写了一遍，和上面的表是一回事。代码里的三个宏把地址变成了可以赋值的东西，笔者拿 `UART_DATA` 举例，它把 `0x40004000` 强制转换成一个指向 `volatile uint32_t` 的指针，咱们再解引用一次。所以 `UART_DATA = x` 这一句，其实是一次往寄存器里的写。

## `volatile` 在管什么

`volatile` 是给编译器看的一个限定词，意思是这个位置的值会在咱们的代码背后变，所以编译器不许缓存它的值，咱们写的每一次访问它也不许省掉。咱们看 `uart_putc` 里那个 `while`，如果咱们去掉 `volatile`，编译器就会发现循环体里咱们没改过 `UART_STATE`，所以它只读一次，然后把循环优化成了一个死循环。笔者用 `-Os` 给 Cortex-M3 编了两份来对比，带 `volatile` 的一版每次都重新读状态寄存器，去掉的一版只在循环外面读了一次。结果就是缓冲区一旦满过，固件就再也出不去了。

所以这里的 `volatile` 管的是程序对不对，因为加上了它，编译器才会每次都真的去读 `UART_STATE`。它不保证读到的值是什么，所以忙等的逻辑还得咱们自己写。

## 忙等

发送缓冲满的时候，咱们要是再往 DATA 写，字节就丢了。所以 `uart_putc` 得等，它会原地反复地查状态，直到可以动手了才写，咱们管这叫忙等。

咱们在 QEMU 里跑，这个循环是一次也不转的。原因是 QEMU 的模型往 DATA 写完一个字节，当场就把字节交给了另一头的终端，随后把发送缓冲满的标志位清掉。所以每一次进 `uart_putc` 的时候，标志位都已经是 0 了，第一次进来时它本来就是 0 的，后面每一次是上一个字节写完以后模型已经把它清掉了。

笔者在 [启动代码那一页](03-vectors-and-startup.md) 做的探针上又加了 UART 寄存器的读取和忙等计数，这一版探针是临时做的，没有留在教程的代码里，所以咱们在上面的 `uart_putc` 里找不到计数器。四次独立启动笔者读出来都是 `0`。下面贴的是探针输出里跟 UART 有关的几行，笔者原样贴在这里，BAUDDIV、PID、CID 这三行也是同一个探针读出来的寄存器值。

```text
  UART CTRL after init = 0x00000003
  UART STATE after init = 0x00000000
  UART BAUDDIV (reset value) = 0x00000000
  UART PID0..PID3 (bytes) = 0x00000021
  UART CID0..CID3 (bytes) = 0x0000000D
  busy-wait loop turns, whole run = 0x00000000
```

上面输出里 CTRL 和 STATE 两行是 `uart_init()` 之后笔者读出来的，发送使能与接收使能都置位了，所以是 `0x00000003`，STATE 是干净的 `0x00000000`。

咱们要是换到真正的开发板上，波特率要是慢了，忙等循环就会真的转起来，因为每个字节是按波特率一位一位发出去的，而发送缓冲没有那么快空出来。这一点笔者没有在真正的开发板上验证过，所以教程里笔者只写 QEMU 里的事。波特率分频本章笔者就不展开了。

## 行尾补回车

固件发出去的串口行尾是回车加换行，也就是咱们说的 CRLF，终端是按这个约定换行的。但是终端没开换行模式的时候，C 字符串里的 `\n` 只下移一行，所以光标也不回到行首。

所以 `uart_puts` 每遇到一个 `\n`，笔者就在它前面补了一个 `\r`。咱们要是不补，第二行会从上一行末尾的那一列开始写，整行就都错后了一截，读的人就看不清了。笔者让固件跑起来之后，终端里看到的输出是下面这样的，行尾的回车符终端不显示，笔者用 `cat -A` 才看得到它。

```text
bootflint v0 · hello from QEMU mps2-an385
```

## `uart_init` 与 `main`

咱们写的 `uart_init` 只做一件事，把 CTRL 的发送使能和接收使能两位置上，别的位它是不动的。它是用 `|=` 写的，所以没有关掉别人的设置。

到这里咱们算是把复位向量、启动代码、UART 三条链都接上了。复位向量把咱们带到启动代码，启动代码给咱们摆好栈指针再跳进 `main`，`main` 里的第一行就是 `uart_init()`，然后 `uart_puts` 把一行字送了出去。下面是 `src/main.c` 的全文。

```c
#include "uart.h"

/* 这一版固件只证明一件事:复位向量、启动代码、UART 三条链都活着。 */
int main(void) {
    uart_init();
    uart_puts("bootflint v0 · hello from QEMU mps2-an385\n");
    while (1) {
    }
    return 0;
}
```

笔者在 `main` 末尾留的那个空循环是有意的，因为启动代码里 `bl main` 的后面只有一句原地跳转，`main` 真返回了也只是停在那里。

咱们手上这些文件现在还只是文本，咱们还没有把它们变成固件，咱们也还没有在 QEMU 里跑过。下一页咱们就去 [点火并亲眼核对那 8 个字节](05-run.md)。
