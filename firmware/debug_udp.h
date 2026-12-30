// Direct mode, opt-in LAN diagnostics. Paired updates use a separate PCB.
// Only core 0 accesses these counters. Network callbacks never send log packets.
#pragma once
#include <stdio.h>
#include "monitor.h"
#ifdef M2W_UPDATE
#include "patch_report.h"
#endif
#define DBG_PORT 47980
#ifdef M2W_LOG_SD
static int log_card;
static void sd_log_write(const char *,unsigned);
#else
#define log_card 0
#endif
static const volatile struct {char tag[16]; uint8_t host[4];}
    dbg_cfg={"MAPLE-DEBUG-01",{0}};
static struct {
    ip_addr_t host;
    struct udp_pcb *pcb;
    unsigned seq,tx,rx,raw,passed,drops,tcpdrop,lost,fail,count;
    uint32_t sent,beat,poll_age;
    struct dbg_item {
        const char *kind;
        uint32_t when;
        ip_addr_t remote;
        unsigned port,dc,lan,len;
        int rc;
    } items[24];
    char msg[1152];
#ifdef M2W_UPDATE
    char scan[180];
    unsigned scan_len;
#endif
} dbg;
#include "ppp_trace.h"
#ifdef M2W_TIMING
#include "timing.h"
#endif

static void dbg_init(void){
    IP4_ADDR(&dbg.host,dbg_cfg.host[0],dbg_cfg.host[1],dbg_cfg.host[2],dbg_cfg.host[3]);
#ifdef M2W_TIMING
    timing_enabled=!ip_addr_isany(&dbg.host);
#endif
}
static void dbg_event(const char *kind,const ip_addr_t *remote,unsigned port,
                      unsigned dc,unsigned lan,unsigned len,int rc){
    if(!log_card && ip_addr_isany(&dbg.host))return;
    if(dbg.count>=24){dbg.lost++;return;}
    dbg.items[dbg.count++]=(struct dbg_item){kind,sys_now(),*remote,port,dc,lan,len,rc};
}
static void dbg_input(struct pbuf *p){
    // Before UDP checksum and PCB lookup. Only count the fixed AFO port.
    uint8_t h[68];
    unsigned n=pbuf_copy_partial(p,h,sizeof(h),0),i=(h[0]&15)*4;
    if(i<20 || n<i+8 || (h[6]&31) || h[7] || h[i+2]*256+h[i+3]!=AFO_PORT)return;
    ip_addr_t from;
    memcpy(&from,h+12,4);
    dbg.raw++;
    dbg_event("WIFI7980",&from,h[i]*256+h[i+1],AFO_PORT,AFO_PORT,p->tot_len-i-8,0);
}
// Emit changes promptly and repeat snapshots to tolerate lost UDP logs.
static unsigned connection_line(char *buf,unsigned cap,unsigned now){
    static unsigned prev_seq,prev_id,stamp;
    static const char *prev_route;
    unsigned seq=0,release=0,source=0;
#ifdef M2W_LOADER_BUS
    seq=boot_seq;
    release=boot_release;
    source=boot_source;
    if((seq&1) || seq!=boot_seq)return 0;
#endif
    const char *route=game_route(active);
    if(prev_route && !strcmp(prev_route,route) && prev_id==active &&
       prev_seq==seq && now-stamp<10000u)return 0;
    char version[12]="unknown";
    if(source)snprintf(version,sizeof version,"%u",release);
    int n=snprintf(buf,cap,"GAME_STATUS session=%u route=%s loader=%s loader_source=%s\n",
        active,route,version,source==2?"pico":source==1?"bundled":"unknown");
    if(n<=0 || (unsigned)n>=cap)return 0;
    prev_seq=seq;prev_id=active;prev_route=route;stamp=now;
    return n;
}
static void dbg_poll(struct netif *sta){
    if(!log_card && ip_addr_isany(&dbg.host))return;
    uint32_t now=sys_now();
#ifdef M2W_UPDATE
    if(!dbg.scan_len)
#endif
    if(now-dbg.sent<100 || (!dbg.count && !negotiation.queued && !monitor_pending && now-dbg.beat<2000))return;
    dbg.sent=now;
    int send_lan=!ip_addr_isany(&dbg.host);
    if(!ip4_addr_net_eq(&dbg.host,netif_ip4_addr(sta),netif_ip4_netmask(sta)) ||
       ip4_addr_isbroadcast(&dbg.host,sta) || ip_addr_cmp(&dbg.host,netif_ip4_addr(sta)))send_lan=0;
    if(!send_lan && !log_card)return;
    if(send_lan && !dbg.pcb){
        dbg.pcb=udp_new();
        if(!dbg.pcb){dbg.fail++;return;}
        udp_bind_netif(dbg.pcb,sta);
        dbg.pcb->ttl=1;
    }
    dbg.beat=now;
    int len=snprintf(dbg.msg,sizeof(dbg.msg),
        "M2W1 seq=%u ms=%lu session=%u ppp=%u afo=%u tx=%u wifi7980=%u rx7980=%u ppp7980=%u drop=%u tcpdrop=%u loglost=%u senderr=%u\n",
        ++dbg.seq,(unsigned long)now,active,(unsigned)(peer && network_up),(unsigned)afo_active,dbg.tx,
        dbg.raw,dbg.rx,dbg.passed,dbg.drops,dbg.tcpdrop,dbg.lost,dbg.fail);
#ifdef M2W_UPDATE
    if(tracing)len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
        "PORTD frames=%u incomplete_or_crc=%u last_command=%02x\n",
        (unsigned)trace_frames,(unsigned)trace_bad,(unsigned)trace_last);
    if(dbg.scan_len){
        memcpy(dbg.msg+len,dbg.scan,dbg.scan_len);
        len+=dbg.scan_len;
        dbg.scan_len=0;
    }
