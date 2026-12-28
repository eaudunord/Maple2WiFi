SECTIONS {
 . = payload;
 .text : { KEEP(*(.entry)) *(.text*) *(.rodata*) }
 .data : { *(.data*) }
 ASSERT(. <= limit, "payload overlaps bootstrap or exceeds modem slot")
 . = DEFINED(web) ? 0x8c00c400 : ALIGN(32);
 .bss (NOLOAD) : { _bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); _bss_end = .; }
 ASSERT(. <= (DEFINED(web) ? 0x8c00ca00 : limit), "overlay state does not fit")
}
