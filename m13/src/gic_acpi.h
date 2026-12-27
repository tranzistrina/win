/* ACPI discovery only: no GIC MMIO accesses before ExitBootServices. */
enum { GIC_OK=0, GIC_NO_TABLES=1, GIC_MALFORMED=2, GIC_UNSUPPORTED_VERSION=3,
 GIC_CPU_UNSUPPORTED=4, GIC_BAD_PPI=5, GIC_BAD_MMIO=6, GIC_HW_UNSUPPORTED=7 };
static const u8*acpi_find(system_table*s,const char*signature){
 if(!s->table||s->tables>2048)return (void*)0;
 const config*c=s->table;const u8*found=(void*)0;
 for(usize i=0;i<s->tables;i++)if(eq(&c[i].id,&acpi20,16)){
   const u8*p=c[i].table;
   if(!p||!mapped((usize)p)||!mapped((usize)p+35))continue;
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
 h.gic_reason=GIC_NO_TABLES;
 const u8*m=acpi_find(s,"APIC"),*gt=acpi_find(s,"GTDT");
 if(!m||!gt)return;
 u32 n=le32(m+4),ng=le32(gt+4);
 h.gic_reason=GIC_MALFORMED;
 if(n<44||ng<80)return;
 u64 mpidr;__asm__ volatile("mrs %0,mpidr_el1":"=r"(mpidr));
 u64 mask=0x000000ff00ffffffULL;
 unsigned distributors=0,cpus=0,matching=0;
 for(u32 off=44;off<n;){
   const u8*t=m+off;if(n-off<2||t[1]<2||t[1]>n-off)return;
   if(t[0]==12){
     if(t[1]<24)return;
     distributors++;h.gicd=le64(t+8);h.gic_version=t[20];
   }else if(t[0]==11){
     if(t[1]<76)return;
     if(le32(t+12)&1){
       cpus++;
       if((le64(t+68)&mask)==(mpidr&mask)){matching++;h.gicc=le64(t+32);}
     }
   }
   off+=t[1];
 }
 h.gic_cpu_count=cpus;h.timer_ppi=le32(gt+64);h.timer_flags=le32(gt+68);
 if(distributors!=1)return;
 if(h.gic_version!=2){h.gic_reason=GIC_UNSUPPORTED_VERSION;return;}
 if(cpus!=1||matching!=1){h.gic_reason=GIC_CPU_UNSUPPORTED;return;}
#ifdef M13_NEGATIVE_TEST
 h.timer_ppi=32; /* Deliberate invalid PPI; separate test-only ISO. */
#endif
 /* Only level-triggered, architected virtual timer PPI on a single CPU. */
 if(h.timer_ppi<16||h.timer_ppi>31||(h.timer_flags&1)||(h.timer_flags&~7U)){h.gic_reason=GIC_BAD_PPI;return;}
 if(h.gicd<4096||h.gicc<4096||h.gicd%4096||h.gicc%4096||h.gicd==h.gicc||
    h.gicd>~0ULL-4096||h.gicc>~0ULL-4096){h.gic_reason=GIC_BAD_MMIO;return;}
 h.gic_reason=GIC_OK;
}