#endif
    uint8_t m[84];
    int sample=monitor_take(m);
    if(sample==16 && m[8]==8){
        unsigned flags=m[11],status=m[15];
        len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
            "PS_DTE module=%u polls=%u opens=%u api=%u get=%u put=%u status=%u event=%u timer_return=%u ticks=%u submit=%u seq=%u tx=%u rx=%u closes=%u state=%u op=%u closing=%u connect=%u\n",
            m[9],m[0]*256u+m[1],m[10],(flags>>4)&1,flags&1,(flags>>1)&1,(flags>>2)&1,
            (flags>>3)&1,flags>>5,m[2]*256u+m[3],m[4]*256u+m[5],m[6]*256u+m[7],
            m[12],m[13],m[14],(status>>2)&3,(status>>4)&3,status>>7,status&1);
    }else if(sample){
        static const char *const stages[]={"boot","timer","enabled","poll","command","ok-marker","init","dial-marker"};
        len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
            "AFO4 stage=%s tick=%u timer=%u reads=%u writes=%u enabled=%u resets=%u errors=%u post=%u setup=%u get=%u put=%u\n",
            stages[m[8]],m[0]*256u+m[1],m[2]*256u+m[3],m[4]*256u+m[5],m[6]*256u+m[7],
            m[9],m[10],m[11],m[12],m[13],m[14],m[15]);
    }
    // Hex keeps direction bits and exact line endings intact on the wire.
    if(sample==84){
        unsigned total=m[16]*256u+m[17],off=m[19];
        if(off<total){
            static const char hex[]="0123456789abcdef";
            len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
                "AT6 offset=%u total=%u stop=%u data=",off,total,m[18]);
            for(unsigned j=0;j<64 && off+j<total;j++){
                dbg.msg[len++]=hex[m[20+j]>>4];
                dbg.msg[len++]=hex[m[20+j]&15];
            }
            dbg.msg[len++]='\n';
        }
    }
    if(active && peer && network_up && sizeof(dbg.msg)-len>=150)
        len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
            "PPP_WATCH idle_ms=%lu echo=%s attempts=%u missed=%u pending=%u down=%u\n",
            (unsigned long)(now-watch.input),watch.supported?"ok":watch.quiet?"unproven":"testing",
            watch.attempts,watch.misses,(unsigned)watch.in_flight,used(&down));
    if(active && peer && !network_up && sizeof(dbg.msg)-len>=170)
        len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
            "PPP_STATE phase=%u lcp=%u ipcp=%u from_dc=%u to_dc=%u in_ctl=%u out_ctl=%u pending=%u poll_age_ms=%u\n",
            (unsigned)peer->phase,(unsigned)peer->lcp_fsm.state,(unsigned)peer->ipcp_fsm.state,
            negotiation.stream[0].bytes,negotiation.stream[1].bytes,
            negotiation.stream[0].frames,negotiation.stream[1].frames,used(&down),
            dbg.poll_age);
