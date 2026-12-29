// Run from uncached P2 after KOS has shut down. No BIOS or game calls.
#define M2W_STREAM
#include <stddef.h>
void *memcpy(void *d,const void *s,size_t n){
    for(size_t i=0;i<n;i++)((unsigned char*)d)[i]=((const unsigned char*)s)[i];
    return d;
}
#include "install.h"
#include "pull.h"
#define REG(a) (*(volatile uint32_t *)(a))
#define MAPLE(n) REG(0xa05f6c00u+(n))
#define REQUEST ((volatile uint32_t *)0xacf04000)
#define RESPONSE ((volatile uint32_t *)0xacf04020)
Plan plan __attribute__((section(".params")))={0};
#include "dma_pull.h"
#if defined(M2W_CHUCHU) || defined(M2W_CATALOG)
#include "cycle.h"
#include "cycle_meta.h"
#endif
#ifdef M2W_CATALOG
volatile unsigned selection[4] __attribute__((section(".params")))={0};
#endif
static void halt(unsigned color){
    // Fatal transfer errors cannot return to the menu. Keep the error screen.
    REG(0xa05f8040)=color;
    unsigned rgb=((color>>8)&0xf800)|((color>>5)&0x7e0)|((color>>3)&31);
    for(unsigned i=0;i<640*480;i++)((volatile uint16_t*)0xa5000000)[i]=rgb;
    for(;;)__asm__ volatile("nop");
}
void run(void){
    if(MAPLE(0x18)&1)halt(0xff8000);
    failed=0;
    MAPLE(0x8c)=0x6155404f;
    MAPLE(0x10)=0;
    MAPLE(0x80)=50000u<<16;
    MAPLE(0x14)=1;
#ifdef M2W_CATALOG
    int ok=0;
    if(selection[0]==2){
        Pair pair=initial_pair;
        pair.game.hash=selection[2];pair.web.hash=selection[3];
        ok=receive_image(GAME,3980,pair.game,pair);
    }else if(selection[0]==1){
        ok=stream_install_hash((uint8_t*)0xac010000,&plan,fetch,selection[1]);
    }
#elif defined(M2W_CHUCHU)
    int ok=receive_image(GAME,3980,initial_pair.game,initial_pair);
#else
    int ok=stream_install((uint8_t*)0xac010000,&plan,fetch);
#endif
    MAPLE(0x14)=0;
    REG(0xa05f6900)=1u<<12; // acknowledge Maple DMA completion
    if(!ok)halt(failed?0xff8000:0xff0030);
#ifdef M2W_CATALOG
    if(selection[0]==2)((Image*)(GAME|0x20000000u))->start();
#elif defined(M2W_CHUCHU)
    ((Image*)(GAME|0x20000000u))->start();
#endif
#ifdef M2W_VISUAL_DIAGNOSTICS
    REG(0xa05f8040)=0x00ff00;
#endif
}
