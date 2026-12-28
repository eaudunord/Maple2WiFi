#include "layout.h"
// Flycast only. One command at a time from the stopped-machine harness.
typedef unsigned char u8;
#define CALL(a) ((int (*)(void))(a))
__attribute__((section(".entry"))) int test(void){
    int cmd=*(volatile int*)0x8ce00900;
    if(cmd==1){
        if(((int (*)(int))NET(0x8c3d5930))(7))return -10;
        return CALL(NET(0x8c3d59e8))();
    }
    if(cmd==2)return ((int (*)(const u8*,int))NET(0x8c3d59c2))((u8*)0x8ce01000,*(volatile int*)0x8ce00904);
    if(cmd==3){
        if(CALL(NET(0x8c3d5a54))())return -11;
        extern int stop(void); return stop();
    }
    return CALL(STATUS_ENTRY)();
}
