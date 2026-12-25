#pragma once
struct pbuf;
struct netif;
int maple_input(struct pbuf *,struct netif *);
#define LWIP_HOOK_IP4_INPUT(p,n) maple_input((p),(n))
