#include <stdint.h>
extern int file_probe(void);
static void sh(uint64_t op,const void *p){
    register uint64_t x0 __asm__("x0")=op;register const void *x1 __asm__("x1")=p;
    __asm__ volatile ("hlt 0xf000" : "+r"(x0),"+r"(x1) :: "memory");
}
void fat_guest_main(void){
    int e=file_probe();uint64_t args[2];
    args[0]=0x20026;args[1]=(uint64_t)(e%255);
    sh(4,e?"NE-FILE-ARM64: FAIL\n":"NE-FILE-ARM64: PASS\n");
    sh(0x20,args);for(;;)__asm__ volatile("wfe");
}
