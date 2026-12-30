// The 255 Maple words include two transport words and up to 253 payload words.
#pragma once
#include <stdint.h>
#define BULK_MIN 128u
#define BULK_MAX 1012u
#define BULK_DEFAULT 512u
typedef struct {uint8_t default_words,max_words,locked;} bulk_config;
static inline int bulk_valid(unsigned n){
    return n>=BULK_MIN && n<=BULK_MAX && !(n&3);
}
static inline unsigned bulk_default(bulk_config c){
    return c.default_words?4u*c.default_words:BULK_DEFAULT;
}
static inline unsigned bulk_limit(bulk_config c){
    return c.max_words?4u*c.max_words:BULK_MAX;
}
static inline unsigned bulk_grant(bulk_config c,unsigned request){
    if(!request || c.locked)return bulk_default(c);
    return request>bulk_limit(c)?bulk_limit(c):request;
}
static inline unsigned bulk_decimal(const char *s){
    unsigned n=0;
    for(;*s;s++){
        if(*s<'0' || *s>'9' || n>101)return 0;
        n=n*10+(*s-'0');
    }
    return n;
}
static inline int bulk_parse(bulk_config *out,const char *def,const char *max,const char *allow){
    unsigned d=bulk_decimal(def),m=bulk_decimal(max);
    if(!bulk_valid(d) || !bulk_valid(m) || d>m ||
       (*allow!='0' && *allow!='1') || allow[1])return 0;
    *out=(bulk_config){d/4,m/4,*allow=='0'};
    return 1;
}
