/* bootflint 启动代码:复位之后、main 之前的最小引导。
 *
 * Cortex-M3 复位硬件只做两件事:从向量表第 0 字加载 MSP,从第 1 字取复位向量跳转。
 * 其余一切(初始化全局变量、清零 .bss、开栈之外的世界)都从这里开始。
 */

.syntax unified
.cpu cortex-m3
.thumb

.section .vectors, "a"
.word _estack          /* 第 0 字:MSP 初值,由链接脚本给到 RAM 顶 */
.word Reset_Handler    /* 第 1 字:复位向量,.thumb_func 保证 bit0 为 1(Thumb 态) */

.section .text
.thumb_func
.global Reset_Handler
Reset_Handler:
    /* 拷贝 .data 初值:从 Flash 里的映像(_sidata)搬到 RAM(_sdata.._edata) */
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
1:  cmp r1, r2
    bcs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
2:  /* 清零 .bss(_sbss.._ebss),C 标准要求未初始化全局变量读出为 0 */
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
3:  cmp r1, r2
    bcs 4f
    str r3, [r1], #4
    b 3b
4:  bl main
    /* main 不该返回;真返回了就原地踏步,别让 PC 跑飞 */
    b .
