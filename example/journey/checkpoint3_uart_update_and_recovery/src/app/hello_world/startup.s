.syntax unified
.cpu cortex-m3
.thumb

.section .vectors, "a", %progbits
.word _estack
.word Reset_Handler

.section .text.Reset_Handler, "ax", %progbits
.global Reset_Handler
.type Reset_Handler, %function
.thumb_func
Reset_Handler:
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
.Lcopy_data:
    cmp r1, r2
    bhs .Lsetup_bss
    ldr r3, [r0], #4
    str r3, [r1], #4
    b .Lcopy_data

.Lsetup_bss:
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
.Lclear_bss:
    cmp r1, r2
    bhs .Lenter_app
    str r3, [r1], #4
    b .Lclear_bss

.Lenter_app:
    bl app_main
.Lhalt:
    b .Lhalt
.size Reset_Handler, . - Reset_Handler
.ltorg
