#pragma once
// One gateway description and one outstanding SOAP transaction per session.
static struct {
    unsigned session,count,index;
    bool directplay,busy,described,daytona;
    struct ig_lease {
        uint16_t port;
        uint8_t proto;
        bool ours;
        unsigned start,wait;
        enum igd_phase result;
    } leases[16];
} plan;

static void want_port(unsigned port,unsigned proto){
    for(unsigned i=0;i<plan.count;i++)
        if(plan.leases[i].port==port && plan.leases[i].proto==proto)return;
    if(plan.count<16)plan.leases[plan.count++]=(struct ig_lease){.port=port,.proto=proto};
}
static void observe_port(unsigned port,unsigned proto){
    if(plan.directplay && port>=2300 && port<=2400)want_port(port,proto);
}
static void plan_game(const char *disc,const char *name,bool upnp){
    if(!strcmp(disc,"df595930565f664e")){
        // Daytona needs the router's external address, never a mapping here.
        plan.daytona=true;return;
    }
    if(!upnp)return;
    if(!strcmp(disc,"7564f810218b1eaf")){want_port(3512,6);want_port(3512,17);}
    else if(!strcmp(disc,"921577371bd6be61"))want_port(6001,17);
    else if(!strcmp(disc,"a6eb61e09961432c"))want_port(9789,17);
    else if(!strcmp(disc,"e90c370b0c4a17e5")){want_port(13713,17);want_port(37171,17);}
    else if(!strcmp(disc,"c8438a5c79cd4a49"))want_port(17219,6);
    else if(!strncmp(name,"Planet Ring",11)){
        want_port(1028,17);want_port(1285,17);want_port(7648,17);
    }else if(!strcmp(disc,"759aee7c30a7bbe9") || !strncmp(name,"PBA Tour Bowling 2001",21)){
        plan.directplay=true;
        want_port(6500,17);want_port(47624,6);
        if(!strncmp(name,"PBA Tour Bowling 2001",21))want_port(13139,17);
    }
}
static void plan_poll(struct netif *sta,unsigned session,bool upnp){
    if(plan.session!=session || (ig.phase!=IG_IDLE && (!sta ||
       !ip_addr_cmp(&ig.target,&game_ip) || !ip_addr_cmp(&ig.gateway,netif_ip4_gw(sta)) ||
       !ip_addr_cmp(&ig.local,netif_ip4_addr(sta))))){
        ig_poll(sta,false);
        memset(&plan,0,sizeof plan);
        wan_clear();
        plan.session=session;
        if(session && package_progress==2 && package_state==PKG_READY && build_report.prior!=session)
            plan_game(build_report.disc,build_report.name,upnp);
    }
    if(!session || !sta)return;
    if(plan.daytona)wan_poll(sta);
    if(upnp && afo_active && !plan.count)want_port(7980,17);
    if(!plan.count)return;
    if(!plan.busy){
        unsigned now=sys_now(),i;
        for(i=0;i<plan.count;i++){
            struct ig_lease *l=plan.leases+i;
            if(!l->result || (l->wait && now-l->start>=l->wait))break;
        }
        if(i==plan.count)return;
        plan.index=i;plan.busy=true;
        struct ig_lease *l=plan.leases+i;
        ig_port=l->port;ig_protocol=l->proto==6?"TCP":"UDP";
        ig.ours=l->ours;
        if(plan.described){ig_enter(IG_CHECK,5000);return;}
        ig_enter(IG_IDLE,0);
    }
    ig_poll(sta,true);
    if(ig.phase>=IG_CHECK && ig.phase<=IG_VERIFY)plan.described=true;
    if(ig.phase<IG_MAPPED)return;
    struct ig_lease *l=plan.leases+plan.index;
    l->result=ig.phase;l->ours=ig.ours;l->start=sys_now();l->wait=ig.wait;
    const char *event=
        ig.phase==IG_MAPPED?"UPNP_MAPPED":ig.phase==IG_EXISTING?"UPNP_EXISTING":
        ig.phase==IG_CONFLICT?"UPNP_CONFLICT":"UPNP_MANUAL";
    dbg_event(event,&ig.gateway,l->port,l->proto,0,0,0);
    plan.busy=false;
}
