// Loaded in the unused IP.BIN region. No permanent interrupt hook.
typedef unsigned U;
typedef unsigned char B;
static U runtime_context,runtime_timer;
#define M2W_RUNTIME
#define M2W_MODEM_STORAGE
#include "../maple.c"
#include "../shared/probe.c"
#define APP 0x8c010000u
#define LOW 0x8c008300u
#define ENTRY 0x8c00e004u
volatile U report[16]={0x4d325731};
static U read_fn=0x8c1bfe2e;
static U crc(const B *p,U n){
    static const U table[16]={0,0x1db71064,0x3b6e20c8,0x26d930ac,
        0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,0xedb88320,0xf00f9344,
        0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
    U v=~0u;
    while(n--){
        v^=*p++;
        v=(v>>4)^table[v&15];
        v=(v>>4)^table[v&15];
    }
    return ~v;
}
static void write_word(U a,U value){
    REG(a)=value;
    __asm__ volatile("ocbp @%0"::"r"(a):"memory");
}
void arrive(void);
// Both MAIGO variants end their handoff with the same indirect jump.
static void arm_low(void){
    U id=crc((B*)LOW,14856);
    report[2]=id;
    if(id!=0x0ced9986 && id!=0x0c2470a3)return;
    write_word(LOW+0x368,(U)arrive);
    write_word(LOW+0x364,0x0009402b);
    write_word(LOW+0x360,(REG(LOW+0x360)&65535)|0xd0010000);
    report[3]++;
}
int after_read(U a,U n,U dest){
    int rc=((int(*)(U,U,U))read_fn)(a,n,dest);
    if(dest==LOW && !rc){report[12]=n;arm_low();}
    return rc;
}
void low_jump(void){arm_low();((void(*)(void))LOW)();}
void start(void){read_fn=0x8c1bfe2e;((void(*)(void))APP)();}
static int final(void){
    report[10]++;
    if(report[10]<=240)REG(0xa05f8040)=report[4]==1?0x00ff00:0x00ffff;
    if(report[10]==241)REG(0xa05f8040)=0;
    return finalize();
}
#include "profiles.h"
#include "dreamkey.h"
static int open_modem(U *a){
    report[11]++;
    if(report[4]==2 && a && a[5]){
        U *api=(U*)a[5];
        U note[2]={0xe0000000,0},status=0x10000;
        reset_rings();
        ((void(*)(const U*))api[2])(&status);
        ((void(*)(const U*))api[4])(note);
    }
    return dte_start(a,report[4]==2?3:1);
}
void arrive(void){
    U entry=REG(ENTRY);
    report[1]++;report[5]=entry;
    if(entry==APP){
        state=closing=0;get=put=0;
        report[4]=report[10]=report[11]=0;
        U prefix=crc((B*)APP,256);report[6]=prefix;
        for(U i=0;i<sizeof(profiles)/sizeof(profiles[0]);i++){
            const struct Profile *p=profiles+i;
            if(prefix!=p->prefix)continue;
            report[7]=crc((B*)APP,p->size);
            if(report[7]!=p->crc)break;
            // All offsets come from unique, validated library signatures.
            modem_storage(p->workspace);
            line_config=0;
            runtime_context=REG(APP+p->maple+80);
            runtime_timer=REG(APP+p->timer);
            report[8]=runtime_context;report[9]=runtime_timer;
            write_word(APP+p->stack,0x8c00d800);
            write_word(APP+p->table,(U)open_modem);
            write_word(APP+p->table+4,(U)dte_close);
            write_word(APP+p->table+8,i==1?(U)dk_event:(U)dte_event);
            if(i==1){
                write_word(DK_RETURN,0x412bd101);
                write_word(DK_RETURN+4,0x00090009);
                write_word(DK_RETURN+8,(U)dk_return);
            }
            write_word(APP+p->maple-5996,(U)final);
            write_word(APP+p->country,(U)modem_identity);
            if(p->probe)write_word(APP+p->probe,(U)modem_id);
            if(p->jump)write_word(APP+p->jump,(U)low_jump);
            if(p->read){
                read_fn=REG(APP+p->read);
                write_word(APP+p->read,(U)after_read);
            }
            report[4]=i+1;
            break;
        }
        if(!report[4])REG(0xa05f8040)=0xff0000;
    }
    ((void(*)(void))entry)();
}
