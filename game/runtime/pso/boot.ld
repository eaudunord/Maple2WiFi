ENTRY(_start)
SECTIONS {
 .early 0x8c004000 : { KEEP(*(.start)) *(.early) . = ALIGN(32); }
 .late 0x8cb00000 : AT(ADDR(.early)+SIZEOF(.early)) {
    KEEP(*(.handoff)) *(.text*) *(.rodata*) *(.data*) . = ALIGN(32);
 }
 _source = LOADADDR(.late);
 _limit = ADDR(.late)+SIZEOF(.late);
 .bss : { *(.bss*) *(COMMON) }
 ASSERT(SIZEOF(.bss)==0,"Boot code must be self-contained")
 ASSERT(SIZEOF(.early)+SIZEOF(.late)<=0x3000,"Too large for initial staging")
 ASSERT(SIZEOF(.late)<=4096,"Exceeded temporary page")
}
