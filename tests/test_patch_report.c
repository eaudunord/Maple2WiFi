// Replay actual package pages against the bus state machine. No board needed.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "catalog_bus.h"
#include "patch_report.h"
static unsigned rd(const uint8_t *p){return little(p);}
static void wr(uint8_t *p,unsigned value){memcpy(p,&value,4);}
#include "digest.h"

static unsigned char q[52]={12,192,224,128,'U','P','0','1'};
static const uint8_t *request(unsigned op,unsigned id){
    unsigned w=__builtin_bswap32(op),t=__builtin_bswap32(id);
    memcpy(q+8,&w,4);memcpy(q+12,&t,4);
    return catalog_reply(q,op==256?52:16);
}
int main(void){
    memcpy(q+4,"LP01",4);
    assert(!request(2,0) && !boot_seq);
    assert(request(2,0x4d325731) && boot_source==2 && boot_release==2 && boot_seq==2);
    memcpy(q+4,"LB01",4);
    assert(request(1,0x4d325731) && boot_source==1 && boot_release==1 && boot_seq==4);
    memcpy(q+4,"UP01",4);
    unsigned n=fread(banks[1],1,BUNDLE_SIZE,stdin);
    assert(n>128 && n==little(banks[1]+8));
    uint8_t digest[32];
    image_digest(banks[1],n,digest);
    char buf[224];
    for(int i=0;i<3;i++){
        const char *source=(const char*[]){"server","sd","flash"}[i];
        ticket=7;result=1;update_state=IDLE;
        memcpy(q+16,banks[1]+16,32);
        assert(request(256,7) && package_state==PKG_REQUEST);
        patch_snapshot(banks[1],digest,source,3);
        package_state=PKG_READY;
        assert(!patch_report_line(buf,sizeof buf,0,0));
        assert(!request(257,8));
        assert(request(257,7) && request(257,7));
        assert(!patch_report_line(buf,10,1,0));
        assert(patch_report_line(buf,sizeof buf,2,3) && strstr(buf,"stage=preview session=0"));
        if(n>384){
            assert(request(257+(n-1)/192,7));
            assert(!patch_report_line(buf,sizeof buf,3,4));
        }
        for(unsigned pos=192;pos<n;pos+=192)assert(request(257+pos/192,7));
        if(n>192){
            assert(patch_report_line(buf,sizeof buf,4,3) && strstr(buf,"stage=transfer session=0"));
            assert(patch_report_line(buf,sizeof buf,5,4) && strstr(buf,"stage=session session=4"));
            fputs(buf,stdout);
            assert(!patch_report_line(buf,sizeof buf,10004,4));
            assert(patch_report_line(buf,sizeof buf,10005,4));
            assert(patch_report_line(buf,sizeof buf,10006,0) && strstr(buf,"stage=idle"));
            assert(patch_report_line(buf,sizeof buf,10007,5) && strstr(buf,"stage=session session=5"));
        }else assert(!patch_report_line(buf,sizeof buf,5,4));
        assert(request(0,8) && !patch_report_line(buf,sizeof buf,30000,6));
    }
    return 0;
}
