// Reuse the normal frame builder, flow control and DTE timer.
static U runtime_context,runtime_timer,reset_latch[1];
#define M2W_RUNTIME
#define M2W_MODEM_STORAGE
#define CHUCHU_CARRIER
#include "../maple.c"
#include "../shared/probe.c"
#include "bindings.h"
static const B model_byte[1]={0x10};
static U other_probe(U arg){
    (void)arg;
    return 0xffff0001u;
}
#ifdef PLANET_RESET
// Retain the stock error and timeout handling. Event 5 is reset OK.
// State 11 normally follows the stock ATI0 parser and starts configuration.
static void planet_reset(U p,U event){
    U next=0x8c097510;
    if(event==5){
        REG(p+0x24)=38400;
        *(volatile B*)p=11;
        next=0x8c09773c;
    }
    ((void(*)(U,U))next)(p,event);
}
#endif
#ifdef RELOAD_DK
#include "dreamkey.h"
#endif
static void modem_bind(U id){
    const struct Binding *b=bindings+id-1;
    state=closing=op=seq=count=credit=0;
    rx.r=rx.w=tx.r=tx.w=0;
    get=put=0;
    line_config=0;
    modem_storage(b->workspace);
    carrier_open(0);
    runtime_context=b->context;
    runtime_timer=b->timer;
    reset_latch[0]=1;
    report[13]=report[14]=0;
    report[15]=b->kind;
}
static int final(void){
    report[13]++;
    return finalize();
}
static int opened(U *args){
    report[14]++;
    if(!args || !args[5])return 4;
    U *api=(U*)args[5];
    if(!api[0] || !api[1])return 4;
    if(report[15]==2){
        U events=~0u,status=0x30;
        if(!api[4] || !api[2])return 4;
        ((StatusCallback)api[4])(&events);
        ((StatusCallback)api[2])(&status);
    }
#ifdef RELOAD_DK
    if(report[15]==3){
        U note[2]={0xe0000000,0},status=0x10000;
        if(!api[2] || !api[3] || !api[4])return 4;
        reset_rings();
        ((StatusCallback)api[2])(&status);
        ((StatusCallback)api[4])(note);
    }
#endif
    return dte_start(args,report[15]);
}
