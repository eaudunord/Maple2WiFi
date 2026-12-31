#include "common.h"
int main(void) {
    screen("HTTP over TCP");
    int fd=connect_pc(SOCK_STREAM);
    if(fd<0) return finish(0);
    const char req[]="GET /test HTTP/1.0\r\nHost: " SERVER ":4242\r\n\r\n";
    unsigned sent=0,used=0;
    char buf[512]={0};
    while(sent<sizeof req-1) {
        int n=send(fd,req+sent,sizeof req-1-sent,0);
        if(n<=0) break;
        sent+=n;
    }
    while(sent==sizeof req-1 && used<sizeof buf-1) {
        int n=receive(fd,buf+used,sizeof buf-1-used);
        if(n<=0) break;
        used+=n;
        if(strstr(buf,"\r\n\r\nMaple2WiFi OK\n")) break;
    }
    close(fd);
    return finish(!strncmp(buf,"HTTP/1.0 200 ",13) && strstr(buf,"\r\n\r\nMaple2WiFi OK\n"));
}
