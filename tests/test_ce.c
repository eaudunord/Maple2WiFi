// In-memory WinCE endpoint and Pico. Both sides run on one thread.
#include "../game/runtime/ce_serial.h"
#ifdef SH4_TRIAL
// Single-threaded emulator test. No shared memory or libatomic required.
#include <stdatomic.h>
#undef atomic_uint
#define atomic_uint unsigned
#undef atomic_flag_test_and_set
#define atomic_flag_test_and_set(p) 0
#undef atomic_flag_clear
#define atomic_flag_clear(p) ((void)0)
#endif
#define session pico_session
#define credit pico_credit
#include "../firmware/link.h"
#undef credit
#undef session
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static U request[51],response[51];
static B storage[1026],q[204],src[2048],dst[2048],chunk[192];
static int exercise(void){
    storage[0]=storage[1025]=0xab;
    CHECK(!ce_open(storage,1023));
    CHECK(ce_open(storage+1,1024) && !ce_open(storage+1,1024));
    for(U i=0;i<sizeof src;i++)src[i]=(B)(i*37+7);
    // A complete reply must satisfy a pending read before the next
    // request is encoded. Both queues can reuse space in this same poll.
    CHECK(ce_poll(request,response)==3);
    response[0]=0x02e0c081;response[1]=request[1];response[2]=0x01000001;
    CHECK(ce_begin(&writing,src,704));
    CHECK(ce_poll(request,response)==51 && writing.done==512 && credit==192);
    CHECK(ce_begin(&reading,dst,192));
    response[0]=0x32e0c081;response[1]=request[1];response[2]=0x02c00001;
    for(U i=3;i<51;i++)response[i]=0x12345678;
    CHECK(ce_poll(request,response)==51);
    CHECK(reading.done==192 && !reading.data && dst[0]==0x12 && dst[191]==0x78);
    CHECK(rx.r==rx.w && credit==192 && writing.done==704 && !writing.data);
    ce_start();
    CHECK(ce_begin(&writing,src,sizeof src));
    CHECK(!ce_begin(&writing,src,1));
    rx_allowed=0;
    U peak=0,done=0,closed=0;
    for(U j=0;j<80;j++){
        if(j==7)rx_allowed=1;
        if(j==15)CHECK(ce_begin(&reading,dst,sizeof dst));
        U words=ce_poll(request,response);
        if(!words){CHECK(closed && !state);break;}
        CHECK(words<=51 && request[0]>>24==words-1);
        if(j==4)CHECK(!ce_cts() && writing.data);
        if(rx.w-rx.r>peak)peak=rx.w-rx.r;
        for(U i=0;i<words*4;i++)q[i]=request[i/4]>>(24-8*(i&3));
        U n=exchange_frame(q,words*4,j+1);
        if(!n){CHECK(j==0);online=desired;continue;}
        U level=used(&up);
        CHECK(level<=sizeof chunk);
        take(&up,chunk,level);put(&down,chunk,level);
        done+=level;
        if(j==3 || j==9)continue; // lost replies must not duplicate bytes
        for(U i=0;i<n;i+=4)response[i/4]=(U)reply[i]<<24|(U)reply[i+1]<<16|
            (U)reply[i+2]<<8|reply[i+3];
        if(!closed && reading.done==sizeof dst){ce_close();closed=1;}
    }
    CHECK(!state && !desired && peak==512 && done==sizeof src && flow_retries==2);
    CHECK(!reading.data && !writing.data && writing.done==sizeof src && flow_zero);
    for(U i=0;i<sizeof src;i++)CHECK(src[i]==dst[i]);
    CHECK(ce_open(storage+1,1024) && !used(&down) && !used(&up));
    CHECK(ce_begin(&writing,src,sizeof src));
    ce_poll(request,response);
    ce_dtr(0);CHECK(!closing);
    ce_dtr(1);ce_dtr(1);CHECK(!closing);
    ce_dtr(0);ce_dtr(1);CHECK(closing);
    CHECK(writing.done==512 && !writing.data && !ce_cts());
    U old=session;
    for(U i=0;i<8 && session==old;i++){
        response[0]=0x02e0c081;response[1]=request[1];response[2]=(request[2]&0xff000000)|1;
        ce_poll(request,response);
    }
    CHECK(session!=old && state==1 && !closing && !tx.w && !rx.w);
    ce_close();ce_dtr(1);CHECK(!ce_line && !ce_handle);
    CHECK(storage[0]==0xab && storage[1025]==0xab);
    return 0;
}
#ifdef SH4_TRIAL
__attribute__((section(".start"))) void trial(void){
    *(volatile U*)0x8c7ffffc=0xce000000u|exercise();
    for(;;){}
}
#else
#include <stdio.h>
int main(void){
    int rc=exercise();printf("CE flow test (zero passes) %d\n",rc);return rc;
}
#endif
