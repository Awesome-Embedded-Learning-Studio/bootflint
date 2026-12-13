/* bootflint linker script: memory layout of QEMU mps2-an385.
 *
 * 0x00000000  ZBT SSRAM1. Code and the vector table live here, because on reset a Cortex-M3
 *             always reads the initial SP and the reset vector from 0x00000000.
 * 0x20000000  ZBT SSRAM. Globals live here, we only use the first 64K,
 *             and the stack top sits at the end of that 64K, growing downwards.
 */
/* 
  As Requested in ARM, We Point the Entry for Reset_Handler
 */
ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 64K /* The application starts at 0x00010000. */
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}

SECTIONS
{
  .text :
  {
    /* Listen up! we need to Keep the vectors even if we dont
       use it later :_ */
    KEEP(*(.vectors))
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
    _etext = .;
  } > FLASH

  .data : AT (_etext)
  {
    . = ALIGN(4);
    _sdata = .; /* Start Data Position Place of the Aligned with 4 bytes */
    *(.data*) /* And We place data here :_ */
    . = ALIGN(4);
    _edata = .; /* End Data Position Place of the Aligned with 4 bytes */
  } > RAM
  _sidata = LOADADDR(.data); /* _sidata is yje loader address locate in Flash */

  /* Keep the BSS */
  .bss (NOLOAD) :
  {
    . = ALIGN(4);
    _sbss = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } > RAM
  /* The stack starts at the top of RAM and grows toward lower addresses. */
  _estack = ORIGIN(RAM) + LENGTH(RAM);

  kbootflint_ram_begin = ORIGIN(RAM);
  kbootflint_app_base = ORIGIN(FLASH) + LENGTH(FLASH);
  kbootflint_flash_end = 0x00400000; /* End of ZBT SSRAM1, exclusive. */
  ASSERT(kbootflint_app_end + 4K == kbootflint_flash_end,
         "reserve the final erase block for image metadata")

  ASSERT(LOADADDR(.data) + SIZEOF(.data) <= ORIGIN(FLASH) + LENGTH(FLASH),
         "bootflint load image overlaps the application slot")
}
