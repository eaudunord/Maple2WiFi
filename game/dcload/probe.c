// Freestanding DC homebrew for the Maple2WiFi dcload-ip hardware test.
// The build appends a deterministic pattern to make four full UDP blocks.
extern void draw_string(int,int,const char*,int);
extern void clrscr(int);
void __attribute__((section(".entry"),noreturn)) probe(void){
    const volatile unsigned char *data=(const volatile unsigned char*)0xac010680;
    unsigned ok=1;
    for(unsigned i=0;i<4096;i++)
        if(data[i]!=(unsigned char)(17+i*37+(i>>6)))ok=0;
    clrscr(0x0447);
    volatile unsigned short *v=(volatile unsigned short*)0xa5000000;
    for(int y=124;y<130;y++)for(int x=56;x<584;x++)v[640*y+x]=ok?0x1f76:0x7972;
    draw_string(56,80,"MAPLE2WIFI   /   DCLOAD-IP",0x7fff);
    draw_string(56,174,ok?"PASS  -  HOMEBREW RUNNING":"FAIL  -  DATA MISMATCH",ok?0x1f76:0x7972);
    draw_string(56,230,"PC  >  LAN  >  PICO  >  MAPLE  >  SH-4",0x7fff);
    draw_string(56,274,ok?"4 KiB test pattern verified":"Check build and transfer",0x7fff);
    draw_string(56,362,"Reset to return to the loader.",0x5af7);
    *(volatile unsigned*)0xac012000=ok?0x4d32574f:0x4641494c;
    for(;;)__asm__ volatile("nop");
}
