// ntLan uses the same Ethernet provider callbacks as PSO Ver. 2.
#ifndef NT_BROWSER
#include "legacy.h"
#endif
static unsigned char frames[6400] __attribute__((aligned(32)));
#define PPP_RINGS frames
#ifdef OUTTRIGGER_DHCP
volatile unsigned discover_attempts=3;
static unsigned route_probe;
#endif
#include "pso/driver.c"
volatile u32 observations[4];
#ifdef NT_BROWSER
int nt_final(void){
#else
int final(void){
#endif
    observations[0]++;
#ifdef M2W_VISUAL_DIAGNOSTICS
    if(observations[0]==1)indicate(0x00ff00);
#endif
    return maple_final();
}
int query(int kind){
    observations[1]++;
    return present(kind);
}
int start(int unused){
    observations[2]++;
    int result=open_link(unused);
#ifdef OUTTRIGGER_DHCP
    if(!result){discover_attempts=3;route_probe=1;}
#endif
    return result;
}
#ifndef NT_BROWSER
void first(unsigned size){
    restore_stage(size);
    ((void(*)(void))PRIMARY_ENTRY)();
}
#endif
