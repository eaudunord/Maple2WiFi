// Host regression for mdmAPI control events. No hardware access.
#include <assert.h>
#include <stdio.h>
typedef unsigned U;
typedef unsigned char B;
#define CHUCHU_CARRIER
#include "../game/shared/carrier.h"
static volatile U state,closing;
static U op,seq,count,credit,session;
static struct {U r,w;} rx,tx;
#include "../game/shared/dtr.h"
static B cfg[4], event[4]={0,0,0,32};
static U calls;
static B *read_config(void){ return cfg; }
static void status(const U *value){ assert(*value==0x30);calls++; }
static void change(B bits){cfg[0]=bits;dte_event(event);}
int main(void){
    for(int profile=1;profile<=3;profile++){
        state=2;session=65535;closing=line_edges=line_bits=line_events=calls=0;
        line_config=read_config;
        line_status=profile==2?status:0;
        change(0);change(3);change(1);change(3);
        event[3]=4;change(0);event[3]=32;
        assert(!closing && !line_edges && line_events==4);
        tx.w=200;rx.w=32;op=2;seq=99;count=192;credit=64;
        change(2);change(0);change(3);
        assert(closing && line_edges==1 && !calls);
        dtr_service();dtr_service();
        carrier_byte(0);carrier_report();
        assert(calls==(profile==2) && closing && state==2 && session==65535);
        assert(tx.w==200 && rx.w==32 && count==192 && credit==64 && op==2 && seq==99);
        state=0;dtr_service();
        assert(state==1 && session==1 && !closing && !seq && !op && !credit && !count);
        assert(!tx.w && !rx.w);
        change(0);state=0;dtr_service();
        assert(!state && closing);
        line_config=0;change(3);dtr_service();
        assert(!state && closing);
    }
    puts("DTR edges, repeated low, RTS changes, retry, early redial and close passed");
}
