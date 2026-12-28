#pragma once
#include <stdint.h>
#include "patch_frames.h"
#ifdef M2W_CYCLE
#include "cycle_frames.h"
#endif
static inline int hash_matches(const uint8_t *q,const uint8_t *r){
    for(unsigned j=0;j<4;j++)if(q[12+j]!=r[8+j])return 0;
    return 1;
}

// PS01 is independent of the modem session. Byte 8 is zero (invalid modem op).
static inline const uint8_t *patch_response(const uint8_t *q,unsigned n){
    if(n!=16 || q[0]!=3 || q[1]!=0xc0 || q[2]!=0xe0 || q[3]!=0x80 ||
       q[4]!='P' || q[5]!='S' || q[6]!='0' || q[7]!='1' || q[8])return 0;
    unsigned index=q[9]*65536u+q[10]*256u+q[11];
#ifdef M2W_CYCLE
    if(index<CYCLE_SPLIT && hash_matches(q,cycle_frames[index]))return cycle_frames[index];
    if(index<sizeof(cycle_frames)/sizeof(cycle_frames[0])-CYCLE_SPLIT &&
       hash_matches(q,cycle_frames[index+CYCLE_SPLIT]))return cycle_frames[index+CYCLE_SPLIT];
#endif
    if(index>=sizeof(patch_frames)/sizeof(patch_frames[0]))return 0;
    return hash_matches(q,patch_frames[index])?patch_frames[index]:0;
}