#ifdef M2W_UPDATE
    len+=patch_report_line(dbg.msg+len,sizeof(dbg.msg)-len,now,active);
#endif
    len+=connection_line(dbg.msg+len,sizeof(dbg.msg)-len,now);
    static uint32_t compat_last;
    if(now-compat_last>=2000 && sizeof(dbg.msg)-len>=280){
        compat_last=now;
        len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
            "COMPAT daytona=%u self=%u wan=%u k2=%u syn=%u synpsh=%u corrected=%u gamespy=%u redirect=%u reverse=%u blocked=%u rules=%u updated=%u source=%s\n",
            fixes.daytona,fixes.self,fixes.wan,fixes.k2,fixes.syn,fixes.synpsh,fixes.corrected,(unsigned)gamespy_enabled,
            fixes.redirect,fixes.reverse,fixes.blocked,redirect_count,fixes.updated,rule_source);
    }
    if(sizeof(dbg.msg)-len>=310)
        len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
            "FLOW up_peak=%u down_peak=%u busy=%u zero_credit=%u retries=%u queued=%u peak=%u overflow=%u fail=%u flushed=%u serial_full=%u rx_wait=%u tx_wait=%u\n",
            (unsigned)flow_up_peak,(unsigned)flow_down_peak,(unsigned)flow_busy,
            (unsigned)flow_zero,(unsigned)flow_retries,flow.queued,flow.peak,
            flow.overflow,flow.failed,flow.flushed,flow.serial_full,stream_rx_busy,stream_tx_busy);
#ifdef M2W_TIMING
    len+=dc_line(dbg.msg+len,sizeof(dbg.msg)-len,now);
    len+=lobby_lines(dbg.msg+len,sizeof(dbg.msg)-len);
    len+=timing_line(dbg.msg+len,sizeof(dbg.msg)-len,now);
    len+=service_line(dbg.msg+len,sizeof(dbg.msg)-len,now);
#endif
    len=trace_lines(len);
#ifdef M2W_USB_ETH
    if(sizeof(dbg.msg)-len>=128)
        len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
            "USB net=%s id=%04x:%04x rev=%04x chip=%02x step=%u failed=%u tx=%u rx=%u bad=%u\n",
            wired?"ETH":"WIFI",ax.vid,ax.pid,ax.rev,ax.chip,ax.step,(unsigned)ax.failed,
            ax.sent,ax.received,ax.bad);
#endif
    unsigned i=0;
    while(i<dbg.count && sizeof(dbg.msg)-len>144){
        const struct dbg_item *e=&dbg.items[i++];
        char addr[16];
        ip4addr_ntoa_r(&e->remote,addr,sizeof(addr));
        len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
            "%lu %s peer=%s:%u dc=%u lan=%u bytes=%u rc=%d\n",
            (unsigned long)e->when,e->kind,addr,e->port,e->dc,e->lan,e->len,e->rc);
    }
    dbg.count-=i;
    memmove(dbg.items,dbg.items+i,dbg.count*sizeof(dbg.items[0]));
#ifdef M2W_LOG_SD
    if(log_card)sd_log_write(dbg.msg,len);
#endif
    if(!send_lan)return;
    struct pbuf *p=pbuf_alloc(PBUF_TRANSPORT,len,PBUF_RAM);
    if(!p){dbg.fail++;return;}
    memcpy(p->payload,dbg.msg,len);
    if(udp_sendto_if(dbg.pcb,p,&dbg.host,DBG_PORT,sta)!=ERR_OK)dbg.fail++;
    pbuf_free(p);
}
