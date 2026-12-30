// KOS owns the Maple queue until arch_exec_at. No raw DMA while the
// controller, VMU and drive prompts are active.
#include <dc/syscalls.h>
#include "catalog_match.h"
static maple_frame_t frame;
static unsigned package_capable;
static unsigned query[12],response[52],catalog_ticket;
static uint8_t catalog[1536];
static int command(unsigned op,unsigned token){
    if(frame.queued || maple_frame_lock(&frame))return 0;
    maple_frame_init(&frame);
    query[0]=0x55503031;query[1]=op;query[2]=token;
    frame.cmd=0x80;frame.dst_port=3;frame.dst_unit=0;
    frame.send_buf=query;frame.length=(op==10 || op==256)?12:3;
    if(maple_queue_frame(&frame))return 0;
    for(unsigned i=0;i<60 && frame.state!=MAPLE_FRAME_VACANT;i++)thd_sleep(2);
    if(frame.state!=MAPLE_FRAME_VACANT)return 0;
    memcpy(response,frame.recv_buf,sizeof response);
    return response[0]==0x33e0c081 && response[1]==query[0] && response[2]==token &&
        (op==10?response[3]==10:(response[3]>>8)==op);
}
static unsigned refresh(void){
    unsigned token=(unsigned)timer_us_gettime64()|1;
    catalog_ticket=token;
    for(unsigned i=0;i<100;i++){
        if(command(0,token) && response[3]){
            unsigned status=response[3];
            if(status>3)return 0;
            package_capable=response[4]==0x4d575031;
            for(unsigned page=1;page<=8;page++){
                int ok=0;
                for(int retry=0;retry<3 && !ok;retry++)ok=command(page,token);
                if(!ok || (response[3]&255)!=status)return 0;
                for(unsigned j=0;j<48;j++)
                    wr(catalog+192*(page-1)+4*j,__builtin_bswap32(response[4+j]));
            }
            return catalog_valid(catalog)?status:0;
        }
        thd_sleep(55);
    }
    return 0;
}
static uint8_t disc[IP_SIZE] __attribute__((aligned(32)));
static char title[56],source_line[48];
static unsigned hash,bytes;
static Plan detected;
static void stock(void) __attribute__((noreturn));
static void stock(void){
    show("Starting normally through the BIOS...");
    thd_sleep(200);
    syscall_system_reset();
}
static void menu(const char *msg){
    show(title);line(3,source_line);line(5,msg);
}
static void unsupported(const char *reason){
    notice("Unsupported",title,reason,"Diagnostics send a scan without a network patch.");
    actions("Boot normally",NULL,"Send diagnostics");
    if(choose(0)!=2)stock();
    show("Sending scan to the Pico...");
    for(unsigned j=0;j<4;j++)query[3+j]=__builtin_bswap32(rd(disc+64+j*4));
    query[7]=bytes;query[8]=detected.table;query[9]=detected.finalizer;
    query[10]=detected.block;query[11]=detected.probe;
    int sent=command(10,hash);
    card();label(70,163,490,body,mint,"Diagnostics");
    label(70,210,490,body,white,title);
    label(70,250,490,body,dim,reason);
    label(70,290,490,body,dim,sent?"Scan sent to Pico":"No Pico acknowledgement");
    actions("Boot normally",NULL,"Save report to VMU");
    if(choose(0)==2){
        char filename[13],report[320];
        snprintf(filename,sizeof filename,"M2W-%08X",hash);
        snprintf(report,sizeof report,"Maple2WiFi unsupported\n%s\n%s\n%s\nbytes=%u DTE=%x final=%x slot=%x probe=%x timer=%x base=%x\n",
            title,source_line,reason,bytes,detected.table,detected.finalizer,detected.block,
            detected.probe,detected.timer,detected.base);
        show(save_report(report,filename)?"Check VMU or existing file.":"Report saved");
        actions("Boot normally",NULL,NULL);
        choose(0);
    }
    stock();
}
#ifdef M2W_DIAGNOSTIC
#ifdef M2W_EMBED_RESIDENTS
typedef struct {
    unsigned ip_crc,size,crc,original,entry,code_crc,length;
    const uint8_t *code;
    const char *label;
} Diagnostic;
#include "diagnostic.h"
#endif
extern uint8_t transfer[],transfer_end[];
extern uint32_t source,words,copy_dest;
static void diagnostic_boot(uint8_t *image,unsigned total) __attribute__((noreturn));
static void diagnostic_boot(uint8_t *image,unsigned total){
    source=(uintptr_t)image|0x20000000u;
    words=total/4;
    dcache_flush_range((uintptr_t)image,total);
    arch_exec_at(transfer,transfer_end-transfer,0xacf00000);
    stop("Diagnostic handoff returned.");
}
#include "package_menu.h"
#include "resident_pull.h"
static void resident_launch(uint8_t *image,unsigned total,unsigned status){
    if(!status || memcmp(catalog+28,"RES1",4))return;
    uint8_t *x=image+IP_SIZE;
    uint32_t ip=crc(image,IP_SIZE);
    const uint8_t *rows[3]={0};
    int count=resident_choices(rows,ip,bytes,hash,rd(x+44),status);
    if(count<0)unsupported("Resident directory failed verification.");
    if(!count)return;
    const unsigned keys[]={CONT_A,CONT_Y,CONT_X};
#ifdef M2W_EMBED_RESIDENTS
    const int rgb=diagnostics[0].ip_crc==ip && diagnostics[0].crc==hash &&
                  diagnostics[0].size==bytes && diagnostics[0].original==rd(x+44);
#else
    const int rgb=0;
#endif
    unsigned mask=CONT_B;
    card();
    label(70,159,500,body,mint,"Resident options");
    label(70,189,500,body,white,title);
    for(unsigned i=0;i<3;i++){
        if(!rows[i] && !(i==2 && rgb))continue;
        badge(81,222+i*39,"AYX"[i]);
        label(112,229+i*39,450,body,white,rows[i]?(const char*)rows[i]+36:"RGB only");
        mask|=keys[i];
    }
    badge(81,363,'B');label(112,370,430,body,white,"Boot normally");
    unsigned key=press_allowed(mask);
    if(key==CONT_B)stock();
    if(crc(x,bytes)!=hash || crc(image,IP_SIZE)!=ip)unsupported("Image changed before launch.");
    if(rgb && !rows[2] && key==CONT_X){
        if(bytes<0xbc || rd(x+0xb8)!=0x89118803)unsupported("RGB cable check mismatch.");
        wr(x+0xb8,0x8b11c802);
    }else{
        const uint8_t *row=rows[key==CONT_A?0:key==CONT_Y?1:2];
        show("Loading resident from port D...");
        if(!resident_install(image,row,status))unsupported("Resident transfer failed. Retry boot.");
    }
    diagnostic_boot(image,total);
}
#ifdef M2W_EMBED_RESIDENTS
static void diagnostic_launch(uint8_t *image,unsigned total,unsigned status){
    uint8_t *x=image+IP_SIZE;
    for(unsigned i=0;i<COUNT(diagnostics);i++){
        const Diagnostic *p=diagnostics+i;
        if(hash!=p->crc || bytes!=p->size || crc(image,IP_SIZE)!=p->ip_crc)continue;
        if(i && !status)unsupported("Update-capable Pico required on D.");
        menu(p->label);
        line(6,"Experimental resident / local build");
        line(7,"Launch at your own risk.");
        // The first diagnostic is the verified US UT bootstrap in both builds.
        if(i==0){
            unsigned choices=CONT_B|CONT_X;
#ifdef UT_LAN_CHOICE
            if(status)choices|=CONT_A|CONT_Y;
            line(8,status?"A Broadband (trial)    Y Modem":"Pico offline. Network modes disabled.");
            if(status)line(10,"Broadband needs BBA firmware and DHCP.");
#else
            if(status)choices|=CONT_A;
            line(8,status?"A Modem":"Pico offline. Network modes disabled.");
#endif
            line(9,"X RGB only             B Boot normally");
            unsigned key=press_allowed(choices);
            if(key==CONT_B)stock();
            if(key==CONT_X){
                // Original startup, stack and IP area. No resident or driver hooks.
                if(bytes<0xbc || crc(x,bytes)!=p->crc || rd(x+0xb8)!=0x89118803)
                    unsupported("RGB cable check mismatch.");
                wr(x+0xb8,0x8b11c802);
                diagnostic_boot(image,total);
            }
#ifdef UT_LAN_CHOICE
            if(key==CONT_Y)p++;
#endif
        }else{
            line(8,"A Try resident    B Boot normally");
            if(press_allowed(CONT_A|CONT_B)!=CONT_A)stock();
        }
        if(crc(x,bytes)!=p->crc || rd(x+44)!=p->original || p->length>0x1400)
            unsupported("Diagnostic verification failed.");
        for(unsigned j=0x4400;j<0x5800;j++)
            if(image[j])unsupported("IP area in use.");
        memcpy(image+0x4400,p->code,p->length);
        if(crc(image+0x4400,p->length)!=p->code_crc)unsupported("Resident readback failed.");
        wr(x+44,p->entry);
        diagnostic_boot(image,total);
    }
}
#endif
#endif
// openMenu has already switched slots, but this copy of KOS just started.
// Wait for the drive to report a ready disc before CMD_INIT.
static void mounted_disc(void){
    for(;;){
        char first[48],last[48],detail[48];
        int init=-1,read_result=-1;
        unsigned attempts=0,reads=0;
        uint64_t start=timer_us_gettime64();
        show(launch.retail?"Checking retail GD-ROM...":"Checking selected openMenu disc...");
        for(unsigned i=0;;i++){
            int state=-1,type=-1;
            int rc=cdrom_get_status(&state,&type);
            snprintf(last,sizeof last,"rc %d  state %d  type %02X",rc,state,(unsigned)type&255);
            if(!i)strcpy(first,last);
            if(rc==ERR_OK && type==CD_GDROM &&
               (state==CD_STATUS_PAUSED || state==CD_STATUS_STANDBY)){
                attempts++;
                init=cdrom_reinit();
                if(init==ERR_OK){
                    reads++;
                    read_result=cdrom_read_sectors(disc,45150,16);
                    if(read_result==ERR_OK)return;
                }
            }
            if(timer_us_gettime64()-start>=10000000u || i>=40)break;
            thd_sleep(250);
        }
        notice("Disc read error","Could not read the game",
               launch.retail?"Check that the disc is seated correctly":"Check the selected game image",
               launch.retail?"and the lid is closed.":"on your GDEMU card.");
        actions("Retry","Boot normally","Diagnostics");
        unsigned key=choose(0);
        if(key==1)stock();
        if(key==2){
            snprintf(detail,sizeof detail,"Init x%u rc %d   Read x%u rc %d",attempts,init,reads,read_result);
            card();label(70,162,500,body,mint,"Drive diagnostics");
            detail_row(0,"First check",first);
            detail_row(1,"Last check",last);
            detail_row(2,"Attempts",detail);
            actions("Retry","Boot normally","Scan options");
            key=choose(0);
            if(key==0)continue;
            if(key==1)stock();
            strcpy(title,"Drive check failed");
            strcpy(source_line,last);
            unsupported(detail);
        }
    }
}
int main(void){
    vid_set_mode(DM_640x480,PM_RGB565);
    if(launch.retail){
    show("Stopping boot disc...");
    cdrom_spin_down();
    swap_screen();
    choose(0);
    iso_reset();
    }
    mounted_disc();
    show("Checking for patches...");
    unsigned status=refresh();
    const char *sources[]={"Pico unavailable","Server","Pico cache","Built-in"};
    if(!status)memcpy(catalog,builtin_cat,sizeof catalog);
    snprintf(source_line,sizeof source_line,"%s / revision %u",sources[status],rd(catalog+8));
    show("Identifying game...");
    strcpy(title,"Unknown game");
    snprintf(title,sizeof title,"%.16s",(char*)disc+64);
    int ce=0;
#ifdef M2W_DIAGNOSTIC
    ce=!memcmp(disc,"SEGA SEGAKATANA ",16) && !memcmp(disc+37,"GD-ROM",6)
        && !memcmp(disc+96,"0WINCEOS.BIN    ",16);
#endif
    if(!ce && !valid_disc(disc))unsupported("Expected a supported Dreamcast GD-ROM.");
    file_t fd=fs_open(ce?"/cd/0WINCEOS.BIN":"/cd/1ST_READ.BIN",O_RDONLY);
    if(fd<0)unsupported("Cannot open boot executable.");
    size_t n=fs_total(fd);
    if(n<SLOT || n>LIMIT)unsupported("Executable size outside scanner limits.");
    bytes=n;
    unsigned total=(IP_SIZE+n+31)&~31u;
    uint8_t *image=memalign(32,total+16384);
    if(image)image+=16384;
    if(!image || (uintptr_t)image<0x8c010000 || (uintptr_t)image+total>0x8cf00000)
        unsupported("Insufficient staging memory.");
    memcpy(image,disc,IP_SIZE);
    uint8_t *x=image+IP_SIZE;
    memset(x+n,0,total-IP_SIZE-n);
    for(unsigned pos=0;pos<n;){
        ssize_t got=fs_read(fd,x+pos,n-pos);
        if(got<=0 || (size_t)got>n-pos)unsupported("Disc read failed.");
        pos+=got;
    }
    fs_close(fd);
    hash=crc(x,n);
    snprintf(title,sizeof title,"%.16s   CRC %08X",(char*)disc+64,hash);
    unsigned patch=mapped(catalog,disc,n,hash);
#ifdef M2W_DIAGNOSTIC
    if(status && package_capable)package_launch(image,total);
    if(ce)unsupported(package_note[0]?package_note:"WinCE needs a matching OS package.");
    resident_launch(image,total,status);
#ifdef M2W_EMBED_RESIDENTS
    if(!patch && memcmp(catalog+28,"RES1",4))diagnostic_launch(image,total,status);
#endif
#endif
    if(!patch){
        notice("No matching patch",title,
#ifdef M2W_DIAGNOSTIC
            package_note[0]?package_note:"No package was found for this disc.",
#else
            "No package was found for this disc.",
#endif
            "Try library detection or boot normally.");
        actions("Try library detection","Boot normally",NULL);
        if(choose(0)!=0)stock();
    }
    show("Verifying library signatures...");
    if(!scan_library(x,n,&detected))unsupported("No unique supported library match.");
    if(patch==2 && !cycle_release(disc,n,hash))unsupported("ChuChu release verification failed.");
    if(patch>2)unsupported("Unknown patch type.");
    if(!status)unsupported("Update-capable Pico required on D.");
    if(!patch){
        notice("Experimental patch",title,
            detected.probe?"Katana helper ID library detected.":"Katana direct ID library detected.",
            "Launch at your own risk.");
        actions("Try Katana patch","Boot normally",NULL);
        patch=1;
    }else{
        card();label(70,163,480,body,mint,"Patch found");
        label(70,220,490,body,white,title);
        label(70,266,490,body,dim,patch==2?"ChuChu game + DreamKey":"Katana shared patch");
        actions("Launch with patch","Boot normally",NULL);
    }
    if(choose(0)!=0)stock();
    show("Checking game and fetching patch...");
    Plan check;
    if(crc(x,n)!=hash || !scan_library(x,n,&check) || memcmp(&check,&detected,sizeof check))
        unsupported("Image changed before launch.");
    wr(stub+OFFSET_source,(uintptr_t)image|0x20000000u);
    wr(stub+OFFSET_words,total/4);
    memcpy(stub+OFFSET_plan,&check,sizeof check);
    wr(stub+OFFSET_selection,patch);
    memcpy(stub+OFFSET_selection+4,catalog+16,12);
    dcache_flush_range((uintptr_t)image,total);
    arch_exec_at(stub,sizeof(stub)&~3u,0xacf00000);
    return 0;
}
