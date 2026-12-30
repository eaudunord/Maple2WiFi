// Frozen v1 wire format. Both CPUs use little endian for the 192-byte payload.
// Only the Maple command, page and ticket are network-order words.
#pragma once
#include <stdint.h>
#include <string.h>
#define LD_PAGE 192u
#define LD_BULK 1012u // LD02 compressed bytes per response, independent of flash geometry
#define LD_SECTOR_DATA (20u*LD_PAGE)
#define LD_FLASH_PAGES 44u
#define LD_PACKED_LIMIT (LD_FLASH_PAGES*LD_SECTOR_DATA)
#define LD_IMAGE_LIMIT (1024u*1024u)
#define LD_MODE_TAG "M2WMODE1"
typedef struct {
    uint8_t magic[8];
    uint32_t generation,release,rollback,packed,size,mode;
    uint8_t packed_sha[32],image_sha[32];
    uint32_t min_fw;
    uint8_t reserved[28],signature[64];
} loader_manifest;
_Static_assert(sizeof(loader_manifest)==LD_PAGE,"loader descriptor");
static inline int loader_shape(const loader_manifest *h){
    const uint8_t zero[32]={0};
    return !memcmp(h->magic,"M2WLD001",8) && h->generation && h->release &&
        h->rollback<=1 && h->packed && h->packed<=LD_PACKED_LIMIT &&
        h->size>=1024 && h->size<=LD_IMAGE_LIMIT && !(h->size&3) &&
        !(h->mode&3) && h->mode<=h->size-12 && !memcmp(h->reserved,zero,sizeof h->reserved);
}
