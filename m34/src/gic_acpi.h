/* Firmware tables only. Hardware access is deferred until after ExitBootServices. */
#include "gic_parse.h"
static const u8*acpi_find(system_table*s,const char*signature){
 if(!s->table||s->tables>2048)return (void*)0;
 const config*c=s->table;const u8*found=(void*)0;
 for(usize i=0;i<s->tables;i++)if(eq(&c[i].id,&acpi20,16)){
   const u8*p=c[i].table;
   if(!p||(usize)p>~0ULL-36||!mapped((usize)p)||!mapped((usize)p+35))continue;
   if(!eq(p,"RSD PTR ",8)||p[15]<2||!checksum(p,20)||le32(p+20)!=36||!checksum(p,36))continue;
   const u8*xs=sdt(le64(p+24));if(!xs||!eq(xs,"XSDT",4)||(le32(xs+4)-36)%8)continue;
   for(u32 n=36,size=le32(xs+4);n+8<=size;n+=8){
     const u8*t=sdt(le64(xs+n));
     if(t&&eq(t,signature,4)){if(found)return (void*)0;found=t;}
   }
 }
 return found;
}
static void discover_gic(system_table*s){
 const u8*m=acpi_find(s,"APIC"),*gt=acpi_find(s,"GTDT");
 u64 mpidr;__asm__ volatile("mrs %0,mpidr_el1":"=r"(mpidr));
#ifdef M14_TEST_GICC_DIRECT
 /* Fixture only: republish the single-PE QEMU discovery range as the alternate
    ACPI GICC-local layout. No default address or synthetic lookup in the release. */
 static u8 alt[8192];
 if(m && le32(m+4)<=sizeof alt && le32(m+4)>=44){
   u32 n=le32(m+4),k=44,newc=0;u64 rd=0;int valid=1;
   for(u32 j=0;j<44;j++)alt[j]=m[j];
   for(u32 j=44;j<n;){
     if(n-j<2||m[j+1]<2||m[j+1]>n-j){valid=0;break;}
     u32 len=m[j+1];
     if(m[j]==14){if(len<16||rd){valid=0;break;}rd=le64(m+j+4);}
     else {if(m[j]==11){if(len<76||newc){valid=0;break;}newc=k;}
       for(u32 t=0;t<len;t++)alt[k++]=m[j+t];}
     j+=len;
   }
   if(valid&&rd&&newc){
     for(u32 j=0;j<4;j++)alt[4+j]=(u8)(k>>(8*j));
     for(u32 j=0;j<8;j++)alt[newc+60+j]=(u8)(rd>>(8*j));
     alt[9]=0;u8 sum=0;for(u32 j=0;j<k;j++)sum+=alt[j];alt[9]=(u8)(0-sum);
     if(checksum(alt,k))m=alt;
   }
 }
#endif
 h.irq.gic_reason=parse_gic(&h.irq,m,m?le32(m+4):0,gt,gt?le32(gt+4):0,mpidr);
}
