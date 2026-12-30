#pragma once
// Flycast DCNet PPP and TAP wire formats. The catalog keys identify the
// actual disc revision, not the mutable package name or its build hash.
static unsigned dcnet_port_for(const char *disc,const char *number){
    if(disc){
        if(!strcmp(disc,"113ea59df21a7541") ||   // Power Smash HDR-0113
           !strcmp(disc,"27db3c778f0de8b8") ||   // Pro Yakyuu HDR-0091
           !strcmp(disc,"4c690ff4fddb4591"))     // Virtual On HDR-0040
            return 7656;
        return 7654;
    }
    return strstr(number,"5360010")?7656:7654;
}
static unsigned dcnet_modem_port(const char *number){
    const char *disc=NULL;
#ifdef M2W_UPDATE
    if(package_state==PKG_READY && package_progress==2 && build_report.source &&
       build_report.prior!=active)disc=build_report.disc;
#endif
    return dcnet_port_for(disc,number);
}
static void tunnel_stop(void);
// Leave escape candidates in the ring until complete. Never match modem
// commands inside a PPP frame or examine ordinary raw game tunnels.
static void dcnet_serial(uint32_t now){
    struct tcp_pcb *p=tunnel.pcb;
    stream_credit(p,0);
    unsigned tail=up.tail,n=used(&up);
    if(!n)return;
    if(tunnel.boundary && up.data[tail&(CAP-1)]=='+'){
        escape_pos=0;
        for(unsigned i=0;i<n && i<24;i++){
            if(hangup_byte(up.data[(tail+i)&(CAP-1)],now)){
                up.tail=tail+i+1;
                dbg_event("DCNET_HANGUP",&tunnel.target,tunnel.port,active,0,0,0);
                tunnel_stop();modem_idle=true;answer("OK\r\n");return;
            }
            if(escape_pos==8)break;
        }
        if(escape_pos!=8 && n<24 && closed_token!=active){
            if(!tunnel.candidate)tunnel.candidate=now;
            unsigned age=now-tunnel.candidate;
            if(age>=1000000 && escape_pos==3 && !escape_ack){
                answer("OK\r\n");escape_ack=true;
            }
            if(age<4000000)return;
        }
    }
    tunnel.candidate=0;escape_ack=false;
    unsigned pos=tail&(CAP-1);
    if(n>CAP-pos)n=CAP-pos;
    if(n>tcp_sndbuf(p))n=tcp_sndbuf(p);
    for(unsigned i=1;i<n;i++){
        if(up.data[pos+i-1]==0x7e && up.data[pos+i]=='+'){n=i;break;}
    }
    if(n && tcp_write(p,up.data+pos,n,TCP_WRITE_FLAG_COPY)==ERR_OK){
        tunnel.boundary=up.data[pos+n-1]==0x7e;
        up.tail=tail+n;tcp_output(p);
    }else stream_tx_busy++;
}
#ifdef M2W_BBA
// Only the record length changes endian. The optional trace observes copies
// after forwarding and never decides whether to accept a frame.
static struct {
    unsigned count,end;
    bool request,pending;
    uint8_t xid[4],client[6];
} tap_trace;
static unsigned tap_word(const uint8_t *p){return 256u*p[0]+p[1];}
static void tap_observe(const uint8_t *f,unsigned n,bool rx){
    if(tap_trace.count>=32 || (!log_card && ip_addr_isany(&dbg.host)) || n<14)return;
    const char *kind=rx?"TAP_RX":"TAP_TX";
    unsigned type=tap_word(f+12),msg=0,match=0;
    if(type==0x806)kind=rx?"TAP_ARP_RX":"TAP_ARP_TX";
    if(type==0x800 && n>=34 && (f[14]>>4)==4 && f[23]==17 && !(tap_word(f+20)&0x3fff)){
        unsigned h=(f[14]&15)*4,iplen=tap_word(f+16);
        if(h>=20 && iplen>=h+8 && iplen<=n-14){
            const uint8_t *u=f+14+h;
            unsigned src=tap_word(u),dst=tap_word(u+2),len=tap_word(u+4);
            if(src==53 || dst==53)kind=rx?"TAP_DNS_RX":"TAP_DNS_TX";
            if((src==67 && dst==68) || (src==68 && dst==67)){
                kind=rx?"TAP_DHCP_RX":"TAP_DHCP_TX";
                const uint8_t *b=u+8;
                if(len>=248 && len<=iplen-h && !memcmp(b+236,"\x63\x82\x53\x63",4)){
                    if(!rx){
                        memcpy(tap_trace.xid,b+4,4);memcpy(tap_trace.client,b+28,6);
                        tap_trace.request=true;
                    }else if(tap_trace.request){
                        match=(!memcmp(tap_trace.xid,b+4,4)?1:0) |
                              (!memcmp(tap_trace.client,b+28,6)?2:0);
                    }
                    for(unsigned i=240;i<len-8;){
                        unsigned opt=b[i++];
                        if(!opt)continue;
                        if(opt==255 || i==len-8)break;
                        unsigned size=b[i++];
                        if(size>len-8-i)break;
                        if(opt==53 && size==1){msg=b[i];break;}
                        i+=size;
                    }
                }
                if(rx){tap_trace.end=down.head;tap_trace.pending=true;}
            }
        }
    }
    tap_trace.count++;
    dbg_event(kind,&tunnel.target,tunnel.port,active,match,n,msg);
}
static uint8_t tap_frame[1516];
static unsigned tap_used;
static err_t tap_receive(struct tcp_pcb *pcb,struct pbuf *b){
    if(b->tot_len+tap_used>CAP-used(&down)){stream_rx_busy++;return ERR_MEM;}
    unsigned pos=0;
    while(pos<b->tot_len){
        unsigned target=tap_used<2?2:2+tap_frame[0]+256u*tap_frame[1];
        unsigned n=target-tap_used;
        if(n>b->tot_len-pos)n=b->tot_len-pos;
        pbuf_copy_partial(b,tap_frame+tap_used,n,pos);tap_used+=n;pos+=n;
        if(tap_used>=2){
            unsigned length=tap_frame[0]+256u*tap_frame[1];
            if(length<14 || length>1514){
                dbg_event("DCNET_BAD_FRAME",&tunnel.target,7655,active,0,length,-1);
                pbuf_free(b);tcp_abort(pcb);return ERR_ABRT;
            }
            if(tap_used==length+2){
                tap_frame[0]=length>>8;tap_frame[1]=length;
                put(&down,tap_frame,tap_used);tap_used=0;
                tap_observe(tap_frame+2,length,true);
            }
        }
    }
    uncredited+=b->tot_len;pbuf_free(b);return ERR_OK;
}
static void tap_pump(void){
    struct tcp_pcb *p=tunnel.pcb;
    stream_credit(p,tap_used);
    if(tap_trace.pending && down.tail-tap_trace.end<CAP){
        tap_trace.pending=false;
        if(closed_token!=active && desired==active)
            dbg_event("TAP_DHCP_DRAIN",&tunnel.target,tunnel.port,active,0,0,0);
    }
    // One whole frame per tcp_write. Keep the tail unchanged if lwIP is full.
    for(unsigned i=0;i<4;i++){
        unsigned tail=up.tail,n=used(&up);
        if(!n)break;
        unsigned size=n<2?0:256u*up.data[tail&(CAP-1)]+up.data[(tail+1)&(CAP-1)];
        if(n<2 || n<size+2){
            if(closed_token==active && n==used(&up))up.tail=tail+n;
            if(n<2 || size<=1514)break;
        }
        if(size<14 || size>1514){
            dbg_event("DCNET_BAD_FRAME",&tunnel.target,7655,active,0,size,-2);
            up.tail=up.head;disconnect_session(active);return;
        }
        if(size+2>tcp_sndbuf(p)){stream_tx_busy++;break;}
        static uint8_t packet[1516];
        packet[0]=size;packet[1]=size>>8;
        unsigned start=(tail+2)&(CAP-1),first=CAP-start;
        if(first>size)first=size;
        memcpy(packet+2,up.data+start,first);
        if(first<size)memcpy(packet+2+first,up.data,size-first);
        if(tcp_write(p,packet,size+2,TCP_WRITE_FLAG_COPY)!=ERR_OK){stream_tx_busy++;break;}
        up.tail=tail+size+2;
        tcp_output(p);
        tap_observe(packet+2,size,false);
    }
}
#endif
