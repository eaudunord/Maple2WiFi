#pragma once
// Callback storage outlives any browser or cancelled setup session.
typedef struct {uint8_t ssid[33];int signal;} setup_ap;
static struct {setup_ap ap[24];unsigned count,state,started;} survey;
static int survey_result(void *arg,const cyw43_ev_scan_result_t *r){
    if(!r || survey.state!=2 || !r->ssid_len || r->ssid_len>32)return 0;
    for(unsigned i=0;i<r->ssid_len;i++)if(r->ssid[i]<32 || r->ssid[i]==127)return 0;
    unsigned i=0;
    while(i<survey.count && (strlen((char*)survey.ap[i].ssid)!=r->ssid_len ||
          memcmp(survey.ap[i].ssid,r->ssid,r->ssid_len)))i++;
    if(i==survey.count){
        if(i==24)return 0;
        survey.count++;
    }else if(survey.ap[i].signal>=r->rssi)return 0;
    memcpy(survey.ap[i].ssid,r->ssid,r->ssid_len);survey.ap[i].signal=r->rssi;
    return 0;
}
static void survey_poll(void){
    if(survey.state==1 && !cyw43_wifi_scan_active(&cyw43_state)){
        if(!cyw43_state.itf_state)cyw43_arch_enable_sta_mode();
        cyw43_wifi_scan_options_t opts={0};
        survey.state=2;
        if(cyw43_wifi_scan(&cyw43_state,&opts,NULL,survey_result))survey.state=4;
    }else if(survey.state==2 && !cyw43_wifi_scan_active(&cyw43_state))survey.state=3;
    if((survey.state==1 || survey.state==2) && sys_now()-survey.started>18000)survey.state=4;
}
static void survey_view(char *out,size_t cap){
    if(survey.state!=3){snprintf(out,cap,"%s",survey.state==4?"Scan failed. Retry or enter a name.":"Scanning");return;}
    int pos=snprintf(out,cap,"[");
    for(unsigned i=0;i<survey.count && pos+92<cap;i++){
        setup_ap *a=survey.ap+i;
        pos+=snprintf(out+pos,cap-pos,"%s[%d,\"",i?",":"",a->signal);
        for(unsigned j=0;a->ssid[j];j++)pos+=snprintf(out+pos,cap-pos,"%02x",a->ssid[j]);
        pos+=snprintf(out+pos,cap-pos,"\"]");
    }
    snprintf(out+pos,cap-pos,"]");
}