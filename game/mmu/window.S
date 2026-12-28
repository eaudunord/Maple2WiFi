! SH-4 isolated P1 experiment. No game code, modem, network or BIOS calls
! inside the window. r4 is the target, r5 is the write value, r6 selects the
! instruction shape. Writes target only a private RAM alias.
.section .text.mmu,"ax"
.balign 4
.global _cycle
_cycle:
    mov.l r8,@-r15
    mov.l r9,@-r15
    mov.l r10,@-r15
    mov.l r11,@-r15
    mov.l r12,@-r15
    sts.l pr,@-r15
    stc sr,r8
    mov.l .mask,r1
    mov r8,r0
    and r1,r0
    tst r0,r0
    bf .skip
    mov r8,r0
    or #240,r0
    ldc r0,sr
    stc vbr,r9
    mov.l .mmucr,r10
    mov.l @r10,r11
    mov r11,r0
    tst #1,r0
    bf .busy
    mov.l .pteh,r1
    mov.l @r1,r12
    mov.l .vector,r1
    ldc r1,vbr
    mov r11,r0
    or #5,r0
    mov.l r0,@r10
    .rept 8
    nop
    .endr
    ! A second, translated page provides a positive mapping control.
    ! With only identity or store queue entries Flycast skips translation.
    mov.l .pteh,r1
    mov.l @(4,r1),r7
    mov.l .control,r2
    mov.l r2,@r1
    mov.l .frame,r3
    mov.l .page,r0
    and r3,r0
    mov.w .flags,r3
    or r3,r0
    mov.l r0,@(4,r1)
    ldtlb
    .rept 8
    nop
    .endr
    mov.l r7,@(4,r1)
    mov.b @r2,r0
    mov.l .sample,r1
    mov.l r0,@r1
    cmp/eq #85,r0
    bf .failed
    mov r6,r0
    cmp/eq #1,r0
    bt .store
    cmp/eq #2,r0
    bt .delay
    cmp/eq #3,r0
    bt .id
.load:
    mov.b @r4,r0
    bra .restore
    nop
.store:
    mov.b r5,@r4
    bra .restore
    mov #0,r0
.delay:
    mov r5,r0
    bsr .retstore
    mov r4,r5
    bra .restore
    mov #0,r0
.retstore:
    rts
    mov.b r0,@r5
    bra .failed
    nop
.id:
    mov r4,r5
.idread:
    mov.b @r5,r2
    bra .restore
    mov r2,r0
.failed:
    mov #-2,r0
.restore:
    mov r11,r1
    mov #4,r2
    or r2,r1
    mov.l r1,@r10
    .rept 8
    nop
    .endr
    mov.l .pteh,r1
    mov.l r12,@r1
    ldc r9,vbr
    ldc r8,sr
    bra .done
    nop
.busy:
    ldc r8,sr
.skip:
    mov #-3,r0
.done:
    lds.l @r15+,pr
    mov.l @r15+,r12
    mov.l @r15+,r11
    mov.l @r15+,r10
    mov.l @r15+,r9
    rts
    mov.l @r15+,r8
.balign 4
.control: .long 0xcf000000
.page: .long _page
.frame: .long 0x1ffff000
.sample: .long _sample
.flags: .word 0x136
.balign 4
.mask: .long 0x30000000
.mmucr: .long 0xff000010
.pteh: .long 0xff000000
.vector: .long .vectors

! BL stays set in these short handlers. Use only bank 1 r0-r7.
.balign 32
.vectors:
.space 0x100
    bra .error
    nop
.space 0x2fc
.miss:
    mov.l .log,r1
    mov.l .tea,r2
    mov.l @r2,r3
    mov.l r3,@(4,r1)
    mov.l .event,r2
    mov.l @r2,r0
    mov.l r0,@(8,r1)
    stc spc,r2
    mov.l r2,@(12,r1)
    ! Fetch only from the bounded P1 instruction block. Never fetch
    ! a translated instruction while BL is set. Reject other shapes.
    mov.l .low,r5
    cmp/hs r5,r2
    bf .error
    mov.l .high,r5
    cmp/hs r5,r2
    bt .error
    mov.w @r2,r5
    cmp/eq #64,r0
    bf .write
    mov.w .ld40,r6
    cmp/eq r5,r6
    bf .checkid
    stc r4_bank,r4
    bra .read0
    nop
.checkid:
    stc r5_bank,r4
    mov.w .ld50,r6
    cmp/eq r5,r6
    bt .read0
    mov.w .ld52,r6
    cmp/eq r5,r6
    bf .error
    cmp/eq r4,r3
    bf .error
    mov.l @(16,r1),r6
    exts.b r6,r6
    ldc r6,r2_bank
    bra .resume
    nop
.read0:
    cmp/eq r4,r3
    bf .error
    mov.l @(16,r1),r6
    exts.b r6,r6
    ldc r6,r0_bank
    bra .resume
    nop
.write:
    cmp/eq #96,r0
    bf .error
    mov.w .st54,r6
    cmp/eq r5,r6
    bf .checkret
    stc r4_bank,r4
    cmp/eq r4,r3
    bf .error
    stc r5_bank,r6
    extu.b r6,r6
    mov.l r6,@(16,r1)
    bra .resume
    nop
.checkret:
    mov #11,r6
    cmp/eq r5,r6
    bf .error
    mov r2,r6
    add #2,r6
    mov.l .high,r5
    cmp/hs r5,r6
    bt .error
    mov.w @r6,r5
    mov.w .st05,r6
    cmp/eq r5,r6
    bf .error
    stc r5_bank,r5
    cmp/eq r5,r3
    bf .error
    stc r0_bank,r6
    extu.b r6,r6
    mov.l r6,@(16,r1)
    sts pr,r2
    add #-2,r2
.resume:
    mov.l @r1,r0
    add #1,r0
    mov.l r0,@r1
    add #2,r2
    ldc r2,spc
    rte
    nop
.error:
    mov.l .badpc,r2
    ldc r2,spc
    rte
    nop
.balign 4
.log: .long _trap
.tea: .long 0xff00000c
.event: .long 0xff000024
.low: .long .load
.high: .long .failed
.ld40: .word 0x6040
.ld50: .word 0x6050
.ld52: .word 0x6250
.st54: .word 0x2450
.st05: .word 0x2500
.balign 4
.badpc: .long .failed
.space 0x200-(.-.miss)
    bra .error
    nop
