ENTRY(_dte_open)
SECTIONS {
 . = 0x8c2406c0;
 .text : {
  trap.o(.text.live) live.o(.text*) live.o(.rodata*)
  . = 0x300;
  trap.o(.misscode) *(.text*) *(.rodata*)
 }
 .data : { *(.data*) }
 .bss : { *(.bss*) *(COMMON) }
 ASSERT(. <= 0x8c24164c, "Exceeds DTE footprint")
}