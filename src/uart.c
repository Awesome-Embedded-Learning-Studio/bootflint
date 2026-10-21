/* CMSDK APB UART 驱动,QEMU mps2-an385 的 UART0。
 *
 * 寄存器布局(ARM CMSDK APB UART,offset 自外设基址):
 *   0x00 DATA    读写一个字节
 *   0x04 STATE   bit0 TX_BF:发送缓冲满,为 1 时写 DATA 会丢字节
 *   0x08 CTRL    bit0 TXEN,bit1 RXEN
 */

#include <stdint.h>

#include "uart.h"

#define UART0_BASE 0x40004000u

#define UART_DATA  (*(volatile uint32_t *)(UART0_BASE + 0x00))
#define UART_STATE (*(volatile uint32_t *)(UART0_BASE + 0x04))
#define UART_CTRL  (*(volatile uint32_t *)(UART0_BASE + 0x08))

#define UART_STATE_TXF (1u << 0)
#define UART_CTRL_TXEN (1u << 0)
#define UART_CTRL_RXEN (1u << 1)

void uart_init(void)
{
    UART_CTRL |= UART_CTRL_TXEN | UART_CTRL_RXEN;
}

void uart_putc(char c)
{
    while (UART_STATE & UART_STATE_TXF) {
        /* 等 TX_BF 清零;QEMU 模型几乎即时取走,真板上是波特率节拍 */
    }
    UART_DATA = (uint8_t)c;
}

void uart_puts(const char *s)
{
    while (*s) {
        if (*s == '\n') {
            uart_putc('\r'); /* 串口终端的行尾是 CRLF,补 \r 防止叠行 */
        }
        uart_putc(*s++);
    }
}
