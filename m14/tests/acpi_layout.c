/* Native host-side unit fixtures ONLY; no MMIO operations in the parser. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t u8;typedef uint32_t u32;typedef uint64_t u64;
#include "../src/gic_types.h"
static u32 le32(const u8*p){return (u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);}
static u64 le64(const u8*p){return le32(p)|((u64)le32(p+4)<<32);}
#include "../src/gic_parse.h"
static void wr32(u8*p,u32 n){for(unsigned i=0;i<4;i++)p[i]=(u8)(n>>(8*i));}
static void wr64(u8*p,u64 n){wr32(p,(u32)n);wr32(p+4,(u32)(n>>32));}
enum{C=44,D=C+80,R=D+24,END=R+16};
static u8 m[320],gt[80];
static unsigned ntests;
static void reset(void){
 memset(m,0,sizeof m);memset(gt,0,sizeof gt);
 m[C]=11;m[C+1]=80;wr32(m+C+12,1);wr64(m+C+32,0xc0000);wr64(m+C+60,0xe0000);
 m[D]=12;m[D+1]=24;wr64(m+D+8,0x80000);m[D+20]=3;
 m[R]=14;m[R+1]=16;wr64(m+R+4,0xa0000);wr32(m+R+12,0x20000);
 wr32(gt+64,27);
}
static int expect(const char*s,u32 got,u32 want){
 ntests++;
 if(got!=want){fprintf(stderr,"FAIL %s: got %u expected %u\n",s,got,want);return 0;}
 printf("PASS %s\n",s);return 1;
}
#define T(label,size,mp,reason) do { gic_desc d={0}; if(!expect(label,parse_gic(&d,m,size,gt,sizeof gt,mp),reason))return 1; } while(0)
int main(void){
 reset();gic_desc d={0};if(!expect("GICR takes priority",parse_gic(&d,m,END,gt,sizeof gt,0),0)||d.source!=1||d.nr!=1||d.range[0].base!=0xa0000)return 1;
 reset();d=(gic_desc){0};if(!expect("GICC direct fallback",parse_gic(&d,m,R,gt,80,0),0)||d.source!=2||d.range[0].base!=0xe0000||d.nr!=1)return 1;
 reset();wr64(m+C+60,0);T("absent redistributor",R,0,GIC_NO_REDIST);
 reset();wr64(m+C+68,0x1200345678ULL);T("nonzero affinity levels",END,0x1200345678ULL,0);
 if(!expect("Aff3 compression",affinity32(0x1200345678ULL),0x12345678U))return 1;
 reset();T("no matching PE",END,1,GIC_CPU_UNSUPPORTED);
 reset();wr64(m+C+68,1ULL<<48);T("RES0 affinity",END,0,GIC_MALFORMED);
 reset();wr32(m+C+12,0);T("disabled CPU",END,0,GIC_CPU_UNSUPPORTED);
 reset();memcpy(m+END,m+C,80);T("more than one enabled CPU",END+80,0,GIC_CPU_UNSUPPORTED);
 reset();memcpy(m+END,m+D,24);T("duplicate distributor",END+24,0,GIC_MALFORMED);
 reset();m[C+1]=0;T("zero record length",END,0,GIC_MALFORMED);
 reset();m[R+1]=255;T("record exceeds table",END,0,GIC_MALFORMED);
 reset();m[D+20]=4;T("unimplemented GICv4",END,0,GIC_UNSUPPORTED_VERSION);
 reset();wr32(gt+64,32);T("out-of-range PPI",END,0,GIC_BAD_PPI);
 reset();wr32(gt+68,1);T("edge-triggered timer",END,0,GIC_BAD_PPI);
 reset();wr32(gt+68,8);T("reserved GTDT flags",END,0,GIC_BAD_PPI);
 reset();wr64(m+R+4,0xb0001);T("unaligned RD",END,0,GIC_BAD_REDIST);
 reset();wr64(m+R+4,~0xffffULL);T("RD overflow",END,0,GIC_BAD_REDIST);
 reset();wr64(m+R+4,0x80000);T("RD overlaps GICD",END,0,GIC_BAD_REDIST);
 reset();wr32(m+R+12,65536);T("incomplete RD+SGI",END,0,GIC_BAD_REDIST);
 reset();memcpy(m+END,m+R,16);T("overlapping GICR ranges",END+16,0,GIC_BAD_REDIST);
 reset();memcpy(m+END,m+R,16);wr64(m+END+4,0x100000);T("two distinct ranges",END+16,0,0);
 reset();m[D+20]=2;T("v2 without GICR",R,0,0);
 reset();m[D+20]=2;T("v2 cannot consume GICR",END,0,GIC_BAD_MMIO);
 reset();m[D+20]=2;wr64(m+C+32,0x80000);T("GICv2 GICC/D overlap",R,0,GIC_BAD_MMIO);
 reset();d=(gic_desc){0};if(!expect("truncated GTDT",parse_gic(&d,m,END,gt,60,0),GIC_MALFORMED))return 1;
 printf("%u checks passed\n",ntests);return 0;
}
