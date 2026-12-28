typedef unsigned U;
extern volatile U trace[];
extern int read_id(U);
extern int finalize(void);
const unsigned char identity=2;

int probe(U addr,unsigned char *out,U width,U count,int a,int b){
    if(!out || width!=1 || count!=1 || a || b ||
       (addr!=0xa0600000 && addr!=0xa0600004))return -1;
    int v=read_id(addr+0x20000000);
    if(v<0)return -1;
    *out=v;
    ++trace[8];
    return 0;
}

int tick(void){
    U n=++trace[6];
    if(n==30){
        int a=read_id(0xc0600004);
        int b=read_id(0xc0600000);
        trace[7]=(a==16 && b==2 && trace[2]==trace[4] && trace[3]==trace[5])?1:2;
    }
    // Brief diagnostic border. Some TVs crop this area completely.
    volatile U *border=(volatile U *)0xa05f8040;
    if(n==30) trace[12]=*border;
    if(n>=30 && n<300){
        U rgb=trace[7]!=1 ? 0xff0000 : (trace[8]>=2 ? 0x00ff00 : 0xffaa00);
        trace[13]=rgb;
        *border=rgb;
    }
    if(n==300 && *border==trace[13])*border=trace[12];
    return finalize();
}
