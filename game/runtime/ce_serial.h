// Serialized WinCE endpoint prototype. The driver shim must own handles,
// timeouts, event signalling and dispatch. No Katana context or DMA access.
#define M2W_CE
#define M2W_MODEM_STORAGE
#define M2W_REGISTERS
static unsigned rx_allowed;
#include "../maple.c"
typedef struct {B *data; U length,done;} Pending;
static Pending reading,writing;
// The shim retains this private modem workspace until CLOSE is acknowledged.
static unsigned ce_handle,ce_line;
static void ce_start(void){
#ifdef CE_RX6
    serial_version=6;open_misses=0;
#endif
    if(!(session=(session+1)&65535))session=1;
    rx.r=rx.w=tx.r=tx.w=seq=op=closing=0;
    reading.data=writing.data=0;
    rx_allowed=state=1;
}
static int ce_open(B *workspace,U bytes){
    if(ce_handle || state || !workspace || bytes<1024)return 0;
    modem_storage((__UINTPTR_TYPE__)workspace);
    ce_handle=1;
    ce_line=0;
    ce_start();
    return 1;
}
static int ce_begin(Pending *p,B *data,U length){
    if(!state || closing || !data || !length || p->data)return 0;
    p->data=data;p->length=length;p->done=0;
    return 1;
}
static void ce_move(Pending *p,Queue *q,int sending){
    if(!p->data)return;
    U level=q->w-q->r;
    U n=min(p->length-p->done,sending?512-level:level);
    for(U i=0;i<n;i++){
        if(sending)q->data[(q->w+i)&511]=p->data[p->done+i];
        else p->data[p->done+i]=q->data[(q->r+i)&511];
    }
    if(sending)q->w+=n;else q->r+=n;
    p->done+=n;
    if(p->done==p->length)p->data=0;
}
static int ce_cts(void){return state==2 && !closing && tx.w-tx.r<512;}
static void ce_hangup(void){
    reading.data=writing.data=0; // caller completes cancellations with partial counts
    closing=1;
}
static void ce_dtr(unsigned asserted){
    if(!ce_handle)return;
    if(ce_line && !asserted)ce_hangup();
    ce_line=!!asserted;
}
static void ce_close(void){
    ce_handle=ce_line=0;
    ce_hangup();
}
// Drain newly arrived bytes and refill acknowledged space before computing credit.
static void ce_transfer(void){
    ce_move(&reading,&rx,0);
    ce_move(&writing,&tx,1);
}
static U ce_poll(U *request,U *response){
    if(!state && ce_handle && ce_line)ce_start();
    return ce_frame(request,response);
}
