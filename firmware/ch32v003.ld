/* CH32V003: 16K flash, 2K RAM. Trimmed from ch32fun's linker script (MIT), with
 * two additions: the last 128 bytes of flash are kept for the saved settings,
 * and .noinit keeps its contents through a reset. */
ENTRY(InterruptVector)

MEMORY
{
  FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 16K - 128
  RAM (xrw)  : ORIGIN = 0x20000000, LENGTH = 2K
}

SECTIONS
{
  .init : ALIGN(4) { KEEP(*(SORT_NONE(.init))) . = ALIGN(4); } >FLASH
  .text : ALIGN(4) { *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); } >FLASH

  _data_lma = LOADADDR(.data);
  .data : ALIGN(4)
  {
    _data_vma = .;
    __global_pointer$ = . + 0x3fc;
    *(.data .data.*) *(.sdata .sdata.*) *(.srodata .srodata.*)
    . = ALIGN(4);
    _edata = .;
  } >RAM AT>FLASH

  .bss (NOLOAD) : ALIGN(4)
  {
    _sbss = .;
    *(.sbss .sbss.*) *(.bss .bss.*) *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } >RAM

  .noinit (NOLOAD) : ALIGN(4) { *(.noinit .noinit.*) } >RAM

  _end = .;
  _eusrstack = ORIGIN(RAM) + LENGTH(RAM);
  ASSERT(_eusrstack - _end >= 512, "less than 512 bytes left for the stack")

  /DISCARD/ : { *(.eh_frame .eh_frame.*) *(.comment) *(.note .note.*) }
}
