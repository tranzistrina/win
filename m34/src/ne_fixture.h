#ifndef INH_NE_FIXTURE_H
#define INH_NE_FIXTURE_H
/* Entirely original synthetic Win16 NE executable; no Microsoft binaries/assets. */
#include <stdint.h>
#include <stddef.h>
#define FIXTURE_SIZE 0x380u
static void f_put16(uint8_t*b,size_t p,uint16_t v){b[p]=(uint8_t)v;b[p+1]=(uint8_t)(v>>8);}
static void f_put32(uint8_t*b,size_t p,uint32_t v){f_put16(b,p,(uint16_t)v);f_put16(b,p+2,(uint16_t)(v>>16));}
static void f_copy(uint8_t*b,size_t p,const uint8_t*s,size_t n){for(size_t i=0;i<n;i++)b[p+i]=s[i];}
static void f_reloc(uint8_t*b,size_t p,uint16_t location,uint16_t module,uint16_t ordinal){b[p]=3;b[p+1]=1;f_put16(b,p+2,location);f_put16(b,p+4,module);f_put16(b,p+6,ordinal);}
static void fixture_build(uint8_t b[FIXTURE_SIZE]){
  const uint8_t program[]={
    0x9a,0xff,0xff,0,0, /* CALL FAR KERNEL.GetVersion (relocation at 1) */
    0xa3,0,0,0x89,0x16,2,0, /* save AX:DX into guest data */
    0x6a,0, /* HWND 0 */
    0x1e,0x68,0x10,0, /* push DS:text */
    0x1e,0x68,0x30,0, /* push DS:caption */
    0x6a,0, /* MB_OK */
    0x9a,0xff,0xff,0,0, /* USER.MessageBox relocation at 25 */
    0xa3,4,0, /* save result */
    0xcd,0xf0 /* test-only bounded task exit */
  };
  const uint8_t imports[]={6,'K','E','R','N','E','L',4,'U','S','E','R'};
  const uint8_t msg[]="HELLO FROM WIN16";
  const uint8_t cap[]="INH TEST";
  for(size_t i=0;i<FIXTURE_SIZE;i++)b[i]=0;
  b[0]='M';b[1]='Z';f_put32(b,60,64);
  uint8_t*h=b+64;h[0]='N';h[1]='E';h[2]=5;h[3]=0;h[54]=2;
  f_put16(h,14,2);f_put16(h,20,0);f_put16(h,22,1);f_put16(h,24,0x100);f_put16(h,26,2);
  f_put16(h,28,2);f_put16(h,30,2);f_put16(h,34,64);f_put16(h,40,80);f_put16(h,42,84);f_put16(h,50,4);
  /* code at 0x200, data at 0x300, using 16-byte alignment units */
  f_put16(b,0x80,0x20);f_put16(b,0x82,(uint16_t)sizeof program);f_put16(b,0x84,0x100);f_put16(b,0x86,(uint16_t)sizeof program);
  f_put16(b,0x88,0x30);f_put16(b,0x8a,0x50);f_put16(b,0x8c,1);f_put16(b,0x8e,0x100);
  f_put16(b,0x90,0);f_put16(b,0x92,7);f_copy(b,0x94,imports,sizeof imports);
  f_copy(b,0x200,program,sizeof program);size_t rel=0x200+sizeof program;f_put16(b,rel,2);
  f_reloc(b,rel+2,1,1,3);f_reloc(b,rel+10,25,2,1);
  f_copy(b,0x310,msg,sizeof msg);f_copy(b,0x330,cap,sizeof cap);
}
#endif
