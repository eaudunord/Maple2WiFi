// Offline experiment. One 16 KiB low-memory resident for staged Katana modules.
// The builder derives every site from the user's disc. No BIOS vector edits.
typedef unsigned int U;
typedef unsigned char B;
#define APP 0x8c010000u
#define LOW 0x8c008300u
#define REG(a) (*(volatile U *)(a))
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
typedef struct { U at,len,value; } Fix;
typedef struct {
    U prefix,size,crc,reader;
    const Fix *fix;
    U count;
} Module;
volatile U report[16]={0x524c4431};
static U reader;
void arrive(void),low_jump(void),enter8(void),enter9(void);
int after_read(U file,U n,U dest);
U after_copy(U dest,U src,U bytes);
#ifdef NT_BROWSER
int nt_final(void),start(int),query(int),link_ready(void),send_frame(const B*,int),stop(void),mac(int,B*,int*);
#endif
#ifdef NET_OVERLAY
void net_return(void);
#endif
#ifdef RELOAD_MODEM
#include "reload_modem.h"
#endif
#ifdef RELOAD_RETURN
static void return_game(U);
static void (*const exit_vector[1])(U)={return_game};
#endif
#ifdef VC_BASE
#include "vc.h"
#endif
#ifdef RELOAD_LAN
#include "../shared/probe.c"
static U reset_latch[1];
static const B model_byte[1]={0x10};
#include "ut_lan.h"
static int quake_final(void){
    report[13]++;
    return lan_final();
}
#endif
#ifdef WSB_MENU
// SCIF's menu servicing fix lives in resident memory here. Keep the logger
// intact. Run the existing guarded stack pump only while connected.
void wsb_menu(void),wsb_keyboard(void);
__asm__(".text\n.balign 4\n.global _wsb_menu,_wsb_keyboard\n"
        "_wsb_menu: mov.l 1f,r0\nbra 0f\nnop\n"
        "_wsb_keyboard: mov.l 2f,r0\n"
        "0: sts.l pr,@-r15\njsr @r0\nnop\n"
        ".irp n,0,1,2,3,4,5,6,7\nmov.l r\\n,@-r15\n.endr\n"
        "mov.l 3f,r0\nmov.l @r0,r0\ncmp/eq #14,r0\nbf 5f\n"
        "mov.l 4f,r0\njsr @r0\nnop\n5:\n"
        ".irp n,7,6,5,4,3,2,1,0\nmov.l @r15+,r\\n\n.endr\n"
        "lds.l @r15+,pr\nrts\nnop\n.balign 4\n"
        "1: .long 0x8c04bed0\n2: .long 0x8c0c236c\n"
        "3: .long 0x8c0f1bc0\n4: .long 0x8c0b2d9c\n");
#endif
#include "reload_plan.h"
#ifndef MAX_SECTORS
#define MAX_SECTORS 3072
#endif

static U digest(const B *p,U n){
    static const U lut[]={0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,
        0x4db26158,0x5005713c,0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,
        0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
    U v=~0u;
    while(n--){
        v^=*p++;
        v=(v>>4)^lut[v&15];v=(v>>4)^lut[v&15];
    }
    return ~v;
}
// SH-4 instruction-cache array access must run in uncached P2. Use
// the same address/index masks as KallistiOS arch/dreamcast/kernel/cache.s.
extern void invalidate_line(U,U,U,U);
__asm__(".text\n.balign 4\n.global _invalidate_line\n_invalidate_line:\n"
        "stc sr,r0\nor r0,r5\nldc r5,sr\nocbp @r4\nmov.l r6,@r7\n"
        "ldc r0,sr\nnop\nnop\nnop\nnop\nnop\nnop\nnop\nrts\nnop\n");
static void sync_line(U a){
    ((void(*)(U,U,U,U))((U)invalidate_line|0x20000000u))
        (a,0x100000f0,a&0xfffffc00u,0xf0000000u|(a&0x1fe0u));
}
static void store(U a,U v){REG(a)=v;sync_line(a);}
#ifdef NET_OVERLAY
// The stock epilogue has restored PR and r12. Tail-call with destination
// and result, passing the result through unchanged for every file.
__asm__(".text\n.balign 4\n.global _net_return\n_net_return:\n"
        "mov.l @r15+,r13\nmov.l 1f,r0\njmp @r0\nmov.l @r15+,r14\n"
        ".balign 4\n1: .long _overlay_done\n");
U overlay_done(U dest,U rc){
    // GMMAIN passes its SG_DPLDR destination to the original reader
    // and later jumps through that same address. Preserve the destination.
    if(!rc && dest==0x8c180000 && digest((B*)dest,179969)==0x012ecdbd){
        store(dest+0x12b24,(U)after_read);
    }
    if(!rc && dest==0x8ce00000 && digest((B*)dest,339820)==0xb5e5f62a){
        store(dest+0x20ac4,(U)opened);
        store(dest+0x20ac8,(U)dte_close);
        store(dest+0x20acc,(U)dte_event);
        store(dest+0x289f0,(U)reset_latch);
        store(dest+0x28cec,(U)modem_identity);
        report[10]++;
    }
    return rc;
}
#endif
#if defined(F355_WEB) || defined(F355_GAME)
// The game's OS occupies the normal resident region. Only transfer to
// that region on the final SG_DPLDR jump, after the game has shut down.
#define WEB_RAM 0x8c004000u
#define WEB_SOURCE 0x8c018000u
#define WEB_CAP 0x2800u
static void move_code(U dest,U src,U bytes){
    for(U i=0;i<bytes;i+=4)REG(dest+i)=REG(src+i);
    for(U i=0;i<bytes;i+=32)sync_line(dest+i);
}
#endif
#ifdef F355_GAME
// Preserve the caller's PR and stack. Its saved entry at SP+4 doubles
// as the read destination until this final shutdown call. Redirect only LOW.
__asm__(".text\n.balign 4\n.global _web_shutdown\n_web_shutdown:\n"
        "mov.l @(4,r15),r2\nmov.l 1f,r3\ncmp/eq r3,r2\nbf 0f\n"
        "mov.l 2f,r2\nmov.l r2,@(4,r15)\n"
        "0: mov.l 3f,r3\njmp @r3\nnop\n.balign 4\n"
        "1: .long 0x8c008300\n2: .long _launch_web\n3: .long 0x0c021200\n");
void launch_web(void){
    // Only the original SG_DPLDR is eligible for the transfer.
    if(digest((B*)LOW,14856)==0x0c2470a3){
        U sr;
        __asm__ volatile("stc sr,%0":"=r"(sr));
        __asm__ volatile("ldc %0,sr"::"r"(sr|0xf0):"memory");
        move_code(WEB_RAM,WEB_SOURCE,WEB_CAP);
        ((void(*)(void))WEB_RAM)();
        return;
    }
    ((void(*)(void))LOW)();
}
#endif
#ifdef F355_WEB
extern B relay_end[];
__attribute__((section(".web_entry"))) void web_start(void){
    // Only text and read-only tables survive browser-to-game returns.
    for(U a=(U)relay_end;a<WEB_RAM+WEB_CAP;a+=4)REG(a)=0;
    report[0]=0x524c4431;
    low_jump();
}
#endif
static void bind(U image,U available,U path){
    report[1]++;report[2]=0;report[3]=path;report[4]=image;report[5]=available;
    if(available<256)return;
    U prefix=digest((B*)image,256);
    report[6]=prefix;
    const Module *hit=0;
    U id=0;
    for(U i=0;i<COUNT(modules);i++){
        const Module *m=modules+i;
        if(m->prefix!=prefix || m->size>available)continue;
        if(path==1 && i)continue;
        if(path==2 && ((m->size+2047)&~2047u)!=available)continue;
        U full=digest((B*)image,m->size);
        report[7]=full;
        if(full!=m->crc)continue;
        if(hit){report[8]++;return;}
        hit=m;id=i+1;
    }
    if(!hit){report[8]++;return;}
    // Validate the complete write set before changing the first byte.
    U end=0;
    for(U i=0;i<hit->count;i++){
        const Fix *f=hit->fix+i;
        U n=f->len?f->len:4;
        if(f->at<end || f->at>=hit->size || n>hit->size-f->at ||
           (!f->len && (f->at&3))){report[8]++;return;}
        end=f->at+n;
    }
    reader=hit->reader;
#ifdef RELOAD_MODEM
    modem_bind(id);
#endif
    for(U i=0;i<hit->count;i++){
        const Fix *f=hit->fix+i;
        U a=image+f->at;
        if(!f->len)store(a,f->value);
        else{
            for(U j=0;j<f->len;j++)*(volatile B*)(a+j)=((const B*)f->value)[j];
            for(U q=a&~31u;q<a+f->len;q+=32)sync_line(q);
        }
    }
#ifdef F355_WEB
    if(id==1)move_code(WEB_SOURCE,WEB_RAM,(U)relay_end-WEB_RAM);
#endif
    report[2]=id;report[9]++;
}
// Stock GINSU computes its transfer address in a preserved register.
// Keep the original JSR and delay-slot store, forwarding the computed value.
__asm__(".text\n.balign 4\n.global _enter9\n_enter9:\nmov.l 1f,r0\njmp @r0\nmov r9,r4\n"
        ".global _enter8\n_enter8:\nmov.l 1f,r0\njmp @r0\nmov r8,r4\n.balign 4\n1: .long _transfer\n");
void transfer(U code){
    report[10]=code;
    if(code>=APP+8192 && code<=0x8d000000-244 && !(code&3) &&
       digest((B*)code,244)==0xa0fc2827){
        U src=REG(code-8192+16),sectors=REG(code-8192+20);
        if(src>=APP && src<code-8192 && !(src&3) && sectors && sectors<=MAX_SECTORS &&
           sectors*2048<=code-8192-src)bind(src,sectors*2048,2);
    }
    ((void(*)(void))code)();
}
void arrive(void){
    U entry=REG(0x8c00e004);
    if(entry==APP)bind(APP,MAX_SIZE,3);
    ((void(*)(void))entry)();
}
static void arm(void){
    U crc=digest((B*)LOW,14856);
    report[11]=crc;
    for(U j=0;j<COUNT(loaders);j++){
        if(!loaders[j] || crc!=loaders[j])continue;
#ifdef RELOAD_MODEM
        // The builder verifies both PC-relative users and the reset routine
        // for every accepted external low loader before emitting its CRC.
        if(REG(LOW+0x704)!=0xa0600004 || REG(LOW+0x708)!=0xa0600480)break;
        store(LOW+0x704,(U)model_byte);
        store(LOW+0x708,(U)reset_latch);
#endif
        // Keep the original instruction at +360. This is a final jump, not a call.
        store(LOW+0x368,(U)arrive);
        store(LOW+0x364,0x0009402b);
        store(LOW+0x360,(REG(LOW+0x360)&65535)|0xd0010000);
        report[12]++;
        break;
    }
}
#ifdef RELOAD_RETURN
// Same confirmed command 3 contract as shared/cycle.c. Preserve the BIOS
// vector. The GD status counter at +1548 varies with drive timing.
static void return_game(U command){
    if(command==3 && report[3]==3 && report[11]==0x0c2470a3 &&
       REG(LOW+0x368)==(U)arrive && REG(LOW+0x364)==0x0009402b &&
       (REG(LOW+0x360)>>16)==0xd001 && REG(LOW+0x1544)==0x8ced4000 &&
       digest((B*)LOW,0x362)==0x94696a46 &&
#ifdef RELOAD_MODEM
       digest((B*)(LOW+0x36c),0x704-0x36c)==0x7c88fb74 &&
       REG(LOW+0x704)==(U)model_byte && REG(LOW+0x708)==(U)reset_latch &&
       digest((B*)(LOW+0x70c),0x1544-0x70c)==0x0fc8e2d5 &&
#else
       digest((B*)(LOW+0x36c),0x1544-0x36c)==0x0f1a5854 &&
#endif
       digest((B*)(LOW+0x154c),14856-0x154c)==0x892ff5f7){
        store(LOW+0x11f8,(U)"1ST_READ.BIN;1");
        ((void(*)(void))LOW)();
        return;
    }
    ((void(*)(U))REG(0x8c0000e0))(command);
}
#endif
#ifdef PLANETWEB_COPY
U after_copy(U dest,U src,U bytes){
    U result=((U(*)(U,U,U))reader)(dest,src,bytes);
    if(dest==LOW && bytes>=14856)arm();
    return result;
}
#endif
void low_jump(void){arm();((void(*)(void))LOW)();}
int after_read(U file,U n,U dest){
    int rc=((int(*)(U,U,U))reader)(file,n,dest);
    if(!rc && dest==LOW)arm();
    return rc;
}
#ifdef ALTERNATE_ENTRY
#include "legacy.h"
void first(U size){
    restore_stage(size);
#ifdef DIRECT_IMAGE
    // The MWP1 digest covers all static changes, including the entire driver.
    modem_bind(1);
    report[2]=1;
#else
    bind(APP,modules[0].size,1);
#endif
#else
void first(void){
    if(REG(APP+44)==(U)first){
        store(APP+44,PRIMARY_ENTRY);
        bind(APP,modules[0].size,1);
    }
#endif
    ((void(*)(void))PRIMARY_ENTRY)();
}
