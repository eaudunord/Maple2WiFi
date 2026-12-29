// Offline Flycast trials. The launcher supplies the exact stock image.
// Bind each module independently and retain the game's own transfer program.
typedef unsigned U;
typedef unsigned char B;
static U runtime_context,runtime_timer;
#define M2W_RUNTIME
#define M2W_MODEM_STORAGE
#include "port_profiles.h"
#ifdef M2W_BBA
#define REG(a) (*(volatile U *)(a))
#else
#ifdef GINSU
#define M2W_TIMING
static U measure_game;
#endif
#ifndef GINSU
#define CHUCHU_CARRIER
#define PS_TRACE
extern volatile U report[12];
#endif
#include "../maple.c"
#include "../shared/probe.c"
#ifdef GINSU
#include "dreamkey.h"
#endif
#endif
#define APP 0x8c010000u
#define LOW 0x8c008300u
volatile U report[12]={0x4d325732};
static U digest(const B *p,U n){
    static const U table[]={0,0x1db71064,0x3b6e20c8,0x26d930ac,
        0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,0xedb88320,0xf00f9344,
        0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
    U v=~0u;
    while(n--){
        v^=*p++;
        v=(v>>4)^table[v&15];
        v=(v>>4)^table[v&15];
    }
    return ~v;
}
static void store(U addr,U value){
    REG(addr)=value;
    __asm__ volatile("ocbp @%0"::"r"(addr):"memory");
}
#ifdef M2W_BBA
#include "ut_lan.h"
#else
#ifdef PS_TRACE
// Sticky browser breadcrumbs, sampled by the existing PS01 list item.
// R4 and R0 are the stock argument and result. Never probe G2 from a trace.
#define path ((volatile B *)(report+9))
static U detect_line(U driver){
    path[0]|=1;
    U rc=((U(*)(U))0x8c0ef08a)(driver);
    path[1]=rc;path[0]|=2;
    return rc;
}
static U dial_line(U driver){
    path[2]=driver;path[0]|=4;
    U rc=((U(*)(U))0x8c0ef08a)(driver);
    path[3]=rc;path[0]|=8;
    return rc;
}
static U other_probe(U arg){
    (void)arg;
    // Stock 0x8c160d76 result when country != 0. No alternate slot access.
    path[4]=1;path[0]|=48;
    return 0xffff0001u;
}
static int opened(U *);
static U *browser_factory(void){
    path[0]|=64;
    U *table=((U*(*)(void))0x8c2fc514)();
    if(table[0]==(U)opened)path[0]|=128;
    return table;
}
// Reuse the inactive tail of the 96-word DMA area, beyond all 192-byte
// stream responses. No stream ACK or sequence is consumed by a snapshot.
static void ps_frame(volatile U *d,U swap){
    d[0]=0x80030006;d[1]=(U)(dma+64)&0xfffffff;
    d[2]=order(0x06c0e080,swap);
    d[3]=order(0x50533031,swap);
    d[4]=order(0x04100001,swap);
    if(report[3]==2 && !(report[4]&64)){
        // State 3 is reserved. Keep polls and opens real for older receivers.
        d[5]=order((report[4]<<16)|0xd900|(B)REG(0x8c28f384),swap);
        d[6]=order((path[0]<<16)|(path[2]<<8)|(B)REG(0x8c28e4c4),swap);
        d[7]=order(0x08020000|((report[5]&255)<<8)|
            (REG(0x8c2fc618)==(U)opened)|((REG(0x8c542260)==(U)opened)<<1),swap);
        d[8]=order(((U)path[1]<<24)|(path[3]<<16)|(path[4]<<8)|12,swap);
        return;
    }
    d[5]=order((report[4]<<16)|(ps_ticks&65535),swap);
    d[6]=order((ps_sent<<16)|(seq&65535),swap);
    d[7]=order(0x08000000|(report[3]<<16)|((report[5]&255)<<8)|ps_flags,swap);
    d[8]=order(((tx.w&255)<<24)|((rx.w&255)<<16)|((ps_closes&255)<<8)|
               (closing<<7)|(op<<4)|(state<<2)|(matched==7),swap);
}
#endif
static int final(void){
    report[4]++;
#ifdef M2W_VISUAL_DIAGNOSTICS
    if(report[4]==1)REG(0xa05f8040)=report[3]==GAME_PROFILE?0x00ff00:0x00ffff;
    if(report[4]==150)REG(0xa05f8040)=0;
#endif
    return finalize();
}
static int opened(U *args){
    report[5]++;
#ifdef GINSU
    measure_game=report[3]==GAME_PROFILE;
    if(report[3]==4 && args && args[5]){
        U *api=(U*)args[5],note[2]={0xe0000000,0},status=0x10000;
        if(!api[2] || !api[3] || !api[4])return 4;
        reset_rings();
        ((void(*)(const U*))api[2])(&status);
        ((void(*)(const U*))api[4])(note);
    }
#else
    // Power Smash gameplay and Dream Passport both read the supported event mask
    // immediately after Open, before interrupts or the first timer tick.
    // Follow the verified SCIF startup order. Carrier follows CONNECT.
    if(args && args[5]){
        const U *api=(const U*)args[5];
        U events=~0u,status=0x30;
        if(!api[4] || !api[2])return 4;
        ((StatusCallback)api[4])(&events);
        ((StatusCallback)api[2])(&status);
    }
#endif
#ifdef GINSU
    int rc=dte_start(args,report[3]==4?3:1);
#else
    int rc=dte_open(args);
    if(!rc)ps_flags|=32;
#endif
    return rc;
}
static void low_jump(void);
#endif
#ifdef GINSU
// Keep the game's original JSR, PR and delay-slot stack store.
// The already computed transfer address is in r9 or r8 respectively.
extern void enter9(void),enter8(void);
__asm__(".text\n.balign 4\n.global _enter9\n_enter9:\nbra _transfer\nmov r9,r4\n"
        ".global _enter8\n_enter8:\nbra _transfer\nmov r8,r4\n");
#else
static int after_read(U,U,U);
#endif
static void bind(U image,U available){
    const struct Profile *p=profiles;
    if(available<256)return;
    report[1]=digest((B*)image,256);
    report[2]=0;
    for(U i=0;i<sizeof profiles/sizeof *p;i++,p++){
        if(report[1]!=p->prefix || p->size>available)continue;
        report[2]=digest((B*)image,p->size);
        if(report[2]!=p->crc)return;
#ifdef M2W_BBA
        if(i>1)return;
#endif
#ifndef M2W_LOW_RAM
        store(image+p->stack,0x8c00d800);
#endif
#ifdef GINSU
        // US Unreal bootstrap only. Accept RGB on initial and return boots.
        if(i==0)store(image+0xb8,0x8b11c802);
        // The alignment words follow RTS and its delay slot. MOV.L at +4
        // reads the pointer at +40. No literal or branch target is shared.
#ifdef M2W_BBA
        if(i==1){
            install_lan(image);
            store(image+p->maple-5996,(U)lan_final);
        }else{
            store(image+p->dispatch+40,(U)(p->r8?enter8:enter9));
            store(image+p->dispatch+4,0x430bd308);
        }
#else
        if(i==3){
            store(image+p->dispatch,(U)low_jump);
            store(image+DK_RETURN-APP,0x412bd101);
            store(image+DK_RETURN-APP+4,0x00090009);
            store(image+DK_RETURN-APP+8,(U)dk_return);
        }else{
            if(i==2)store(image+0x4dbc,(U)low_jump);
            store(image+p->dispatch+40,(U)(p->r8?enter8:enter9));
            store(image+p->dispatch+4,0x430bd308);
        }
#endif
#else
        if(i==1){
            report[9]=report[10]=0;
            // Both alternate adapter tests stop on a nonzero country byte.
            store(image+0xdef58,(U)modem_identity);
            store(image+0x333d20,(U)(modem_identity+1));
            store(image+0x14a6ec,(U)&report[11]);
            store(image+0x31195c,(U)&report[11]);
            store(image+0x333d24,(U)&report[11]);
            store(image+0xdef48,(U)detect_line);
            store(image+0xbd6e0,(U)dial_line);
            store(image+0x104aec,(U)browser_factory);
            store(image+0x14a704,(U)other_probe);
        }
        else store(image+0x253978,(U)&report[11]);
        report[11]=1; // private reset latch, shared only within this module
        store(image+p->dispatch,(U)low_jump);
        store(image+(i==0?READ_SITE:EXIT_READ_SITE),(U)after_read);
#endif
#ifndef M2W_BBA
        if(p->table){
            state=closing=0;get=put=0;
#ifdef PS_TRACE
            ps_ticks=ps_sent=ps_flags=ps_closes=matched=tx.w=rx.w=op=seq=0;
#endif
            modem_storage(p->workspace);
            line_config=0;
            runtime_context=REG(image+p->maple+80);
            runtime_timer=REG(image+p->timer);
            store(image+p->country,(U)modem_identity);
            if(p->probe)store(image+p->probe,(U)modem_id);
            store(image+p->table,(U)opened);
            store(image+p->table+4,(U)dte_close);
            store(image+p->table+8,(U)dte_event);
#ifdef GINSU
            if(i==3)store(image+p->table+8,(U)dk_event);
#endif
            store(image+p->maple-5996,(U)final);
        }
#endif
        report[3]=i+1;report[4]=0;report[5]=0;report[6]++;
        return;
    }
}
#ifdef GINSU
void transfer(U code){
    report[7]=code;
    if(code>=0x8c012000 && code<=0x8cffff0c && !(code&3) &&
       digest((B*)code,244)==0xa0fc2827){
        U src=REG(code-0x2000+16),sectors=REG(code-0x2000+20);
        report[8]=src;report[9]=sectors;
        if(src>=APP && src<code-8192 && !(src&3) && sectors<8192 &&
           sectors*2048<=code-8192-src)bind(src,sectors*2048);
    }
    ((void(*)(void))code)();
}
#endif
void arrive(void){
    U entry=REG(0x8c00e004);
    if(entry==APP)bind(APP,MAX_SIZE);
    ((void(*)(void))entry)();
}
#ifndef M2W_BBA
static void arm(void){
    U id=digest((B*)LOW,14856);
    report[7]=id;
#ifdef GINSU
    if(id==0xec50ef6f || id==0xaed9038d){
#else
    if(id==0x0c2470a3 || id==0x24fd9afa){
#endif
        store(LOW+0x368,(U)arrive);
        store(LOW+0x364,0x0009402b);
        store(LOW+0x360,(REG(LOW+0x360)&65535)|0xd0010000);
    }
}
#ifndef GINSU
static int after_read(U file,U n,U dest){
    U reader=report[3]==1?READ_FN:EXIT_READ_FN;
    int rc=((int(*)(U,U,U))reader)(file,n,dest);
    if(dest==LOW && !rc)arm();
    return rc;
}
#endif
static void low_jump(void){
    arm();((void(*)(void))LOW)();
}
#endif
// A loader may substitute the first startup literal. Restore it before
// hashing. The common entry prologue has already configured the CPU.
void first(void){
    if(REG(APP+44)==(U)first)store(APP+44,PRIMARY_ENTRY);
    bind(APP,PRIMARY_SIZE);
    ((void(*)(void))PRIMARY_ENTRY)();
}
