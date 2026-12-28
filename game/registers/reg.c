typedef unsigned U;
typedef unsigned char B;
#define R(a) (*(volatile U *)(a))
#define BORD R(0xa05f8040)
#define BASE 0xcc008400u
#define HW ((volatile U *)0x8c008400)
#define CALL(a) ((int(*)(void))(a))
#define MMU R(0xff000010)
#define UA(i) R(0xf6000000u+256*(i))
#define UD(i) R(0xf7000000u+256*(i))
extern char vectors[];
volatile U trace[34];
// Keep the diagnostic variant within the original menu sector allocation.
#ifdef MONITOR
#define DETAIL(x)
#else
#define DETAIL(x) x
#endif
static unsigned short *slot(U a);
#include "link.h"
static unsigned short dsp[128][2];
static U wide,txbudget,rxbudget;
const char dialfmt[]="AT\\N1DT1111111";
static U bits,nbits,frame,nframe;
// The synchronous data pump carries LSB-first asynchronous 8N1 frames.
static void unpack(U data){
    for(U i=0;i<8;i++,data>>=1){
        if(!nframe){if(!(data&1))nframe=1;}
        else if(nframe<=8){frame|=(data&1)<<(nframe-1);++nframe;}
        else {
            if(!(data&1)||tx.w-tx.r>=512)trace[30]++;
            else {tx.data[tx.w++&511]=frame;trace[26]++;}
            frame=nframe=0;
        }
    }
}
static U pack(void){
    if(nbits<8){
        if(rx.r!=rx.w){bits|=(0x200u|(rx.data[rx.r++&511]<<1))<<nbits;nbits+=10;}
        else {bits|=255<<nbits;nbits=8;}
    }
    U out=bits&255;bits>>=8;nbits-=8;
    if(!nbits)bits=0;
    return out;
}
static unsigned short *slot(U a){
    for(U i=0;i<128;i++){
        if(!dsp[i][0])dsp[i][0]=a+1;
        if(dsp[i][0]==a+1)return &dsp[i][1];
    }
    trace[31]++;
    return &dsp[127][1];
}
static void transfer(U d){
    U a=((d&15)<<8)|HW[28];
    unsigned short *v=slot(a);
    if(d&32)*v=HW[24]|(wide?HW[25]<<8:*v&0xff00);
    else{HW[24]=*v&255;HW[25]=*v>>8;}
    wide=0;
    HW[31]|=8;
}

