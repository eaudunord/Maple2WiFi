// SSD1306, 128x64, I2C0 on GP4/GP5. Only core 0 touches the display.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#ifndef DISPLAY_TEST
#include "hardware/i2c.h"
static void panel_bus_init(void){
    i2c_init(i2c0,400000);
    for(unsigned pin=4;pin<=5;pin++){
        gpio_set_function(pin,GPIO_FUNC_I2C);
        gpio_pull_up(pin);
    }
}
static bool panel_write(uint8_t addr,const uint8_t *bytes,unsigned n){
    return i2c_write_timeout_us(i2c0,addr,bytes,n,false,1200)==(int)n;
}
#endif

// Columns, top pixel first in the low bit. Lowercase for the DHCP name.
static const uint8_t glyphs[][5]={
    {62,81,73,69,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},
    {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
    {54,73,73,73,54},{6,73,73,41,30},
    {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
    {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
    {0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
    {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
    {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
    {63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},
    {3,4,120,4,3},{97,81,73,69,67},
    {124,4,56,4,120},{32,84,84,84,120},{252,20,20,20,8},{0,65,127,64,0},
    {56,84,84,84,24},{60,64,48,64,60},{0,68,125,64,0},{8,126,9,1,2},
    {0,96,96,0,0},{8,8,8,8,8},{0,54,54,0,0},{0}
};
static const char alphabet[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZmaplewif.-: ";
_Static_assert(sizeof(glyphs)/5==sizeof(alphabet)-1,"font table mismatch");
static uint8_t screen[8][128],shown[8][128];
static char panel_mac[18];
static void format_mac(const uint8_t *mac){
    static const char hex[]="0123456789ABCDEF";
    for(int i=0;i<6;i++){
        panel_mac[3*i]=hex[mac[i]>>4];
        panel_mac[3*i+1]=hex[mac[i]&15];
        panel_mac[3*i+2]=i==5?0:':';
    }
}
static uint8_t panel_addr;
static unsigned tile;
static bool pending;
static void label(unsigned page,unsigned x,const char *s){
    while(*s && x+5<=128){
        const char *c=strchr(alphabet,*s++);
        if(c)memcpy(screen[page]+x,glyphs[c-alphabet],5);
        x+=6;
    }
}
// Large 3x7 digits leave room for all 15 characters of a dotted IPv4 address.
static void address_text(const char *ip){
    static const uint8_t digits[][3]={
        {127,65,127},{66,127,64},{121,73,79},{73,73,127},{15,8,127},
        {79,73,121},{127,73,121},{1,1,127},{127,73,127},{79,73,127},{0,96,0}
    };
    unsigned x=(128-8*strlen(ip))/2+1;
    for(;*ip && x+6<=128;ip++,x+=8){
        unsigned d=*ip=='.'?10:(unsigned)(*ip-'0');
        if(d>10)return;
        for(unsigned j=0;j<3;j++){
            uint16_t bits=0;
            for(unsigned k=0;k<7;k++)if(digits[d][j]&(1u<<k))bits|=3u<<(2*k+2);
            screen[1][x+2*j]=screen[1][x+2*j+1]=bits;
            screen[2][x+2*j]=screen[2][x+2*j+1]=bits>>8;
        }
    }
}
static void traffic(unsigned x,const char *name,uint32_t bytes){
    char count[8]={0};
    unsigned end=6,unit=0;
    while(bytes>99999){bytes/=1024;unit++;}
    count[end]="BKM"[unit];
    do{count[--end]='0'+bytes%10;bytes/=10;}while(bytes);
    label(7,x,name);
    label(7,x+17,count+end);
}
static void draw_status(const char *ip,const char *state,const char *detail,
                        uint32_t tx,uint32_t rx){
    pending=true;
    memset(screen,0,sizeof(screen));
    label(0,1,"maple2wifi");
#ifdef MAPLE_DIRECT
#ifdef M2W_USB_ETH
    label(0,89,wired?"ETH":"DIRECT");
#else
    label(0,89,"DIRECT");
#endif
#else
    label(0,89,"BRIDGE");
#endif
    for(unsigned i=86;i<128;i++)screen[0][i]^=0xff;
    if(ip)address_text(ip);
    else label(2,34,"NO ADDRESS");
    memset(screen[3],8,128);
    memset(screen[6],8,128);
    label(4,1,state);
    label(5,1,detail);
    traffic(1,"TX",tx);
    traffic(68,"RX",rx);
}
// Address one 16-column tile at a time. A missing display or bus error
// disables further I2C traffic until reboot. Nothing delays Maple requests.
static bool panel_flush(void){
    if(!panel_addr || !pending)return false;
    for(unsigned i=0;i<64;i++){
        unsigned y=tile/8,x=(tile%8)*16;
        tile=(tile+1)%64;
        if(!memcmp(shown[y]+x,screen[y]+x,16))continue;
        uint8_t pos[]={0,0x21,x,x+15,0x22,y,y};
        uint8_t data[17]={0x40};
        memcpy(data+1,screen[y]+x,16);
        if(!panel_write(panel_addr,pos,sizeof(pos)) || !panel_write(panel_addr,data,sizeof(data))){
            panel_addr=0;
            return false;
        }
        memcpy(shown[y]+x,data+1,16);
        return true;
    }
    pending=false;
    return false;
}
static void panel_message(const char *state,const char *detail){
    draw_status(NULL,state,detail,0,0);
    while(panel_flush()){}
}
static void panel_start(void){
    panel_bus_init();
    const uint8_t off[]={0,0xae};
    if(panel_write(0x3c,off,sizeof(off)))panel_addr=0x3c;
    else if(panel_write(0x3d,off,sizeof(off)))panel_addr=0x3d;
    else return;
    const uint8_t init[]={0,0xd5,0x80,0xa8,63,0xd3,0,0x40,0x8d,0x14,
                          0x20,0,0xa1,0xc8,0xda,0x12,0x81,0x7f,0xd9,0xf1,
                          0xdb,0x40,0xa4,0xa6,0x2e};
    if(!panel_write(panel_addr,init,sizeof(init))){panel_addr=0;return;}
    memset(shown,0xff,sizeof(shown));
    panel_message("STARTING","WI-FI INIT");
    const uint8_t on[]={0,0xaf};
    if(panel_addr && !panel_write(panel_addr,on,sizeof(on)))panel_addr=0;
}
