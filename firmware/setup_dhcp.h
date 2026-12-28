#pragma once
// Private setup AP only. Four leases live for the session. No DNS interception.
static const uint8_t web_ap_ip[]={192,168,4,1};
static int web_offer(uint8_t *b,unsigned n,uint8_t clients[4][6]){
    if(n<241 || memcmp(b,"\1\1\6",3) || memcmp(b+236,"\x63\x82\x53\x63",4))return 0;
    unsigned type=0;
    const uint8_t *want=NULL;
    for(unsigned i=240;i<n;){
        unsigned k=b[i++];
        if(!k)continue;
        if(k==255)break;
        if(i>=n)return 0;
        unsigned len=b[i++];
        if(len>n-i)return 0;
        if(k==53 && len==1)type=b[i];
        if(k==54 && (len!=4 || memcmp(b+i,web_ap_ip,4)))return 0;
        if(k==50 && len==4)want=b+i;
        i+=len;
    }
    if(type!=1 && type!=3)return 0;
    static const uint8_t empty[6]={0};
    if(!memcmp(b+28,empty,6))return 0;
    int slot=0;
    while(slot<4 && memcmp(clients[slot],empty,6) && memcmp(clients[slot],b+28,6))slot++;
    if(slot==4)return 0;
    uint8_t addr[]={192,168,4,2+slot};
    if(type==3 && want && memcmp(want,addr,4))return 0;
    memcpy(clients[slot],b+28,6);
    b[0]=2;memset(b+12,0,16);memcpy(b+16,addr,4);memcpy(b+20,web_ap_ip,4);
    memset(b+44,0,192);memset(b+240,0,60);
    uint8_t options[]={53,1,type==1?2:5,54,4,192,168,4,1,51,4,0,0,2,88,
        1,4,255,255,255,0,3,4,192,168,4,1,255};
    memcpy(b+240,options,sizeof options);return 300;
}
