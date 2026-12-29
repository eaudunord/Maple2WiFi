#ifndef NT_LAN
#include "layout.h"
#endif
/* Ver.2, experimental. Stream commands are wire bytes. */
typedef unsigned int u32;
typedef unsigned char u8;
typedef u8 *(*callback)(u32,int,int,int);
#define CB ((volatile u32 *)CB_ADDR)
typedef struct {
    volatile u32 pending,id,seq,op,sent,head,amount,got,need,misses,closing;
    volatile u32 tail,length[4],color,ticks;
    u8 rx[1514];
} Link;
// Keep the native callback literals at NET(0x8c3dbdfc)..NET(0x8c3dbe0b) intact.
Link link_state __attribute__((section(".state"), aligned(32)));
#define L link_state
#define QUEUE __attribute__((section(".queue"),noinline))
#define AUX __attribute__((section(".aux")))
static inline void indicate(u32 color){
#ifdef M2W_VISUAL_DIAGNOSTICS
    L.color=color;
    L.ticks=121;
#else
    (void)color;
#endif
}
AUX int present(int kind) { return kind==4?0:-1; }
// PSO supplies two fixed 3200-byte default serial rings in the gameplay
// image. Other ntLan games use their own reserved resident storage.
// Never follow a caller-supplied PPP pointer or use physical G2 memory.
static QUEUE int available(void){
#ifdef NT_LAN
    // The alternate entry allocates a private queue within the resident.
    return 1;
#else
    if(*(volatile u32*)PPP_OPEN)return 0;
    volatile u32 *v=(volatile u32*)PPP_OVERRIDES;
    return !(v[0]|v[1]|v[2]|v[3]);
#endif
}
static inline u8 *slot(u32 index){
    return (u8*)PPP_RINGS+1600u*(index&3);
}
static QUEUE void reset_link(void){
    L.op=0;L.pending=L.amount=L.head=L.tail=L.sent=L.got=L.need=0;
}
AUX int open_link(int unused) {
    (void)unused;
    if(L.op || !available())return -1;
    L.id=(L.id+1)&65535;
    if(!L.id)L.id=1;
    L.seq=L.sent=L.head=L.tail=L.got=L.need=L.amount=0;
    L.pending=L.misses=L.closing=0;
    indicate(0x0040ff);
    L.op=1;
    return 0;
}
AUX int stop(void) {
    if(CB[0] || CB[1])return -2;
    if(!L.op)return 0;
    L.closing=1;
    if(!L.pending && L.head==L.tail)L.op=3;
    return 0;
}
AUX int mac(int handle, u8 *p, int *len) {
    (void)handle;
    if (*len < 6) return -1;
    p[0]=2; p[1]=0x4d; p[2]=0x32; p[3]=0x57; p[4]=0; p[5]=2; *len=6;
    return 0;
}
static int deliver(const u8 *frame, int n) {
    if (n<14 || n>1514 || frame[12]!=8) return -2;
    if (frame[13]!=6 && frame[13]!=0) return -2;
    u32 h=CB[frame[13]==0];
    if (!h) return -2;
    callback cb=(callback)(h|0x80000000u);
    u8 *p=cb(h,0,n,0);
    if (!p) return -1;
    for (int i=0;i<n;i++) p[i]=frame[i];
    cb(h,1,n,0);
    return 0;
}

