// PPP liveness on core 0. The game's Maple poller can survive the modem
// worker. Only trust a timeout after this call has proved Echo-Reply support.
// lwIP's periodic LCP timer stays disabled: we charge only delivered probes.
#pragma once
static void watch_start(void){
    uint32_t now=sys_now();
    memset(&watch,0,sizeof watch);
    watch.input=now;
    watch.next=now+1500;
}
static void watch_input(void){
    if(!network_up || !peer)return;
    uint32_t now=sys_now();
    watch.input=now;
    watch.misses=0;
    // lwIP checks the FCS, LCP state and peer magic before clearing this.
    if(watch.in_flight && !peer->lcp_echos_pending){
        if(!watch.supported)dbg_event("LCP_ECHO_OK",IP_ADDR_ANY,0,active,0,0,0);
        watch.supported=true;
        watch.in_flight=watch.delivered=false;
    }
    if(watch.supported){
        // Any console traffic postpones failure, even without an Echo-Reply.
        watch.next=now+15000;
        watch.in_flight=watch.delivered=false;
        peer->lcp_echos_pending=0;
    }
}
static void watch_poll(void){
    if(!peer || !network_up || peer->phase!=PPP_PHASE_RUNNING ||
       peer->lcp_fsm.state!=PPP_FSM_OPENED || peer->settings.lcp_echo_interval ||
       watch.quiet || used(&up) || hanging_up || escape_pos==3)return;
    uint32_t now=sys_now();
    if(watch.in_flight && !watch.delivered){
        // A stalled Maple reader or queued data is not a missed LCP reply.
        if((int32_t)(down.tail-watch.end)<0)return;
        watch.delivered=true;
        watch.next=now+10000;
    }
    if((int32_t)(now-watch.next)<0)return;
    if(watch.in_flight){
        if(!watch.supported && watch.attempts>=3){
            dbg_event("LCP_ECHO_UNPROVEN",IP_ADDR_ANY,0,active,0,0,0);
            watch.quiet=true;
            watch.in_flight=false;
            peer->lcp_echos_pending=0;
            return;
        }
        if(watch.supported && ++watch.misses>=3){
            dbg_event("LCP_ECHO_LOST",IP_ADDR_ANY,0,active,0,now-watch.input,watch.misses);
            ppp_close(peer,1);
            return;
        }
        watch.in_flight=false;
    }
    // Avoid adding traffic behind a backlog, including flow-controlled RX.
    if(used(&down))return;
    uint32_t magic=lwip_htonl(peer->lcp_gotoptions.magicnumber);
    unsigned before=down.head;
    fsm_sdata(&peer->lcp_fsm,ECHOREQ,peer->lcp_echo_number++,(const u8_t*)&magic,4);
    watch.next=now+1000;
    if(down.head==before)return; // Allocation failure: no probe was sent.
    watch.end=down.head;
    watch.in_flight=true;
    watch.delivered=false;
    peer->lcp_echos_pending=1;
    if(!watch.supported)watch.attempts++;
    if(!watch.supported || watch.misses)
        dbg_event("LCP_ECHO_PROBE",IP_ADDR_ANY,0,active,0,now-watch.input,watch.misses);
}
