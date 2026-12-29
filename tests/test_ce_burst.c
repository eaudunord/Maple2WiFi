// Buffered reads with a burst already queued at the Pico. Verify completion
// at the last reply, before the next Maple list, including one lost reply.
#define CE_LATENCY
#include "test_ce_wdm.c"

static U burst(void){
    CHECK(!driver_entry(driver));
    REG(WRITE_IAT)=0x1234;
    REG(ACK_IAT)=(U)stock_ack;
    CHECK(!io(7,0,0,0,0,0));
    ctx[LIST]=(U)list;ctx[LIST+1]=(U)list;ctx[LIST+2]=(U)(list+3);
    ctx[LIST-1]=0xc500000;
    list[0]=0x80000000;list[1]=0xc600000;list[2]=0x002001;
#ifdef M2W_BBA
    const U limit=224;
#else
    const U limit=192;
#endif
    U misses=0;
    for(U i=0;i<sizeof src;i++)src[i]=(B)(i*23+5);
    const U sizes[]={56,192,193,814,857,857};
    for(U k=0;k<6;k++){
        U bytes=sizes[k],lost=k==5;
        CHECK(io(9,2,dst,bytes,0,0)==PENDING);
        put(&down,src,bytes);
        U polls=0;
        while(completions[2]==k){
            service(ctx);
            CHECK(list[1]==0xc600000 && list[2]==0x002001 && !(list[0]>>31));
            U words=1+(list[3]&255);
            CHECK(words==3);
            for(U j=0;j<words;j++)((U*)frame)[j]=__builtin_bswap32(list[j+5]);
            U got=exchange_frame(frame,4*words,1+polls+k*10);
            if(!got && !k && !polls && !online){
                CHECK(++misses<=4);
                online=desired;
                continue;
            }
            CHECK(got && got<=12+limit && reply[11]==(limit==224?6:1));
            if(frame[8]==2){
                CHECK(++polls<=6 && frame[10]==limit);
                if(lost && polls==2)continue;
            }
            for(U j=0;j<got/4;j++)
                list[1536+j]=((U)reply[4*j]<<24)|((U)reply[4*j+1]<<16)|((U)reply[4*j+2]<<8)|reply[4*j+3];
            CHECK(trial_ack(ctx,1)==123);
        }
        CHECK(polls==(bytes+limit-1)/limit+lost && !used(&down));
        CHECK(irp[2][6]==bytes && completions[2]==k+1);
        for(U j=0;j<bytes;j++){CHECK(src[j]==dst[j]);dst[j]=0;}
    }
    CHECK(flow_retries==1);
#if defined(CE_RX6) && !defined(M2W_BBA)
    CHECK(misses==4 && session==2 && serial_version==1);
#else
    CHECK(misses==1 && session==1);
#endif
    return 0;
}
__attribute__((section(".start"))) void trial(void){
    *(volatile U*)0x8c7ffffc=0xce000000u|burst();
    for(;;){}
}
