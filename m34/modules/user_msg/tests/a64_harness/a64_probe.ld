ENTRY(_start)
SECTIONS {
  . = 0x40080000;
  .text : { KEEP(*(.text.entry)) *(.text*) }
  .rodata : { *(.rodata*) }
  .data : { *(.data*) }
  .bss (NOLOAD) : ALIGN(16) {
    __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(16); __bss_end = .;
    . += 0x10000; __stack_top = .;
  }
}
