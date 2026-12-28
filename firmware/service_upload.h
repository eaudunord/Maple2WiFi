#pragma once
// Only available on the temporary setup AP. Each block authenticates its
// offset and total length under a key unique to the displayed AP session.
static struct {
    uint8_t *data;
    unsigned length,used;
    char pass[15];
} upload;
static void upload_reset(void){
    if(upload.data){
        mbedtls_platform_zeroize(upload.data,upload.length);
        free(upload.data);
    }
    mbedtls_platform_zeroize(&upload,sizeof upload);
}
static int upload_accept(const char *hex,const char *pin){
    uint8_t msg[8+12+448+16],block[448],key[32];
    size_t n=strlen(hex);
    if(!upload.pass[0] || n%2 || n>2*sizeof msg || n<=72)return 0;
    n/=2;
    for(unsigned i=0;i<n;i++){
        int a=sd_hex(hex[2*i]),b=sd_hex(hex[2*i+1]);
        if(a<0 || b<0)return 0;
        msg[i]=a*16+b;
    }
    unsigned offset=little(msg),total=little(msg+4),len=n-36;
    if(total<sizeof(service_config) || total>sizeof(service_config)+SERVICE_LIMIT ||
       offset>total-len || len>total || (offset && (!upload.data ||
       total!=upload.length || offset!=upload.used)))return 0;
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int ok=!mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
        (uint8_t*)upload.pass,14,(uint8_t*)pin,strlen(pin),key) &&
        !mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256) &&
        !mbedtls_gcm_auth_decrypt(&ctx,len,msg+8,12,msg,8,msg+n-16,16,msg+20,block);
    mbedtls_gcm_free(&ctx);
    mbedtls_platform_zeroize(key,sizeof key);
    if(ok && !offset){
        if(upload.data){
            mbedtls_platform_zeroize(upload.data,upload.length);
            free(upload.data);
        }
        upload.length=total;upload.used=0;
        upload.data=malloc(total);ok=upload.data!=NULL;
    }
    if(ok){memcpy(upload.data+offset,block,len);upload.used+=len;}
    mbedtls_platform_zeroize(block,sizeof block);
    if(!ok)return 0;
    if(upload.used!=total)return 1;
    unsigned size;
    return service_valid((const service_config*)upload.data,&size) &&
        size+sizeof(service_config)==total?2:0;
}
static const char *upload_commit(void){
    uint8_t key[32];
    int ok=upload.data && upload.used==upload.length && sd_device_key(key) &&
        service_save((const service_config*)upload.data,upload.data+sizeof(service_config),
                     upload.length-sizeof(service_config),key);
    mbedtls_platform_zeroize(key,sizeof key);
    return ok?NULL:"SERVICE WRITE ERROR";
}
