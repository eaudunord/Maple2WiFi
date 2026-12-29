// At entry the package loader has verified the entire patched executable.
// Return the temporary staging area to its exact stock contents.
static void restore_stage(unsigned size){
    *(volatile unsigned *)(0x8c010000u+FIELD)=PRIMARY_ENTRY;
#ifndef DIRECT_IMAGE
    volatile unsigned *p=(volatile unsigned *)(STUB&0xdfffffffu);
    for(unsigned i=0;i<size/4;i++)p[i]=0;
    for(unsigned a=(unsigned)p;a<(unsigned)p+size;a+=32)
        __asm__ volatile("ocbp @%0"::"r"(a):"memory");
#endif
    __asm__ volatile("ocbp @%0"::"r"(0x8c010000u+FIELD):"memory");
}
