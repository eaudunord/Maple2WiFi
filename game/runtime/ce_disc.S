! Run inside WSEGACD. No access to the modem DLL on startup reads.
! The caller still has its original stack frame and R11 points to the
! current read descriptor slot. Preserve the original status store.
.section .gate,"ax"
.align 2
.global _on_read
_on_read:
 mov #64,r0
 mov.l @(r0,r15),r3
 mov.l r3,@(20,r8)
 tst r3,r3
 bf skip
 mov.l @r11,r4
 tst r4,r4
 bt skip
 mov.l @(4,r4),r1
 mov.l high,r2
 cmp/hi r2,r1
 bt skip
 mov.l low,r2
 cmp/hs r2,r1
 bt apply
 sub r1,r2
 mov.l @(8,r4),r0
 cmp/hi r2,r0
 bf skip
apply:
 mov.l target,r0
 jmp @r0
 nop
skip:
 rts
 nop
.align 2
low: .long _sector_lo
high: .long _sector_hi
target: .long _patch_read
