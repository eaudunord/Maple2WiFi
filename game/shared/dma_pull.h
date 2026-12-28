#ifdef M2W_FINAL_CLOSE
static __attribute__((noinline)) void swap_words(volatile uint32_t *p,unsigned n){
    while(n--){*p=__builtin_bswap32(*p);p++;}
}
#endif
static int failed __attribute__((section(".data")))=0;
static uint32_t wire_order(uint32_t v,int swap){return swap?__builtin_bswap32(v):v;}
static const volatile uint32_t *fetch(unsigned index,unsigned hash){
    if(failed)return 0;
    int swap=!(MAPLE(0xe8)&1);
    volatile uint32_t *q=REQUEST,*r=RESPONSE;
    unsigned len=3,tag=0x50533031,control=index;
#ifdef M2W_FINAL_CLOSE
    if(index==~0u){
        // Native CLOSE, with the DTE session and sequence in hash.
        len=2;tag=hash;control=0x03000001;
    }
#endif
    q[0]=0x80030000|len; q[1]=(uint32_t)r&0x0fffffff;
#ifdef M2W_FINAL_CLOSE
    q[2]=(len<<24)|0xc0e080;q[3]=tag;q[4]=control;q[5]=hash;
    if(swap)swap_words(q+2,4);
#else
    q[2]=wire_order((len<<24)|0xc0e080,swap); q[3]=wire_order(tag,swap);
    q[4]=wire_order(control,swap); q[5]=wire_order(hash,swap);
#endif
    r[0]=~0u;
    MAPLE(4)=(uint32_t)q&0x0fffffff;
    MAPLE(0x18)=1;
    for(unsigned timeout=2000000;MAPLE(0x18)&1;){
        if(!--timeout){failed=1;return 0;}
    }
#ifdef M2W_FINAL_CLOSE
    // This scratch buffer is reserved for the largest reply.
    if(swap)swap_words(r,52);
    if(len==2)return r[0]==0x02e0c081 && r[1]==tag && r[2]==control?r:0;
    if(r[0]!=0x33e0c081)return 0;
#else
    if(wire_order(r[0],swap)!=0x33e0c081)return 0;
    if(swap)for(unsigned i=0;i<52;i++)r[i]=__builtin_bswap32(r[i]);
#endif
    return r;
}
#ifdef M2W_FINAL_CLOSE
// Last resort at an executable handoff, with exclusive idle DMA. Only one
// exchange can be outstanding. If its ACK was unread, the next key wins.
static inline void final_close(void){
    if(!state)return;
    state=0;
    for(U i=6;i;i--)
        if(fetch(~0u,(session<<16)|((seq+(i&1))&65535)))break;
}
#endif
