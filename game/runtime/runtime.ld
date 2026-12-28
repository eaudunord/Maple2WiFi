ENTRY(_arrive)
SECTIONS {
 . = DEFINED(m2w_low) ? 0x8c004000 : 0x8c00c400;
 .text : { *(.text*) *(.rodata*) }
 .data : { *(.data*) }
 .bss : { *(.bss.ps_dma) *(.bss*) *(COMMON) }
 ASSERT(. <= (DEFINED(m2w_low) ? 0x8c008000 : 0x8c00d800), "overlaps bootstrap")
}
