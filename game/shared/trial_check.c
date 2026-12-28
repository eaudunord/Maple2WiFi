// Run with a stock IP.BIN and boot executable. Writes no game files.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "trial.h"
int main(int argc,char **argv){
    assert(argc==3);
    uint8_t ip[128];
    FILE *f=fopen(argv[1],"rb");
    assert(f && fread(ip,1,sizeof ip,f)==sizeof ip);
    fclose(f);
    f=fopen(argv[2],"rb");
    assert(f && !fseek(f,0,SEEK_END));
    long len=ftell(f);
    assert(len>0 && len<=LIMIT);
    rewind(f);
    unsigned n=len;
    uint8_t *x=malloc(n),*saved=malloc(n);
    assert(x && saved && fread(x,1,n,f)==n);
    fclose(f);
    memcpy(saved,x,n);
    Plan p;
    enum verdict v=inspect(ip,x,n,&p);
    assert(!launch_trial(ip,x,n,0) && !memcmp(x,saved,n));
    if(v==LISTED){
        x[0]^=1;
        assert(inspect(ip,x,n,&p)==WRONG_REVISION && !launch_trial(ip,x,n,1));
        x[0]^=1;
        ip[32]^=1;
        assert(inspect(ip,x,n,&p)==WRONG_REVISION);
        ip[32]^=1;
        assert(launch_trial(ip,x,n,1));
        uint8_t *expected=malloc(n);
        assert(expected);
        memcpy(expected,x,n);
        memcpy(x,saved,n);
        memcpy(ip+64,"TEST-00001",10);
        assert(inspect(ip,x,n,&p)==TRIAL);
        unsigned sites[]={p.table,p.finalizer,p.probe,p.country,p.block,p.timer-BASE};
        for(unsigned j=0;j<COUNT(sites);j++){
            x[sites[j]]^=1;
            assert(!launch_trial(ip,x,n,1));
            x[sites[j]]^=1;
            assert(!memcmp(x,saved,n));
        }
        assert(launch_trial(ip,x,n,1) && !memcmp(x,expected,n));
        free(expected);
    }else if(v==TRIAL){
        unsigned sites[]={p.table,p.finalizer,p.country,p.block,p.timer-p.base};
        for(unsigned j=0;j<COUNT(sites);j++){
            x[sites[j]]^=1;
            assert(!launch_trial(ip,x,n,1));
            x[sites[j]]^=1;
            assert(!memcmp(x,saved,n));
        }
        assert(launch_trial(ip,x,n,1));
        for(unsigned i=0;i<3;i++)assert(rd(x+p.table+4*i)==p.base+p.start+entry[i]);
        assert(rd(x+p.finalizer)==p.base+p.start+entry[3]);
        assert(rd(x+p.country)==p.base+p.start+IDENTITY_OFFSET);
        assert(!memcmp(x,saved,64));
        assert(!launch_trial(ip,x,n,1));
    }else{
        assert(!launch_trial(ip,x,n,1));
        if(v!=TRIAL)assert(!memcmp(saved,x,n));
    }
    printf("%d %08x\n",v,crc(x,n));
    free(saved);free(x);
}
