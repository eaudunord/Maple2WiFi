// NexGenDcLan provider. Addresses are selected only after full image checks.
#ifdef RELOAD_LAN
static U lan_report[16];
#define LAN_REPORT lan_report
#ifdef RELOAD_BO
// The game's connection menu checks type 4 before opening the provider.
static int bomber_adapter(int kind){return kind==4?0:-1;}
// Only adjust the option list builder's temporary copy. A saved manual
// DNS flag with no primary otherwise prevents option 6 from being collected.
// The game has already loaded the primary into 0x8c2da3e4 at this call.
static int bomber_dhcp_flags(U *flags){
    int rc=((int(*)(U *))0x8c0f71ac)(flags);
    if(!rc && !(*flags & (2u|0x100u|0x200u)) && !REG(0x8c2da3e4))
        *flags&=~1u;
    return rc;
}
#define DC_KICK 0x8c16a7bc
#define DC_STATUS 0x8c16ab5a
#define DC_MASK 0x8c169b6e
#define DC_RX 0x8c16a8c4
#define DC_TX 0x8c16aa08
#define DC_UNLOCK 0x8c209a24
#define DC_CONTEXT 0x8c3c2444
#else
#define DC_KICK 0x8c0bd274
#define DC_STATUS 0x8c0bd612
#define DC_MASK 0x8c0cedb6
#define DC_RX 0x8c0bd37c
#define DC_TX 0x8c0bd4c0
#define DC_UNLOCK 0x8c12919c
#define DC_CONTEXT 0x8c53b168
#endif
#else
#define LAN_REPORT report
#define DC_KICK 0x8c1c66fc
#define DC_STATUS 0x8c1c6a9a
#define DC_MASK 0x8c1c5a02
#define DC_RX 0x8c1c6804
#define DC_TX 0x8c1c6948
#define DC_UNLOCK 0x8c01ec48
#define DC_CONTEXT 0x8c2f6b74
#endif
// UTDC US NexGenDcLan. No direct G2 accesses or second Maple DMA.
// Version 4 uses a 16-bit byte count and grants one full receive buffer per DATA.
enum { LAN_CHUNK=512, LAN_WORDS=(LAN_CHUNK+36)/4 };
static U lan_dma[136] __attribute__((aligned(32)));
static U iface,session,seq,op,amount,closing,received,need;
static B *outgoing,*destination;
static U sent,total;
#if defined(M2W_LOW_RAM) || defined(RELOAD_LAN)
// Bounded work inside one existing Maple list. Bytes released to the
// stock driver stay in resident storage until the transaction is ACKed.
#define UT_PAIR
#ifndef UT_BATCH_MAX
#define UT_BATCH_MAX 4
#endif
#if UT_BATCH_MAX < 1 || UT_BATCH_MAX > 4
#error Unsupported batch limit
#endif
static U prefix;
static union {U words[LAN_CHUNK/4];B bytes[LAN_CHUNK];} staged;
#endif
static B packet[1514];
// UTDC TMU0 counts down at 781250 Hz. Four words frozen per DATA.
#define TICKS REG(0xffd8000c)
static U tx_at,busy_at,busy_ticks,rx_ticks,rx_at,rejects,stats[4];
static int lan_kick(U dev){
    // Stock queue just appended a frame. Time only the first waiting
    // frame behind an occupied transmitter. Never walk the list.
    if(REG(dev+68)==1)busy_at=total?TICKS:0;
    return ((int(*)(U))DC_KICK)(dev);
}
static int present(void){return 0;}
static int lan_open(U dev){
    if(iface && !closing)return -7;
    iface=dev;
    session=(session+1)&65535;if(!session)session=1;
    seq=amount=closing=received=need=total=sent=0;
#ifdef UT_PAIR
    prefix=0;
#endif
    busy_at=busy_ticks=rx_ticks=rejects=0;
    op=1;
    for(U i=0;i<136;i+=8)__asm__ volatile("ocbi @%0"::"r"(lan_dma+i):"memory");
    *(volatile U*)((U)lan_dma|0xa0000000)=0xffffffff;
    REG(dev+12)|=64;
    static const B mac[]={2,0x4d,0x32,0x57,0,2};
    for(U i=0;i<6;i++)*(volatile B*)(dev+0xa4+i)=mac[i];
    ((void(*)(U,U))DC_STATUS)(dev,1);
    LAN_REPORT[5]++;
    return 0;
}
static int lan_close(U dev){
    if(dev!=iface)return -7;
    U (*mask)(U)=(void*)DC_MASK;
    U old=mask(15);
    REG(dev+12)&=~65u;
    // A single frame is read directly from the pinned stock buffer.
    // Preserve it for retries if close releases the buffer before ACK.
    if(!closing && total
#ifdef UT_PAIR
       && !prefix
#endif
       ){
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
    LAN_REPORT[10]++;
    return 0;
}
static int lan_buffer(B *p){destination=p;return 0;}
static void accept_byte(B b){
    if(received<2)need=(need<<8)|b;
    else packet[received-2]=b;
    if(++received<2)return;
    if(need<14 || need>sizeof packet){closing=1;LAN_REPORT[9]++;return;}
    if(received!=need+2)return;
    // Stock driver requests a buffer, then publishes it after the copy.
    void (*rx)(U,U,B*)=(void*)DC_RX;
    destination=0;
    rx(iface,need,0);
    if(destination){
        B *dst=destination;
        for(U i=0;i<need;i++)dst[i]=packet[i];
        rx_ticks=rx_at-TICKS;
        rx(iface,need,dst);LAN_REPORT[11]++;
    }else LAN_REPORT[9]++;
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
#ifndef UT_PAIR
            for(U j=0;j<n && !closing;j++)
                accept_byte(convert(r[3+j/4],swap)>>(24-8*(j&3)));
#else
            for(U j=0;j<n && !closing;j+=4){
                U v=convert(r[3+j/4],swap);
                for(U k=0;k<4 && j+k<n && !closing;k++,v<<=8)accept_byte(v>>24);
            }
            amount-=prefix;
            prefix=0;
#endif
            sent+=amount;
            if(total && sent==total){
                total=sent=0;
                if(!closing)((void(*)(U,B*))DC_TX)(iface,outgoing);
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
    return ((U(*)(void))DC_UNLOCK)();
}
static int lan_final(void){
    U ctx=REG(DC_CONTEXT);
    volatile U *last=(volatile U*)REG(ctx+0xfcc);
    *last|=0x80000000;
    ++LAN_REPORT[4];
#ifdef M2W_VISUAL_DIAGNOSTICS
    if(LAN_REPORT[4]==1)REG(0xa05f8040)=0x00ff00;
    if(LAN_REPORT[4]==150)REG(0xa05f8040)=0;
#endif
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
        // CLOSE has no telemetry. The game may already have freed the
        // interface and queue by the time Maple builds this request.
        U head=closing?0:REG(iface+60);
        stats[0]=amount && !sent?tx_at-TICKS:0;
        stats[1]=busy_ticks;
        stats[2]=rx_ticks;
        stats[3]=closing?0:(REG(iface+68)<<24)|((head?REG(head+24):0)<<8)|(rejects&255);
        rx_ticks=busy_ticks=rejects=0;
#ifdef UT_PAIR
        // Only after reserving list space. The current descriptor is
        // pinned. Stock DC_TX alone dequeues and can call lan_send inline.
        // Keep the last descriptor pinned, even on a partial transfer.
        U frames=1;
        while(amount && (prefix || (head && amount<=LAN_CHUNK-16))){
            U offset=prefix;
            if(!sent){
                staged.bytes[offset++]=(total-2)>>8;
                staged.bytes[offset++]=total-2;
            }
            const B *src=outgoing+(sent?sent-2:0);
            while(offset<amount)staged.bytes[offset++]=*src++;
            if(frames==UT_BATCH_MAX || amount>LAN_CHUNK-16 || !head || !REG(iface+68))break;
            U next=REG(head+24);
            if(next<14 || next>sizeof packet)break;
            prefix=amount;
            total=sent=0;
            ((void(*)(U,B*))DC_TX)(iface,outgoing);
            if(total!=next+2)break;
            frames++;
            amount=prefix+total;
            if(amount>LAN_CHUNK)amount=LAN_CHUNK;
            head=REG(iface+60);
        }
        for(U i=amount;i&3;i++)staged.bytes[i]=0;
        if(frames>1){
            stats[3]|=0x800000|((frames-2)<<20);
            if(amount-prefix<total)stats[3]|=0x400000;
        }
#endif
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
#ifdef UT_PAIR
    if(prefix){
        // SH-4 is little-endian. Retries reuse the whole frozen batch.
        for(U i=0;i<amount;i+=4)d[5+i/4]=convert(staged.words[i/4],!swap);
    }else if(amount){
        // One pinned descriptor. Read unaligned data in bounds and skip
        // staging. A continuation always starts after the length field.
        U i=0;
        const B *p=outgoing;
        if(!sent){
            d[5]=convert(((total-2)<<16)|(p[0]<<8)|p[1],swap);
            p+=2;i=4;
        }else p+=sent-2;
        for(;i+4<=amount;i+=4,p+=4){
            U v=((U)p[0]<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
            d[5+i/4]=convert(v,swap);
        }
        if(i<amount){
            U v=0;
            for(U j=0;i+j<amount;j++)v|=(U)p[j]<<(24-8*j);
            d[5+i/4]=convert(v,swap);
        }
    }
#else
    for(U i=0;i<amount;i+=4){
        U v=0;
        for(U j=0;j<4;j++){
            U k=sent+i+j;
            v=(v<<8)|(i+j>=amount?0:k<2?((total-2)>>(8-8*k))&255:outgoing[k-2]);
        }
        d[5+i/4]=convert(v,swap);
    }
#endif
    *last&=0x7fffffff;
    return 0;
}
#ifndef RELOAD_LAN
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
#endif
