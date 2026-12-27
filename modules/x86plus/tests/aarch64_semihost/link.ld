ENTRY(_start)
SECTIONS {
  . = 0x40080000;
  .text : { *(.text.start) *(.text .text.*) }
  .rodata : { *(.rodata .rodata.*) }
  .data : { *(.data .data.*) }
  . = ALIGN(16);
  .bss (NOLOAD) : { __bss_start = .; *(.bss .bss.*) *(COMMON) . = ALIGN(16); __bss_end = .; }
  .stack (NOLOAD) : { . += 0x10000; __stack_top = .; }
  /DISCARD/ : { *(.comment) *(.eh_frame*) *(.note*) }
}
