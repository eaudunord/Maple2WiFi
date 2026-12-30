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
    show("Looking for a patch...");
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
    unsigned medium=response[12]&255;
    char provider[36]={0};
    for(unsigned i=0;i<8;i++)wr((uint8_t*)provider+i*4,__builtin_bswap32(response[4+i]));
    if(!provider[0])strcpy(provider,"Unknown");
    if(!package_page(0) || !package_header(package_data,id,bytes)){
        strcpy(package_note,"Invalid package header or read error.");
        show("Invalid developer package. Skipping.");thd_sleep(1200);return;
    }
    int ce=!memcmp(image+96,"0WINCEOS.BIN    ",16);
    if(ce && memcmp(package_data,"MWP1",4))unsupported("WinCE requires an OS edit package.");
    // Keep the original package label available, even when the summary
    // separates a region or simplifies an adapter description.
    const char *full=(const char*)package_data+80;
    char name[48],region[32],prefix[12];
    strcpy(name,full); // header validation requires a terminator by byte 127
    char *suffix=strstr(name," - ");
    if(suffix){*suffix=0;suffix+=3;}
    char *area=strrchr(name,' ');
    if(area && (!strcmp(area," US") || !strcmp(area," JP") || !strcmp(area," PAL"))){
        *area++=0;
        snprintf(region,sizeof region,"%s / %.6s",area,(char*)disc+74);
    }else snprintf(region,sizeof region,"%.6s",(char*)disc+74);
    const char *kind=package_data[1]=='R'?"Resident hook":"Executable edits";
    if(memchr(package_data+80,0,44) && !memcmp(package_data+124,"C1",2))
        medium=package_data[126]=='B'?1:package_data[126]=='M'?2:0;
    const char *summary=medium==1?"BBA emulation":medium==2?"Modem emulation":"Unspecified";
    snprintf(prefix,sizeof prefix,"%08X",hash);
    unsigned selected=0;
    for(;;){
        ready_screen(name,summary,region,provider);
        selected=choose(selected);
        if(selected==1)stock();
        if(!selected)break;
        card();label(70,153,500,body,mint,"Patch details");
        label(70,181,500,body,white,full);
        detail_row(0,"Boot CRC32",prefix);
        detail_row(1,"Patch type",kind);
        detail_row(2,"Patch source",provider);
        actions("Back",NULL,NULL);
        choose(0);
    }
    unsigned length=rd(package_data+8);
    show("Verifying patch...");middle(286,body,dim,name);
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
