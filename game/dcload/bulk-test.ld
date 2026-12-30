ENTRY(_bulk_test)
SECTIONS {
    . = 0x8c010000;
    .text : { *(.entry) *(.text*) *(.rodata*) *(.data*) }
    ASSERT(SIZEOF(.text) <= 0x2000, "Test overlaps result marker")
    . = 0x8c014000;
    .bss (NOLOAD) : { *(.bss*) *(COMMON) }
}
