#pragma once
#include <kos.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <errno.h>
#include "m2w_kos.h"

#define STR_(x) #x
#define STR(x) STR_(x)
#define SERVER STR(M2W_PC)
KOS_INIT_FLAGS(INIT_DEFAULT);

static inline void screen(const char *title) {
    dbgio_dev_select("fb");
    dbgio_enable();
    printf("\n   Maple2WiFi   /   %s\n\n",title);
}
static inline int finish(int ok) {
    m2w_kos_shutdown();
    printf("\n   %s   /   Press START to exit\n",ok?"PASS":"FAIL");
    for(;;) {
        maple_device_t *pad=maple_enum_type(0,MAPLE_FUNC_CONTROLLER);
        cont_state_t *s=pad?maple_dev_status(pad):NULL;
        if(s && (s->buttons&CONT_START)) return !ok;
        thd_sleep(20);
    }
}
static inline int connect_pc(int type) {
    printf("   Opening port D and waiting for DHCP...\n");
    netif_t *d=m2w_kos_init(1012);
    if(!d) { puts("   Check the adapter, LAN and DHCP."); return -1; }
    printf("   %u.%u.%u.%u   /   %u bytes per poll\n",
           d->ip_addr[0],d->ip_addr[1],d->ip_addr[2],d->ip_addr[3],m2w_kos_grant());
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(4242)};
    if(inet_pton(AF_INET,SERVER,&addr.sin_addr)!=1) return -1;
    printf("   Connecting to %s port 4242\n",SERVER);
    int fd=socket(AF_INET,type,0);
    if(fd<0) return -1;
    if(connect(fd,(struct sockaddr *)&addr,sizeof addr)<0) { close(fd); return -1; }
    return fd;
}
static inline int receive(int fd,void *buf,unsigned n) {
    uint64_t end=timer_ms_gettime64()+5000;
    do {
        int got=recv(fd,buf,n,MSG_DONTWAIT);
        if(got>=0 || (errno!=EWOULDBLOCK && errno!=EAGAIN)) return got;
        thd_sleep(5);
    } while(m2w_kos_grant() && timer_ms_gettime64()<end);
    return -1;
}
