// Flycast only. Count additional list submissions after a short serial
// reply lands. Test both an outstanding read and EV_RXCHAR followed by read.
#define CE_LATENCY
#include "test_ce_wdm.c"

static U short_reply(U wait){
    CHECK(!driver_entry(driver));
    REG(WRITE_IAT)=0x1234;
#ifdef ACK_IAT
    REG(ACK_IAT)=(U)stock_ack;
#endif
    CHECK(!io(7,0,0,0,0,0));
    ctx[LIST]=(U)list;ctx[LIST+1]=(U)list;ctx[LIST+2]=(U)(list+3);
    ctx[LIST-1]=0xc500000;
    list[0]=0x80000000;list[1]=0xc600000;list[2]=0x002001;
    service(ctx);
    U *r=list+1536;
    r[0]=0x02e0c081;r[1]=list[6];r[2]=0x01000001;
    service(ctx);
    CHECK(op==2);
    U bits=1;
    if(wait){
        CHECK(!io(12,0,&bits,0,4,0x1b0028));
        CHECK(io(12,3,&bits,4,0,0x1b002c)==PENDING);
    }else CHECK(io(9,2,dst,56,0,0)==PENDING);
    r[0]=0x10e0c081;r[1]=list[6];r[2]=0x02380001;
    for(U i=3;i<17;i++)r[i]=0x01020304;
#ifdef ACK_IAT
    CHECK(trial_ack(ctx,1)==123);
#endif
    U ticks=0;
    while(!completions[wait?3:2] && ticks<3){service(ctx);ticks++;}
    CHECK(ticks<3);
    if(wait)CHECK(bits==1 && !io(9,2,dst,56,0,0));
    CHECK(irp[2][6]==56 && dst[0]==1 && dst[55]==4);
    return ticks;
}
__attribute__((section(".start"))) void trial(void){
    U read=short_reply(0),event=short_reply(1);
    *(volatile U*)0x8c7ffffc=0xce000000u|(read<<8)|event;
    for(;;){}
}
