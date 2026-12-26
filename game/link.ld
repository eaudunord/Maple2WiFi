ENTRY(_dte_open)
SECTIONS {
 . = driver_start;
 .text : { *(.text*) *(.rodata*) }
 .data : { *(.data*) }
 .bss : { *(.bss*) *(COMMON) }
 ASSERT(. <= driver_end, "Exceeds previous DTE footprint")
}
