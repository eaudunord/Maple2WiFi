// Run in the fixture directory with a scratch copy of firmware headers and
// the fixture public key. Only the transport and physical device are mocked.
#define PAIR_TEST
#define M2W_FEED_RELEASE 5
#define main unused_feed_main
#include "test_device_feed.c"
#undef main

static void response(unsigned job,const char *file,int corrupt){
    assert(gh.job==job);
    assert(receive_text("HTTP/1.1 200 OK\r\n\r\n",1));
    FILE *f=fopen(file,"rb");assert(f);
    uint8_t buf[1109];size_t n;
    while((n=fread(buf,1,sizeof buf,f))){
        if(corrupt){buf[n-1]^=1;corrupt=0;}
        assert(feed_data(buf,n));
    }
    fclose(f);gh.eof=true;
    assert(feed_finished());feed_complete();
}
static void check_pair(int automatic,unsigned dest,int bad){
    notices=0;memset(flash,255,sizeof flash);memset(&gh,0,sizeof gh);
    memset(&feeds,0,sizeof feeds);feed_addr=0;feed_restore();
    selected_source=0;
    if(!automatic){
        sources.items[0].official=0;
        strcpy(sources.items[0].url,"http://example.local:8080/feed/");
    }else sources.items[0].automatic=1;
    feeds.seen.generation=5;
    assert(feed_save(feeds,NULL));ld_restore();
    ota.enabled=1;ota.version=0x10000;ota.dest=dest;
    feed_begin(FEED_CHECK,automatic);response(FEED_CHECK,"device.txt",0);
    if(!automatic){
        assert(feed_offer && !gh.job && fw_choices[0].minimum_loader==2);
        start_firmware(fw_choices,false);
    }
    if(!gh.pair)fprintf(stderr,"Check failed %s auto=%d case=%d\n",feed_status,automatic,bad);
    assert(gh.pair && gh.automatic==automatic);
    assert(strstr(gh.target,automatic?"/refs/tags/pair-test/loader/loader.idx":"/feed/loader/loader.idx"));
    response(LD_CHECK,"loader.idx",bad==1);
    if(bad==1){assert(!gh.job && !ld_available);return;}
    assert(gh.pair && gh.automatic==automatic);
    response(LD_INSTALL,"loader.lz4",bad==2);
    if(bad==2){assert(!gh.job && !ld_available);return;}
    assert(!notices);
    assert(gh.job==FEED_FW && gh.automatic==automatic && !ld_available);
    assert(strstr(gh.target,automatic?"/refs/tags/pair-test/firmware/":"/feed/firmware/"));
    if(bad==5)fw_target.minimum_loader=1;
    if(bad==4)flash[ld_offset(ld_dest[1])+256]^=1;
    if(!setjmp(reboot)){
        response(FEED_FW,"application.bin",bad==3);
        assert(!notices && bad && !gh.job && little(flash+dest)==UINT32_MAX);
        return;
    }
    assert(notices==!automatic);
    assert(!bad && feeds.trial==0x10001 && feeds.attempt==6);
    ld_restore();ld_select_pair(dest,feeds.trial,2,6);
    assert(ld_pair_valid && ld_available && ld_active.min_fw==6);
    assert(!feed_recover(feeds.trial));
    assert(feed_recover(0x10000) && feeds.seen.generation==5 && feeds.attempt==6);
    memset(&gh,0,sizeof gh);
    feed_begin(FEED_CHECK,true);response(FEED_CHECK,"device.txt",0);
    assert(!gh.job);
}
int main(void){
    for(int bad=0;bad<=5;bad++){
        check_pair(1,0x280000,bad);
        check_pair(0,8192,bad);
    }
    puts("Paired signed automatic and manual updates, rejection, rollback and retry suppression passed");
}
