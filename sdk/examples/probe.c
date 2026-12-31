#include "common.h"
int main(void) {
    screen("Adapter detection and echo");
    unsigned sizes[]={512,128,768,1012};
    for(unsigned i=0;i<sizeof sizes/sizeof *sizes;i++) {
        int n=m2w_kos_probe(sizes[i]);
        if(n<0) { puts("   No valid echo on port D."); return finish(0); }
        printf("   Requested %4u    Granted %4d    Echo OK\n",sizes[i],n);
    }
    return finish(1);
}
