// Included by test_ut_dma.py. Feed the real game-side builder through the
// Pico transaction handler, then echo each accepted byte once to the game.
#define M2W_BBA
#define M2W_TIMING
#define session pico_session
#include "../firmware/link.h"
#undef session
#include <stdlib.h>
enum { ITEMS=1024 };
static B data[ITEMS][1514], expect[ITEMS][1514], buf[ITEMS*1516];
static U lengths[ITEMS], ends[ITEMS], arrival[ITEMS], enqueued, retired, delivered;
static U inbound, injected;
// Ethernet + IPv4 + UDP overhead, with short game packets and occasional
// responses spanning a transfer. These are synthetic sizes and arrivals.
static const U incoming[]={75,85,110,128,149,180,280,554,110,86};
static void publish(void){
    U depth=enqueued-retired-1;
    device[15]=depth?(U)node:0;device[17]=depth;
    node[6]=depth?lengths[retired+1]:0;
}
static void on_tx(B *p){
    assert(retired<enqueued && p==data[retired]);
    memset(p,0xee,lengths[retired]); // immediate reuse by the stock driver
    retired++;
    if(retired<enqueued){
        assert(!lan_send(data[retired],lengths[retired]));
        publish();
    }else device[15]=device[17]=0;
}
static void on_rx(B *p,U n){
    if(inbound){
        assert(delivered<injected && n==incoming[delivered%10]);
        for(U j=0;j<n;j++)assert(p[j]==(B)(delivered*17+j*11));
    }else{
        assert(delivered<enqueued && lengths[delivered]==n);
        assert(!memcmp(p,expect[delivered],n));
    }
    delivered++;
}
static int compare(const void *a,const void *b){return *(const int*)a-*(const int*)b;}
static void run(const char *label,const U *sizes,U period,U count,U burst,U spacing,U faults){
    static U token=1234;
    session=++token;op=1;seq=sent=total=received=need=prefix=closing=amount=0;
    iface=(U)device;acks=handed=retired=delivered=enqueued=0;
    inbound=burst==0;injected=0;
    device[15]=device[17]=0;
    U bytes=0,got=0,done=0,frame=0,retries=0,accept=0;
    U delays[ITEMS]={0},sum=0,peak=0;
    for(U i=0;i<count;i++){
        U len=lengths[i]=sizes[i%period];
        assert(len>=14 && len<=1514);
        // 12 game sends in 13 polls, one doublet and two idle polls.
        arrival[i]=1+(inbound?(i/12)*13+(i%12)*11/12:(i/burst)*spacing);
        buf[bytes++]=len>>8;buf[bytes++]=len;
        for(U j=0;j<len;j++)buf[bytes++]=data[i][j]=expect[i][j]=(B)(i*31+j*37+frame);
        ends[i]=bytes;
    }
    // Start near both the physical and unsigned index boundaries.
    up.head=up.tail=down.head=down.tail=0xfffffff1u;
    while(delivered<count || retired<count || got<bytes){
        assert(frame<20000);
        clockval=0xffffff00u-frame*13034u;
        if(inbound && injected<count && frame && frame%spacing==0){
            B bytes_in[556];
            U len=incoming[injected%10];
            assert(used(&down)+len+2<=CAP);
            bytes_in[0]=len>>8;bytes_in[1]=len;
            for(U j=0;j<len;j++)bytes_in[2+j]=(B)(injected*17+j*11);
            put(&down,bytes_in,len+2);
            injected++;
        }
        while(enqueued<count && arrival[enqueued]<=frame){
            U i=enqueued++;
            if(i==retired)assert(!lan_send(data[i],lengths[i]));
            publish();
        }
        list[0]=0;ctx[0xfd8/4]=(faults && frame%23==15)?490:3;
        lan_final();
        if(list[0]&0x80000000u){frame++;continue;}
        U size=4*((list[3]&255)+1);
        B w[540];
        assert(size<=sizeof w);
        for(U i=0;i<size;i++)w[i]=convert(list[5+i/4],!mode)>>(24-8*(i&3));
        U tick=frame*16683u;
        if(!frame){
            assert(!exchange_frame(w,size,tick));online=desired;
        }
        U out=exchange_frame(w,size,tick);
        assert(out>=12 && out<=524);
        U n=used(&up);
        if(n){
            assert(n<=512 && got+n<=bytes);
            B slice[512];take(&up,slice,n);
            assert(!memcmp(slice,buf+got,n));
            got+=n;
            if(!inbound){assert(used(&down)+n<=CAP);put(&down,slice,n);}
            accept++;
            while(done<count && got>=ends[done]){
                U wait=frame-arrival[done];
                delays[done++]=wait;sum+=wait;if(wait>peak)peak=wait;
            }
        }
        if(faults && frame%13==2){
            retries++;frame++;continue;
        }
        for(U j=0;j<out;j+=4){
            U v=0;for(U k=0;k<4;k++)v=(v<<8)|reply[j+k];
            lan_dma[j/4]=convert(v,!mode);
        }
        if(!faults || frame%11!=5)lan_complete();
        if(!frame){seq=expected=65534;} // exercise the 16-bit sequence rollover
        frame++;
    }
    assert(done==count && acks==count && handed==count && !used(&down) && !used(&up));
    qsort(delays,count,sizeof(U),compare);
#ifdef UT_BATCH_MAX
    // Compare accepted uploads, excluding retries. The old two-frame
    // reference can also run this harness without defining UT_BATCH_MAX.
    if(!strcmp(label,"single"))assert(accept==count && !peak);
    if(!strcmp(label,"large"))assert(accept==3*count);
    if(UT_BATCH_MAX>=2){
        if(!strcmp(label,"pairs"))assert(accept==count/2 && !peak);
        if(!strcmp(label,"duplex"))assert(accept==880 && !peak);
        if(!strcmp(label,"duplex+loss"))assert(retries && peak<=2);
        if(!strcmp(label,"medium"))assert(accept<=450);
    }
    if(UT_BATCH_MAX==4){
        if(!strcmp(label,"four") || !strcmp(label,"exact512"))
            assert(accept==count/4 && !peak);
        if(!strcmp(label,"mixed"))assert(accept<=500 && delays[(95*count-1)/100]<=4);
        if(!strcmp(label,"loss+pressure"))assert(accept==count/4 && retries);
    }
#endif
    if(mode)printf("%-15s frames=%u uploads=%u retry=%u extra polls mean=%.3f p95=%u max=%u\n",
        label,count,accept,retries,(double)sum/count,delays[(95*count-1)/100],peak);
}
#define RUN(label,arr,n,b,s,f) run(label,arr,sizeof(arr)/sizeof(*arr),n,b,s,f)
int main(void){
    ctx[0xfcc/4]=(U)list;ctx[0x10a8/4]=(U)list;ctx[0x10ac/4]=(U)(list+512);
    const U small[]={82,94,76,109},full[]={1514,1513,1512,1511};
    const U mixed[]={46,390,82,241,96,504,94,512,515,63,1514,130};
    const U edges[]={14,15,16,17,508,509,510,511,512,513,1021,1022,1023,1514};
    const U tight[]={80,90,60,274},large[]={303,301,313,355,401,410};
    const U game[]={65,67,73,74,77,78,80,73,73,67,73,150};
    U random[ITEMS],seed=999;
    for(U i=0;i<ITEMS;i++){seed=seed*1664525u+1013904223u;random[i]=14+seed%1501;}
#ifdef UT_BATCH_MAX
    printf("batch limit %u\n",UT_BATCH_MAX);
#endif
    for(mode=0;mode<2;mode++){
        RUN("single",small,600,1,1,0);
        RUN("pairs",small,600,2,2,0);
        RUN("four",small,600,4,4,0);
        RUN("exact512",tight,600,4,4,0);
        RUN("medium",large,600,4,5,0);
        RUN("large",full,100,4,15,0);
        RUN("mixed",mixed,600,4,7,0);
        RUN("loss+pressure",small,600,4,5,1);
        RUN("edges",edges,700,7,15,1);
        RUN("random",random,ITEMS,6,16,1);
        RUN("duplex",game,960,0,3,0);
        RUN("duplex+loss",game,960,0,1,1);
    }
}
