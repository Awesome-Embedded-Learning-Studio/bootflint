#ifndef BOOTFLINT_UART_H
#define BOOTFLINT_UART_H

/** @file
 * @brief CMSDK APB UART 驱动对外接口(QEMU mps2-an385 的 UART0)。
 *
 * 三个入口覆盖裸机阶段的最小输出需求:初始化、单字节发送、字符串发送。
 * 实现与寄存器布局说明见 src/uart.c。
 */

/** @brief 初始化 UART0,打开发送与接收使能。
 *
 * 对应 CTRL 寄存器置位 TXEN 与 RXEN,调用一次即可。
 */
void uart_init(void);

/** @brief 发送单个字节,发送缓冲忙时原地等待。
 *
 * @param[in] c 待发送的字节。
 */
void uart_putc(char c);

/** @brief 发送以 NUL 结尾的字符串,换行前自动补回车。
 *
 * 串口终端的行尾是 CRLF,遇到 '\n' 先补发 '\r' 再发送换行。
 *
 * @param[in] s 以 '\0' 结尾的字符串。
 */
void uart_puts(const char* s);

#endif
