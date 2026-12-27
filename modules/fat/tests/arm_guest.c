/* Functional smoke on an actual AArch64 instruction-set emulator.
 * Semihost calls limited to WRITE0 and EXIT_EXTENDED. No files or disks. */
#include "w31fat_ram.h"
#define LSEC 5000u
static uint8_t img[LSEC*512], input[1401], result[1401];
static w31f_volume v;
static struct w31f_ram ram;
static void sh(uint64_t op,const void *arg){
    register uint64_t x0 __asm__("x0")=op;
    register const void *x1 __asm__("x1")=arg;
    __asm__ volatile ("hlt 0xf000" : "+r"(x0),"+r"(x1) :: "memory");
}
static _Noreturn void finish(int code){
    uint64_t args[2];args[0]=0x20026;args[1]=(uint64_t)code;
    sh(4,code?"W31F-ARM64: FAIL\n":"W31F-ARM64: PASS\n");
    sh(0x20,args);
    for(;;)__asm__ volatile("wfe");
}
static void put16(uint8_t *p,unsigned x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
void fat_guest_main(void){
    unsigned i;size_t n;uint8_t *f;
    put16(img+11,512);img[13]=1;put16(img+14,1);img[16]=2;
    put16(img+17,64);put16(img+19,LSEC);img[21]=0xf8;put16(img+22,20);put16(img+510,0xaa55u);
    for(i=0;i<2;i++){f=img+512*(1u+i*20u);put16(f,0xfff8);put16(f+2,0xffff);}
    for(i=0;i<sizeof input;i++)input[i]=(uint8_t)(i*11u+61u);
    if(w31f_ram_mount(&v,&ram,img,sizeof img,-1,1) || v.bits!=16 ||
       w31f_mkdir(&v,"DESK") ||
       w31f_put(&v,"DESK/TEST.DAT",input,sizeof input,W31F_CREATE) ||
       w31f_check(&v) || w31f_rename(&v,"DESK/TEST.DAT","SAVED.BIN") ||
       w31f_ram_mount(&v,&ram,img,sizeof img,-1,0) ||
       w31f_read(&v,"DESK/SAVED.BIN",0,result,sizeof result,&n) || n!=sizeof input)
        finish(1);
    for(i=0;i<n;i++)if(input[i]!=result[i])finish(2);
    if(w31f_unlink(&v,"DESK/SAVED.BIN")!=W31F_EROFS ||
       w31f_ram_mount(&v,&ram,img,sizeof img,-1,1) ||
       w31f_unlink(&v,"DESK/SAVED.BIN") || w31f_rmdir(&v,"DESK") || w31f_check(&v))
        finish(3);
    finish(0);
}
