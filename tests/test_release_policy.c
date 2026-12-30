// End-to-end fixture using two independent signing keys. Simulated flash and network only.
#define PAIR_TEST
#define M2W_FEED_RELEASE 0x81010057u
#define main unused_main
#include "test_device_feed.c"
#undef main

static void read_key(const char *path,source_item *s){
    FILE *f=fopen(path,"rb");assert(f && fread(s->key,1,130,f)==130);fclose(f);
    s->enabled=1;strcpy(s->name,path);strcpy(s->url,"http://lab/");
}
static void serve(int job,const char *name,int flip){
    assert(gh.job==job && receive_text("HTTP/1.0 200 OK\r\n\r\n",1));
    FILE *f=fopen(name,"rb");assert(f);
    unsigned pos=0;
    for(int ch;(ch=fgetc(f))!=EOF;pos++){
        uint8_t b=ch^(flip==(int)pos);
        assert(feed_data(&b,1));
    }
    fclose(f);gh.eof=true;assert(feed_finished());feed_complete();
}
static void disc(int expect,int flip){
    disc_status=0;
    feed_begin(DISC_PATCH,false);
    serve(DISC_PATCH,"patch.bin",flip);
    assert((disc_status==1)==expect);
}
int main(void){
    memset(flash,255,sizeof flash);feed_restore();
    ota.enabled=1;ota.dest=0x280000;ota.version=0x10000;
    selected_source=1;sources.count=3;
    source_item *f=sources.items+1,*l=sources.items+2;
    read_key("fw",f);read_key("ld",l);
    source_list candidate=sources;
    assert(!discover_source("ftp://example.com/"));
    assert(discover_source("http://lab:8080/sample/") && !strcmp(gh.target,"/sample/source.json"));
    assert(!discover_source("http://other/"));
    assert(receive_text("HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\n{}",1));
    feed_complete();assert(!strcmp(discovery,"{}") && !memcmp(&candidate,&sources,sizeof sources));
    strcpy(candidate.items[1].key,l->key);
    assert(!trust_changes(&candidate,"000") && trust_changes(&candidate,"010"));
    memset(candidate.items[1].key,'0',130);
    assert(!trust_changes(&candidate,"010"));
    f->automatic=18;l->automatic=18; // explicitly patch only
    strcpy(l->url,"http://other/");
    feed_begin(FEED_CHECK,false);serve(FEED_CHECK,"device.txt",-1);
    assert(!feed_offer && strstr(feed_status,"permission"));
    f->automatic=30;
    feeds.seen.generation=100;
    feed_begin(FEED_CHECK,false);serve(FEED_CHECK,"device.txt",12);
    assert(!feed_offer && strstr(feed_status,"Signature"));
    feed_begin(FEED_CHECK,true);serve(FEED_CHECK,"device.txt",-1);
    assert(!gh.job); // no automatic publisher switches
    feed_begin(FEED_CHECK,false);serve(FEED_CHECK,"device.txt",-1);
    assert(feed_offer && manual_entry.generation==1 && feed_fw_available(&manual_entry));
    start_firmware(&manual_entry,false);serve(LD_CHECK,"loader.idx",-1);
    assert(!gh.job && !ld_staging); // other key has no loader grant
    l->automatic=20;
    start_firmware(&manual_entry,false);serve(LD_CHECK,"loader.idx",211);
    assert(!gh.job && !ld_staging);
    gh.review=true;feed_begin(FEED_CHECK,false);serve(FEED_CHECK,"device.txt",-1);
    assert(gh.review && !feed_offer && gh.job==LD_CHECK);
    serve(LD_CHECK,"loader.idx",-1);
    assert(!gh.job && feed_offer && !ld_staging && !feed_addr);
    start_firmware(&manual_entry,false);serve(LD_CHECK,"loader.idx",-1);
    assert(gh.job==LD_INSTALL);
    serve(LD_INSTALL,"loader.lz4",-1);
    assert(gh.job==FEED_FW && !ld_available);
    if(!setjmp(reboot)){serve(FEED_FW,"application.bin",-1);abort();}
    assert(notices==1);
    memset(&gh,0,sizeof gh);memset(&feeds,0,sizeof feeds);
    memset(&offer_ld,0,sizeof offer_ld);memset(&offer_fw,0,sizeof offer_fw);
    ld_staging=0;ota.version++;feed_restore();ld_restore();
    ld_select_pair(ota.dest,ota.version,1,M2W_FEED_RELEASE);
    assert(ld_available && ld_pair_valid && ld_active.release==0x810203ffu);
    assert(!same_owner(&installed.fw,&installed.loader));
    assert(declaration_ok(&installed,0,&installed.fw,1,&feeds.seen,sizeof feeds.seen,0));
    release_owner changed=installed.fw;
    changed.rules.accepts[0].first++;
    assert(!declaration_ok(&installed,0,&changed,1,&feeds.seen,sizeof feeds.seen,0));
    assert(ld_matches(&installed.fw,M2W_FEED_RELEASE,&installed.loader,&ld_active));
    assert(!ld_matches(&installed.fw,0x820000ff,&installed.loader,&ld_active));
    assert(release_check(0,&installed.fw,0,1,0,feeds.seen.hash));
    assert(!release_check(0,&installed.loader,1,1,0,feeds.seen.hash));
    disc(1,-1);disc(0,90);
    release_owner original=installed.loader;
    installed.loader=(release_owner){0};
    disc(0,-1); // valid firmware and loader halves, but in different rows
    installed.loader=original;
    installed.fw.rules.channel++;
    disc(0,-1);
    assert(feed_recover(ota.version-1));
    assert(!installed.fw.rules.protocol && !installed.loader.rules.protocol);
    puts("Independent publishers, permission gates, channel isolation, signed pair, cold boot, exact patch combinations and rollback passed");
}
