OUTPUT_ARCH(sh)
ENTRY(_start)
MEMORY { ram : ORIGIN = 0x06004000, LENGTH = 0x80000 }
SECTIONS {
 .text : { *(.start) *(.text*) *(.rodata*) . = ALIGN(4); *(.data*) . = ALIGN(16); } > ram
 .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > ram
 /DISCARD/ : { *(.comment) *(.eh_frame*) }
}
