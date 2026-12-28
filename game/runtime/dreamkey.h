// Advertise configuration changes (bit 29) alongside DreamKey events 30/31.
// DreamKey 1 expects an initial status and raises carrier on parser success.
#define STR1(x) #x
#define STR(x) STR1(x)
extern void dk_return(void);
__asm__(".text\n.balign 4\n.global _dk_return\n_dk_return:\n"
 "mov.l 1f,r1\nmov.b @r1,r2\nextu.b r2,r2\n"
 "tst r0,r0\nbf 2f\nmov #-128,r3\nor r3,r2\nbra 3f\nnop\n"
 "2: mov #127,r3\nand r3,r2\n3: mov.b r2,@r1\n"
 "add #72,r15\nlds.l @r15+,pr\nmov.l @r15+,r8\nmov.l @r15+,r9\n"
 "mov.l @r15+,r10\nmov.l @r15+,r11\nmov.l @r15+,r12\nmov.l @r15+,r13\n"
 "rts\nmov.l @r15+,r14\n.balign 4\n1: .long " STR(DK_STATUS) "\n");
static void reset_rings(void){
    volatile U *r=(volatile U*)DK_RINGS;
    r[0]=r[1]=DK_TX;
    r[3]=r[4]=DK_RX;
    r[2]=r[5]=0x4096;
    *(volatile B*)DK_STATUS&=127;
}
static int dk_event(B *e){
    const B *cfg=line_event(e);
    if(cfg && !(cfg[0]&1))reset_rings();
    return 0;
}
