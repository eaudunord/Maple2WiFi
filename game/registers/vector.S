! No nested exceptions or FP operations. Use the interrupted register bank.
.section .vectors,"ax"
.global _vectors
_vectors:
.space 0x100
    mov.l r0,@-r15
    mov.l .error,r0
    jmp @r0
    mov.l @r15+,r0
.error: .long 0x8c00f500
.org 0x400
    mov.l r8,@-r15
    mov.l r9,@-r15
    stc ssr,r8
    mov.l .rb,r9
    tst r8,r9
    bf .same
    stc sr,r8
    xor r9,r8
    ldc r8,sr
.same:
    mov.l @r15+,r9
    mov.l @r15+,r8
    sts.l pr,@-r15
    sts.l mach,@-r15
    sts.l macl,@-r15
    stc.l ssr,@-r15
    stc.l spc,@-r15
    mov.l r14,@-r15
    mov.l r13,@-r15
    mov.l r12,@-r15
    mov.l r11,@-r15
    mov.l r10,@-r15
    mov.l r9,@-r15
    mov.l r8,@-r15
    mov.l r7,@-r15
    mov.l r6,@-r15
    mov.l r5,@-r15
    mov.l r4,@-r15
    mov.l r3,@-r15
    mov.l r2,@-r15
    mov.l r1,@-r15
    mov.l r0,@-r15
    mov.l .dispatch,r0
    jsr @r0
    mov r15,r4
    mov.l @r15+,r0
    mov.l @r15+,r1
    mov.l @r15+,r2
    mov.l @r15+,r3
    mov.l @r15+,r4
    mov.l @r15+,r5
    mov.l @r15+,r6
    mov.l @r15+,r7
    mov.l @r15+,r8
    mov.l @r15+,r9
    mov.l @r15+,r10
    mov.l @r15+,r11
    mov.l @r15+,r12
    mov.l @r15+,r13
    mov.l @r15+,r14
    ldc.l @r15+,spc
    ldc.l @r15+,ssr
    lds.l @r15+,macl
    lds.l @r15+,mach
    lds.l @r15+,pr
    rte
    nop
.balign 4
.rb: .long 0x20000000
.dispatch: .long _dispatch
.org 0x600
    mov.l r0,@-r15
    mov.l .irq,r0
    jmp @r0
    mov.l @r15+,r0
.irq: .long 0x8c00fa00

#ifdef DSP_WINDOW
! These entries are also reached by BSR and tail BRA in the original game.
! R1 is call-clobbered. Read uses R0 to preserve its width argument.
.section .text
.balign 4
.global _raw_read
_raw_read:
    mov.l r14,@-r15
    mov r5,r0
    mov.l r13,@-r15
    mov.l r12,@-r15
    sts.l pr,@-r15
    add #-8,r15
    mov.l .read_cont,r1
    jmp @r1
    nop
.balign 4
.read_cont: .long 0x0c209418
.global _raw_write
_raw_write:
    mov.l r14,@-r15
    mov.l r13,@-r15
    mov.l r12,@-r15
    mov.l r11,@-r15
    mov.l r10,@-r15
    sts.l pr,@-r15
    mov.l .write_cont,r1
    jmp @r1
    nop
.balign 4
.write_cont: .long 0x0c20952c
#endif
