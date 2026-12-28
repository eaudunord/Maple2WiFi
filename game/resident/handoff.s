! KOS arch_exec_at stages this position-independent handoff at 0xacf00000.
! The image starts above its destination. Forward copy permits overlap.
    .section .text.handoff,"ax"
    .balign 4
    .global _transfer, _transfer_end, _source, _words
_transfer:
    mov.l .mask,r0
    ldc r0,sr
    mov.l .src,r4
    mov.l .dest,r5
    mov.l .count,r6
.copy:
    mov.l @r4+,r0
    mov.l r0,@r5
    dt r6
    bf/s .copy
    add #4,r5
    ! Only the CE loader supplies an uncached pointer to the record sector.
    ! Wait until KOS has shut down before touching BIOS scratch RAM.
    mov.l .record,r4
    tst r4,r4
    bt .normal
    mov.l .scratch,r5
    mov #32,r6
    shll2 r6
    shll2 r6
.record_copy:
    mov.l @r4+,r0
    mov.l r0,@r5
    dt r6
    bf/s .record_copy
    add #4,r5
.normal:
    mov.l .sp,r15
    ldc r15,vbr
    mov.l .sys,r0
    ldc r0,gbr
    mov.l .fp,r0
    lds r0,fpscr
    mov.l .pc,r1
    mov.l .ccr,r2
    mov.l .enable,r3
    mov.l r3,@r2
    mov #0,r0
    mov #0,r2
    mov #0,r3
    mov #0,r4
    mov #0,r5
    mov #0,r6
    clrmac
    clrt
    jmp @r1
    nop
    .balign 4
    .global _ce_record
.record:
_ce_record: .long 0
.scratch: .long 0xace01000
.src:
_source: .long 0
.count:
_words: .long 0
    .global _copy_dest
_copy_dest:
.dest: .long 0xac008000
.mask: .long 0x700000f0
.sp: .long 0x8c00f400
.sys: .long 0x8c000000
.fp: .long 0x00040001
.pc: .long 0xac00b800
.ccr: .long 0xff00001c
.enable: .long 0x909
_transfer_end:
