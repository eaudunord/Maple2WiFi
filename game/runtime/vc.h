// Visual Concepts PPP keeps its callbacks and 4 KiB transmit/receive buffers.
// The original poll service handles Hayes state. Maple sends one frame per
// normal list and never polls controllers from a network callback.
#define M2W_RUNTIME
#define M2W_MODEM_STORAGE
#define M2W_REGISTERS
#define M2W_QUEUE_MASK 4095u
#ifndef runtime_context
#define runtime_context 0x0c024168u
#endif
#include "../maple.c"
typedef void (*Notify)(void *);
typedef struct {B *data; U size,count,r,w;} VCRing;
typedef struct {
    U th,tt,rh,rt,status,txbps,rxbps,te,re,busy,suspended,unused[4];
    B send[4096],recv[4096];
#ifdef VC_OOGA
    VCRing txring,rxring,*to,*from;
#endif
    Notify transmit,receive;
    void *ta,*ra;
} VC;
#define M ((volatile VC*)VC_BASE)
static U registered,wait_ticks,line_size;
static B line[32];
static inline U hold(void){
    U sr,mask;
    __asm__ volatile("stc sr,%0\nmov %0,%1\nor %2,%1\nldc %1,sr"
        :"=&r"(sr),"=&r"(mask):"r"(0xf0):"memory");
    return sr;
}
static inline void resume(U sr){__asm__ volatile("ldc %0,sr"::"r"(sr):"memory");}
static void publish(void){
#ifdef VC_OOGA
    M->txring.r=tx.r&4095;M->txring.w=tx.w&4095;M->txring.count=tx.w-tx.r;
    M->rxring.r=rx.r&4095;M->rxring.w=rx.w&4095;M->rxring.count=rx.w-rx.r;
#else
    M->th=tx.w&4095;M->tt=tx.r&4095;M->rh=rx.w&4095;M->rt=rx.r&4095;
#endif
}
static int vc_final(void){
    report[13]++;
#ifdef M2W_VISUAL_DIAGNOSTICS
    if(report[13]==1)REG(0xa05f8040)=0x00ff00;
    if(report[13]==150)REG(0xa05f8040)=0;
#endif
    U old=state;
    int rc=finalize();
    if(old && M->status==5)publish();
    if(old && (M->status==3 || M->status==4))wait_ticks++;
    return rc;
}
static int enqueue(const B *p,int n){
    if(!p || n<=0)return 0;
    U sr=hold(),w=tx.w;
    U done=min((U)n,4095-(w-tx.r));
    for(U i=0;i<done;i++)tx.data[(w+i)&4095]=p[i];
    __asm__ volatile("":::"memory");
    tx.w=w+done;
    publish();resume(sr);
    return (int)done;
}
static int vc_write(const B *p,int n){return M->status==5?enqueue(p,n):0;}
static void vc_byte(B b){vc_write(&b,1);}
static int vc_read(B *p,int n){
    if(M->status!=5 || !p || n<=0)return 0;
    U sr=hold(),r=rx.r,done=min((U)n,rx.w-r);
    for(U i=0;i<done;i++)p[i]=rx.data[(r+i)&4095];
    rx.r=r+done;publish();resume(sr);
    return (int)done;
}
static void vc_close(void){
    if(state)closing=1;
    wait_ticks=line_size=0;
}
static void vc_hangup(void){
    U sr=hold();
    if(M->status==5 || M->status==3){vc_close();M->status=4;}
    resume(sr);
}
static void vc_shutdown(void){
    U sr=hold();vc_close();M->status=1;M->transmit=M->receive=0;resume(sr);
}
static void vc_dial(const char *number){
    if(!number || M->status!=2)return;
    B cmd[86];cmd[0]='A';cmd[1]='T';cmd[2]='D';cmd[3]='T';
    U n=0;
    while(n<79 && number[n] && number[n]>=32 && number[n]<127){
        cmd[4+n]=number[n];n++;
    }
    if(!n || number[n]){REG(VC_RESULT)=1;return;}
    cmd[4+n]='\r';
    U sr=hold();
    REG(VC_RESULT)=REG(VC_RESULT+4)=0;
    tx.w=tx.r=rx.w=rx.r=op=seq=count=credit=closing=line_size=wait_ticks=0;
    session=(session+1)&65535;if(!session)session=1;
    for(U i=0;i<sizeof(dma)/sizeof(*dma);i+=8)__asm__ volatile("ocbi @%0"::"r"(dma+i):"memory");
    state=1;M->status=3;
    enqueue(cmd,n+5);
    report[14]++;
    resume(sr);
}
static void vc_service(void){
    if(M->busy)return;
    M->busy=1;
    // Retire a completed DATA exchange before checking CONNECT, notifying
    // the reader or granting transmit space. Keep the list builder as fallback.
    if(state==2 && !closing && (M->status==3 || M->status==5)){
        completed_reply();
        if(M->status==5)publish();
    }
    if(M->status==3){
        while(rx.r!=rx.w){
            B c=rx.data[rx.r++&4095];
            if(c!=10 && c!=13){if(line_size<sizeof line)line[line_size++]=c;continue;}
            U n=line_size;line_size=0;
            if(n>=7 && line[0]=='C' && line[1]=='O' && line[2]=='N' && line[3]=='N' &&
               line[4]=='E' && line[5]=='C' && line[6]=='T' && (n==7 || line[7]==' ')){
                if(c==13 && rx.r!=rx.w && rx.data[rx.r&4095]==10)rx.r++;
                M->txbps=M->rxbps=115200;publish();M->status=5;break;
            }
            if(n && (line[0]=='B'||line[0]=='N'||line[0]=='E')){
                REG(VC_RESULT)=line[0]=='B'?3:5;vc_hangup();break;
            }
        }
        if(wait_ticks>4500){REG(VC_RESULT)=5;vc_hangup();}
    }
    if(M->status==5 && !M->suspended){
        if(M->receive && rx.r!=rx.w)M->receive(M->ra);
        if(M->status==5 && M->transmit && tx.w-tx.r<4095)M->transmit(M->ta);
    }
    if(M->status==4 && (!state || wait_ticks>180))M->status=2;
    M->busy=0;
}
static void vc_init(void){
    U sr=hold();
    vc_close();M->te=M->re=M->busy=M->suspended=0;
    M->transmit=M->receive=0;M->ta=M->ra=0;
    tx.data=(B*)M->send;rx.data=(B*)M->recv;
#ifdef VC_OOGA
    M->to=(VCRing*)&M->txring;M->from=(VCRing*)&M->rxring;
    M->txring.data=tx.data;M->rxring.data=rx.data;
    M->txring.size=M->rxring.size=4096;
#endif
    if(!state)tx.w=tx.r=rx.w=rx.r=0;
    publish();REG(VC_RESULT)=REG(VC_RESULT+4)=0;
    M->status=2;
    if(!registered){
        registered=1;
        ((void(*)(void*,void(*)(void)))VC_ADD)((void*)(VC_BASE-8),vc_service);
    }
    resume(sr);
}
static int vc_idle(void){return 1;}
