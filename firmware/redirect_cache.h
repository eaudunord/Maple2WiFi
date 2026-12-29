#pragma once
#include "mbedtls/sha256.h"
// Borrow at most two otherwise empty sectors. The package allocator already
// skips non-package records, including when running older firmware.
typedef struct {
    uint8_t magic[8];
    uint32_t generation,count;
    redirect_rule rules[COMPAT_MAX];
    uint8_t reserved[480-16-sizeof(redirect_rule)*COMPAT_MAX];
    uint8_t digest[32];
} rule_record;
_Static_assert(sizeof(rule_record)==512,"redirect cache layout");
static unsigned rule_slot,rule_generation;
static bool rule_record_valid(const rule_record *r){
    uint8_t hash[32];
    return !memcmp(r->magic,"M2W-DNT1",8) && r->count && r->count<=COMPAT_MAX && r->generation &&
        !mbedtls_sha256((const uint8_t*)r,480,hash,0) && !memcmp(hash,r->digest,32);
}
static void rule_restore(void){
    if(!cache_fits())return;
    for(unsigned i=0;i<PACKAGE_SECTORS;i++){
        const rule_record *r=(const rule_record*)cache_at(package_off(i));
        if(rule_record_valid(r) && r->generation>rule_generation){
            rule_generation=r->generation;rule_slot=package_off(i);
        }
    }
    if(rule_generation){
        const rule_record *r=(const rule_record*)cache_at(rule_slot);
        rule_publish(r->rules,r->count);
    }
}
static int rule_save(const redirect_rule *rules,unsigned count){
    if(!cache_fits() || !count || count>COMPAT_MAX || rule_generation==UINT32_MAX)return 0;
    if(rule_generation){
        const rule_record *r=(const rule_record*)cache_at(rule_slot);
        if(count==r->count && !memcmp(rules,r->rules,count*sizeof *rules))return 1;
    }
    unsigned off=0;
    for(unsigned i=PACKAGE_SECTORS;i--;){
        unsigned here=package_off(i);
        if(here==rule_slot)continue;
        if(!memcmp(cache_at(here),"M2W-DNT1",8)){off=here;break;}
        if(!off && package_blank(i))off=here;
    }
    if(!off || loader_seen)return 0;
    rule_record record={.magic="M2W-DNT1",.generation=rule_generation+1,.count=count};
    memcpy(record.rules,rules,count*sizeof *rules);
    if(mbedtls_sha256((uint8_t*)&record,480,record.digest,0))return 0;
    if(!memcmp(cache_at(off),"M2W-DNT1",8) && !cache_write(off,NULL,4096))return 0;
    if(loader_seen || !cache_write(off,(uint8_t*)&record,sizeof record) ||
       memcmp(cache_at(off),&record,sizeof record))return 0;
    rule_slot=off;rule_generation=record.generation;
    return 1;
}
