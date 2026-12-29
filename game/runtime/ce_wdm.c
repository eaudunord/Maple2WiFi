// WinCE Dreamcast WDM serial replacement. ChatGPT 6.3 Astra.
// Offsets are from the shipped WDM dispatchers, not desktop Windows headers.
#include "ce_profile.h"
#include "ce_serial.h"
extern U create_device(U *,U *);
extern void complete(U *,U);
extern void writer(void);
extern U original;
#ifdef ACK_IAT
extern void acknowledge(void);
U original_ack;
static U *submitted;
#endif
static B workspace[1024];
static U *read_irp,*write_irp,*wait_irp,mask,ages[2],timeouts[5],dcb[7];
volatile U trace_ce[16];
static volatile B busy;
static int claim(void){
    U ok;
    __asm__ volatile("tas.b @%1\n\tmovt %0":"=r"(ok):"r"(&busy):"memory","t");
    return ok;
}
static void release(void){__asm__ volatile("":::"memory");busy=0;}
#define INVALID 0xc000000du
#define CANCEL 0xc0000120u
#define BUSY 0xc000009eu
#define PENDING 0x103
static U finish(U *irp,U status,U done){
    irp[5]=status;irp[6]=done;complete(irp,0);return status;
}
static U pending(U **slot,U *p){
    ((B*)p[24])[3]|=1;
    *slot=p;
    return p[5]=PENDING;
}
static void copy(B *to,const B *from,U n){while(n--)*to++=*from++;}
static U events(void){
    return mask&((rx.w!=rx.r?1:0)|(tx.w==tx.r && !writing.data?4:0));
}
static U control(U *p,U *sp){
    U *b=(U*)p[2],out=sp[2],in=sp[3],code=sp[4];
    trace_ce[8]=code;
    if((out||in)&&!b)return INVALID;
    if((code>>16)!=27)return INVALID;
    switch(code&65535){
    case 0x0c:ce_dtr(1);break;
    case 0x10:ce_dtr(0);break;
    case 0x24:if(out<4)return INVALID;*b=mask;p[6]=4;break;
    case 0x28:if(in<4)return INVALID;mask=*b;break;
    case 0x2c:
        if(out<4||!mask||wait_irp)return INVALID;
        if(!events())return pending(&wait_irp,p);
        *b=events();p[6]=4;break;
    case 0x30:
        if(out<16)return INVALID;
        b[0]=0;b[1]=ce_cts()?0:1;b[2]=rx.w-rx.r;b[3]=tx.w-tx.r;p[6]=16;break;
    case 0x34:if(out<4)return INVALID;*b=0xa0|(ce_cts()?16:0);p[6]=4;break;
    case 0x38:
        if(out<64)return INVALID;
        for(U i=0;i<16;i++)b[i]=0;
        b[0]=0x10040;b[1]=1;b[3]=b[4]=512;b[6]=1;b[13]=b[14]=512;p[6]=64;break;
    case 0x3c:if(in<20)return INVALID;copy((B*)timeouts,(B*)b,20);break;
    case 0x40:if(out<20)return INVALID;copy((B*)b,(B*)timeouts,20);p[6]=20;break;
    case 0x44:
        if(in<4)return INVALID;
        if(*b&8)rx.r=rx.w;
        if(*b&2)reading.data=0;
        if(*b&1)writing.data=0;
        break;
    case 0x50:if(out<28)return INVALID;copy((B*)b,(B*)dcb,28);p[6]=28;break;
    case 0x54:
        if(in<28)return INVALID;
        copy((B*)dcb,(B*)b,28);ce_dtr((dcb[2]&48)!=0);break;
    case 4:case 8:case 0x14:case 0x18:case 0x1c:case 0x20:case 0x48:case 0x4c:break;
    default:trace_ce[9]=code;return INVALID;
    }
    return 0;
}
static void cancel_all(void){
    U *r=read_irp,*w=write_irp,*e=wait_irp,rc=reading.done,wc=writing.done;
    read_irp=write_irp=wait_irp=0;
    reading.data=writing.data=0;
    release();
    if(r)finish(r,CANCEL,rc);
    if(w)finish(w,CANCEL,wc);
    if(e)finish(e,CANCEL,0);
}
static U dispatch(U *p,U which){
    U *sp=(U*)p[24],rc=0;
    p[6]=0;
    if(!claim())return finish(p,BUSY,0);
    trace_ce[which]++;
    if(which==1){
        if(ce_handle||state)rc=BUSY;
        else{
            if(!original){
                original=REG(WRITE_IAT);
#ifdef ACK_IAT
                original_ack=REG(ACK_IAT);
                REG(ACK_IAT)=(U)acknowledge;
#endif
                REG(WRITE_IAT)=(U)writer;
            }
            mask=0;dcb[0]=28;dcb[1]=115200;dcb[2]=0x1011;dcb[4]=8;
            for(U j=0;j<5;j++)timeouts[j]=0;
            ce_open(workspace,sizeof workspace);
        }
    }else if(which==2||which==3){
        if(ce_handle)ce_close();
        cancel_all();
        return finish(p,0,0);
    }else if(which==4||which==5){
        U rd=which==4,n=sp[2];
        Pending *q=rd?&reading:&writing;
        U **slot=rd?&read_irp:&write_irp;
        if(*slot)rc=BUSY;
        else if(n){
            if(!ce_begin(q,(B*)p[2],n))rc=INVALID;
            else{
                ce_move(q,rd?&rx:&tx,!rd);
                ages[!rd]=0;
                if(rd && timeouts[0]==~0u && !timeouts[1] && !timeouts[2])q->data=0;
                if(q->data)rc=pending(slot,p);
                else p[6]=q->done;
            }
        }
    }else if(which==6)rc=control(p,sp);
    release();
    return rc==PENDING?rc:finish(p,rc,p[6]);
}
#define HANDLER(name,num) static U name(U *dev,U *p){return dispatch(p,num);}
HANDLER(open_port,1)
HANDLER(close_port,2)
HANDLER(cleanup,3)
HANDLER(read_port,4)
HANDLER(write_port,5)
HANDLER(ioctl,6)
HANDLER(flush,7)
static void unload(U *driver){
    if(original)REG(WRITE_IAT)=original;
#ifdef ACK_IAT
    if(original_ack)REG(ACK_IAT)=original_ack;
#endif
}
U original;
U driver_entry(U *driver){
    extern B start_bss[],end_bss[];
    for(B *p=start_bss;p<end_bss;p++)*p=0;
    trace_ce[0]=0x43455732;
    driver[5]=(U)flush;driver[6]=(U)unload;driver[7]=(U)open_port;
    driver[8]=(U)close_port;driver[9]=(U)read_port;driver[10]=(U)write_port;
    driver[12]=driver[13]=(U)ioctl;driver[15]=(U)cleanup;
    U *dev=0;
    U rc=create_device(driver,(U*)&dev);
    if(!rc)dev[4]|=4;
    trace_ce[15]=rc;
    return rc;
}
static int expired(U wr,Pending *q){
    U ms=timeouts[2+wr*2],mul=timeouts[1+wr*2];
    if(mul!=~0u)ms+=mul*q->length;
    U age=++ages[wr]*17;
    return (ms && age>=ms)||(!wr && q->done && timeouts[0] && age>=timeouts[0]);
}
// Called with the lock held. Count time only on submission and release
// before notifying CE, which can immediately dispatch another request.
static void completions_ready(U tick){
    U *r=0,*w=0,*e=0,rc=0,wc=0;
    if(read_irp&&(!reading.data||(tick&&expired(0,&reading)))){
        r=read_irp;read_irp=0;reading.data=0;rc=reading.done;
    }
    if(write_irp&&(!writing.data||(tick&&expired(1,&writing)))){
        w=write_irp;write_irp=0;writing.data=0;wc=writing.done;
    }
    if(wait_irp&&(!mask||events()||closing)){
        e=wait_irp;wait_irp=0;*(U*)e[2]=events();
    }
    trace_ce[12]=state;trace_ce[13]=op;trace_ce[14]=seq;
    release();
    if(r)finish(r,0,rc);
    if(w)finish(w,0,wc);
    if(e)finish(e,0,4);
}

