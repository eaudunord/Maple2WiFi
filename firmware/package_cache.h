// Persistent GET3 cache. A package can span the end of the ring. Every
// sector has an ownership marker. Only the first sector publishes a record.
#pragma once
#define SERVICE_BASE (CACHE_END+3u*4096u)
#define SERVICE_SLOT (100u*1024u)
#define PACKAGE_BASE (SERVICE_BASE+2u*SERVICE_SLOT)
#ifdef M2W_DUAL_BOOT
#define PACKAGE_END 0x280000u
#else
#define PACKAGE_END PICO_FLASH_SIZE_BYTES
#endif
#define PACKAGE_SECTORS ((PACKAGE_END-PACKAGE_BASE)/4096u)
#define PACKAGE_DATA 4000u
_Static_assert(PACKAGE_END>=PACKAGE_BASE+20*4096u,"insufficient package storage");
typedef struct {
    uint8_t magic[8];
    uint32_t generation,bytes,index;
    uint8_t nonce[8],tag[32],id[32],reserved[4];
    uint8_t data[PACKAGE_DATA];
} package_sector;
_Static_assert(sizeof(package_sector)==4096,"package sector layout");
static unsigned package_off(unsigned i){
    return PACKAGE_BASE+(i%PACKAGE_SECTORS)*4096;
}
static const package_sector *package_at(unsigned i){
    return (const package_sector*)cache_at(package_off(i));
}
static unsigned package_pages(unsigned bytes){return (bytes+PACKAGE_DATA-1)/PACKAGE_DATA;}
static int package_header(const package_sector *p){
    return !memcmp(p->magic,"M2W-PKG1",8) && p->generation && p->bytes>128 &&
        p->bytes<=BUNDLE_SIZE && p->index<package_pages(p->bytes);
}
static int package_shape(const uint8_t *b,unsigned n){
    if(n<=128 || n>BUNDLE_SIZE || little(b+8)!=n || memcmp(b+16,package_id,32) ||
       little(b+4)<3988 || little(b+4)>6291456 || !b[80] || b[127])return 0;
    unsigned count=little(b+12);
    if(!memcmp(b,"MRL1",4))return n<=16512 && !(count&1) && count<n-128;
    if(memcmp(b,"MWP1",4) || !count)return 0;
    unsigned pos=128,end=0;
    while(count--){
        if(n-pos<8)return 0;
        unsigned off=little(b+pos),size=little(b+pos+4);
        pos+=8;
        if(!size || off<end || off>little(b+4) || size>little(b+4)-off || size>n-pos)return 0;
        pos+=size;end=off+size;
    }
    return pos==n;
}
// Compare in place on update so the VPN client need not yield another 32 KiB.
static int package_unpack(unsigned start,uint8_t *buf,const uint8_t *expected){
    if(expected && package_at(start)->bytes!=little(expected+8))return 0;
    const package_sector *h=package_at(start);
    unsigned bytes=h->bytes;
    if(buf)memset(buf,0,BUNDLE_SIZE);
    for(unsigned i=0,pos=0;pos<bytes;i++){
        const package_sector *p=package_at(start+i);
        if(!package_header(p) || p->index!=i || p->generation!=h->generation ||
           p->bytes!=bytes || memcmp(p->id,h->id,32) || memcmp(p->nonce,h->nonce,8))return 0;
        unsigned n=bytes-pos>PACKAGE_DATA?PACKAGE_DATA:bytes-pos;
        if(expected && memcmp(expected+pos,p->data,n))return 0;
        if(buf)memcpy(buf+pos,p->data,n);
        pos+=n;
    }
    const uint8_t *content=expected?expected:buf;
    return package_shape(content,bytes) && authenticate_kind(1,content,h->nonce,h->tag);
}
// Authentication is repeated on every restore with the active server key.
static int package_find(uint8_t *buf){
    uint32_t before=UINT32_MAX;
    for(;;){
        unsigned best=0,where=0;
        for(unsigned i=0;i<PACKAGE_SECTORS;i++){
            const package_sector *p=package_at(i);
            if(package_header(p) && !p->index && p->generation>best && p->generation<before &&
                !memcmp(p->id,package_id,32)){best=p->generation;where=i;}
        }
        if(!best)return -1;
        if(package_unpack(where,buf,NULL))return (int)where;
        before=best;
    }
}
static int package_blank(unsigned i){
    const uint8_t *p=cache_at(package_off(i));
    for(unsigned j=0;j<4096;j++)if(p[j]!=255)return 0;
    return 1;
}
static int package_store(const uint8_t *data,const uint8_t *nonce,const uint8_t *tag){
    unsigned bytes=little(data+8);
    if(!package_shape(data,bytes) || !authenticate_kind(1,data,nonce,tag))return 0;
    for(unsigned i=bytes;i<BUNDLE_SIZE;i++)if(data[i])return 0;
    int previous=-1;
    unsigned generation=0,cursor=0,need=package_pages(bytes);
    for(unsigned i=0;i<PACKAGE_SECTORS;i++){
        const package_sector *p=package_at(i);
        if(!package_header(p))continue;
        if(!p->index && !memcmp(p->id,package_id,32) &&
           (previous<0 || p->generation>package_at(previous)->generation))previous=(int)i;
        if(p->generation>generation){
            generation=p->generation;cursor=i+package_pages(p->bytes)-p->index;
        }
    }
    if(previous>=0 && package_unpack(previous,NULL,data))return 1;
    // Rotate through the pool, preserving the newest prior record until commit.
    unsigned span=0;
    for(unsigned j=0;j<PACKAGE_SECTORS+need-1;j++){
        unsigned idx=(cursor+j)%PACKAGE_SECTORS;
        const package_sector *p=package_at(idx);
        int protected=previous>=0 && (idx+PACKAGE_SECTORS-(unsigned)previous)%PACKAGE_SECTORS
            <package_pages(package_at(previous)->bytes);
        if(protected || (!package_header(p) && !package_blank(idx)))span=0;
        else if(++span==need){cursor+=j+1-need;break;}
    }
    if(span<need || generation>=UINT32_MAX-1)return 0;
    uint8_t *scratch=malloc(4096);
    if(!scratch)return 0;
    package_sector *s=(package_sector*)scratch;
    memset(s,0,sizeof *s);
    memcpy(s->magic,"M2W-PKG1",8);s->generation=generation+1;s->bytes=bytes;
    memcpy(s->nonce,nonce,8);memcpy(s->tag,tag,32);memcpy(s->id,package_id,32);
    int ok=1;
    for(unsigned k=need;k && ok;k--){
        s->index=k-1;
        unsigned pos=s->index*PACKAGE_DATA,off=package_off(cursor+s->index);
        unsigned n=bytes-pos>PACKAGE_DATA?PACKAGE_DATA:bytes-pos;
        memcpy(s->data,data+pos,n);
        ok=(package_blank(cursor+s->index) || cache_write(off,NULL,4096)) &&
            cache_write(off,scratch,(96+n+255)&~255u) && !memcmp(cache_at(off),scratch,96+n);
    }
    ok=ok && package_unpack(cursor,NULL,data);
    free(scratch);return ok;
}
