// Keep the existing Pico protocol. The native Katana modem supplies
// DTMF and a data FIFO. Only the adapter sees this synthetic dial line.
#define M2W_REGISTERS
#define ALIEN_FRONT
#ifdef AT_TRACE
static volatile U at_changed;
#endif
#include "../maple.c"
static U phase,when,matched;
static void start_call(void){
    static const B dial[]="ATDT1111111\r";
    if(phase || state)return;
    phase=1;
    when=trace[0];
    matched=0;trace[26]=0;
#ifndef BENCH
    seq=op=closing=rx.r=rx.w=tx.r=0;
    session=(session+1)&65535;
    if(!session)session=1;
    for(U i=0;i<sizeof(dma)/sizeof(*dma);i+=8)__asm__ volatile("ocbi @%0"::"r"(dma+i):"memory");
    for(U i=0;i<sizeof(dial)-1;i++)tx.data[i]=dial[i];
    tx.w=sizeof(dial)-1;
    state=1;
#endif
}
static void hangup(void){
    if(state)closing=1;
    phase=0;
}
static void poll_line(void){
    static const B result[]="CONNECT";
    if(phase==1 && trace[0]-when>60){
#ifdef BENCH
        phase=2;
#else
        while(rx.r!=rx.w){
            B c=rx.data[rx.r++&511];
            if(matched==7){
                if(c=='\n'){phase=2;break;}
            }else matched=c==result[matched]?matched+1:(c=='C');
        }
#endif
        if(phase==2){
            *slot(0x302)|=8;
            HW[11]|=16;HW[15]|=8;HW[31]|=8;
            when=trace[0];
        }
    }
    if(phase==2 && (HW[9]&1) && ((HW[9]&4)||(HW[21]&8)) && trace[0]-when>20){
        HW[11]&=~16;
        HW[15]=0xf2;HW[31]|=0x88;
        HW[9]=(HW[9]&~32)|4;
        HW[21]&=~8;
        HW[20]=0;
        *slot(0x301)|=16;
        *slot(0x302)=24|(*slot(0x304)&224);
        *slot(0x303)=0xe1;
        *slot(0x2e3)=5;
        *slot(0x239)=12;
        *slot(0x208)=255;
        *slot(0x209)=191;
        *slot(0x309)=0xc8;
        HW[14]=10;
        *slot(0x2e4)=8;*slot(0x2e5)=8;
        HW[18]=0xc8;
        HW[31]|=8;
        phase=3;
    }
    if(trace[27]!=phase && (HW[31]&16))HW[31]|=128;
    trace[27]=phase;
}
