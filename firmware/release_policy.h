#pragma once
// A publisher is a signing key and a signed channel number, never a URL or display name.
typedef struct {uint8_t bytes[16];} publisher_id;
typedef struct {publisher_id id;uint32_t first,until;} version_range;
typedef struct {uint32_t protocol,channel;version_range accepts[4];} release_rules;
typedef struct {uint8_t pub[65],pad[3];release_rules rules;} release_owner;
typedef struct {publisher_id id;uint32_t generation,version;uint8_t hash[32],declaration[16];} release_stamp;
typedef struct {
    release_owner fw,loader,pair;
    release_stamp history[2][16]; // Independent firmware and loader replay floors.
    publisher_id attempt;
    uint8_t selected[32]; // Exact signed loader descriptor selected by an explicit install.
} release_book;
_Static_assert(sizeof(release_rules)==104 && sizeof(release_book)<=3072,"policy storage");
static release_book installed;
static release_owner offer_fw,offer_ld;
static int id_equal(publisher_id a,publisher_id b){return !memcmp(&a,&b,sizeof a);}
static publisher_id publisher(const release_owner *o){
    uint8_t input[69],hash[32];publisher_id id;
    memcpy(input,o->pub[0]?o->pub:feed_key,65);
    memcpy(input+65,&o->rules.channel,4);
    if(mbedtls_sha256(input,sizeof input,hash,0))memset(hash,0,sizeof hash);
    memcpy(&id,hash,sizeof id);return id;
}
static int same_owner(const release_owner *a,const release_owner *b){
    return id_equal(publisher(a),publisher(b));
}
static void publisher_text(char out[33],const release_owner *o){
    publisher_id id=publisher(o);
    for(unsigned i=0;i<16;i++)snprintf(out+2*i,3,"%02x",id.bytes[i]);
}
static int range_valid(const version_range *r){
    return r->first && (!r->until || r->until>r->first) && !id_equal(r->id,(publisher_id){0});
}
static int range_match(const version_range *r,publisher_id id,unsigned v){
    return range_valid(r) && id_equal(r->id,id) && v>=r->first && (!r->until || v<r->until);
}
static int rules_valid(const release_rules *r){
    if(r->protocol!=1 || !r->accepts[0].first)return 0;
    int ended=0;
    for(unsigned i=0;i<4;i++){
        const version_range *a=r->accepts+i;
        if(!memcmp(a,&(version_range){0},sizeof *a))ended=1;
        else if(ended || !range_valid(a))return 0;
    }
    return 1;
}
static int accepts(const release_owner *o,const release_owner *dep,unsigned version){
    if(!o->rules.protocol)return same_owner(dep,&(release_owner){0});
    publisher_id id=publisher(dep);
    for(unsigned i=0;i<4;i++)if(range_match(o->rules.accepts+i,id,version))return 1;
    return 0;
}
// A signed declaration names a complete combination. Never mix halves of alternatives.
typedef struct {
    uint8_t magic[8];uint32_t version,protocol;
    struct {version_range fw,loader;} rows[4];
} patch_rules;
static int patch_accepts(const patch_rules *p,unsigned fw,unsigned origin,unsigned boot,unsigned stored){
    if(memcmp(p->magic,"M2WREQ01",8) || !p->version || p->protocol!=1 ||
       !boot || (origin!=1 && origin!=2) || (origin==2 && stored!=boot))return 0;
    publisher_id f=publisher(&installed.fw);
    publisher_id l=publisher(origin==2?&installed.loader:&(release_owner){0});
    int ok=0,ended=0;
    for(unsigned i=0;i<4;i++){
        const version_range *a=&p->rows[i].fw,*b=&p->rows[i].loader;
        if(!memcmp(a,&(version_range){0},sizeof *a) && !memcmp(b,&(version_range){0},sizeof *b)){ended=1;continue;}
        if(ended || !range_valid(a) || !range_valid(b))return 0;
        ok|=range_match(a,f,fw) && range_match(b,l,boot);
    }
    return ok;
}
static release_stamp *stamp_for(release_book *book,int loader,const release_owner *owner){
    publisher_id id=publisher(owner);
    if(id_equal(id,(publisher_id){0}))return NULL;
    for(unsigned i=0;i<16;i++){
        release_stamp *r=&book->history[loader][i];
        if(!r->generation || id_equal(r->id,id))return r;
    }
    return NULL;
}
// Include the signed dependency policy in the generation identity. Compare
// unsigned descriptors so re-signing identical bytes cannot create a conflict.
static int declaration_ok(release_book *book,int loader,const release_owner *o,uint32_t generation,
                          const void *descriptor,size_t size,int store){
    release_stamp *s=stamp_for(book,loader,o);
    uint8_t hash[32];mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);
    int ok=s && !mbedtls_sha256_starts(&ctx,0) && !mbedtls_sha256_update(&ctx,descriptor,size) &&
        !mbedtls_sha256_update(&ctx,(const uint8_t*)&o->rules,sizeof o->rules) &&
        !mbedtls_sha256_finish(&ctx,hash);
    mbedtls_sha256_free(&ctx);
    if(!ok)return 0;
    if(store)memcpy(s->declaration,hash,16);
    return s->generation!=generation || !memcmp(s->declaration,(uint8_t[16]){0},16) ||
        !memcmp(s->declaration,hash,16);
}
static const char *release_check(int loader,const release_owner *o,uint32_t generation,
                                 uint32_t version,int rollback,const uint8_t hash[32]){
    const release_stamp *s=stamp_for(&installed,loader,o);
    if(!s)return "Publisher history full";
    if(s->generation>generation)return "Older signed channel. No update needed.";
    if(s->generation==generation && (s->version!=version || memcmp(s->hash,hash,32)))return "Conflicting generation";
    if(s->version>version && !rollback)return "Older version, no rollback requested";
    if(s->version==version && memcmp(s->hash,hash,32))return "Version content changed";
    return NULL;
}
static int remember(release_book *book,int loader,const release_owner *o,uint32_t generation,
                    uint32_t version,const uint8_t hash[32]){
    release_stamp *s=stamp_for(book,loader,o);
    if(!s)return 0;
    *s=(release_stamp){.id=publisher(o),.generation=generation,.version=version};
    memcpy(s->hash,hash,32);
    if(loader)book->loader=*o;else book->fw=*o;
    return 1;
}
