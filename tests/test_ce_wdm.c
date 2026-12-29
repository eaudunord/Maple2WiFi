// Flycast only. Exercise CE buffered IRPs and the real Pico link state machine.
#include "../game/runtime/ce_wdm.c"
#define session pico_session
#define credit pico_credit
#include <stdatomic.h>
#undef atomic_uint
#define atomic_uint unsigned
#undef atomic_flag_test_and_set
#define atomic_flag_test_and_set(p) 0
#undef atomic_flag_clear
#define atomic_flag_clear(p) ((void)0)
#include "../firmware/link.h"
#undef credit
#undef session
static U device[32],driver[24],ctx[80],list[2048],irp[5][32],stack[5][10];
static B src[2048],dst[2048],frame[204] __attribute__((aligned(4)));
static U completions[5];
#ifdef ACK_IAT
extern U trial_ack(U *context,U success);
static U acks;
static U stock_ack(U irq){if(irq==18)acks++;return 123;}
#else
void writer(void){}
#endif
U create_device(U *d,U *out){*out=(U)device;return 0;}
void complete(U *p,U boost){completions[(p-&irp[0][0])/32]++;}
static U io(U slot,U ch,void *buf,U len,U in,U code){
    U *p=irp[ch],*s=stack[ch];
    p[2]=(U)buf;p[24]=(U)s;s[2]=len;s[3]=in;s[4]=code;
    return ((U(*)(U*,U*))driver[slot])(device,p);
}
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static U exercise(void){
    CHECK(!driver_entry(driver) && (device[4]&4));
    REG(WRITE_IAT)=0x1234;
#ifdef ACK_IAT
    REG(ACK_IAT)=(U)stock_ack;
#endif
    CHECK(!io(7,0,0,0,0,0) && original==0x1234);
    ctx[LIST]=(U)list;ctx[LIST+1]=(U)list;ctx[LIST+2]=(U)(list+3);
    ctx[LIST-1]=0xc500000;
    list[0]=0x80000000;list[1]=0xc600000;list[2]=0x002001;
    U bits=1;
    CHECK(!io(12,0,0,0,0,0x1b000c));
    CHECK(!io(12,0,&bits,0,4,0x1b0028));
    CHECK(io(12,3,&bits,4,0,0x1b002c)==PENDING);
    for(U j=0;j<sizeof src;j++)src[j]=(B)(j*19+1);
    CHECK(io(10,1,src,sizeof src,0,0)==PENDING);
    U sent=0,stalled=0,old=session;
    for(U i=0;i<100;i++){
        if(i==15)CHECK(io(9,2,dst,sizeof dst,0,0)==PENDING);
        if(i==45)CHECK(!io(12,0,0,0,0,0x1b0010));
        service(ctx);
        CHECK(list[1]==0xc600000 && list[2]==0x002001);
        if(list[0]>>31){CHECK(!state && i>45);break;}
        CHECK(list[4]==0xc501800 && (list[3]&0xffff0000)==0x80030000);
        U n=1+(list[3]&255);
        CHECK(n<=51);
        for(U j=0;j<n;j++)((U*)frame)[j]=__builtin_bswap32(list[j+5]);
        U got=exchange_frame(frame,4*n,i+1);
        if(!got && !i){online=desired;continue;}
        CHECK(got>0);
        if(i!=2)for(U j=0;j<got/4;j++)list[1536+j]=((U)reply[4*j]<<24)|((U)reply[4*j+1]<<16)|((U)reply[4*j+2]<<8)|reply[4*j+3];
        while(used(&up)){
            B v;
            take(&up,&v,1);
            CHECK(sent<sizeof src && v==src[sent++]);
            put(&down,&v,1);
        }
#ifdef ACK_IAT
        // Test the real assembly wrapper, including the no-completion branch.
        U consumed=rx.w,prior=acks;
        CHECK(trial_ack(ctx,0)==123 && acks==prior+1 && rx.w==consumed);
        U bytes=reply[9];
        if(i==5)busy=1; // force the fallback path
        CHECK(trial_ack(ctx,1)==123 && acks==prior+2);
        busy=0;
        if(i==2 || i==5)CHECK(op && rx.w==consumed);
        else{
            CHECK(!op && rx.w==consumed+bytes);
            if(i>=15 && bytes)CHECK(reading.done==rx.w);
            if(rx.w==sizeof src)CHECK(completions[2]==1);
        }
        if(i!=2 && i!=5)CHECK(trial_ack(ctx,1)==123 && rx.w==consumed+bytes);
#endif
        if(i<15 && rx.w-rx.r==512)stalled++;
    }
    CHECK(!state && stalled && sent==sizeof src && completions[1]==1 && completions[2]==1);
    CHECK(completions[3]==1 && bits==1 && irp[1][6]==2048 && irp[2][6]==2048);
    for(U j=0;j<sizeof src;j++)CHECK(src[j]==dst[j]);
    CHECK(!io(12,0,0,0,0,0x1b000c));
    service(ctx);
    CHECK(session!=old && state==1);
    CHECK(io(9,4,dst,8,0,0)==PENDING);
    CHECK(!io(15,0,0,0,0,0) && completions[4]==1 && irp[4][5]==CANCEL);
    CHECK(!io(8,0,0,0,0,0) && !ce_handle);
    unload(driver);
    CHECK(REG(WRITE_IAT)==0x1234);
#ifdef ACK_IAT
    CHECK(REG(ACK_IAT)==(U)stock_ack);
#endif
    return 0;
}
#ifndef CE_LATENCY
__attribute__((section(".start"))) void trial(void){
    *(volatile U*)0x8c7ffffc=0xce000000u|exercise();
    for(;;){}
}
#endif