// Copy synchronously. The caller reuses its staging buffer immediately.
// Only publish a slot after its prefix and entire payload have been copied.
QUEUE int send_frame(const u8 *p,int n){
    if(n<14 || n>1514)return -2;
    u32 sr,masked;
    __asm__ volatile("stc sr,%0\n\tmov %0,%1\n\tor %2,%1\n\tldc %1,sr"
        :"=&r"(sr),"=&r"(masked):"r"(0xf0):"memory");
    u32 tail=L.tail;
    int result=-2;
    if(!L.closing && (L.op==1 || L.op==2) && available()){
        result=-1;
        if(tail-L.head<4){
            u8 *dst=slot(tail);
            dst[0]=n>>8;dst[1]=n;
            for(int i=0;i<n;i++)dst[i+2]=p[i];
            L.length[tail&3]=n+2;
            __asm__ volatile("" ::: "memory");
            L.tail=tail+1;
            result=0;
        }
    }
    __asm__ volatile("ldc %0,sr"::"r"(sr):"memory");
    return result;
}
// The consumer owns head and sent. Take one tail snapshot per new
// request. A retry can see new slots but never extends its wire length.
static QUEUE u32 gather(u8 *dst){
    u32 limit=L.pending?L.amount:512;
    u32 i=L.head,off=L.sent,end=L.tail,n=0;
    while(i!=end && n<limit){
        const u8 *src=slot(i);
        u32 len=L.length[i&3];
        while(off<len && n<limit)dst[n++]=src[off++];
        off=0;i++;
    }
    return n;
}
// Retire each frame as soon as its last byte is ACKed, including when
// one Maple transfer finishes one frame and starts the next.
static QUEUE void retire(void){
    u32 n=L.sent+L.amount;
    L.amount=0;
    while(n && L.head!=L.tail){
        u32 len=L.length[L.head&3];
        if(n<len)break;
        n-=len;
        L.head++;
    }
    L.sent=n;
}
static void be16(u8 *p,u32 n){p[0]=n>>8;p[1]=n;}
static u32 read16(const u8 *p){return (p[0]<<8)|p[1];}
__attribute__((section(".extra"))) int request(u8 *p){
    if(!L.op)return 0;
    // Accept a first DHCP packet during OPEN. Only DATA can carry it.
    if(!available()){reset_link();return 0;}
    u32 n=L.op==2?gather(p+12):0;
    L.pending=1;L.amount=n;
    u32 pad=(n+3)&~3u;
    p[0]=2+pad/4;p[1]=0xc0;p[2]=0xe0;p[3]=0x80;
    be16(p+4,L.id);be16(p+6,L.seq);
    p[8]=L.op; be16(p+9,n);p[11]=4;
#ifdef OUTTRIGGER_DHCP
    if(L.op==1 && route_probe)p[11]=8;
#endif
    for(u32 i=n;i<pad;i++)p[i+12]=0;
    return 12+pad;
}
int response(const u8 *p,u32 size){
    if(!L.pending || !L.op || size<12)return -1;
    u32 n=read16(p+9);
    int version_ok=p[11]==4;
#ifdef OUTTRIGGER_DHCP
    int dcnet=L.op==1 && route_probe && p[11]==8;
    version_ok|=dcnet;
#endif
    if(p[0]*4u+4!=size || size!=12+((n+3)&~3u) || n>512 ||
       p[1]!=0xe0 || p[2]!=0xc0 || p[3]!=0x81 || p[8]!=L.op ||
       read16(p+4)!=L.id || read16(p+6)!=L.seq || !version_ok ||
       (L.op!=2 && n))return -1;
#ifdef OUTTRIGGER_DHCP
    if(L.op==1)discover_attempts=dcnet?6:3;
#endif
    L.pending=0;
    L.seq=(L.seq+1)&65535;
    retire();
    if(L.op==3){L.op=L.got=L.need=0;return 0;}
    if(L.op==1)indicate(0x00ffff);
    L.op=2;
    int result=0;
    for(u32 i=0;i<n;i++){
        u8 b=p[i+12];
        if(L.got<2)L.need=(L.need<<8)|b;
        else L.rx[L.got-2]=b;
        if(++L.got==2 && (L.need<14 || L.need>1514)){reset_link();L.op=3;return -2;}
        if(L.got==L.need+2){
            result=deliver(L.rx,L.need);
            L.got=L.need=0;
        }
    }
    return result;
}

