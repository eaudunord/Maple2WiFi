! Flycast fixture for the Maple worker's interrupt acknowledgement call site.
#include "ce_profile.h"
.text
.align 2
.global _trial_ack,_trial_return
_trial_ack:
 mov.l r8,@-r15
 mov.l r9,@-r15
 sts.l pr,@-r15
 add #-16,r15
 mov r4,r8
 mov r5,r9
 mov.l ack_slot,r0
 mov.l @r0,r0
 jsr @r0
 mov #18,r4
_trial_return:
 add #16,r15
 lds.l @r15+,pr
 mov.l @r15+,r9
 rts
 mov.l @r15+,r8
.align 2
ack_slot: .long ACK_IAT