#ifdef ACK_IAT
// Maple worker thread, after the game's own completion processing.
// On contention, leave the reply intact for the next submission.
void retired(U *ctx){
    if(!claim())return;
    if(ctx && submitted==ctx && state && op){
        submitted=0;
        accept_reply((volatile U*)ctx[LIST]+1536,0);
        if(!op){
            ce_transfer();
            completions_ready(0);
            return;
        }
    }
    release();
}
#endif
// Called immediately before the original DMA trigger. Keep its timing and list.
void service(U *ctx){
    volatile U *base=(U*)ctx[LIST],*last=(U*)ctx[LIST+1],*tail=(U*)ctx[LIST+2];
    if(!base || last<base || tail<=last || tail>base+1024 || tail-last!=3+(*last&255))return;
    *last|=0x80000000;
    if(!claim())return;
    trace_ce[10]++;
#ifdef ACK_IAT
    submitted=0;
#endif
    if(state){
        volatile U *reply=base+1536;
        if(!op)reply[0]=~0u;
        U n=ce_poll((U*)tail+2,(U*)reply);
        if(n){
            tail[0]=0x80030000|(n-1);tail[1]=ctx[LIST-1]+6144;
            *last&=0x7fffffff;
            trace_ce[11]++;
#ifdef ACK_IAT
            submitted=ctx;
#endif
        }
    }else if(ce_handle&&ce_line)ce_start();
    completions_ready(1);
}
