#include "layout.h"
// PSO Ver. 2. MRL1 runs before 1ST_READ initializes its own stack.
// The original launcher reuses the whole MRL1 area. Only the transition
// page travels across the load, outside both the game and file buffers.
typedef unsigned U;
typedef unsigned char B;
#define W(a) (*(volatile U *)(a))
#define EARLY __attribute__((section(".early")))
extern B source[],limit[];
extern void handoff(void),flush(U,U,U,U);
__asm__(".section .start,\"ax\"\n.balign 4\n.global _start\n_start:\n"
 "mov r15,r14\nmov.l 1f,r15\nsts.l pr,@-r15\n"
 "mov.l 2f,r0\njsr @r0\nnop\nlds.l @r15+,pr\n"
 "mov.l 3f,r0\njmp @r0\nmov r14,r15\n.balign 4\n"
 "1: .long 0x8c007fe0\n2: .long _stage\n3: .long " LAUNCH "\n"
 ".section .handoff,\"ax\"\n.balign 4\n.global _handoff\n_handoff:\n"
 "mov.l r0,@-r15\nmov.l r2,@-r15\nmov.l r3,@-r15\nmov.l r4,@-r15\n"
 "mov.l r5,@-r15\nmov.l r6,@-r15\nmov.l r7,@-r15\nsts.l pr,@-r15\n"
 "mov.l 2f,r1\njsr @r1\nnop\nlds.l @r15+,pr\nmov.l @r15+,r7\nmov.l @r15+,r6\n"
 "mov.l @r15+,r5\nmov.l @r15+,r4\nmov.l @r15+,r3\nmov.l @r15+,r2\n"
 "mov.l @r15+,r0\nmov.l 1f,r1\njmp @r1\nnop\n.balign 4\n1: .long " CONTINUE_AT "\n2: .long _apply\n"
 ".global _flush\n_flush:\n"
 "stc sr,r0\nor r0,r5\nldc r5,sr\nocbp @r4\nmov.l r6,@r7\n"
 "ldc r0,sr\nnop\nnop\nnop\nnop\nnop\nnop\nnop\nrts\nnop\n.text\n");
static inline __attribute__((always_inline)) void sync(U a){
    ((void(*)(U,U,U,U))((U)flush|0x20000000u))
        (a,0x100000f0,a&0xfffffc00u,0xf0000000u|(a&0x1fe0u));
}
EARLY void stage(void){
    W(0x8c01002c)=ENTRY_PC;
    if(W(HOOK_PC-2)>>16!=0x50a1 || W(LITERAL))return;
    U *from=(U*)source;
    for(U a=(U)handoff;a<(U)limit;a+=4)W(a)=*from++;
    // Publish the P2 cache routine before executing it.
    for(U a=(U)handoff;a<(U)limit;a+=32)
        __asm__ volatile("ocbp @%0"::"r"(a):"memory");
    for(U a=(U)handoff;a<(U)limit;a+=32)sync(a);
    // Local PC-relative load of the continuation, leaving the data and
    // the original caller's stack and register contract intact.
    W(LITERAL)=(U)handoff;
    *(volatile unsigned short*)HOOK_PC=0xd000 | ((LITERAL-((HOOK_PC+4)&~3u))/4);
    sync(HOOK_PC);
    sync(LITERAL);
}
__asm__(".section .rodata\n.balign 4\n"
 "_installer: .incbin \"install.bin\"\n_inst_end:\n"
 "_auxiliary: .incbin \"aux.bin\"\n_aux_end:\n"
 "_queue_code: .incbin \"queue.bin\"\n_queue_end:\n"
 "_extra: .incbin \"extra.bin\"\n_extra_end:\n"
 "_driver: .incbin \"repeat.bin\"\n_drv_end:\n.text\n");
extern const B queue_code[],queue_end[],extra[],extra_end[],installer[],inst_end[],auxiliary[],aux_end[],driver[],drv_end[];
static U crc(U a,U n){
    U c=~0u;
    while(n--){
        c^=*(const B*)a++;
        for(U k=0;k<8;k++)c=(c>>1)^((0u-(c&1))&0xedb88320u);
    }
    return ~c;
}
static void paste(U a,const B *src,const B *end){
    U line=a&~31u;
    while(src<end)*(volatile B*)a++=*src++;
    for(;line<a;line+=32)sync(line);
}
void apply(void){
    W(RESUME_PTR)=RESUME_PC;
    if(W(0x8c01002c)!=GAME_ENTRY ||
       crc(PPP_ENTRY,0xca)!=PPP_CRC ||
       crc(QUERY_START,0x94)!=QUERY_CRC ||
       crc(STATUS_ENTRY,0x7c)!=STATUS_CRC ||
       crc(MAPLE(0x8c37d1e0),0xa8)!=LIST_CRC ||
       crc(MAPLE(0x8c37c038),0xa4)!=COMPLETION_CRC ||
       crc(MAPLE(0x8c37ea04),32)!=0x9789b776 ||
       crc(NET(0x8c3d5930),0x294)!=PROVIDER_CRC ||
       crc(NET(0x8c3dba74),0x19c6)!=HW_CRC)return;
    paste(NET(0x8c3dba74),installer,inst_end);
    paste(NET(0x8c3dbc2c),auxiliary,aux_end);
    paste(NET(0x8c3dc4e0),queue_code,queue_end);
    paste(NET(0x8c3dca80),extra,extra_end);
    paste(NET(0x8c3dcb88),driver,drv_end);
    // Retire any dirty cached lines before the P2 DMA buffer is used.
    for(U a=NET(0x8c3dd000);a<NET(0x8c3dd400);a+=32)sync(a);
    W(QUERY_PTR)=NET(0x8c3dba74);
    sync(QUERY_PTR);
}
