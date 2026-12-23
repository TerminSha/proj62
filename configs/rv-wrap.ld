OUTPUT_ARCH(riscv)
ENTRY(_start)
SECTIONS
{
  . = 0x80200000;
  _start = .;
  .image : { KEEP(*(.data)) }
}
