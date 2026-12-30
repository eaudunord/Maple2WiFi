// The standalone Dreamcast disc requests one upload over Maple. There is
// no UI grant or IP listener on the Pico. Only the disc renews the watchdog.
#pragma once
static atomic_uint dev_until,dev_client,dev_game,dev_token,dev_available;
static int dev_enabled(unsigned now){
    unsigned deadline=dev_until;
    return deadline && (int32_t)(deadline-now)>0 && dev_game && dev_game==dev_available;
}
static void dev_publish(unsigned game,unsigned now){
    dev_available=game;
    unsigned deadline=dev_until;
    if(deadline && !dev_enabled(now))
        atomic_compare_exchange_strong(&dev_until,&deadline,0);
}
static void dev_reply(const uint8_t *q,uint8_t *r,unsigned now){
    memcpy(r,"\x05\xe0\xc0\x81" "DC01",8);
    memcpy(r+8,q+12,4);memcpy(r+12,q+8,4);
    unsigned op=q[11],game=0,client=0;
    if(!q[8] && !q[9] && !q[10]){
        if(op==1)dev_until=0;
        if(op==2){
            dev_until=0;
            dev_client=0;
            dev_game=dev_available;
        }
        if((op==2 && dev_game) || (op==3 && dev_enabled(now))){
            unsigned deadline=now+5000000u;
            dev_until=deadline?deadline:1;
            game=dev_game;client=dev_client;
        }
    }
    memcpy(r+16,&game,4);memcpy(r+20,&client,4);
}
