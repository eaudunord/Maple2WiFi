// Synthetic CD reads for the Flycast preboot fixture. No game data.
#include "../game/runtime/ce_disc.c"
static B data[4096];
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static U exercise(void){
    // Sector 101 offset 128 is 2176 bytes into this two-sector request.
    U r[]={0,100,2,0,0,2,(U)data,2048,(U)(data+2048),2048};
    B *dst=data+2176;
    for(U i=0;i<2;i++){
        for(U j=0;j<24;j++)dst[j]=edits[0].before[j];
        patch_read(r);
        CHECK(dst[0]==9 && dst[1]==8 && dst[2]==3 && dst[23]==24);
        patch_read(r);
        CHECK(dst[0]==9 && dst[1]==8);
    }
    dst[0]=1;dst[1]=2;dst[23]=0;
    patch_read(r);
    CHECK(dst[0]==1 && dst[1]==2);
    dst[23]=24;
    r[9]=151; // missing final guard byte
    patch_read(r);
    CHECK(dst[0]==1);
    r[9]=2048;r[1]=98;
    patch_read(r);
    CHECK(dst[0]==1);
    r[1]=100;r[0]=1;
    patch_read(r);
    CHECK(dst[0]==1);
    r[0]=0;r[5]=65;
    patch_read(r);
    CHECK(dst[0]==1);
    r[5]=1;r[7]=4096;
    patch_read(r);
    CHECK(dst[0]==9 && dst[1]==8 && !dst[-1] && !dst[24]);
    return 0;
}
__attribute__((section(".start"))) void trial(void){
    *(volatile U*)0x8c7ffffc=0xce000000u|exercise();
    for(;;){}
}
