/* Disposable Flycast pre-boot fixture only. No live WinCE allocation. */
ENTRY(_trial)
SECTIONS {
    . = 0x8c800000;
    .text : { *(.start) *(.text*) *(.rodata*) }
    .data : { *(.data*) }
    .bss : { _start_bss = .; *(.bss*) *(COMMON) _end_bss = .; }
    ASSERT(. < 0x8c810000, "test size")
}
