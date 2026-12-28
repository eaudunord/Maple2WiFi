// Host-only integration and failure tests. Pass an original IP and executable.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "trial.h"
#include "pull.h"
#include "../../firmware/patch_server.h"
static unsigned calls,fault;
static unsigned words[52];
static uint8_t large[5120];
static unsigned be(const uint8_t *p){
    return (unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];
}
static const volatile unsigned *mock(unsigned i,unsigned hash){
    uint8_t q[16]={3,0xc0,0xe0,0x80,'P','S','0','1'};
    for(unsigned k=0;k<4;k++){
        q[11-k]=i>>(k*8);
        q[15-k]=hash>>(k*8);
    }
    const uint8_t *r=patch_response(q,sizeof q);
    if(!r)return NULL;
    calls++;
    for(unsigned j=0;j<52;j++)words[j]=be(r+4*j);
    if(i==3){
        if(fault==1)return NULL;
        if(fault==2)words[3]--;
        if(fault==3)words[10]^=1;
        if(fault==4 && calls==4)return NULL;
        if(fault==5)words[0]=0xffffffff;
    }
    return words;
}
static const volatile unsigned *big(unsigned i,unsigned hash){
    words[0]=0x33e0c081;words[1]=0x50533031;words[2]=hash;words[3]=i;
    for(unsigned j=0;j<48 && i*192+j*4<sizeof large;j++)
        words[j+4]=be(large+i*192+j*4);
    calls++;
    return words;
}
#ifdef M2W_CYCLE
typedef struct { unsigned length,hash; } Part;
typedef struct { Part game,web; unsigned generation; } Pair;
#include "cycle_meta.h"
static void check_image(const char *path,Part part,unsigned capacity){
    uint8_t source[3980],result[3982]={0};
    FILE *f=fopen(path,"rb");
    assert(f && part.length<=capacity && capacity<=sizeof source);
    assert(fread(source,1,part.length,f)==part.length && fgetc(f)==EOF);
    fclose(f);
    unsigned count=(part.length+191)/192;
    assert(!mock(count,part.hash) && !mock(0,part.hash^1));
    calls=0;
    assert(pull(result+1,capacity,part.length,part.hash,mock));
    assert(calls==count && !memcmp(result+1,source,part.length));
    assert(!result[0] && !result[part.length+1]);
    printf("OK %u bytes in %u frames\n",part.length,count);
}
#endif
int main(int argc,char **argv){
#ifdef M2W_CYCLE
    assert(argc==5);
    check_image(argv[3],initial_pair.game,3980);
    check_image(argv[4],initial_pair.web,0xe00);
    calls=0;
#else
    assert(argc==3);
#endif
    uint8_t ip[128],test[5122]={0};
    for(unsigned i=0;i<sizeof large;i++)large[i]=i*71+i/89;
    assert(!pull(test,5119,5120,0,big) && !calls);
    assert(pull(test+1,5120,5120,crc(large,5120),big) && calls==27);
    assert(!memcmp(test+1,large,5120) && !test[0] && !test[5121]);
    assert(!mock(0,DRIVER_CRC^1) && !mock(8,DRIVER_CRC));
    FILE *f=fopen(argv[1],"rb");
    assert(f && fread(ip,1,128,f)==128);fclose(f);
    f=fopen(argv[2],"rb");
    assert(f && !fseek(f,0,SEEK_END));
    unsigned n=ftell(f);rewind(f);
    uint8_t *stock=malloc(n),*expected=malloc(n),*actual=malloc(n);
    assert(actual && stock && expected && fread(stock,1,n,f)==n);fclose(f);
    Plan p;
    enum verdict v=inspect(ip,stock,n,&p);
    assert(v==TRIAL || v==LISTED);
    memcpy(expected,stock,n);
    assert(launch_trial(ip,expected,n,1));
    for(fault=0;fault<6;fault++){
        calls=0;
        memcpy(actual,stock,n);
        int ok=stream_install(actual,&p,mock);
        if(fault==0 || fault==4){
            assert(ok && calls==(fault?9:8) && !memcmp(actual,expected,n));
        }else{
            assert(!ok && !memcmp(actual,stock,p.block));
            unsigned tail=p.block+SLOT;
            assert(!memcmp(actual+tail,stock+tail,n-tail));
        }
    }
    printf("OK %.16s CRC %08x\n",ip+64,crc(expected,n));
    free(stock);free(expected);free(actual);
}