static const B post[2][14]={
 {0x41,0x42,0x30,0x37,1,8,0x35,0x38,0x4c,0x5f,0x36,0x55,0x3c,0xea},
 {0x41,0x20,0x30,0x37,9,10,0xfa,0,0xee,0x46,0x83,0xf0,0,0}
};
static void reset(U value){
    for(U i=0;i<33;i++)HW[i]=0;
    HW[32]=value;
    trace[6]=value?1:0;
    trace[7]++;
}
static U access(U reg,U write,U data){
    if(write){
        trace[3]++;DETAIL(trace[21]=reg;)
        data &= 255;
        if(reg==32)reset(data&1);
        else if(reg==20 && (data==79||data==95)){trace[28]=1;trace[29]=0;HW[27]=data;}
        else if(reg==20 && !data && trace[28]){HW[23]=255;HW[22]=trace[29];HW[27]=trace[28]=0;}
        else if(reg==16 && trace[28])trace[29]=(trace[29]*2+(trace[29]>>7)+data)&255;
        else if(reg==16){
            if(phase<3){bits=nbits=frame=nframe=0;start_call();when=trace[0];}
            else if(tx.w-tx.r<512){if(txbudget)--txbudget;unpack(data);}
            else trace[30]++;
        }
        else if(reg==25){wide=1;HW[25]=data;}
        else if(reg==31)HW[31]=data&0x14;
        else if(reg==29){if(data&128)transfer(data);HW[29]=data&127;}
        else HW[reg]=data;
        return 0;
    }

    trace[2]++;DETAIL(trace[23]=reg;)
    if(reg==32)return HW[32];
    U state=trace[6];
    if(state==1 || state==2){
        if(reg==30)return 8;
        if(reg==16){trace[6]++;HW[30]=8;return 0;}
        if(reg==0)return post[state-1][0];
        if(reg>=17 && reg<=29)return post[state-1][reg-16];
    }
    // Keep clocking mark bits even between bursts. The native receiver
    // buffers the last frame until it sees more bit times.
    U avail=phase==3?rxbudget:0,full=tx.w-tx.r;

    if(phase==3 && !txbudget)full=512;
    if(reg==0 && avail){--rxbudget;return pack();}
    if(reg==1)return (HW[1]&~6)|(avail>=8?2:0)|(full>=480?4:0);
    if(reg==12)return (HW[12]&~2)|(avail?2:0);
    if(reg==13)return full>=496?0:2;
    if(reg==30)return (HW[30]&0x24)|(avail?1:0)|(full<496?8:0)
        |(avail&&(HW[30]&4)?64:0)|(full<496&&(HW[30]&32)?128:0);
    if(reg==18 && phase==3)return 0xc8;
    if(reg==21 && phase==3)return HW[21]&~12;
    if(reg==11)return HW[11]|(phase<3?224:0);
    return HW[reg]&255;
}
void dispatch(U *r){
    U pc=r[15], tea=R(0xff00000c), evt=R(0xff000024);
    DETAIL(trace[4]=pc;trace[5]=tea;)
    U op=*(volatile unsigned short *)(pc|0x80000000u);
    U next=pc+2;
    if((op&0xf0df)==0x400b && ((op>>8)&15)!=15){
        next=r[(op>>8)&15];
        if(!(op&32))r[19]=pc+4;
        op=*(volatile unsigned short *)((pc+2)|0x80000000u);
    }else if(op==11 || (op>>12)==10 || (op>>12)==11 || (op>>8)==0x8d || (op>>8)==0x8f){
        next=pc+4;
        if(op==11)next=r[19];
        else if((op>>12)==10 || (op>>12)==11){
            if((op>>12)==11)r[19]=pc+4;
            next+=((int)(op<<20)>>19);
        }
        else if((r[16]&1)==((op>>8)==0x8d))next+=2*(signed char)op;
        op=*(volatile unsigned short *)((pc+2)|0x80000000u);
    }
    U a=(op>>8)&15,b=(op>>4)&15, shape=op&0xf00f;
    U reg=(tea-BASE)>>2;
    if((tea==0xc0600000 || tea==0xc0600004) && evt==64 && shape==0x6000 && a!=15){
        r[a]=tea&4?16:2;
        r[15]=next;
        return;
    }
    if(reg>32 || (tea&3))goto error;

    if(evt==64){
        if((op>>8)==0x84)a=0;
        else if(shape!=0x6000 && shape!=0x000c && shape!=0x6004)goto error;
        if(a==15)goto error;
        if(shape==0x6004 && a!=b && b!=15)r[b]++;
        r[a]=(signed char)access(reg,0,0);
    }else if(evt==96){
        if((op>>8)==0x80)b=0;
        else if(shape!=0x2000 && shape!=0x0004)goto error;
        if(b==15)goto error;
        access(reg,1,r[b]);
    }else goto error;
    r[15]=next;
    return;
error:
    DETAIL(trace[10]=pc;trace[11]=tea;trace[12]=op;trace[13]=evt;)
    BORD=0xff00ff;
    for(;;){}
}