// The driver code overlays the inactive
// BBA interrupt routine. Do not register the original interrupt handler.
#define V(a) (*(volatile u32 *)(a))
// In-place wire conversion only while Maple DMA is idle. The DMA buffer
// is exclusively accessed through P2, never the cached alias.
#ifdef NT_LAN
static u32 nt_dma[256] __attribute__((aligned(32)));
#define RX ((u32)nt_dma|0x20000000u)
#else
#define RX NET(0xac3dd000u)
#endif
#define TEMP ((u8*)RX)
static void finish(int early){
    volatile u32 *buf=(volatile u32*)RX;
    u32 count=(buf[0]>>24)+1;
    if(count>=3 && count<=131){
        for(u32 i=0;i<count;i++)buf[i]=__builtin_bswap32(buf[i]);
        response(TEMP,count*4);
        // A malformed or stale reply must not be converted a second time.
        if(early)buf[0]=0xffffffff;
    }
    if(!L.pending)L.misses=0;
    else if(!early && ++L.misses>=180){
        indicate(0xff0000);
        reset_link();
        return;
    }
    if(L.op && L.closing && !L.pending && L.head==L.tail)L.op=3;
#ifdef OUTTRIGGER_DHCP
    // Older firmware ignores marker 8. Start a distinct legacy session
    // rather than changing a pending request under the same ID.
    if(L.op==1 && route_probe && L.misses>=12){
        route_probe=0;
        L.id=L.id==65535?1:L.id+1;
        L.pending=0;
    }
#endif
}
int maple_final(void){
    u32 ctx=V(MAPLE_CTX);
    volatile u32 *last=(volatile u32*)V(ctx+0xfcc);
    *last|=0x80000000;
#ifdef M2W_VISUAL_DIAGNOSTICS
    if(L.ticks)V(0xa05f8040)=--L.ticks?L.color:0;
#endif
    if(!L.op || (V(0xa05f6c18)&1) || !(V(0xa05f6ce8)&1))return 0;
    if(L.pending)finish(0);
    if(!L.op)return 0;
    u32 words=V(ctx+0xfd8);
    u32 start=V(ctx+0x10a8+4*(V(ctx+0x10b8)&1));
    u32 capacity=V(ctx+0x10ac)-V(ctx+0x10a8);
    // Reserve a complete 512-byte transfer before claiming any bytes.
    if(capacity!=12288 || words<3 || words>capacity/4-133 ||
       (u32)last-start>capacity-4*(words+133))return 0;
    u32 count=request(TEMP)/4;
    if(count<3 || count>131)return 0;
    volatile u32 *d=last+words;
    d[0]=0x80030000|(count-1);
    d[1]=RX&0x0fffffff;
    // The in-place request is word aligned and padded. Read each
    // uncached DMA word once, including an incomplete final record.
    for(u32 i=0;i<count;i++)d[2+i]=__builtin_bswap32(V(RX+4*i));
    __asm__ volatile("" ::: "memory");
    V(RX)=0xffffffff;
    *last&=0x7fffffff;
    return 0;
}
AUX int link_ready(void){return L.op==2 && !L.closing;}

#ifndef NT_LAN
// Stock Maple releases the list lock before this status call. Preserve
// its return value. Never start a transfer or count a timeout here.
static QUEUE u32 maple_complete(void){
    if(L.pending && !(V(0xa05f6c18)&1) && (V(0xa05f6ce8)&1))
        finish(1);
    return ((u32(*)(void))MAPLE(0x8c37d770))();
}
static void clear_state(void);
static QUEUE int bind_maple(void){
    if(V(MAPLE(0x8c37c0d8))!=MAPLE(0x8c37d770) ||
       V(MAPLE(0x8c37d284))!=MAPLE(0x8c37ea04))return -1;
    clear_state();
    V(MAPLE(0x8c37c0d8))=(u32)maple_complete;
    V(MAPLE(0x8c37d284))=(u32)maple_final;
    return 0;
}
static AUX __attribute__((noinline)) void clear_state(void){
    volatile u8 *p=(volatile u8*)&L;
    for(u32 i=0;i<sizeof(Link);i++)p[i]=0;
    indicate(0x00ff00);
}
// Entered only by the local type-4 selector, before any BBA open.
// This replaces physical open (which would register the old IRQ handler).
// The startup harness checks the complete overlay and pointer preimages.
__attribute__((section(".install"))) int install(int kind){
    if(kind!=4 || CB[0] || CB[1] || V(LIVE_TABLE) ||
       bind_maple())return -1;
    volatile u32 *table=(volatile u32*)NET(0x8c3d5af4);
    table[0]=(u32)open_link;
    table[4]=(u32)send_frame;
    table[5]=(u32)stop;
    table[6]=(u32)mac;
    V(STATUS_PTR)=(u32)link_ready;
    V(CHECK_PTR)=(u32)present;
    V(QUERY_PTR)=(u32)present;
    return 0;
}
#endif
