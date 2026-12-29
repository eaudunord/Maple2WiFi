// Offline preboot fixture. No game or real Maple transaction is needed.
static volatile unsigned report[16];
static unsigned ctx[1100],list[128],context;
#define runtime_context ((unsigned)&context)
#define VC_BASE 0x8c820000u
#define VC_RESULT 0x8c823000u
#define VC_ADD 0
#include "../game/runtime/vc.h"
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static unsigned calls;
static void notified(void *ignored){calls++;}
static U exercise(void){
    volatile U *r=(volatile U*)((U)dma|DMA_ALIAS);
    U swap=!(REG(0xa05f6ce8)&1);
    CHECK(!(REG(0xa05f6c18)&1));
    context=(U)ctx;
    ctx[0xfcc/4]=ctx[0x10a8/4]=(U)list;
    ctx[0x10ac/4]=(U)(list+64);
    ctx[0xfd8/4]=3;
    registered=1;
    vc_init();
    M->receive=notified;
    M->status=5;state=2;session=7;
    tx.r=tx.w=rx.r=rx.w=4090;
    B data[384];
    for(U i=0;i<384;i++)data[i]=(B)i;
    CHECK(vc_write(data,70)==70 && vc_write(data+70,314)==314);
    list[56]=0x12345678;
    finalize();
    CHECK(count==192 && credit==192 && order(list[8],swap)==0x00010203);
    CHECK(order(list[55],swap)==0xbcbdbebf && list[56]==0x12345678);
    vc_service();
    CHECK(!calls && tx.r==4090);
    r[0]=order(0x32e0c081,swap);
    r[1]=order(0x70001,swap);
    r[2]=order(0x02c00001,swap);
    for(U i=0;i<48;i++)r[3+i]=list[8+i];
    vc_service();
    CHECK(!calls && op==2);
    r[1]=order(0x70000,swap);
    CHECK(claim_reply());
    vc_service();
    CHECK(!calls && op==2);
    release_reply();
    vc_service();
    CHECK(calls==1 && !op && seq==1 && tx.r==4282 && rx.w==4282);
    CHECK(vc_read(data,384)==192);
    for(U i=0;i<192;i++)CHECK(data[i]==(B)i);
    vc_service();
    CHECK(calls==1 && seq==1);
    finalize();
    CHECK(count==192 && order(list[8],swap)==0xc0c1c2c3);
    CHECK(order(list[55],swap)==0x7c7d7e7f);
    finalize();
    CHECK(seq==1 && tx.r==4282 && count==192);
    CHECK(vc_write(data,384)==384);
    r[0]=order(0x02e0c081,swap);
    r[1]=order(0x70001,swap);
    r[2]=order(0x02000001,swap);
    finalize();
    CHECK(seq==2 && tx.r==4474 && count==192);
    return 0;
}
__attribute__((section(".start"))) void trial(void){
    *(volatile U*)0x8c7ffffc=0xce000000u|exercise();
    for(;;){}
}
