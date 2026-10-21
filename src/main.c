#include "uart.h"

/* 第一版只证明一件事:复位向量、启动代码、UART 三条链都活着。
 * 后面每一章都从这个死循环前的位置往外长。 */
int main(void)
{
    uart_init();
    uart_puts("bootflint v0 · hello from QEMU mps2-an385\n");
    while (1) {
    }
    return 0;
}
