// WinCE CD completion, after DMA or cache copy and before unlocking pages.
// Every rule is a disc sector, byte offset, guarded preimage and replacement.
// Only touch one contiguous slice of a completed scatter/gather request.
typedef unsigned U;
typedef unsigned char B;
typedef struct { U sector,offset,length; B before[24],after[16]; } Edit;
#include "disc_rules.h"

static void apply(const Edit *e, const U *request){
    U sector=request[1],count=request[2],segments=request[5];
    if(e->sector<sector || e->sector-sector>=count || !segments || segments>64)return;
    U offset=(e->sector-sector)*2048+e->offset;
    for(U i=0;i<segments;i++){
        U n=request[7+i*2];
        if(offset>=n){offset-=n;continue;}
        U base=request[6+i*2];
        if(!base || n-offset<sizeof e->before || base+n<base)return;
        volatile B *dst=(volatile B*)(base+offset);
        for(U j=0;j<sizeof e->before;j++)if(dst[j]!=e->before[j])return;
        for(U j=0;j<e->length;j++)dst[j]=e->after[j];
        return;
    }
}

void patch_read(const U *request){
    if(!request || request[0] || !request[2] || request[2]>0x100000)return;
    for(U i=0;i<sizeof edits/sizeof edits[0];i++)apply(edits+i,request);
}
