// ChuChu Rocket US v1.007. Two independently linked transport overlays.
#include <stdint.h>
#include <stddef.h>
void *memcpy(void *d,const void *s,size_t n){
    for(size_t i=0;i<n;i++)((uint8_t*)d)[i]=((const uint8_t*)s)[i];
    return d;
}
#define M2W_RUNTIME
#define CYCLE_PAYLOAD
#ifdef BROWSER
#define M2W_FINAL_CLOSE
#define M2W_MODEM_STORAGE
#define runtime_context 0x8c3c08b4u
#define runtime_timer 0x8c267774u
#else
// The overlay transfer and gameplay never run concurrently. Reuse its
// existing uncached DMA destination while the modem owns the bus slot.
#define M2W_CYCLE_DMA 0x8c00c400u
#define CHUCHU_CARRIER
#define runtime_context 0x8c313e40u
#define runtime_timer 0x8c14abc4u
#endif
#include "../maple.c"
#include "probe.c"
static U crc(const B *p,U n){
    U v=~0u;
    while(n--){
        v^=*p++;
        for(unsigned i=0;i<8;i++)v=(v>>1)^((0u-(v&1))&0xedb88320u);
    }
    return ~v;
}
#define MAPLE(n) REG(0xa05f6c00u+(n))
#ifdef BROWSER
// Confine exit diagnostics to the aligned modem DMA buffer.
#define REQUEST ((volatile uint32_t *)((U)dma|0x20000000u))
#define RESPONSE (REQUEST+8)
#else
#define REQUEST ((volatile uint32_t *)0xac00c400u)
#define RESPONSE ((volatile uint32_t *)0xac00c420u)
#endif
#include "dma_pull.h"
#include "pull.h"
#include "cycle.h"
static void activate(void);
volatile Image image __attribute__((section(".entry")))={activate};
extern U bss_start[],bss_end[];
static void clear_state(void){
    for(U *p=bss_start;p<bss_end;p++)*p=0;
    session=image.pair.generation*257u;
}
static void stop(U code){
#ifdef M2W_VISUAL_DIAGNOSTICS
    REG(0xa05f8040)=0xff0000|code;
#endif
    for(;;)__asm__ volatile("nop");
}
static void transfer(void){
    if(MAPLE(0x18)&1)stop(4);
    failed=0;
    MAPLE(0x8c)=0x6155404f;
    MAPLE(0x10)=0;
    MAPLE(0x80)=50000u<<16;
    MAPLE(0x14)=1;
    // The next overlay is outside this image. Carry the small header
    // directly, without two temporary copies on the game stack.
#ifdef BROWSER
    volatile Image *next=(volatile Image *)(GAME|0x20000000u);
    volatile Part *part=&image.pair.game;
    U capacity=3980;
#else
    volatile Image *next=(volatile Image *)(WEB|0x20000000u);
    volatile Part *part=&image.pair.web;
    U capacity=0xe00;
#endif
    U len=part->length;
    int ok=len>=sizeof(Image) && pull((B*)next,capacity,len,part->hash,fetch);
    if(ok){
        next->pair.game.length=image.pair.game.length;
        next->pair.game.hash=image.pair.game.hash;
        next->pair.web.length=part==&image.pair.web?len:image.pair.web.length;
        next->pair.web.hash=image.pair.web.hash;
        next->pair.generation=image.pair.generation+1;
    }
    MAPLE(0x14)=0;
    REG(0xa05f6900)=1u<<12;
    if(!ok)stop(5);
}
static void write_word(U addr,U v){
    REG(addr)=v;
    __asm__ volatile("ocbp @%0"::"r"(addr):"memory");
}
static int final(void){
#ifdef M2W_VISUAL_DIAGNOSTICS
    static U ticks;
    if(++ticks<=180)
#ifdef BROWSER
        REG(0xa05f8040)=0xffff;
#else
        REG(0xa05f8040)=0xff00;
#endif
    else if(ticks==181)REG(0xa05f8040)=0;
#endif
    return finalize();
}
#ifndef BROWSER
// This call is AFTER the stock SG_DPLDR read. Preserve the shutdown call.
static void leave_game(void){
    ((void(*)(void))0x8c01e948)();
    if(crc((B*)LOW,14856)!=0x0c2470a3)return;
    U sr;
    __asm__ volatile("stc sr,%0":"=r"(sr));
    U masked=sr|240;
    __asm__ volatile("ldc %0,sr"::"r"(masked):"memory");
    for(U a=0x8c00c400;a<0x8c00d800;a+=32)
        __asm__ volatile("ocbi @%0"::"r"(a):"memory");
    transfer();
    write_word(LOW+0x368,REG(0xac00ca00));
    write_word(LOW+0x364,0x0009402b);
    write_word(LOW+0x360,(REG(LOW+0x360)&65535)|0xd0010000);
    __asm__ volatile("ldc %0,sr"::"r"(sr):"memory");
}
static void activate(void){
    clear_state();
    REG(0x8c10fbb4)=(U)dte_open;
    REG(0x8c10fbb8)=(U)dte_close;
    REG(0x8c10fbbc)=(U)dte_event;
    REG(0x8c142c90-5996)=(U)final;
    REG(0x8c14ab60)=(U)modem_identity;
    REG(0x8c0f2a7c)=(U)leave_game;
}
#else
#define DK_RINGS 0x8c1d6d38
#define DK_TX 0x8c351e6c
#define DK_RX 0x8c355f02
#define DK_STATUS 0x8c359f9c
#include "../runtime/dreamkey.h"
static int browser_open(U *a){
    if(a && a[5]){
        U *api=(U*)a[5],note[2]={0xe0000000,0},status=0x10000;
        reset_rings();
        ((void(*)(const U*))api[2])(&status);
        ((void(*)(const U*))api[4])(note);
    }
    // Verified ChuChu US DreamKey physical modem workspace.
    modem_storage(0x8c29ca48);
    return dte_start(a,3);
}
// Reserved PS01 indices carry a checkpoint and one observed word.
// A missing diagnostic reply must never select a different boot path.
static void marker(U stage,U value){
    U sr;
    __asm__ volatile("stc sr,%0":"=r"(sr));
    __asm__ volatile("ldc %0,sr"::"r"(sr|240):"memory");
    if(!(MAPLE(0x18)&1)){
        U list=MAPLE(4),mode=MAPLE(0x10),enabled=MAPLE(0x14),speed=MAPLE(0x80);
        MAPLE(0x10)=0;
        MAPLE(0x8c)=0x6155404f;
        MAPLE(0x80)=50000u<<16;
        MAPLE(0x14)=1;
        failed=0;
        // DreamKey can abandon the list builder without dte_close.
        if(stage==1 && value==3)final_close();
        fetch(0xcc000000|stage,value);
        MAPLE(0x14)=0;
        REG(0xa05f6900)=1u<<12;
        MAPLE(4)=list;
        MAPLE(0x80)=speed;
        MAPLE(0x10)=mode;
        MAPLE(0x14)=enabled;
    }
    __asm__ volatile("ldc %0,sr"::"r"(sr):"memory");
}
// Only the confirmed Exit to Game fallback dereferences this vector.
// The MAIGO lookup, confirmation dialog and all other exits stay stock.
static void return_game(U command){
    U stage=1,v;
    marker(stage,command);
#define CHECK(actual,expected) do{++stage;v=(actual);if(v!=(expected))goto fallback;}while(0)
    CHECK(command,3);
    CHECK(crc((B*)LOW,0x362),0x94696a46);
    CHECK(REG(LOW+0x368),(U)activate);
    CHECK(REG(LOW+0x364),0x0009402b);
    CHECK(*(volatile uint16_t*)(LOW+0x362),0xd001);
    CHECK(crc((B*)(LOW+0x36c),0x1544-0x36c),0x0f1a5854);
    CHECK(crc((B*)(LOW+0x154c),14856-0x154c),0x892ff5f7);
    CHECK(REG(LOW+0x1544),0x8ced4000);
#undef CHECK
    // SG_DPLDR clears this word at 8c009398 and increments it at
    // 8c00941e..9426 while GD-ROM status is busy. Timing varies by drive.
    marker(11,REG(LOW+0x1548));
    write_word(LOW+0x11f8,(U)"1ST_READ.BIN;1");
    ((void(*)(void))LOW)();
    return;
fallback:
    marker(stage,v);
    ((void(*)(U))REG(0x8c0000e0))(command);
}
static void (*exit_vector)(U)=return_game;
static void activate(void){
    if(REG(0x8c00e004)!=APP)stop(2);
    if(image.pair.generation&1){
        if(crc((B*)APP,WEB_SIZE_CC)!=WEB_CRC_CC)stop(3);
        clear_state();
        REG(0x8c1dd51c)=0x8c00d800;
        REG(0x8c246084)=(U)browser_open;
        REG(0x8c246088)=(U)dte_close;
        REG(0x8c24608c)=(U)dk_event;
        REG(0x8c0ddd70)=0x412bd101;
        REG(0x8c0ddd74)=0x00090009;
        REG(0x8c0ddd78)=(U)dk_return;
        REG(0x8c249020-5996)=(U)final;
        REG(0x8c26767c)=(U)modem_identity;
        REG(0x8c061e24)=(U)&exit_vector;
        image.pair.generation++;
        marker(0,(U)activate);
    }else{
        U actual=crc((B*)APP,GAME_SIZE_CC);
        marker(12,actual);
        if(actual!=GAME_CRC_CC)stop(3);
        image.pair.generation--;
        transfer();
        ((Image*)GAME)->start();
        marker(13,REG(0x8c0f2a7c));
    }
    ((void(*)(void))APP)();
    stop(6);
}
#endif
