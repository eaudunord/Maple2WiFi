delta = DEFINED(pal) ? 0xcf40 : DEFINED(jp) ? 0x29c0 : 0;
SECTIONS {
    .install (0x8c3dba74 - delta) : { driver.o(.install) }
    .aux (0x8c3dbc2c - delta) : { driver.o(.aux) }
    .state (0x8c3dbe60 - delta) (NOLOAD) : { driver.o(.state) }
    .queue (0x8c3dc4e0 - delta) : { driver.o(.queue) }
    .extra (0x8c3dca80 - delta) : { driver.o(.extra) }
    .driver (0x8c3dcb88 - delta) : { driver.o(.text* .rodata*) }
    .dma (0x8c3dd000 - delta) (NOLOAD) : { . += 1024; }
    .test 0x8ce00000 : { fixture.o(.entry .text* .rodata* .data*) }
    .bss 0x8ce20000 : { *(.bss*) *(COMMON) }
}
ASSERT(SIZEOF(.aux)<=0x1d0,"Would overwrite native callback literals")
ASSERT(SIZEOF(.state)<=0x680,"Would overwrite queue code")
ASSERT(SIZEOF(.queue)<=0x5a0,"Would overwrite request routine")
ASSERT(SIZEOF(.driver)<=0x478,"Would overwrite DMA receive buffer")
ASSERT(SIZEOF(.test)<=0x900,"Test overlaps command word")
ASSERT(SIZEOF(.bss)==0,"Unexpected scratch dependency")
ASSERT(SIZEOF(.install)<=0xb6,"Would overwrite native probe constants")
ASSERT(SIZEOF(.extra)<=0xc0,"Would overwrite shared delay routine")
