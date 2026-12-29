// Flycast preboot only. Exercise the same Katana timer and uncached DMA reply
// as the resident, with no active Maple transfers or real network connection.
#define RELOAD_MODEM
#define M2W_RUNTIME
#define M2W_MODEM_STORAGE
#define CHUCHU_CARRIER
static unsigned runtime_context,runtime_timer;
#include "../game/maple.c"
static B workspace[1024];
static U bytes,calls,amount;
static U *receive(Transfer *t){
    calls++;
    amount=t->len;
    for(U i=0;i<amount;i++){
        if(t->buf[i]!=(B)(bytes+1))amount=0;
        bytes++;
    }
    return &amount;
}
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static U exercise(void){
    volatile U *r=(volatile U*)((U)dma|DMA_ALIAS);
    U swap=!(REG(0xa05f6ce8)&1);
    CHECK(!(REG(0xa05f6c18)&1));
    modem_storage((U)workspace);
    put=receive;
    session=7;state=op=2;seq=65535;count=tx.w=12;credit=192;
    rx.r=rx.w=500;
    r[0]=~0u;
    pump();
    CHECK(!calls && op==2);
    r[0]=order(0x32e0c081,swap);
    r[1]=order(0x7fffe,swap);
    r[2]=order(0x02c00001,swap);
    for(U j=0;j<192;j+=4)r[3+j/4]=order(0x01020304+j*0x01010101,swap);
    pump();
    CHECK(!calls && op==2 && tx.r==0);
    r[1]=order(0x7ffff,swap);
    CHECK(claim_reply());
    pump();
    CHECK(!calls && op==2);
    release_reply();
    pump();
    CHECK(calls==2 && bytes==192 && rx.r==692 && rx.w==692);
    CHECK(!op && !seq && tx.r==12);
    pump();
    CHECK(calls==2 && bytes==192);
    op=3;closing=1;
    pump();
    CHECK(op==3 && state==2);
    return 0;
}
__attribute__((section(".start"))) void trial(void){
    *(volatile U*)0x8c7ffffc=0xce000000u|exercise();
    for(;;){}
}
