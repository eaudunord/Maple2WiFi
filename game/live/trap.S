! P1 only. Map a control page using an unused UTLB entry. No TI flush.
! No stack, calls or translated game pointers between setting and clearing AT.
.section .text.live,"ax"
.balign 32
.global _read_id,_trace
.general:
    bra .fail
    nop
_read_id:
    mov.l r8,@-r15
    mov.l r9,@-r15
    mov.l r10,@-r15
    mov.l r11,@-r15
    mov.l r12,@-r15
    mov.l r13,@-r15
    mov.l r14,@-r15
    stc sr,r8
    mov.l .log,r1
    mov.l r8,@(36,r1)
    mov.l .blocked,r1
    tst r1,r8
    bf .skip
    mov r8,r0
    or #240,r0
    ldc r0,sr
    mov r4,r14
    mov.l .bank,r1
    tst r1,r8
    bt .bank0
    xor r1,r0
    ldc r0,sr
    mov.l r0,@-r15
    mov.l r1,@-r15
    mov.l r2,@-r15
    mov.l r3,@-r15
    mov.l r4,@-r15
    mov.l r5,@-r15
    mov.l r6,@-r15
    mov.l r7,@-r15
    mov r14,r4
.bank0:
    stc vbr,r9
    mov.l .ccn,r10
    mov.l @(16,r10),r11
    mov r11,r0
    tst #1,r0
    bf .busy
    mov.l .ua,r6
    mov.l .ud,r7
    mov.l @r6,r12
    mov.l @r7,r13
    mov.l .log,r1
    mov.l r12,@(40,r1)
    mov.l r11,@(44,r1)
    mov.w .valid,r1
    tst r1,r12
    bf .busy
    stc.l spc,@-r15
    stc.l ssr,@-r15
    mov.l @(36,r10),r0
    mov.l r0,@-r15
    mov.l @r10,r14
    mov.l .log,r1
    mov.l r9,@(8,r1)
    mov.l r11,@(12,r1)
    mov.l .vbr,r2
    ldc r2,vbr
    mov r11,r0
    or #1,r0
    mov.l r0,@(16,r10)
    .rept 8
    nop
    .endr
    mov.l .frame,r0
    mov.l r0,@r7
    mov.l .address,r0
    mov.l r0,@r6
    .rept 8
    nop
    .endr
    mov r4,r5
    mov #-1,r3
.load:
    mov.b @r5,r2
    bra .exit
    nop
.fail:
    mov #-1,r3
.exit:
    mov.l r11,@(16,r10)
    .rept 8
    nop
    .endr
    mov.l r12,@r6
    mov.l r13,@r7
    mov.l r14,@r10
    mov.l @r15+,r0
    mov.l r0,@(36,r10)
    ldc.l @r15+,ssr
    ldc.l @r15+,spc
    ldc r9,vbr
    mov.l .log,r1
    stc vbr,r0
    mov.l r0,@(16,r1)
    mov.l @(16,r10),r0
    mov.l r0,@(20,r1)
    tst r3,r3
    bf .busy
    bra .return
    mov r2,r14
.busy:
    mov #-1,r14
.return:
    mov.l .bank,r1
    tst r1,r8
    bt .noswap
    mov.l @r15+,r7
    mov.l @r15+,r6
    mov.l @r15+,r5
    mov.l @r15+,r4
    mov.l @r15+,r3
    mov.l @r15+,r2
    mov.l @r15+,r1
    mov.l @r15+,r0
.noswap:
    ldc r8,sr
    bra .done
    mov r14,r0
.skip:
    mov #-1,r0
.done:
    mov.l @r15+,r14
    mov.l @r15+,r13
    mov.l @r15+,r12
    mov.l @r15+,r11
    mov.l @r15+,r10
    mov.l @r15+,r9
    rts
    mov.l @r15+,r8
.balign 4
.valid: .word 0x100
.balign 4
.blocked: .long 0x10000000
.bank: .long 0x20000000
.ccn: .long 0xff000000
.ua: .long 0xf6003f00
.ud: .long 0xf7003f00
.frame: .long 0x0c240036
.address: .long 0xcf000300
.vbr: .long .general-0x100
.log: .long _trace
_trace: .space 56
.section .misscode,"ax"
.miss:
    stc spc,r2
    mov.l .pc,r1
    cmp/eq r1,r2
    bf .abort
    mov.l .event,r1
    mov.l @r1,r0
    cmp/eq #64,r0
    bf .abort
    mov.l .tea,r1
    mov.l @r1,r3
    stc r5_bank,r4
    cmp/eq r3,r4
    bf .abort
    mov.l .base,r1
    mov #2,r5
    cmp/eq r1,r3
    bt .resume
    add #4,r1
    cmp/eq r1,r3
    bf .abort
    mov #16,r5
.resume:
    mov.l .counter,r1
    mov.l @r1,r0
    add #1,r0
    mov.l r0,@r1
    mov.l r3,@(4,r1)
    ldc r5,r2_bank
    mov #0,r0
    ldc r0,r3_bank
    add #2,r2
    ldc r2,spc
    rte
    nop
.abort:
    mov.l .bad,r2
    ldc r2,spc
    rte
    nop
.balign 4
.pc: .long .load
.bad: .long .fail
.base: .long 0xc0600000
.event: .long 0xff000024
.tea: .long 0xff00000c
.counter: .long _trace
