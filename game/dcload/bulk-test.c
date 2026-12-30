// Flat dcload payload. Uses the same API as applications, with its own Maple cadence.
#include "m2w_bulk.h"
#include "maple.h"
#include "video.h"
#define WHITE 0x7fff
#define GREEN 0x1f76
#define RED 0x7972
#define COUNT 60u
static m2w_link client;
static uint8_t pattern[M2W_TRANSFER_MAX],received[M2W_TRANSFER_MAX];

static const volatile uint32_t *poll_bus(void *ctx,uint32_t *data,unsigned words){
    (void)ctx;
    volatile unsigned *status=(volatile unsigned*)0xa05f810c;
    unsigned last=*status&1023;
    for(unsigned i=0;i<300000;i++){
        unsigned line=*status&1023;
        if(line<last)break;
        last=line;
    }
    return maple_docmd(3,0,0x80,words,data);
}
static int sample(unsigned *time){
    if(m2w_transaction(&client,5,0,NULL,received,sizeof received)!=4)return 0;
    *time=0;
    for(unsigned i=0;i<4;i++)*time=*time*256+received[i];
    return 1;
}
static void number(char *end,unsigned n){
    do{*--end='0'+n%10;n/=10;}while(n);
}
static int run(unsigned row,unsigned request){
    unsigned retries=client.retries,start,end;
    int size=m2w_set_transfer_size(&client,request);
    if(size<0 || !sample(&start))return 0;
    unsigned correct=0;
    for(unsigned i=0;i<COUNT;i++){
        for(int j=0;j<size;j++)pattern[j]=(uint8_t)(i*113+j*37+(j>>8));
        if(m2w_transaction(&client,5,size,pattern,received,sizeof received)!=size)return 0;
        int j=0;
        while(j<size && pattern[j]==received[j])j++;
        if(j==size)correct++;
    }
    if(!sample(&end))return 0;
    unsigned ms=(end-start+500)/1000;
    if(!ms)return 0;
    char line[46];
    for(int i=0;i<45;i++)line[i]=' ';
    line[45]=0;
    if(request)number(line+5,request);
    else{line[2]='D';line[3]='E';line[4]='F';}
    number(line+13,size);
    number(line+21,correct);
    number(line+30,client.retries-retries);
    number(line+42,COUNT*(unsigned)size*1000/ms);
    draw_string(42,150+row*35,line,correct==COUNT?GREEN:RED);
    return correct==COUNT?1:-1;
}
void __attribute__((section(".entry"),noreturn)) bulk_test(void){
    static const unsigned sizes[]={0,128,256,512,768,1012};
    maple_init();
    clrscr(0x0447);
    draw_string(42,42,"MAPLE2WIFI   /   BULK LOOPBACK",WHITE);
    draw_string(42,76,"60 echoes each. DEF = adapter default.",WHITE);
    draw_string(42,112,"  REQ   GRANT    GOOD    RETRY     BYTES/S",WHITE);
    unsigned ok=0;
    if(m2w_open(&client,poll_bus,NULL,0x4254,0)>0){
        for(unsigned i=0;i<6;i++){
            int result=run(i,sizes[i]);
            if(!result)break;
            if(result>0)ok++;
        }
        if(m2w_close(&client)<0)ok=0;
    }
    draw_string(42,378,ok==6?"PASS   /   360 echoes verified":"FAIL   /   Check Pico, LAN and firmware",ok==6?GREEN:RED);
    draw_string(42,416,"Reset to exit. Rate is per direction.",WHITE);
    *(volatile unsigned*)0xac012000=ok==6?0x42554c4b:0x4641494c;
    for(;;)__asm__ volatile("nop");
}
