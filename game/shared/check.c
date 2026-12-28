// Offline host test. Only pass local unmodified executable pairs.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "install.h"
int modem_id(unsigned,uint8_t*,unsigned,unsigned,int,int);
int main(int argc,char **argv){
    assert(argc==3);
    uint8_t id=0;
    assert(!modem_id(0xa0600004,&id,1,1,0,0) && id==16);
    assert(!modem_id(0xa0600000,&id,1,1,0,0) && id==2);
    assert(modem_id(0xa0600400,&id,1,1,0,0)==-1 && id==2);
    assert(modem_id(0xa0600000,&id,2,1,0,0)==-1);
    uint8_t ip[128];
    FILE *f=fopen(argv[1],"rb");
    assert(f && fread(ip,1,128,f)==128);
    fclose(f);
    const Release *r=identify(ip);
    assert(r);
    ip[32]^=1;
    assert(!identify(ip));
    unsigned n=r->bytes;
    uint8_t *x=malloc(n), *saved=malloc(n);
    f=fopen(argv[2],"rb");
    assert(f && x && saved && fread(x,1,n,f)==n && getc(f)==EOF);
    fclose(f);
    memcpy(saved,x,n);
    Plan p,q;
    assert(discover(x,n,&p));
    // Verify the normal list builder JSR @r3, not a sibling EOL call.
    assert(rd(x+p.finalizer-96)==0x430bd317);
    assert(rd(x+p.finalizer)==BASE+p.finalizer+5996);
    unsigned bad[]={p.block,p.country,p.table,p.finalizer,p.probe,p.timer-BASE,p.table+304,p.finalizer+5996};
    for(unsigned i=0;i<COUNT(bad);i++){
        x[bad[i]]^=1;
        assert(!discover(x,n,&q));
        x[bad[i]]^=1;
    }
    x[0]^=1;
    assert(!install(x,n,r,&q));
    x[0]^=1;
    assert(!install(x,n-1,r,&q));
    assert(!memcmp(x,saved,n));
    assert(install(x,n,r,&q));
    assert(!memcmp(&p,&q,sizeof p));
    unsigned at[]={p.table,p.finalizer,p.probe,p.block,p.country,p.model};
    unsigned len[]={12,4,4,SLOT,4,4};
    assert(x[rd(x+p.country)-BASE]==2);
    if(p.model)assert(x[rd(x+p.model)-BASE]==16);
    for(unsigned i=0;i<COUNT(at);i++)if(at[i])memcpy(saved+at[i],x+at[i],len[i]);
    assert(!memcmp(x,saved,n));
    assert(!install(x,n,r,&q));
    for(unsigned i=0;i<5;i++){
        unsigned off=i<3?p.table+i*4:i==3?p.finalizer:p.probe;
        assert(rd(x+off)==BASE+p.start+entry[i]);
    }
    fprintf(stderr,"%s %s table=%x final=%x probe=%x block=%x start=%x timer=%x ctx=%x result=%08x\n",
            r->product_version,r->disc,p.table,p.finalizer,p.probe,p.block,p.start,p.timer,p.context,crc(x,n));
    assert(fwrite(x,1,n,stdout)==n);
    free(saved);free(x);
}
