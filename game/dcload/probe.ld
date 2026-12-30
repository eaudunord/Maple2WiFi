ENTRY(_probe)
SECTIONS {
    . = 0x8c010000;
    .text : { *(.entry) *(.text*) *(.rodata*) *(.data*) }
    ASSERT(SIZEOF(.text) <= 0x680, "Probe overlaps test pattern")
}
