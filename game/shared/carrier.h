// ChuChu gameplay signals DSR, CTS and carrier once per DTE open.
// Only the timer calls the game. The Maple handler may split CONNECT.
typedef void (*StatusCallback)(const U *);
static StatusCallback notify_status;
static volatile U matched;
static void carrier_open(StatusCallback cb){
    notify_status=cb;
    matched=0;
}
static void carrier_byte(B c){
    U i=matched;
    if(i<7)matched=(B)(c&0xdf)=="CONNECT"[i]?i+1:((c&0xdf)=='C');
}
static void carrier_report(void){
    if(matched==7 && notify_status){
        U status=0xb0;
        StatusCallback cb=notify_status;
        notify_status=0;
        cb(&status);
    }
}
