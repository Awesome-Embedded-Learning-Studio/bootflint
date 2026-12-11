.syntax unified
.cpu cortex-m3
.thumb

.equ SCB_VTOR, 0xE000ED08

.section .text.bootflint_enter_app, "ax", %progbits
.global bootflint_enter_app
.type bootflint_enter_app, %function
.thumb_func
bootflint_enter_app:
    // Called from reset thread mode before any interrupts are enabled.
    ldr r1, [r0, #0]
    ldr r2, [r0, #4]

    ldr r3, =SCB_VTOR
    str r0, [r3]
    dsb
    isb

    // Do not use the bootloader stack after installing the application's MSP.
    msr msp, r1
    bx r2
.size bootflint_enter_app, . - bootflint_enter_app
.ltorg
