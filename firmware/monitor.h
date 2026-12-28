#pragma once
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>

// Independent of the stream cache. Core 1 drops a sample on contention.
static atomic_flag monitor_lock=ATOMIC_FLAG_INIT;
static atomic_uint monitor_pending;
static uint8_t monitor_bytes[84];
static const uint8_t monitor_ack[]={2,0xe0,0xc0,0x81,'A','F','O','1',4,0,0,1};
static const uint8_t ps_ack[]={2,0xe0,0xc0,0x81,'P','S','0','1',4,0,0,1};
static const uint8_t at_ack[]={2,0xe0,0xc0,0x81,'A','F','O','1',5,0,0,1};
static int monitor_receive(const uint8_t *q,unsigned n){
    static const uint8_t prefix[]={6,0xc0,0xe0,0x80,'A','F','O','1',4,16,0,1};
    static const uint8_t extended[]={23,0xc0,0xe0,0x80,'A','F','O','1',5,84,0,1};
    static const uint8_t ps[]={6,0xc0,0xe0,0x80,'P','S','0','1',4,16,0,1};
    if(n==28 && !memcmp(q,ps,sizeof ps)){
        if(q[20]!=8 || q[21]<1 || q[21]>2 || q[23]>63)return 0;
    }else{
        if(n==96){
            if(memcmp(q,extended,sizeof extended) || q[28]*256u+q[29]>256 ||
               q[30]>3 || (q[31]&63))return 0;
        }else if(n!=28 || memcmp(q,prefix,sizeof prefix))return 0;
        if(q[20]>7 || q[21]>1)return 0;
    }
    if(atomic_flag_test_and_set(&monitor_lock))return 0;
    memcpy(monitor_bytes,q+12,n-12);
    monitor_pending=n-12;
    atomic_flag_clear(&monitor_lock);
    return 1;
}
static int monitor_take(uint8_t *out){
    if(!monitor_pending || atomic_flag_test_and_set(&monitor_lock))return 0;
    unsigned size=monitor_pending;
    memcpy(out,monitor_bytes,size);
    monitor_pending=0;
    atomic_flag_clear(&monitor_lock);
    return size;
}
