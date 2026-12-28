// RES1 follows CAT1 in the paired bundle. Only the directory and one
// response page are staged separately from the final resident location.
#pragma once
static uint8_t resident_dir[1536];
static int resident_read(uint8_t *dst,unsigned off,unsigned size,unsigned status){
    if(off<9216 || off>=32768 || size>32768-off)return 0;
    while(size){
        unsigned pos=off-9216,page=11+pos/192,skip=pos%192;
        int ok=0;
        for(unsigned i=0;i<4 && !ok;i++)ok=command(page,catalog_ticket);
        if(!ok || (response[3]&255)!=status)return 0;
        unsigned n=192-skip;
        if(size<n)n=size;
        for(unsigned i=0;i<n;i++){
            unsigned j=skip+i;
            dst[i]=(uint8_t)(response[4+j/4]>>(24-8*(j%4)));
        }
        size-=n;off+=n;dst+=n;
    }
    return 1;
}
static int resident_choices(const uint8_t **rows,unsigned ip,unsigned size,unsigned hash,
                            unsigned original,unsigned status){
    uint8_t *d=resident_dir;
    if(!resident_read(d,9216,1536,status) || memcmp(d,"RES1",4) ||
       crc(d,1536)!=rd(catalog+32) || rd(d+4)>23 || rd(d+8)>32768 ||
       rd(d+8)<10752 || crc(d+16,1520)!=rd(d+12))return -1;
    int count=0;
    for(unsigned i=0;i<rd(d+4);i++){
        const uint8_t *p=d+16+64*i;
        if(rd(p)!=ip || rd(p+4)!=size || rd(p+8)!=hash)continue;
        unsigned key=rd(p+32),length=rd(p+24),off=rd(p+28),entry=rd(p+16);
        if(!key || key>3 || rows[key-1] || !length || length>5120 ||
           off<10752 || off>rd(d+8) || length>rd(d+8)-off || rd(p+12)!=original ||
           (entry&1) || entry-0x8c00c400u>=length || p[63])return -1;
        rows[key-1]=p;count++;
    }
    return count;
}
static int resident_install(uint8_t *image,const uint8_t *p,unsigned status){
    if(!p || rd(image+IP_SIZE+44)!=rd(p+12))return 0;
    uint8_t *slot=image+0x4400;
    for(unsigned i=0;i<5120;i++)if(slot[i])return 0;
    unsigned length=rd(p+24);
    if(!length || length>5120 || !resident_read(slot,rd(p+28),length,status) ||
       crc(slot,length)!=rd(p+20))return 0;
    wr(image+IP_SIZE+44,rd(p+16));
    return 1;
}
