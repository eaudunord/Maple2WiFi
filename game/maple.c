// Quake III and Alien Front Online USA, Katana DTE API. Timer owns tx.w/rx.r. Reply processing owns tx.r/rx.w.
typedef unsigned int U;
typedef unsigned char B;
typedef struct {B *buf; U len;} Transfer;
typedef U *(*Callback)(Transfer *);
#ifdef M2W_MODEM_STORAGE
typedef struct { volatile U r,w; B *data; } Queue;
static Queue rx,tx;
static void modem_storage(__UINTPTR_TYPE__ address){
    rx.data=(B*)address;
    tx.data=address?(B*)(address+512):0;
}
#else
// In-place drivers link their queues inside the displaced modem slot.
typedef struct { volatile U r,w; B data[512]; } Queue;
static Queue rx,tx;
#endif
#ifndef M2W_REGISTERS
static Callback get,put;
#ifdef CHUCHU_CARRIER
#include "shared/carrier.h"
#endif
#endif
static volatile U state,closing;
static U session,seq,op,count,credit;
#ifdef CE_RX6
static U serial_version,open_misses;
#define SERIAL_VERSION serial_version
#define SERIAL_CREDIT (serial_version==6?224u:192u)
#else
#define SERIAL_VERSION 1u
#define SERIAL_CREDIT 192u
#endif
#if defined(M2W_CE)
// The WinCE driver, rather than this endpoint, owns DMA buffers.
#elif defined(M2W_CYCLE_DMA)
#define dma (*(U (*)[96])M2W_CYCLE_DMA)
#elif defined(PS_TRACE)
// Place this first in BSS to avoid a second cache-line alignment gap.
static U dma[96] __attribute__((aligned(32),section(".bss.ps_dma")));
#elif defined(AT_TRACE) || defined(M2W_RUNTIME)
static U dma[96] __attribute__((aligned(32)));
#else
static U dma[264] __attribute__((aligned(32)));
#endif
#define REG(a) (*(volatile U *)(a))
#ifdef M2W_RUNTIME
#define CONTEXT runtime_context
#define TIMER_ADDR runtime_timer
#define DMA_ALIAS 0xa0000000u
#elif defined(M2W_SHARED)
extern U maple_context;
extern void katana_timer(char,void (*)(void));
#define CONTEXT ((U)&maple_context)
#define DMA_ALIAS 0xa0000000u
#define TIMER_ADDR katana_timer
#elif defined(ALIEN_FRONT)
#define CONTEXT 0x0ccc998c
#define DMA_ALIAS 0xa0000000
#define TIMER_ADDR 0x0c20b5fc
#else
#define CONTEXT 0x8c53b168
#define DMA_ALIAS 0x20000000
#define TIMER_ADDR 0x8c1323e0
#endif
#define TIMER ((void (*)(char,void (*)(void)))TIMER_ADDR)
static U min(U a,U b){return a<b?a:b;}
#ifdef M2W_TIMING
// UTDC initializes TMU0 at Pphi/64. Never write the game's timer.
static volatile U tx_mark,rx_mark,last_pump,rx_delay,pump_gap;
static U sample,measuring;
#ifndef M2W_CLOCK
#define M2W_CLOCK REG(0xffd8000c)
#endif
static U elapsed(U mark){
    return min((mark-M2W_CLOCK)>>7,1022)+1;
}
#endif
#ifdef PS_TRACE
static volatile U ps_ticks,ps_sent,ps_flags,ps_closes;
static void ps_frame(volatile U *d,U swap);
#endif
static U order(U x,U swap){return swap?__builtin_bswap32(x):x;}
#if defined(RELOAD_MODEM) || defined(VC_BASE)
#define M2W_EARLY_REPLY
// A timer or service callback can run after DMA but before list construction.
// Neither callback spins or invokes game code with the claim held.
static volatile B reply_busy;
static void accept_reply(volatile U *,U);
static int claim_reply(void){
    U ok;
    __asm__ volatile("tas.b @%1\n\tmovt %0":"=r"(ok):"r"(&reply_busy):"memory","t");
    return ok;
}
static void release_reply(void){
    __asm__ volatile("":::"memory");
    reply_busy=0;
}
static void completed_reply(void){
    if(!claim_reply())return;
    volatile U *r=(volatile U*)((U)dma|DMA_ALIAS);
    // The builder poisons word 0 before submitting. Check MDST after the
    // header, so a transfer that has only just started cannot be consumed.
    if(op==2 && r[0]!=~0u && !(REG(0xa05f6c18)&1))
        accept_reply(r,!(REG(0xa05f6ce8)&1));
    release_reply();
}
#endif
#ifndef M2W_REGISTERS
#include "shared/dtr.h"
static void pump(void){
    dtr_service();
    B buf[128];
    Transfer t={buf,0};
#ifdef PS_TRACE
    ps_ticks++;
#endif
    if(!state || closing)return;
#ifdef M2W_EARLY_REPLY
    completed_reply();
#endif
#ifdef M2W_TIMING
    if(measuring){
        if(last_pump)pump_gap=elapsed(last_pump);
        last_pump=M2W_CLOCK;
    }
#endif
#ifdef CHUCHU_CARRIER
    carrier_report();
#endif
    for(U i=0;i<4 && put && rx.w!=rx.r;i++){
        U n=min(rx.w-rx.r,128);
        for(U j=0;j<n;j++)buf[j]=rx.data[(rx.r+j)&511];
        t.buf=buf;t.len=n;
        U *p=put(&t);
        if(!p || !*p)break;
#ifdef M2W_TIMING
        if(rx_mark){rx_delay=elapsed(rx_mark);rx_mark=0;}
#endif
        rx.r+=min(*p,n);
    }
    for(U i=0;i<4 && get;i++){
        U n=min(512-(tx.w-tx.r),128);
        if(!n)break;
        t.buf=buf;t.len=n;
        U *p=get(&t);
        if(!p || !*p)break;
        n=min(*p,n);
#ifdef M2W_TIMING
        if(measuring && tx.w==tx.r)tx_mark=M2W_CLOCK;
#endif
        for(U j=0;j<n;j++)tx.data[(tx.w+j)&511]=buf[j];
        tx.w+=n;
    }
}
static int dte_start(U *a,U profile){
    if(!a || !a[5])return 4;
#ifdef M2W_MODEM_STORAGE
    if(!rx.data || !tx.data)return 4;
#endif
    state=0;
    Callback *api=(Callback*)a[5];
    line_config=(B*(*)(void))api[3];
    line_bits=line_drop=line_events=line_edges=0;
    // Plain DTE profiles do not otherwise register for changes. Request
    // only the configuration event. DreamKey owns its two-word mask.
    if(profile==1 && line_config && api[4]){
        U mask[2]={0x20000000,0};
        ((void(*)(const U*))api[4])(mask);
    }
    get=api[0];put=api[1];
#ifdef PS_TRACE
    ps_flags=!!get|(!!put<<1)|(!!api[2]<<2)|(!!api[4]<<3)|16;
#endif
#ifdef CHUCHU_CARRIER
    line_status=profile==2?(StatusCallback)api[2]:0;
    carrier_open(line_status);
#endif
    rx.r=rx.w=tx.r=tx.w=seq=op=closing=0;
#ifdef M2W_TIMING
    sample=measuring=tx_mark=rx_mark=last_pump=rx_delay=pump_gap=0;
#endif
    session=(session+1)&65535;
    if(!session)session=1;
    for(U i=0;i<sizeof(dma)/sizeof(*dma);i+=8)__asm__ volatile("ocbi @%0"::"r"(dma+i):"memory");
    state=1;
    TIMER(1,pump);
    return 0;
}
int dte_open(U *a){
#ifdef CHUCHU_CARRIER
    return dte_start(a,2);
#else
    return dte_start(a,1);
#endif
}
int dte_close(void *unused){
#ifdef PS_TRACE
    ps_closes++;
#endif
    line_config=0;
    TIMER(0,0);
    pump();
    closing=1;
    return 1;
}
#endif

