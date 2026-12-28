// UTDC US NexGenDcLan. No direct G2 accesses or second Maple DMA.
// Version 4 uses a 16-bit byte count and grants one full receive buffer per DATA.
enum { LAN_CHUNK=512, LAN_WORDS=(LAN_CHUNK+36)/4 };
static U lan_dma[136] __attribute__((aligned(32)));
static U iface,session,seq,op,amount,closing,received,need;
static B *outgoing,*destination;
static U sent,total;
static B packet[1514];
// UTDC TMU0 counts down at 781250 Hz. Four words frozen per DATA.
#define TICKS REG(0xffd8000c)
static U tx_at,busy_at,busy_ticks,rx_ticks,rx_at,rejects,stats[4];
static int lan_kick(U dev){
    // Stock queue just appended a frame. Time only the first waiting
    // frame behind an occupied transmitter. Never walk the list.
    if(REG(dev+68)==1)busy_at=total?TICKS:0;
    return ((int(*)(U))0x8c1c66fc)(dev);
}
static int present(void){return 0;}
static int lan_open(U dev){
    if(iface && !closing)return -7;
    iface=dev;
    session=(session+1)&65535;if(!session)session=1;
    seq=amount=closing=received=need=total=sent=0;
    busy_at=busy_ticks=rx_ticks=rejects=0;
    op=1;
    for(U i=0;i<136;i+=8)__asm__ volatile("ocbi @%0"::"r"(lan_dma+i):"memory");
    *(volatile U*)((U)lan_dma|0xa0000000)=0xffffffff;
    REG(dev+12)|=64;
    static const B mac[]={2,0x4d,0x32,0x57,0,2};
    for(U i=0;i<6;i++)*(volatile B*)(dev+0xa4+i)=mac[i];
    ((void(*)(U,U))0x8c1c6a9a)(dev,1);
    report[5]++;
    return 0;
}
static int lan_close(U dev){
    if(dev!=iface)return -7;
    U (*mask)(U)=(void*)0x8c1c5a02;
    U old=mask(15);
    REG(dev+12)&=~65u;
    // The stock descriptor stays pinned until TX completion. Preserve
    // its bytes for any last retry before close releases the buffer.
    if(!closing && total){
        for(U i=0;i<total-2;i++)packet[i]=outgoing[i];
        outgoing=packet;
    }
    closing=1;
    mask(old);
    return 0;
}
// The stock busy bit pins the packet until the completion callback.
static int lan_send(B *p,U n){
    if(!iface || closing || total || n<14 || n>sizeof packet){rejects++;return -6;}
    tx_at=TICKS;
    if(busy_at){busy_ticks=busy_at-tx_at;busy_at=0;}
    outgoing=p;sent=0;total=n+2;
    report[10]++;
    return 0;
}
static int lan_buffer(B *p){destination=p;return 0;}
static void accept_byte(B b){
    if(received<2)need=(need<<8)|b;
    else packet[received-2]=b;
    if(++received<2)return;
    if(need<14 || need>sizeof packet){closing=1;report[9]++;return;}
    if(received!=need+2)return;
    // Stock driver requests a buffer, then publishes it after the copy.
    void (*rx)(U,U,B*)=(void*)0x8c1c6804;
    destination=0;
    rx(iface,need,0);
    if(destination){
        B *dst=destination;
        for(U i=0;i<need;i++)dst[i]=packet[i];
        rx_ticks=rx_at-TICKS;
        rx(iface,need,dst);report[11]++;
    }else report[9]++;
    received=need=0;
}
static U convert(U x,U swap){return swap?__builtin_bswap32(x):x;}
// Called only after MDST clears. The ordinary builder also drains late
// replies if completion was skipped. Never submit DMA from the interrupt.
#define RX_DMA ((volatile U*)((U)lan_dma|0xa0000000))
static U lan_finish(void){
    if(REG(0xa05f6c18)&1)return 0;
    volatile U *r=RX_DMA;
    U swap=!(REG(0xa05f6ce8)&1);
    U key=session<<16|seq;
    if(op && convert(r[1],swap)==key){
        U h=convert(r[0],swap),c=convert(r[2],swap),n=(c>>8)&65535;
        if((h&0xffffff)==0xe0c081 && (h>>24)==2+((n+3)>>2) &&
           (c>>24)==op && (c&255)==4 && n<=(op==2?LAN_CHUNK:0u)){
            if(op==3){iface=op=0;return 0;}
            op=0; // Claim the reply before either stock driver callback.
            for(U j=0;j<n && !closing;j++)
                accept_byte(convert(r[3+j/4],swap)>>(24-8*(j&3)));
            sent+=amount;
            if(total && sent==total){
                total=sent=0;
                if(!closing)((void(*)(U,B*))0x8c1c6948)(iface,outgoing);
            }
            seq=(seq+1)&65535;
        }
    }
    return iface;
}
static U lan_complete(void){
    // UTDC has released its Maple lock and is still masking interrupts.
    rx_at=TICKS;
    lan_finish();
    return ((U(*)(void))0x8c01ec48)();
}
static int lan_final(void){
    U ctx=REG(0x8c2f6b74);
    volatile U *last=(volatile U*)REG(ctx+0xfcc);
    *last|=0x80000000;
    if(++report[4]==1)REG(0xa05f8040)=0x00ff00;
    if(report[4]==150)REG(0xa05f8040)=0;
    rx_at=TICKS;
    if(!lan_finish())return 0;
    U start=REG(ctx+0x10a8+4*(REG(ctx+0x10b8)&1));
    U words=REG(ctx+0xfd8),capacity=REG(ctx+0x10ac)-REG(ctx+0x10a8);
    if(capacity<4*LAN_WORDS || capacity>24576 || !words || words>capacity/4-LAN_WORDS ||
       (U)last-start>capacity-4*(words+LAN_WORDS))return 0;
    volatile U *d=last+words,*r=RX_DMA;
    U swap=!(REG(0xa05f6ce8)&1);
    U key=session<<16|seq;
    if(!op){
        op=closing?3:2;
        amount=closing?0:total-sent;
        if(amount>LAN_CHUNK)amount=LAN_CHUNK;
        U head=REG(iface+60);
        stats[0]=amount && !sent?tx_at-TICKS:0;
        stats[1]=busy_ticks;
        stats[2]=rx_ticks;
        stats[3]=(REG(iface+68)<<24)|((head?REG(head+24):0)<<8)|(rejects&255);
        rx_ticks=busy_ticks=rejects=0;
    }
    r[0]=0xffffffff;
    U len=2+((amount+3)>>2);
    if(op==2){
        for(U i=0;i<4;i++)d[3+len+i]=convert(stats[i],swap);
        len+=4;
    }
    d[0]=0x80030000|len;d[1]=(U)lan_dma&0xfffffff;
    d[2]=convert((len<<24)|0xc0e080,swap);
    d[3]=convert(key,swap);
    d[4]=convert((op<<24)|(amount<<8)|(op==2?5:4),swap);
    for(U i=0;i<amount;i+=4){
        U v=0;
        for(U j=0;j<4;j++){
            U k=sent+i+j;
            v=(v<<8)|(i+j>=amount?0:k<2?((total-2)>>(8-8*k))&255:outgoing[k-2]);
        }
        d[5+i/4]=convert(v,swap);
    }
    *last&=0x7fffffff;
    return 0;
}
static void install_lan(U image){
    store(image+0xd500,(U)lan_complete);
    store(image+0x77e6c,(U)present);
    store(image+0x26dfe4,(U)lan_kick);
    store(image+0x26dfd8,(U)lan_open);
    store(image+0x26dfdc,(U)lan_close);
    store(image+0x1b67fc,(U)lan_send);
    store(image+0x1b6a60,(U)lan_send);
    store(image+0x1b693c,(U)lan_buffer);
}
