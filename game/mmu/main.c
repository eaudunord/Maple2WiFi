#include <kos.h>
#include <stdint.h>
#include <stdio.h>
extern int cycle(uint32_t address, unsigned value, unsigned store);
volatile uint32_t trap[5],sample;
volatile uint32_t result[48];
uint8_t page[4096] __attribute__((aligned(4096)));
static unsigned vbr(void){ unsigned v; __asm__ volatile("stc vbr,%0":"=r"(v));return v; }
static unsigned mmucr(void){ return *(volatile unsigned*)0xff000010; }
static void text(int row,const char *s) {
    bfont_draw_str(vram_s+640*(36+row*34)+32,640,1,s);
}
int main(void) {
    vid_set_mode(DM_640x480,PM_RGB565);
    vid_clear(8,16,32);
    text(0,"Maple2WiFi  /  SH-4 MMU test 01");
    text(1,"Running isolated P3 trap test...");
    uint32_t p=(uint32_t)page | 0x40000000u;
    result[0]=0x4d325701;
    result[1]=vbr(); result[2]=mmucr(); result[3]=p;
    page[0]=page[4]=page[0x480]=0x55;
    dcache_flush_range((uint32_t)page,sizeof page);
    unsigned ok=1;
    const unsigned offset[]={0,4,0x480,0x480,0x480,4,0};
    const unsigned value[]={2,16,0xa5,0xa5,0x5a,16,2};
    const unsigned mode[]={0,0,1,0,2,3,3};
    for(int i=0;i<7;i++){
        unsigned store=i==2 || i==4, address=(i>=5?0xc0600000u:p)+offset[i];
        if(i<2 || i>=5)trap[4]=value[i];
        unsigned before=trap[0];
        int r=cycle(address,value[i],mode[i]);
        unsigned j=i<4?4+5*i:32+5*(i-4);
        result[j]=trap[0]; result[j+1]=trap[1];result[j+2]=trap[2];result[j+3]=trap[3];result[j+4]=r;
        ok &= sample==0x55 && trap[0]==before+1 && trap[1]==address && trap[2]==(store?96:64)
            && r==(store?0:(int8_t)value[i]) && trap[4]==value[i];
        if(!ok)break;
    }
    result[24]=vbr();result[25]=mmucr();
    result[26]=*(volatile uint8_t*)(((unsigned)page | 0x20000000u)+0x480);
    ok &= result[24]==result[1] && result[25]==result[2] && result[26]==0x55;
    result[29]=sample; ok &= sample==0x55;
    result[27]=ok;
    result[28]=0x454e4421;
    dcache_flush_range((uintptr_t)result,sizeof result);
    vid_clear(8,16,32);
    text(0,"Maple2WiFi  /  SH-4 MMU test 01");
    text(1,ok?"PASS  /  7 exceptions handled":"FAIL  /  photograph this screen");
    char line[64];
    for(int i=0;i<7;i++){
        int j=i<4?4+i*5:32+5*(i-4);
        snprintf(line,sizeof line,"%u  TEA %08x  EVT %02x  R0 %08x",(unsigned)result[j],(unsigned)result[j+1],(unsigned)result[j+2],(unsigned)result[j+4]);
        text(i+3,line);
    }
    snprintf(line,sizeof line,"VBR %08x > %08x",(unsigned)result[1],(unsigned)result[24]);text(10,line);
    snprintf(line,sizeof line,"MMU %08x > %08x",(unsigned)result[2],(unsigned)result[25]);text(11,line);
    text(12,"Reset to exit. No network traffic.");
    for(;;)thd_sleep(500);
}
