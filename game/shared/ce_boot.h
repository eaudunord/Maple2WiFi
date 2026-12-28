#pragma once
extern uint32_t ce_record;

// KOS reads /cd via PIO. Locate the last OS sector for the final BIOS DMA.
// Only accept a single contiguous extent in the GD-ROM root directory.
static unsigned ce_last_fad(uint8_t *buf,unsigned n){
    if(cdrom_read_sectors(buf,45150+16,1)!=ERR_OK ||
       memcmp(buf,"\001CD001\001",7))return 0;
    unsigned root=rd(buf+158),size=rd(buf+166);
    if(root<45000 || root>549000 || size>1024*1024)return 0;
    for(unsigned off=0;off<size;off+=2048){
        if(cdrom_read_sectors(buf,root+150+off/2048,1)!=ERR_OK)return 0;
        for(unsigned j=0;j<2048 && buf[j];j+=buf[j]){
            const uint8_t *e=buf+j;
            if(e[0]<34 || j+e[0]>2048 || 33+e[32]>e[0])return 0;
            if((e[32]==12 || (e[32]==14 && !memcmp(e+45,";1",2))) &&
               !memcmp(e+33,"0WINCEOS.BIN",12) && rd(e+10)==n &&
               !(e[25]&0x82) && !e[1] && !e[26] && !e[27]){
                unsigned lba=rd(e+2);
                return lba>=45000 && lba<=550000-n/2048 ? lba+149+n/2048 : 0;
            }
        }
    }
    return 0;
}

static void ce_prepare(uint8_t *image,unsigned n){
    uint8_t *os=image+IP_SIZE;
    if(n<4096 || n%2048 || rd(os)!=0x1ad6 || rd(os+16)!=1 ||
       rd(os+20)!=0x0c010000 || rd(os+24)!=2048 ||
       rd(os+28)!=n-2048 || rd(os+32)!=0x0c010000)
        unsupported("Unsupported WinCE load record.");
    memcpy(image-2048,os,2048);
    // Early bootstrap versions (Rally) do not consume GDSTARD.
    int check=0;
    for(unsigned i=0;i+8<=IP_SIZE;i+=4)
        if(rd(image+i)==0x8ce01010 && rd(image+i+4)==0xa05f74f4)check=1;
    if(!check)return;
    unsigned fad=ce_last_fad(image-4096,n);
    if(!fad)unsupported("WinCE OS extent unavailable.");
    uintptr_t end=0x8c010000u+n-2048,addr=end-2048;
    // Borrow only a sector inside the disposable staging allocation.
    // Restore it before the package engine re-hashes the entire source.
    if(addr<(uintptr_t)image || end>(uintptr_t)(os+n-2048))
        unsupported("WinCE DMA outside staging area.");
    memcpy(image-4096,(void*)addr,2048);
    dcache_purge_range(addr,2048);
    int rc=cdrom_read_sectors_ex((void*)addr,fad,1,CDROM_READ_DMA);
    dcache_inval_range(addr,2048);
    if(rc!=ERR_OK || *(volatile uint32_t*)0xa05f74f4!=(end&0x1fffffffu) ||
       memcmp((void*)addr,os+n-2048,2048))
        unsupported("WinCE final GD DMA mismatch.");
    memcpy((void*)addr,image-4096,2048);
}
