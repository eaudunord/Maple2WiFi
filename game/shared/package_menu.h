#pragma once
#include "package.h"
static uint8_t package_data[PKG_MAX];
static char package_note[48];
static int package_page(unsigned page){
    for(unsigned attempt=0;attempt<4;attempt++){
        if(command(257+page,catalog_ticket) && (response[3]&255)==1){
            unsigned off=page*192;
            for(unsigned i=0;i<48 && off<PKG_MAX;i++,off+=4)
                wr(package_data+off,__builtin_bswap32(response[4+i]));
            return 1;
        }
    }
    return 0;
}
#include "ce_boot.h"
static void package_launch(uint8_t *image,unsigned total){
    uint8_t id[32];
    show("Checking developer packages...");
    image_digest(image,IP_SIZE+bytes,id);
    for(unsigned i=0;i<8;i++)query[i+3]=__builtin_bswap32(rd(id+i*4));
    query[11]=bytes;
    unsigned state=0;
    for(unsigned tries=0;tries<125 && !state;tries++){
        if(command(256,catalog_ticket))state=response[3]&255;
        if(!state)thd_sleep(40);
    }
    snprintf(package_note,sizeof package_note,"Package %02X%02X%02X%02X / %s",
             id[0],id[1],id[2],id[3],state==2?"Unavailable":state?"Skipped":"Timed out");
    if(state!=1)return;
    if(!package_page(0) || !package_header(package_data,id,bytes)){
        strcpy(package_note,"Invalid package header or read error.");
        show("Invalid developer package. Skipping.");thd_sleep(1200);return;
    }
    int ce=!memcmp(image+96,"0WINCEOS.BIN    ",16);
    if(ce && memcmp(package_data,"MWP1",4))unsupported("WinCE requires an OS edit package.");
    menu("Local developer package");
    line(6,(char*)package_data+80);
    line(7,package_data[1]=='R'?"Resident code in low RAM":"Executable edits only");
    line(8,"A Run trusted package   Y Other options");
    line(9,"B Boot normally");
    unsigned key=press();
    if(key==CONT_B)stock();
    if(key!=CONT_A)return;
    unsigned length=rd(package_data+8);
    show("Reading and verifying package...");
    for(unsigned page=1;page*192<length;page++)
        if(!package_page(page))unsupported("Package read failed.");
    if(ce)ce_prepare(image,bytes);
    int mode=package_apply(image,bytes,package_data,length,image-LOW_SIZE);
    if(!mode)unsupported("Package verification failed.");
    if(mode==2){
        copy_dest=0xac004000;
        diagnostic_boot(image-LOW_SIZE,total+LOW_SIZE);
    }
    if(ce){
        // Verify the entire disc file first. The BIOS skips its CE record sector.
        if(memcmp(image-2048,image+IP_SIZE,2048) || rd(image+IP_SIZE+2048)!=0x00090009)
            unsupported("Unexpected Windows CE entry.");
        memmove(image+IP_SIZE,image+IP_SIZE+2048,bytes-2048);
        total-=2048;
        // The forward copy can overwrite the staging prefix. Keep the
        // record immediately beyond the copied image until KOS is gone.
        memcpy(image+total,image-2048,2048);
        dcache_flush_range((uintptr_t)(image+total),2048);
        ce_record=(uintptr_t)(image+total)|0x20000000u;
    }
    diagnostic_boot(image,total);
}