#ifndef M2W_QUEUE_MASK
#define M2W_QUEUE_MASK 511u
#endif
// Consume one validated reply without starting another transfer.
static void accept_reply(volatile U *r,U swap){
    U key=(session<<16)|seq;
    if(op && order(r[1],swap)==key){
        U h=order(r[0],swap),control=order(r[2],swap),m=(control>>16)&255;
        if((h&0xffffff)==0xe0c081 && (h>>24)==2+((m+3)>>2) &&
           (control>>24)==op && (control&255)==SERIAL_VERSION && m<=credit){
            for(U i=0;i<m;i++){
                B c=order(r[3+i/4],swap)>>(24-8*(i&3));
                rx.data[(rx.w+i)&M2W_QUEUE_MASK]=c;
#ifdef CHUCHU_CARRIER
                carrier_byte(c);
#endif
            }
#ifdef M2W_TIMING
            if(op==1)measuring=measure_game && ((control>>8)&255)==0x54;
            if(measuring && m && rx.r==rx.w)rx_mark=M2W_CLOCK;
#endif
            rx.w+=m; tx.r+=count;
            if(op==3){state=0;op=0;return;}
            state=2;seq=(seq+1)&65535;
            op=0;
        }
    }
}
#ifdef M2W_CE
static void ce_transfer(void);
#endif
#ifdef TELEMETRY
static void monitor_frame(volatile U *d,U swap);
#endif
#ifdef M2W_CE
// Caller supplies 51 request words and 51 (v1) or 59 (v6) reply words.
// Set the reply header to all ones on timeout. No direct DMA from WinCE.
static U ce_frame(volatile U *request,volatile U *r){
    if(!state)return 0;
    volatile U *d=request;
    U swap=0;
#else
// Called in place of the final EOL setter at 8c128c50. Previous DMA is idle.
int finalize(void){
    U ctx=REG(CONTEXT);
    volatile U *last=(volatile U*)REG(ctx+0xfcc);
    *last|=0x80000000;
#ifdef TELEMETRY
    if(!state && (trace[0]&15))return 0;
#elif defined(PS_TRACE)
    if(!state && (report[4]&63)!=1)return 0;
#else
    if(!state)return 0;
#endif
    U start=REG(ctx+0x10a8+4*(REG(ctx+0x10b8)&1));
    U words=REG(ctx+0xfd8);
    U capacity=REG(ctx+0x10ac)-REG(ctx+0x10a8);
    if(capacity<212 || capacity>24576 || !words || words>capacity/4-53 ||
       (U)last-start>capacity-4*(words+53))return 0;
    volatile U *d=last+words;

    U swap=!(REG(0xa05f6ce8)&1);
    volatile U *r=(volatile U*)((U)dma|DMA_ALIAS);
#endif
#ifdef TELEMETRY
#ifdef AT_TRACE
    if(!state || (!(trace[0]&15) && trace[0]-at_changed<480)){
#else
    if(!state){
#endif
        monitor_frame(d,swap);
        *last&=0x7fffffff;
        return 0;
    }
#endif
#ifdef PS_TRACE
    // One diagnostic in place of a poll, at most once per 64 callbacks.
    // Let the normal stream run uninterrupted after CONNECT.
    if(!state || ((report[4]&63)==1 && matched!=7)){
        ps_frame(d,swap);
        *last&=0x7fffffff;
        return 0;
    }
    ps_sent++;
#endif
#ifdef M2W_EARLY_REPLY
    if(!claim_reply())return 0; // EOL already set on the original list
#endif
    accept_reply(r,swap);
#ifdef CE_RX6
    // A legacy adapter ignores v6. Switch only before any DATA can be
    // delivered. A new session id also rejects a delayed v6 OPEN reply.
    if(op==1 && serial_version==6 && ++open_misses==3){
        serial_version=1;
        if(!(session=(session+1)&65535))session=1;
    }
#endif
    if(!state){
#ifdef M2W_EARLY_REPLY
        release_reply();
#endif
        return 0;
    }
#ifdef M2W_CE
    ce_transfer();
#endif
    U key=(session<<16)|seq;
    if(!op){
        op=state==1?1:(closing && tx.r==tx.w?3:2);
        count=op==2?min(tx.w-tx.r,192):0;
        credit=op==2&&!closing?min((M2W_QUEUE_MASK==511u?512u:M2W_QUEUE_MASK)-(rx.w-rx.r),SERIAL_CREDIT):0;
#ifdef M2W_TIMING
        // Freeze the trailer across retries. Never displace payload bytes.
        sample=0;
        if(measuring && op==2 && count<=188){
            sample=(pump_gap<<20)|(rx_delay<<10);
            if(count && tx_mark)sample|=elapsed(tx_mark);
            rx_delay=pump_gap=0;
        }
        if(count)tx_mark=0;
#endif
#ifdef M2W_CE
        if(!rx_allowed)credit=0;
#endif
    }
    r[0]=0xffffffff;
#ifdef M2W_EARLY_REPLY
    release_reply();
#endif
    U len=2+((count+3)>>2);
#ifdef M2W_TIMING
    if(sample){d[3+len]=order(sample,swap);len++;}
#endif
#ifndef M2W_CE
    d[0]=0x80030000|len; d[1]=(U)dma&0xfffffff;
    enum {header=2};
#else
    enum {header=0};
#endif
    d[header]=order((len<<24)|0xc0e080,swap);
    d[header+1]=order(key,swap);
    d[header+2]=order((op<<24)|(count<<16)|(credit<<8)|SERIAL_VERSION,swap);
#ifdef M2W_TIMING
    if(sample)d[header+2]^=order(3,swap);
#endif
    for(U i=0;i<count;i+=4){
        U v=0;
        for(U j=0;j<4;j++)v=(v<<8)|(i+j<count?tx.data[(tx.r+i+j)&M2W_QUEUE_MASK]:0);
        d[header+3+i/4]=order(v,swap);
    }
#ifdef M2W_CE
    return len+1;
#else
    *last&=0x7fffffff;
    return 0;
#endif
}
