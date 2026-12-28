// Host checks for ChuChu's gameplay callback and aligned DreamKey handoff.
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef unsigned U;
typedef unsigned char B;
#include "carrier.h"
#define M2W_STREAM
#define CYCLE_PAYLOAD
#define CHUCHU_CARRIER
#include "install.h"
#include "pull.h"
#include "cycle_frames.h"
static unsigned calls;
static void status(const U *v){assert(*v==0xb0);calls++;}
static void feed(const char *s){
    while(*s)carrier_byte(*s++);
    carrier_report();
}
static const volatile uint32_t *fetch(unsigned i,unsigned hash){
    static uint32_t data[52];
    assert(i<COUNT(cycle_frames)-CYCLE_SPLIT);
    for(unsigned j=0;j<52;j++)
        data[j]=__builtin_bswap32(rd(cycle_frames[i+CYCLE_SPLIT]+4*j));
    return data;
}
int main(int argc,char **argv){
    assert(argc==2);
    carrier_open(status);
    feed("OK\r\nCON");assert(!calls);
    feed("NECT 115200\r\n");assert(calls==1);
    feed("CONNECT");assert(calls==1);
    carrier_open(NULL);feed("CONNECT");assert(calls==1);
    carrier_open(status);feed("BUSY\r\n");assert(calls==1);
    feed("Cconnect");assert(calls==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    uint32_t out[896]={0};
    uint8_t data[sizeof out];
    unsigned len=fread(data,1,sizeof data,f);assert(len && fgetc(f)==EOF);fclose(f);
    assert(!pull((B*)out,sizeof out,len-1,crc(data,len),fetch));
    assert(pull((B*)out,sizeof out,len,crc(data,len),fetch));
    assert(!memcmp(data,out,len));
    puts("Carrier callback, reopen, null callback and aligned browser transfer passed");
}
