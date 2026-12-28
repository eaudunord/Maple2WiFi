// The boot selector and upload verifier must agree on the relocated image.
#pragma once
#include "stock_layout.h"
static const uint8_t dual_expected[32]={
        0xb2,0x03,0x3b,0x47,0x43,0x84,0x31,0x7b,0x3e,0x92,0x79,0xac,0x94,0x9f,0x8a,0xc1,
        0x5f,0x0b,0x23,0x24,0xa9,0xfc,0x50,0x4b,0x66,0xe7,0x84,0x54,0x81,0x3d,0xc0,0x03};
static bool dual_stock_ok(void){
    uint8_t digest[32];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    int ok=!mbedtls_sha256_starts(&ctx,0) &&
        !mbedtls_sha256_update(&ctx,cache_at(DUAL_STOCK),DUAL_BYTES) &&
        !mbedtls_sha256_finish(&ctx,digest) && !memcmp(dual_expected,digest,32);
    mbedtls_sha256_free(&ctx);
    return ok;
}