static inline U sr(void){U n;__asm__ volatile("stc sr,%0":"=r"(n));return n;}
static inline U vbr(void){U n;__asm__ volatile("stc vbr,%0":"=r"(n));return n;}
static inline void setsr(U n){__asm__ volatile("ldc %0,sr"::"r"(n):"memory");}
static inline void setv(U n){__asm__ volatile("ldc %0,vbr"::"r"(n):"memory");}
static inline void wait_at(void){__asm__ volatile(".rept 8\nnop\n.endr":::"memory");}
static U saved[34];
struct dsp_io {U addr,data,width,write;};
#ifdef DSP_WINDOW
static volatile U dsp_flags;
extern U raw_read(U addr,U width);
extern void raw_write(U addr,U value,U width);
static U native_dsp(const struct dsp_io *io){
    if(!io->write)return raw_read(io->addr,io->width);
    raw_write(io->addr,io->data,io->width);
    return 0;
}
#endif
static int window_core(int (*fn)(void),const struct dsp_io *io){
    U s=sr(),v=vbr(),m=MMU;
    if((s&0x10000000)||v!=0x8c00f400||(m&1)){trace[14]++;return 0;}
    setsr(s|240);
    U hi=R(0xff000000),ex=R(0xff000024);
    for(U i=0;i<17;i++){
        saved[2*i]=UA(i);saved[2*i+1]=UD(i);
        if(UA(i)&256){trace[15]=i+1;setsr(s);return 0;}
    }
    setv((U)vectors);
    MMU=m|1;
    wait_at();
    for(U i=0;i<17;i++){
        U frame=0xc000000+(i<<20);
        UD(i)=i==16?0x0c000036:frame|0xfe;
        UA(i)=i==16?0xcf000300:frame|0x300;
    }
    wait_at();
#ifdef DSP_WINDOW
    int ret=io?(int)native_dsp(io):fn();
#else
    (void)io;
    int ret=fn();
#endif
    MMU=m;
    wait_at();
    for(U i=0;i<17;i++){UA(i)=saved[2*i];UD(i)=saved[2*i+1];}
    R(0xff000000)=hi;R(0xff000024)=ex;
    setv(v);setsr(s);
    return ret;
}
static int window(int (*fn)(void)){return window_core(fn,0);}
#ifdef DSP_WINDOW
// Reuse only a window we installed. Keep arguments on the caller's stack
// so an interrupt cannot overwrite the operation before masking.
static U protected_dsp(const struct dsp_io *io){
    if(MMU&1){
        if(vbr()==(U)vectors)return native_dsp(io);
        trace[14]++;
        return 0;
    }
    dsp_flags|=io->write?32:16;
    U result=window_core(0,io);
    if(HW[29]&128)dsp_flags|=64;
    return result;
}
U dsp_read(U addr,U width){
    struct dsp_io io={addr,0,width,0};
    return protected_dsp(&io);
}
void dsp_write(U addr,U value,U width){
    struct dsp_io io={addr,value,width,1};
    protected_dsp(&io);
}
#endif
static int test(void){
    R(0x8ccc71f8)=BASE;
    return CALL(0x0c2058b0)();
}
static int nativeboot(void){return CALL(0x0c205b24)();}
int boot(void){
    DETAIL(trace[24]++;)
    return (MMU&1)?nativeboot():window(nativeboot);
}
static int init(void){return CALL(0xc20b2b8)();}
int setup(void){
#ifdef STAGES
    trace[33]=1;
#endif
    return trace[16]=(MMU&1)?init():window(init);}
int modemstart(void){return (MMU&1)?CALL(0xc205b16)():window(CALL(0xc205b16));}
int begin(void){
#ifdef STAGES
    trace[33]=2;
#endif
    return window(CALL(0xc20b5ac));}
