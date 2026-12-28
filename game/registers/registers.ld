ENTRY(_tick)
SECTIONS {
 . = 0x8c008800;
 .text : { *(.vectors) *(.text*) *(.rodata*) }
 .data : { *(.data*) }
 .bss : { *(.bss*) *(COMMON) }
 ASSERT(. <= 0x8c00b800, "resident overrun")
}
