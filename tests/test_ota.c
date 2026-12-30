// Run the production state machine and mbedTLS against a simulated RP2350.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define OTA_TEST
#define WATCHDOG_LOAD_BITS 0xffffffu
static struct {unsigned load;} fake_watchdog;
#define watchdog_hw (&fake_watchdog)
#define PICO_FLASH_SIZE_BYTES 4194304
#define CACHE_BASE 2097152u
#define CACHE_END (CACHE_BASE+73728)
#define XIP_BASE ((uintptr_t)flash)
#define __flash_binary_end flash[8000]
#define PT_INFO_PARTITION_LOCATION_AND_FLAGS 16
#define BOOT_TBYB_AND_UPDATE_FLAG_BUY_PENDING 1
#define REBOOT2_FLAG_REBOOT_TYPE_FLASH_UPDATE 4
#define IDLE 0
#define PBUF_TRANSPORT 0
#define PBUF_RAM 0
#define DBG_PORT 47980
#define ip_addr_cmp(a,b) ((a)==(b))
#define ip_addr_isany(a) 0
#define ip4_addr_net_eq(a,b,c) 1
#define ip4_addr_isbroadcast(a,b) 0
#define netif_ip4_addr(n) NULL
#define dbg_event(...) ((void)0)
#define panel_message(...) ((void)0)
#define udp_bind_netif(...) ((void)0)
#define udp_recv(...) ((void)0)
#define pbuf_free(...) ((void)0)
#define pbuf_memcmp(p,o,b,n) memcmp((p)->buf+(o),b,n)
#define pbuf_copy_partial(p,b,n,o) (memcpy(b,(p)->buf+(o),n),n)
#define pbuf_take(p,b,n) memcpy((p)->buf,b,n)
#define tight_loop_contents() abort()
static unsigned now=20000;
static unsigned sys_now(void){return now;}
#define time_us_32() (now*1000u)
#define get_rand_64() ((uint64_t)rand())
typedef unsigned ip_addr_t;
typedef uint16_t u16_t;
typedef struct {int partition,tbyb_and_update_info;} boot_info_t;
static struct netif {int unused;} sta;
static struct udp_pcb {int ttl;} pcb;
static struct pbuf {unsigned tot_len;uint8_t buf[1100];} msg;
static struct {uint8_t ssid[114];} config;
static struct {uint8_t settings[13];} lan_config;
static struct {uint8_t ip[4];} afo_config;
static struct {uint8_t host[4];} dbg_cfg;
static struct {unsigned host;} dbg;
static struct {int running;} updater;
static unsigned update_state,desired,active,ota_maple_us;
static int cache_victim_ready=1,slot,trial,bought;
static uint8_t flash[PICO_FLASH_SIZE_BYTES],update_key[32];
static uint32_t little(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
static struct udp_pcb *udp_new(void){return &pcb;}
static struct pbuf *pbuf_alloc(int t,unsigned n,int m){msg.tot_len=n;return &msg;}
static void udp_sendto_if(struct udp_pcb *s,struct pbuf *p,ip_addr_t *a,int port,struct netif *net){
    assert(p->tot_len==92 && s->ttl==1);
    fwrite(p->buf,1,92,stdout);fflush(stdout);
}
static int rom_get_boot_info(boot_info_t *b){b->partition=slot;b->tbyb_and_update_info=trial;return 1;}
#ifdef M2W_DUAL_BOOT
#define TEST_B 0x280000u
#define TEST_LIMIT 0xb7000u
#else
#define TEST_B 1048576u
#define TEST_LIMIT (1016*1024u)
#endif
static int rom_get_partition_table_info(uint32_t *p,int n,int flags){
    p[0]=16;p[1]=2|((1+TEST_LIMIT/4096)<<13);
    p[3]=TEST_B/4096|(((TEST_B+TEST_LIMIT)/4096-1)<<13);return 5;
}
static uintptr_t rom_flash_runtime_to_storage_addr(uintptr_t a){return a+(slot?TEST_B:8192);}
static int rom_explicit_buy(uint8_t *buf,int n){assert(n>=4096);bought++;return 0;}
static const uint8_t *cache_at(unsigned off){return flash+off;}
static int cache_write(unsigned off,const uint8_t *data,unsigned n){
    unsigned base=slot?8192:TEST_B;
    assert(!desired && !active && off>=base && off+n<=base+TEST_LIMIT && n==4096);
    if(!data)memset(flash+off,255,n);
    else{
        for(unsigned i=0;i<n;i++)assert(flash[off+i]==255);
        memcpy(flash+off,data,n);
    }
    return 1;
}
static int rom_reboot(int type,int delay,uintptr_t addr,int flags);
#ifdef M2W_SD_CONFIG
#define patch_host dbg.host
static int ota_allowed;
#endif
#ifdef M2W_FEEDS
#define M2W_PAIR
static int valid_loader;
static int trial_loader_ready(void){return valid_loader;}
#endif
#include "ota.h"
static int rom_reboot(int type,int delay,uintptr_t addr,int flags){
    assert(addr==XIP_BASE+ota.dest && type==4);
    assert(little(cache_at(ota.dest+OTA_IMAGE+12))==0x10001);
    assert(!memcmp(ota.header,cache_at(ota.dest),4096));
    for(unsigned i=CACHE_BASE;i<CACHE_END;i++)assert(flash[i]==0x55);
    trial=1;slot^=1;
    memcpy(flash+OTA_IMAGE+12,cache_at(ota.dest+OTA_IMAGE+12),4);
    ota.size=ota.waiting=0;
    mbedtls_gcm_free(&ota.gcm);
    now=UINT32_MAX-9000u;
    assert(ota_setup() && ota.trial && fake_watchdog.load==WATCHDOG_LOAD_BITS);
    for(unsigned i=1;i<=6;i++){
        fake_watchdog.load=0;
        now+=4000;
        ota_poll(&sta,0);
        assert(!bought && fake_watchdog.load==WATCHDOG_LOAD_BITS);
    }
    fake_watchdog.load=0;
    cache_victim_ready=0;
    now+=4000;
    ota_poll(&sta,1);
    assert(!bought && fake_watchdog.load==WATCHDOG_LOAD_BITS);
    cache_victim_ready=1;
    fake_watchdog.load=0;
    now=ota.trial_start+45000;
    ota_poll(&sta,0);
    assert(!bought && !fake_watchdog.load);
#ifdef M2W_PAIR
    ota_poll(&sta,1);assert(!bought && !ota.enabled && ota.trial);
    ota.enabled=valid_loader=1;
#endif
    ota_poll(&sta,1);assert(bought==1 && !ota.trial);
    puts("BOOT");exit(0);
}
int main(int argc,char **argv){
    slot=atoi(argv[1]);
    memset(flash,0x55,sizeof flash);
    uint32_t version=0x10000;
    memcpy(flash+OTA_IMAGE+12,&version,4);
    assert(fread(update_key,1,32,stdin)==32);
    assert(fread(config.ssid,1,114,stdin)==114);
    assert(fread(lan_config.settings,1,13,stdin)==13);
    assert(fread(afo_config.ip,1,4,stdin)==4);
    assert(fread(dbg_cfg.host,1,4,stdin)==4);
    ota.enabled=ota_setup();assert(ota.enabled);
    assert(!fake_watchdog.load);
    now+=9000;
#ifdef M2W_SD_CONFIG
    ota_poll(&sta,1);
    assert(!ota.waiting);
#ifdef M2W_FEEDS
    // Preview a real authenticated server offer before authorizing its digest.
    local_probe=1;
#else
    ota_allowed=1;
#endif
#endif
    for(;;){
        ota_poll(&sta,1);
#ifdef M2W_FEEDS
        if(local_probe==2){
            assert(!ota.size && !ota.waiting && flash[ota.dest]==0x55);
            ota_poll(&sta,1);
            assert(!ota.size && !ota.waiting);
            local_probe=3;ota.check_at=now;
            continue;
        }
#endif
        if(!ota.waiting){
            assert(!ota.size && flash[ota.dest]==255);
            puts("ABORT");return 0;
        }
        if(ota.sent!=now){now+=1;continue;}
        assert(fread(&msg.tot_len,1,4,stdin)==4);
        if(msg.tot_len==0){now+=360;continue;}
        if(msg.tot_len==1){desired=1;continue;}
        if(msg.tot_len==2){flash[ota.dest+4100]^=1;now+=360;continue;}
        assert(msg.tot_len<=sizeof msg.buf && fread(msg.buf,1,msg.tot_len,stdin)==msg.tot_len);
        ota_rx(NULL,&pcb,&msg,&dbg.host,DBG_PORT);
        now++;
    }
}
