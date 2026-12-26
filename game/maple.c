// Quake III and Alien Front Online USA, Katana DTE API. Timer owns tx.w/rx.r, list builder owns tx.r/rx.w.
typedef unsigned int U;
typedef unsigned char B;
typedef struct {B *buf; U len;} Transfer;
typedef U *(*Callback)(Transfer *);
typedef struct { volatile U r,w; B data[512]; } Queue;
static Queue rx,tx;
static Callback get,put;
static volatile U state,closing;
static U session,seq,op,count,credit;
static U dma[264] __attribute__((aligned(32)));
#define REG(a) (*(volatile U *)(a))
#ifdef ALIEN_FRONT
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
static U order(U x,U swap){return swap?__builtin_bswap32(x):x;}
static void pump(void){
    B buf[128];
    Transfer t={buf,0};
    if(!state || closing)return;
    for(U i=0;i<4 && put && rx.w!=rx.r;i++){
        U n=min(rx.w-rx.r,128);
        for(U j=0;j<n;j++)buf[j]=rx.data[(rx.r+j)&511];
        t.buf=buf;t.len=n;
        U *p=put(&t);
        if(!p || !*p)break;
        rx.r+=min(*p,n);
    }
    for(U i=0;i<4 && get;i++){
        U n=min(512-(tx.w-tx.r),128);
        if(!n)break;
        t.buf=buf;t.len=n;
        U *p=get(&t);
        if(!p || !*p)break;
        n=min(*p,n);
        for(U j=0;j<n;j++)tx.data[(tx.w+j)&511]=buf[j];
        tx.w+=n;
    }
}
int dte_open(U *a){
    if(!a || !a[5])return 4;
    state=0;
    Callback *api=(Callback*)a[5];
    get=api[0];put=api[1];
    rx.r=rx.w=tx.r=tx.w=seq=op=closing=0;
    session=(session+1)&65535;
    if(!session)session=1;
    for(U i=0;i<264;i+=8)__asm__ volatile("ocbi @%0"::"r"(dma+i):"memory");
    state=1;
    TIMER(1,pump);
    return 0;
}
int dte_close(void *unused){
    TIMER(0,0);
    pump();
    closing=1;
    return 1;
}
int dte_event(void *unused){return 0;}

// Called in place of the final EOL setter at 8c128c50. Previous DMA is idle.
int finalize(void){
    U ctx=REG(CONTEXT);
    volatile U *last=(volatile U*)REG(ctx+0xfcc);
    *last|=0x80000000;
    if(!state)return 0;
    U start=REG(ctx+0x10a8+4*(REG(ctx+0x10b8)&1));
    U words=REG(ctx+0xfd8);
    U capacity=REG(ctx+0x10ac)-REG(ctx+0x10a8);
    if(capacity<212 || capacity>24576 || !words || words>capacity/4-53 ||
       (U)last-start>capacity-4*(words+53))return 0;
    volatile U *d=last+words;

    U swap=!(REG(0xa05f6ce8)&1);
    volatile U *r=(volatile U*)((U)dma|DMA_ALIAS);
    U key=(session<<16)|seq;
    if(op && order(r[1],swap)==key){
        U h=order(r[0],swap),control=order(r[2],swap),m=(control>>16)&255;
        if((h&0xffffff)==0xe0c081 && (h>>24)==2+((m+3)>>2) &&
           (control>>24)==op && (control&255)==1 && m<=credit){
            for(U i=0;i<m;i++)
                rx.data[(rx.w+i)&511]=order(r[3+i/4],swap)>>(24-8*(i&3));
            rx.w+=m; tx.r+=count;
            if(op==3){state=0;return 0;}
            state=2;seq=(seq+1)&65535;key=(session<<16)|seq;
            op=0;
        }
    }
    if(!op){
        op=state==1?1:(closing && tx.r==tx.w?3:2);
        count=op==2?min(tx.w-tx.r,192):0;
        credit=op==2&&!closing?min(512-(rx.w-rx.r),192):0;
    }
    r[0]=0xffffffff;
    U len=2+((count+3)>>2);
    d[0]=0x80030000|len; d[1]=(U)dma&0xfffffff;
    d[2]=order((len<<24)|0xc0e080,swap);
    d[3]=order(key,swap);
    d[4]=order((op<<24)|(count<<16)|(credit<<8)|1,swap);
    for(U i=0;i<count;i+=4){
        U v=0;
        for(U j=0;j<4;j++)v=(v<<8)|(i+j<count?tx.data[(tx.r+i+j)&511]:0);
        d[5+i/4]=order(v,swap);
    }
    *last&=0x7fffffff;
    return 0;
}
