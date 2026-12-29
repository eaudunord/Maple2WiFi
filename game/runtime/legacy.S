! First transfer runs through P2. No stack or C runtime needed.
! Populate the low resident, zero its remaining storage and publish lines.
.text
.balign 4
    mov.l data,r1
    mov.l dest,r2
    mov.l count,r3
1:  mov.l @r1+,r0
    mov.l r0,@r2
    dt r3
    bf/s 1b
    add #4,r2
    mov.l limit,r3
    mov #0,r0
2:  cmp/hs r3,r2
    bt 3f
    mov.l r0,@r2
    bra 2b
    add #4,r2
3:  mov.l dest,r2
4:  ocbp @r2
    add #32,r2
    cmp/hs r3,r2
    bf 4b
! Invalidate the instruction array while still running uncached in P2.
! The new 16 KiB resident covers every 32-byte SH-4 I-cache index.
    mov.l array,r1
    mov #64,r2
    shll2 r2
5:  mov.l r0,@r1
    dt r2
    bf/s 5b
    add #32,r1
    mov.l entry,r0
    mov.l size,r4
    jmp @r0
    nop
.balign 4
data: .long STUB+96
dest: .long 0x8c004000
count: .long WORDS
limit: .long 0x8c008000
entry: .long FIRST
size: .long 96+4*WORDS
array: .long 0xf0000000
.org 96
