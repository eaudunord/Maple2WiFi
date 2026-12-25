ENTRY(_dte_open)
SECTIONS {
 . = 0x8c14fd00;
 .text : { *(.text*) *(.rodata*) }
 .data : { *(.data*) }
 .bss : { *(.bss*) *(COMMON) }
 ASSERT(. <= 0x8c150c94, "Exceeds previous DTE footprint")
}
