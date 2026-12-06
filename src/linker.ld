/* bootflint 的链接脚本:QEMU mps2-an385 的内存布局。
 *
 * 0x00000000  ZBT SSRAM1。代码和向量表放这里,因为 Cortex-M3 复位时
 *             固定从 0x00000000 取栈指针初值和复位向量。
 * 0x20000000  ZBT SSRAM。全局变量住这里,我们只占开头的 64K,
 *             栈顶设在 64K 的末端,向下长。
 */

ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}

SECTIONS
{
  .text :
  {
    KEEP(*(.vectors))
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
    _etext = .;
  } > FLASH

  .data : AT (_etext)
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM
  _sidata = LOADADDR(.data);

  .bss (NOLOAD) :
  {
    . = ALIGN(4);
    _sbss = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } > RAM

  _estack = ORIGIN(RAM) + LENGTH(RAM);
}
