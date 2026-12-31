#include "common.h"
int main(void) {
    screen("UDP echo");
    int fd=connect_pc(SOCK_DGRAM);
    if(fd<0) return finish(0);
    static unsigned char msg[1400],reply[1401];
    unsigned i;
    for(i=0;i<10;i++) {
        if(i==3 && m2w_kos_request_size(512)<0) break;
        if(i==6 && m2w_kos_request_size(1012)<0) break;
        for(unsigned j=0;j<sizeof msg;j++) msg[j]=(unsigned char)(j+i);
        if(send(fd,msg,sizeof msg,0)!=(int)sizeof msg ||
           receive(fd,reply,sizeof reply)!=(int)sizeof msg ||
           memcmp(reply,msg,sizeof msg)) break;
        printf("   %u / 10   1400 bytes verified   /   grant %u\n",i+1,m2w_kos_grant());
    }
    close(fd);
    return finish(i==10);
}
