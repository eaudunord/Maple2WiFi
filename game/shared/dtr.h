// mdmAPI line changes may arrive with interrupts masked. Never call the
// game or change DMA ownership here except to read its configuration.
static B *(*line_config)(void);
#ifdef CHUCHU_CARRIER
static StatusCallback line_status;
#endif
static volatile U line_bits,line_drop,line_events,line_edges;

static const B *line_event(B *event){
    if(line_config && event && (event[3]&0x20)){
        const B *cfg=line_config();
        if(!cfg)return 0;
        U old=line_bits,now=cfg[0];
        line_bits=now;
        line_events++;
        if((old&1) && !(now&1)){
            line_edges++;
            line_drop=1;
            closing=1; // Finish queued TX and retry CLOSE until acknowledged.
        }
        return cfg;
    }
    return 0;
}
int dte_event(B *event){
    line_event(event);
    return 0;
}

// The game keeps the same driver open for subsequent calls. The timer
// owns carrier notifications. A quick reassertion must not cancel CLOSE.
static void dtr_service(void){
    if(!line_config)return;
    if(line_drop){
        line_drop=0;
#ifdef CHUCHU_CARRIER
        if(line_status){
            U status=0x30;
            carrier_open(line_status);
            line_status(&status);
        }
#endif
    }
    if(!state && closing && (line_bits&1)){
        rx.r=rx.w=tx.r=tx.w=seq=op=count=credit=0;
        session=(session+1)&65535;
        if(!session)session=1;
        closing=0;
        state=1;
    }
}
