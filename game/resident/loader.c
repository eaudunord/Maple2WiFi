// Maple2WiFi AFO boot experiment. No disc writes or persistent BIOS changes.
#include <stdint.h>
#include <string.h>
#include "payload.h"

static uint32_t checksum(const uint8_t *p, unsigned n) {
    uint32_t v = ~0u;
    while(n--) {
        v ^= *p++;
        for(int k=0;k<8;k++) v=(v>>1) ^ ((0u-(v&1)) & 0xedb88320u);
    }
    return ~v;
}
static int patch(uint8_t *p) {
    if(checksum(p,GAME_SIZE)!=STOCK_CRC) return 0;
    install(p);
    return checksum(p,GAME_SIZE)==RESULT_CRC;
}

#ifdef HOST_TEST
#include <stdio.h>
int main(void) {
    static uint8_t game[GAME_SIZE];
    if(fread(game,1,GAME_SIZE,stdin)!=GAME_SIZE || getchar()!=EOF || !patch(game))return 1;
    return fwrite(game,1,GAME_SIZE,stdout)!=GAME_SIZE;
}
#else
#include <kos.h>
#include <malloc.h>
#include <arch/cache.h>
extern uint8_t transfer[],transfer_end[];
extern uint32_t source,words;
#define IP_SIZE 32768u
#define TOTAL ((IP_SIZE+GAME_SIZE+31u)&~31u)

static void show(const char *text) {
    vid_clear(8,16,32);
    bfont_draw_str(vram_s+640*170+42,640,1,"Maple2WiFi   /   Alien Front Online US");
    bfont_draw_str(vram_s+640*220+42,640,1,text);
}
static void stop(const char *text) {
    show(text);
    bfont_draw_str(vram_s+640*270+42,640,1,"Reset to return to the menu.");
    for(;;)thd_sleep(250);
}
int main(void) {
    vid_set_mode(DM_640x480,PM_RGB565);
    show("Select stock AFO with the drive button.");
    int state=0,type=0;
    while(cdrom_get_status(&state,&type)!=ERR_OK || type!=CD_GDROM ||
          (state!=CD_STATUS_PAUSED && state!=CD_STATUS_STANDBY) || cdrom_reinit()!=ERR_OK)
        thd_sleep(250);
    show("Reading game disc...");
    uint8_t *image=memalign(32,TOTAL);
    if(!image || (uintptr_t)image<0x8c010000 || (uintptr_t)image+TOTAL>0x8cf00000)
        stop("Not enough staging memory.");
    memset(image,0,TOTAL);
    if(cdrom_read_sectors(image,45150,16)!=ERR_OK)stop("Cannot read IP.BIN.");
    if(memcmp(image+0x40,"MK-51171  V1.000",16) || memcmp(image+0x60,"1ST_READ.BIN",12))
        stop("Wrong disc. Use MK-51171 US v1.000.");
    uint8_t *game=image+IP_SIZE;
    file_t fd=fs_open("/cd/1ST_READ.BIN",O_RDONLY);
    if(fd<0 || fs_total(fd)!=GAME_SIZE)stop("Cannot open stock 1ST_READ.BIN.");
    unsigned pos=0;
    while(pos<GAME_SIZE) {
        ssize_t n=fs_read(fd,game+pos,GAME_SIZE-pos);
        if(n<=0)stop("Disc read failed.");
        pos+=n;
    }
    fs_close(fd);
    show("Checking stock game and applying driver...");
    if(!patch(game))stop("Wrong revision or already patched.");
    show("Maple driver verified. Launching AFO...");
    thd_sleep(700);
    source=(uintptr_t)image | 0x20000000u;
    words=TOTAL/4;
    dcache_flush_range((uintptr_t)image,TOTAL);
    arch_exec_at(transfer,transfer_end-transfer,0xacf00000);
    return 0;
}
#endif