#ifdef MONITOR
#include "monitor.h"
#endif
static int service(void){
#ifdef MONITOR
    mark(*(volatile B*)0x8cCbbb60?2:1);
    beat++;
#endif
    txbudget=rxbudget=16;
    if(*(volatile B*)0x8c24300d && phase==3){
        DETAIL(trace[24]++;)
        CALL(0xc20a2ce)();
    }
    return CALL(0xc1f4258)();
}
int timer(void){trace[17]++;return window(service);}
int closemodem(void){hangup();return window(CALL(0xc20b49c));}
static int id0(void){return *(volatile B*)0xc0600000;}
static int id4(void){return *(volatile B*)0xc0600004;}
int probe(U addr,B *out,U width,U count,int a,int b){
    if(!out || width!=1 || count!=1 || a || b ||
       (addr!=0xa0600000 && addr!=0xa0600004))return -1;
    int id=window(addr&4?id4:id0);
    if(id!=(addr&4?16:2))return -1;
    *out=id;trace[1]++;return 0;
}
const B identity=2;
#ifdef BENCH
#ifdef DSP_PROBE
// Exercise the original DSP pair from the list finalizer, outside timer().
volatile U probe_result[6];
static void check_dsp(void){
    void (*write_dsp)(U,U,U)=(void (*)(U,U,U))0xc209520;
    U (*read_dsp)(U,U)=(U (*)(U,U))0xc20940c;
    probe_result[0]=MMU;
    probe_result[1]=trace[3];
    write_dsp(0x3fe,0x5a,1);
    probe_result[2]=trace[3];
    probe_result[3]=HW[29];
    if(!(HW[29]&128))probe_result[4]=read_dsp(0x3fe,1);
    probe_result[5]=MMU;
}
#endif
static U modules(void){return 0xc1d2aa4;}
static U signals(void){static U bits=0x00000101;return (U)&bits;}
static U stub(void){return 0;}
static U reply[2],outpos;
B response[512],hist[128][8];
static U *getbyte(U *t){
    static const char at[]="AT\r\nATZ\r\nATM1L3H0\r\nAT\\N1DT1111111\r\n~TX\0\377}~";
    U k=0;
    while(outpos<(trace[0]<278?4:trace[0]<315?9:trace[0]<335?19:trace[0]<550?35:sizeof(at)-1) && k<t[1])((B*)t[0])[k++]=at[outpos++];
    if(trace[0]>=560)while(outpos>=42 && outpos<298 && k<t[1]){
        ((B*)t[0])[k++]=outpos-42;
        outpos++;
    }
    trace[19]=outpos;
    reply[0]=k;
    return reply;
}
static U *putbyte(U *t){
    for(U i=0;i<t[1] && trace[20]<512;i++)response[trace[20]++]=((B*)t[0])[i];
    reply[0]=t[1];
    return reply;
}
static U table[32],args[12];
static void bench(void){
    for(U i=0;i<32;i++)table[i]=(U)stub;
    table[3]=(U)signals;table[16]=(U)modules;table[0]=(U)getbyte;table[1]=(U)putbyte;
    args[5]=(U)table;args[6]=(U)(table+16);
    trace[18]=0xdead;
    trace[18]=((int(*)(U*))0xc1f42d2)(args);
    U evt=0x01000000;
    ((void(*)(U*))0xc1f4494)(&evt);
    evt=0x20000000;
    ((void(*)(U*))0xc1f4494)(&evt);
}
#endif
int tick(void){
#ifdef BENCH
    if(trace[0]==90)bench();
#ifdef DSP_PROBE
    if(trace[0]==155)check_dsp();
#endif
    if(trace[0]==545 && phase==3){
        static const B probe[]={126,'R','X',0,255,125,126};
        for(U i=0;i<sizeof(probe);i++)rx.data[rx.w++]=probe[i];
    }
    if(trace[0]==560 && phase==3)for(U j=0;j<256;j++)rx.data[rx.w++]=255-j;
    U i=trace[0]/5;
    if(i<128){
        B *h=hist[i];
        h[0]=HW[9];h[1]=HW[18];h[2]=HW[31];h[3]=HW[15];
        h[4]=HW[21];h[5]=*(volatile B*)0x8c24300d;h[6]=phase;h[7]=trace[7];
    }
#endif
    U n=++trace[0];
    if(n==60){
        DETAIL(trace[8]=1;)
        trace[9]=window(test);
        DETAIL(trace[8]=2;)
    }
#ifdef TELEMETRY
    poll_line();
#elif defined(MONITOR)
    poll_line();
    if(n>=60)monitor();
#elif defined(STAGES)
    poll_line();
    if(phase)trace[32]=phase;
    if(n>=60){
        // Keep the first failed window or furthest connection stage visible.
        BORD=trace[14]||trace[15]||trace[30]||trace[31]||trace[9]!=1?0xff0000:
             trace[26]?0x2080ff:trace[32]==3?0x00ffff:
             trace[32]==2?0x00ff80:trace[32]?0xff8000:
             trace[17]?0x9900ff:trace[33]==2?0xffff00:
             trace[33]?0xffffff:trace[1]>=2?0x00ff00:0xff0080;
    }
#else
    if(n==60)trace[25]=BORD;
    poll_line();
    if(phase) {
        // Amber while waiting for the Pico, cyan on carrier, blue after
        // the native driver writes data. Do not display payload bytes.
        BORD=trace[30]||trace[31]?0xff0000:
             phase<3?0xff9900:trace[26]?0x2080ff:0x00ffff;
    } else if(n>=60 && n<300) {
        BORD=trace[1]>=2 && trace[9]==1 && trace[3]>=2 && trace[6]==3?0xff00:0xff0000;
    } else if(n==300 || trace[32])BORD=trace[25];
    trace[32]=phase;
#endif
    return finalize();
}
