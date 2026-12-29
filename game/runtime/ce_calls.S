#include "ce_profile.h"
.section .text
.align 2
.global _create_device,_complete,_writer
#ifndef CE_FIXTURE
_create_device:
 sts.l pr,@-r15
 add #-40,r15
 mov.l r5,@(24,r15)
 mov #0,r0
 mov.l r0,@(16,r15)
 mov #1,r0
 mov.l r0,@(20,r15)
 mov #24,r0
 mov r15,r1
 add #28,r1
 mov.w r0,@r1
 mov #26,r0
 mov.w r0,@(2,r1)
 mov.l name,r0
 mov.l r0,@(32,r15)
 mov r15,r6
 add #28,r6
 mov #4,r5
 mov.l create,r0
 mov.l @r0,r0
 jsr @r0
 mov #27,r7
 add #40,r15
 lds.l @r15+,pr
 rts
 nop
.align 2
name: .long port
create: .long CREATE_IAT
port: .short 92,68,101,118,105,99,101,92,67,79,77,54,0
.align 2
_complete:
 sts.l pr,@-r15
 add #-16,r15
 mov.l done,r0
 mov.l @r0,r0
 jsr @r0
 nop
 add #16,r15
 lds.l @r15+,pr
 rts
 nop
.align 2
done: .long COMPLETE_IAT
#endif
_writer:
 sts pr,r0
 mov.l site,r1
 cmp/eq r1,r0
 bf forward
 sts.l pr,@-r15
 mov.l r4,@-r15
 mov.l r5,@-r15
 mov.l poll,r0
 jsr @r0
 mov r8,r4
 mov.l @r15+,r5
 mov.l @r15+,r4
 lds.l @r15+,pr
forward:
 mov.l saved,r0
 mov.l @r0,r0
 jmp @r0
 nop
.align 2
site: .long SUBMIT_PR
poll: .long _service
saved: .long _original

#ifdef ACK_IAT
! Only the verified success branch of the Maple worker has R8=ctx, R9=1.
! Forward the stock acknowledgement first, including its argument home area.
.global _acknowledge
.align 2
_acknowledge:
 sts pr,r0
 mov.l ack_site,r1
 cmp/eq r1,r0
 bf ack_forward
 mov #1,r1
 cmp/eq r1,r9
 bf ack_forward
 sts.l pr,@-r15
 add #-16,r15
 mov.l ack_saved,r0
 mov.l @r0,r0
 jsr @r0
 nop
 add #16,r15
 mov.l r0,@-r15
 mov.l retire_addr,r0
 jsr @r0
 mov r8,r4
 mov.l @r15+,r0
 lds.l @r15+,pr
 rts
 nop
ack_forward:
 mov.l ack_saved,r0
 mov.l @r0,r0
 jmp @r0
 nop
.align 2
ack_site: .long ACK_PR
ack_saved: .long _original_ack
retire_addr: .long _retired
#endif
