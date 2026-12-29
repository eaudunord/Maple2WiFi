ENTRY(_first)
SECTIONS {
 . = DEFINED(local_image) ? 0x8c014000 : 0x8c004000;
 .text : { *(.web_entry) *(.text*) *(.rodata*) *(.aux) *(.queue) *(.extra) . = ALIGN(4); _relay_end = .; }
 .data : { *(.data*) . = ALIGN(4); }
 .bss (NOLOAD) : { *(.state) *(.bss*) *(COMMON) _limit = .; }
 ASSERT(. <= (DEFINED(local_image) ? 0x8c018000 : 0x8c008000), "Legacy resident exceeds low memory")
}
