// Host only. Feed little endian length-prefixed stock modules on stdin.
// Exercise the production scanner and publish into disposable memory only.
#include <stdio.h>
#include <stdlib.h>
#include "install.h"
#include "catalog_match.h"
#include "cached_probe.h"

int main(void){
    uint8_t header[4];
    while(fread(header,1,4,stdin)==4){
        unsigned n=rd(header);
        if(!n || n>LIMIT)return 2;
        uint8_t *x=malloc(n);
        if(!x || fread(x,1,n,stdin)!=n)return 3;
        Plan p;
        int ok=scan_library(x,n,&p);
        Plan candidate;
        if(cached_plan(x,n,&candidate)){
            if(ok)return 8;
            p=candidate;ok=2;
            unsigned guard[]={p.table,p.table-114,p.finalizer,p.probe,p.probe-424,
                              p.country,p.block,p.timer-p.base,rd(x+p.probe)-p.base};
            for(unsigned i=0;i<COUNT(guard);i++){
                x[guard[i]]^=1;
                if(cached_plan(x,n,&candidate))return 9;
                x[guard[i]]^=1;
            }
            uint8_t *extended=malloc(n+4);
            if(!extended)return 10;
            memcpy(extended,x,n);
            wr(extended+(n&~3u),0xa0600004);
            if(cached_plan(extended,n+4,&candidate))return 11;
            free(extended);
        }
        unsigned before=crc(x,n);
        if(ok){
            if(crc(driver,sizeof driver)!=DRIVER_CRC)return 12;
            unsigned targets[]={p.base+p.start,p.timer,p.context};
            for(unsigned i=0;i<COUNT(relocs);i++){
                if(relocs[i].kind>=COUNT(targets) || relocs[i].pos+4>DRIVER_BYTES ||
                   (relocs[i].kind==0 && p.start+relocs[i].delta>=p.block+SLOT))return 13;
            }
            apply_plan(x,&p);
            for(unsigned i=0;i<COUNT(relocs);i++)
                if(rd(x+p.start+relocs[i].pos)!=targets[relocs[i].kind]+relocs[i].delta)return 14;
            for(unsigned i=0;i<3;i++)
                if(rd(x+p.table+4*i)!=p.base+p.start+entry[i])return 4;
            if(rd(x+p.finalizer)!=p.base+p.start+entry[3] ||
               rd(x+p.country)!=p.base+p.start+IDENTITY_OFFSET ||
               (p.probe && rd(x+p.probe)!=p.base+p.start+entry[4]) ||
               (p.model && rd(x+p.model)!=p.base+p.start+IDENTITY_OFFSET+1))return 5;
            Plan retry;
            if(scan_library(x,n,&retry) || cached_plan(x,n,&retry))return 6;
        }
        printf("%d %x %x %x %x %x %x %x %x %x %x %x %x\n",ok,before,crc(x,n),
            p.base,p.table,p.finalizer,p.probe,p.country,p.model,p.block,p.start,p.timer,p.context);
        fflush(stdout);
        free(x);
    }
    return ferror(stdin)?7:0;
}
