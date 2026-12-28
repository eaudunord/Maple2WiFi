// AFO policy is separate from the transport. Only the original lobby
// endpoint needs translation. Game servers use their advertised addresses.
#pragma once
static ip_addr_t afo_server;
// Snapshot of https://dreamcast.online/afo.txt. Keep the stock destination
// in the game so the same disc still works with DreamPi's own redirect.
static const volatile struct {
    char tag[16];
    uint8_t ip[4];
} afo_config={"MAPLE-AFO-IP-01",{146,185,135,179}};
static void afo_init(void){
    IP4_ADDR(&afo_server,afo_config.ip[0],afo_config.ip[1],afo_config.ip[2],afo_config.ip[3]);
}

static bool afo_replied;
static bool afo_lobby(const ip_addr_t *dst,uint16_t port){
    ip_addr_t old;
    IP4_ADDR(&old,63,251,242,131);
    return port==8080 && ip_addr_cmp(dst,&old);
}
