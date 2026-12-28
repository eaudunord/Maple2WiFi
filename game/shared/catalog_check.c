// Host test using the actual UP01 and PS01 handlers and a served bundle.
#include <stdio.h>
#include <assert.h>
#define M2W_STREAM
#include "trial.h"
#include "catalog_match.h"
#include "../../firmware/catalog_bus.h"
static uint8_t q[52]={3,0xc0,0xe0,0x80,'U','P','0','1'};
static const uint8_t *page(unsigned op,unsigned token){
    wr(q+8,__builtin_bswap32(op));wr(q+12,__builtin_bswap32(token));
    return catalog_reply(q,16);
}
int main(int argc,char **argv){
    assert(argc==4);
    FILE *f=fopen(argv[1],"rb");
    assert(f && fread(banks[1],1,9216,f)==9216);fclose(f);
    assert(!page(0,1)[15] && update_state==REQUESTED);
    update_state=REJECTED;
    assert(page(0,1)[15]==3 && !memcmp(page(1,1)+16,builtin_cat,192));
    assert(!page(0,2)[15]);
    update_state=VERIFIED;
    assert(page(0,2)[15]==1 && !page(1,1));
    uint8_t cat[1536];
    for(int i=0;i<8;i++)memcpy(cat+i*192,page(i+1,2)+16,192);
    assert(catalog_valid(cat) && !memcmp(cat,banks[1],1536));
    assert(!page(0,3)[15]);update_state=REJECTED;
    assert(page(0,3)[15]==2 && !memcmp(page(1,3)+16,cat,192));
    uint8_t ip[32768];
    f=fopen(argv[2],"rb");assert(f && fread(ip,1,sizeof ip,f)==sizeof ip);fclose(f);
    static uint8_t x[LIMIT];
    f=fopen(argv[3],"rb");assert(f);unsigned n=fread(x,1,sizeof x,f);fclose(f);
    unsigned hash=crc(x,n);
    Plan p;
    assert(cycle_release(ip,n,hash) && mapped(cat,ip,n,hash)==2);
    assert(!mapped(cat,ip,n,hash^1));
    wr(cat+12,0);
    assert(!mapped(cat,ip,n,hash) && scan_library(x,n,&p));
    memset(x,0,n);assert(!scan_library(x,n,&p));
    memcpy(q+4,"PS01",4);
    assert(!page(0xcc00000e,3) && !exit_in);
    for(unsigned j=0;j<17;j++){
        const uint8_t *r=page(0xcc000000+j%14,0xf1230000+j);
        assert(r && wire32(r+8)==0xf1230000+j && wire32(r+12)==0xcc000000+j%14);
    }
    assert(exit_in==16 && exit_lost==1 && exit_records[0].value==0xf1230000);
    assert(exit_records[12].stage==12 && exit_records[12].value==0xf123000c);
    exit_out=exit_in;
    assert(page(0xcc000001,3) && exit_records[0].value==3 && exit_in==17);
    unsigned pos=1536;
    for(unsigned i=0;i<3;i++){
        unsigned id=rd(cat+16+4*i),size=part_sizes[i];
        assert(crc(banks[1]+pos,size)==id);
        for(unsigned j=0;j<size;j+=192){
            const uint8_t *r=page(j/192,id);
            assert(r && wire32(r+8)==id && wire32(r+12)==j/192);
            assert(!memcmp(r+16,banks[1]+pos+j,size-j<192?size-j:192));
        }
        assert(!page((size+191)/192,id));
        pos+=size;
    }
    memcpy(q+4,"UP01",4);q[0]=12;wr(q+8,__builtin_bswap32(10));
    assert(catalog_reply(q,52)[15]==10 && scan_pending && tracing);
    observe_bus(q,53,53,0);observe_bus(q,1,53,1);
    assert(trace_frames==1 && trace_bad==1);
    puts("OK built-in, update, cache, mapped, trial, unsupported, patches and debug");
}
