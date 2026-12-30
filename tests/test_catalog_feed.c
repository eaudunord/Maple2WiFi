// Run actual signed catalog objects through the Pico and Dreamcast header checks.
#define PAIR_TEST
#define CATALOG_TEST
#define M2W_LOADER_BUS
#define M2W_FEED_RELEASE 2148073559u
#define M2W_MIN_LOADER 5
#define main unused_main
#include "test_device_feed.c"
#undef main
#define rd little
static void wr(uint8_t *p,unsigned n){memcpy(p,&n,4);}
#define package_header game_header
#include "../game/shared/package.h"
#undef package_header
static void take(void *p,unsigned n){assert(fread(p,1,n,stdin)==n);}
int main(void){
    memset(flash,255,sizeof flash);feed_restore();
    unsigned count=0,n,len,size;
    uint8_t raw[BUNDLE_SIZE],wire[BUNDLE_SIZE+272];
    ld_available=1;ld_active.release=5;
    while(fread(&n,1,4,stdin)==4){
        assert(n>128 && n<=sizeof raw);
        take(package_id,32);take(&size,4);take(raw,n);
        assert(cache_shape(raw,n) && game_header(raw,package_id,size));
        take(&len,4);assert((len==n+64 || len==n+272) && len<=sizeof wire);
        take(wire,len);
        source_item *s=sources.items;
        take(s->key,130);s->key[130]=0;
        s->official=!s->key[0];s->automatic=18;
        strcpy(s->url,"http://lab/");strcpy(disc_tag,"catalog");
        for(boot_source=1;boot_source<=2;boot_source++){
            uint8_t q[52]={12,192,224,128,'U','P','0','1'};
            ticket=98;result=1;package_state=PKG_IDLE;package_cursor=0;
            wr(q+8,__builtin_bswap32(256));wr(q+12,__builtin_bswap32(ticket));
            memcpy(q+16,raw+16,32);
            // The current bundled recovery copy can boot but cannot request a patch.
            if(boot_source==1){
                boot_release=4;
                assert(catalog_reply(q,52)[15]==2 && package_state==PKG_IDLE);
            }
            // Exercise the Pico loader and a compatible embedded copy.
            boot_release=5;
            assert(catalog_reply(q,52)[15]==0 && package_state==PKG_REQUEST);
            disc_status=0;feed_begin(DISC_PATCH,false);
            assert(gh.job==DISC_PATCH && receive_text("HTTP/1.0 200 OK\r\n\r\n",2));
            for(unsigned pos=0;pos<len;){
                unsigned chunk=pos<272?1:1379;
                if(chunk>len-pos)chunk=len-pos;
                assert(feed_data(wire+pos,chunk));pos+=chunk;
            }
            gh.eof=true;assert(feed_finished());feed_complete();
            assert(disc_status==1 && !memcmp(banks[current^1],raw,n));
            package_state=PKG_READY;
            assert(catalog_reply(q,52)[15]==1);
            q[0]=3;
            for(unsigned pos=0;pos<n;pos+=192){
                wr(q+8,__builtin_bswap32(257+pos/192));
                const uint8_t *page=catalog_reply(q,16);
                assert(page && !memcmp(page+16,raw+pos,n-pos<192?n-pos:192));
            }
            assert(policy_patch==(len==n+272));
            installed.fw.rules.channel=42;assert(!disc_policy_ok());installed.fw.rules.channel=0;
            installed.loader.rules.channel=42;
            assert(disc_policy_ok()==(boot_source==1));installed.loader.rules.channel=0;
        }
        count++;
    }
    assert(count && feof(stdin));
    printf("%u signed objects accepted by both Loader 5 paths with identical package bytes\n",count);
}
