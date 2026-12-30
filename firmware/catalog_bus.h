#pragma once
#include "catalog.h"
#include <stdatomic.h>
#include <string.h>
// Core 1 owns the active bank. Core 0 writes only the other bank while
// REQUESTED. Only a loader poll can publish a verified candidate.
enum { IDLE, REQUESTED, VERIFIED, REJECTED };
static atomic_uint update_state, scan_pending;
static atomic_uint tracing,trace_frames,trace_bad,trace_last;
static void observe_bus(const uint8_t *p,unsigned count,unsigned want,unsigned crc){
    if(!tracing || !count)return;
    if(count!=want || crc)trace_bad++;
    else {trace_frames++;trace_last=p[3];}
}
#define BUNDLE_SIZE 32768u
#define BUNDLE_PAGES (BUNDLE_SIZE/1024)
#define RES_BASE 9216u
static uint8_t banks[2][BUNDLE_SIZE], scan_record[40];
// A developer request borrows the inactive bank until the next catalog refresh.
enum { PKG_IDLE, PKG_REQUEST, PKG_READY, PKG_MISS };
static atomic_uint package_state;
static char package_provider[33];
static uint8_t package_medium;
// Only core 1 changes the page cursor. A header read alone is a preview.
static unsigned package_cursor;
static atomic_uint package_progress;
static uint8_t package_id[32];
static unsigned current, cached_bundle, ticket, result;
// Core 1 publishes complete records. Core 0 formats them off the Maple path.
static atomic_uint exit_in,exit_out,exit_lost;
static struct {unsigned stage,value;} exit_records[16];
static void exit_record(unsigned stage,unsigned value){
    unsigned i=exit_in;
    if(i-exit_out>=16){exit_lost++;return;}
    exit_records[i%16].stage=stage;
    exit_records[i%16].value=value;
    exit_in=i+1;
}
// A single Maple writer publishes the last handoff. A header read alone
// clears stale evidence, including when booting an older bootstrap.
static atomic_uint boot_seq,boot_release,boot_source;
static void boot_publish(unsigned source,unsigned release){
    unsigned i=boot_seq;
    boot_seq=i+1;
    boot_release=release;
    boot_source=source;
    boot_seq=i+2;
}
static uint8_t catalog_frame[1024];
static uint32_t little(const uint8_t *p){
    uint32_t v; memcpy(&v,p,4);return v;
}
static uint32_t wire32(const uint8_t *p){return __builtin_bswap32(little(p));}
static const uint8_t *catalog_reply(const uint8_t *q,unsigned size){
    uint8_t *r=catalog_frame;
    unsigned op=wire32(q+8),token=wire32(q+12);
    if(size==16 && token==0x4d325731 && op &&
       (!memcmp(q+4,"LB01",4) || !memcmp(q+4,"LP01",4))){
        boot_publish(q[5]=='P'?2:1,op);
        memset(r,0,208);
        memcpy(r,"\x33\xe0\xc0\x81",4);
        memcpy(r+4,q+4,4);
        memcpy(r+8,q+12,4);memcpy(r+12,q+8,4);
        return r;
    }
#ifdef M2W_LOADER_BUS
    if(size==16 && !memcmp(q+4,"LD02",4))return loader_reply(q,r);
    if(size==16 && !memcmp(q+4,"LD01",4)){
        if(!op && token==0x4d325731)boot_publish(0,0);
        return loader_reply(q,r);
    }
#endif
    if(size==16 && !memcmp(q+4,"PS01",4) && op>=0xcc000000 && op<=0xcc00000d){
        exit_record(op&255,token);
        memset(r,0,208);
        memcpy(r,"\x33\xe0\xc0\x81PS01",8);
        memcpy(r+8,q+12,4);memcpy(r+12,q+8,4);
        return r;
    }
    if(!memcmp(q+4,"PS01",4) && size==16 && cached_bundle){
        const uint8_t *b=banks[current];
        unsigned pos=1536;
        for(unsigned i=0;i<3;pos+=part_sizes[i++]){
            if(token!=little(b+16+4*i))continue;
            if(op>=(part_sizes[i]+191)/192)return NULL;
            unsigned n=part_sizes[i]-op*192;
            memcpy(r,"\x33\xe0\xc0\x81PS01",8);
            memcpy(r+8,q+12,4);memcpy(r+12,q+8,4);
            memcpy(r+16,b+pos+op*192,n<192?n:192);
            if(n<192)memset(r+16+n,0,192-n);
            return r;
        }
    }
    if(memcmp(q+4,"UP01",4))return NULL;
    memset(r,0,208);
    memcpy(r,"\x33\xe0\xc0\x81UP01",8);
    memcpy(r+8,q+12,4);
    if(op==10 && size==52){
        if(scan_pending)return NULL;
        package_progress=0;
        memcpy(scan_record,q+12,40);
        trace_frames=0;trace_bad=0;trace_last=0;
        tracing=1;scan_pending=1;
        r[15]=10;
        return r;
    }
    if(op==256 && size==52 && token==ticket && result && update_state==IDLE){
#if defined(M2W_MIN_LOADER) && M2W_MIN_LOADER > 0
        // Bundled recovery remains bootable. Never pass a newer package to
        // a known incompatible stage 2. Older stage 1 may omit the handoff.
        if(boot_source && boot_release<M2W_MIN_LOADER){r[13]=1;r[15]=2;return r;}
#endif
        if(package_state==PKG_IDLE){
            memcpy(package_id,q+16,32);
            package_state=PKG_REQUEST;
        }
        if(memcmp(package_id,q+16,32))return NULL;
        r[13]=1;
        unsigned ps=package_state;
        r[15]=ps==PKG_READY?1:ps==PKG_MISS?2:0;
        if(ps==PKG_READY){memcpy(r+16,package_provider,sizeof package_provider);r[51]=package_medium;}
        return r;
    }
    if(op>=257 && op<257+(BUNDLE_SIZE+191)/192 && size==16 &&
       token==ticket && package_state==PKG_READY && update_state==IDLE){
        unsigned off=(op-257)*192;
        r[13]=op>>8;r[14]=op;r[15]=1;
        memcpy(r+16,banks[current^1]+off,BUNDLE_SIZE-off<192?BUNDLE_SIZE-off:192);
        if(off==package_cursor){
            package_cursor+=192;
            if(!off)package_progress=1;
            else if(package_cursor>=little(banks[current^1]+8))package_progress=2;
        }
        return r;
    }
    // Page 11 starts RES1. The loader uses its original ticket throughout.
    if(size!=16 || (op>8 && (op<11 || op>=11+(BUNDLE_SIZE-RES_BASE+191)/192)) || !token)return NULL;
    unsigned state=update_state;
    if(state==VERIFIED || state==REJECTED){
        if(state==VERIFIED){current^=1;cached_bundle=1;}
        result=state==VERIFIED?1:cached_bundle?2:3;
        update_state=IDLE;
    }
    if(!op && token!=ticket && update_state==IDLE){
        if(package_state==PKG_REQUEST)return NULL;
        package_cursor=0;
        package_progress=0;
        package_state=PKG_IDLE;
        tracing=0;
        result=0;ticket=token;update_state=REQUESTED;
    }
    if(token!=ticket)return NULL;
    r[14]=op;r[15]=result;
    if(!op)memcpy(r+16,"MWP1",4);
    if(op>=11){
        if(!cached_bundle || !result)return NULL;
        package_progress=0;
        unsigned pos=RES_BASE+(op-11)*192;
        unsigned n=BUNDLE_SIZE-pos;
        memcpy(r+16,banks[current]+pos,n<192?n:192);
    }else if(op && result){
        const uint8_t *cat=cached_bundle?banks[current]:builtin_cat;
        memcpy(r+16,cat+192*(op-1),192);
    }
    return r;
}
