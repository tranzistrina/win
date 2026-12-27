/* ACPI 6.5 MADT/GTDT payload parser. GICR discovery ranges take precedence
 * over the per-GICC GICR base. Pure / host-testable; never dereference MMIO. */
static int subrange_valid(u64 base,u64 length,u64 align){
 return base>=align && !(base&(align-1)) && length && length<=~0ULL-base;
}
static int overlaps(u64 a,u64 na,u64 b,u64 nb){return a<b+nb && b<a+na;}
static u32 affinity32(u64 mpidr){return (u32)(mpidr&0xffffff)|((u32)(mpidr>>32)<<24);}
static u32 parse_gic(gic_desc*d,const u8*m,u32 n,const u8*gt,u32 ng,u64 mpidr){
 if(!m||!gt)return GIC_NO_TABLES;
 if(n<44||ng<80)return GIC_MALFORMED;
 d->mpidr=mpidr&GIC_AFF_MASK;
 unsigned distributors=0,matching=0;
 for(u32 off=44;off<n;){
   const u8*t=m+off;if(n-off<2||t[1]<2||t[1]>n-off)return GIC_MALFORMED;
   if(t[0]==12){
     if(t[1]<24||++distributors!=1)return GIC_MALFORMED;
     d->gicd=le64(t+8);d->gic_version=t[20];
   }else if(t[0]==11){
     if(t[1]<76)return GIC_MALFORMED;
     if(le32(t+12)&1){
       d->gic_cpu_count++;
       u64 aff=le64(t+68);
       if(aff&~GIC_AFF_MASK)return GIC_MALFORMED;
       if(aff==d->mpidr){matching++;d->gicc=le64(t+32);d->gicc_red=le64(t+60);}
     }
   }else if(t[0]==14){
     if(t[1]<16||d->nr>=RED_MAX_RANGES)return GIC_MALFORMED;
     d->range[d->nr].base=le64(t+4);d->range[d->nr].size=le32(t+12);d->nr++;
   }
   off+=t[1];
 }
 d->timer_ppi=le32(gt+64);d->timer_flags=le32(gt+68);
#ifdef M14_BAD_PPI
 d->timer_ppi=32;
#endif
 if(distributors!=1)return GIC_MALFORMED;
 if(d->gic_version!=2&&d->gic_version!=3)return GIC_UNSUPPORTED_VERSION;
 /* This kernel owns the global GIC on an isolated 1-vCPU guest only. */
 if(d->gic_cpu_count!=1||matching!=1)return GIC_CPU_UNSUPPORTED;
 if(d->timer_ppi<16||d->timer_ppi>31||(d->timer_flags&1)||(d->timer_flags&~7U))return GIC_BAD_PPI;
 if(d->gic_version==2){
   if(d->nr||!subrange_valid(d->gicd,4096,4096)||!subrange_valid(d->gicc,4096,4096)||d->gicd==d->gicc)return GIC_BAD_MMIO;
   return GIC_OK;
 }
 if(!subrange_valid(d->gicd,65536,65536))return GIC_BAD_MMIO;
 if(d->nr)d->source=1;
 else{
   if(!d->gicc_red)return GIC_NO_REDIST;
   d->source=2;d->nr=1;d->range[0].base=d->gicc_red;d->range[0].size=GICR_FRAME_BYTES;
 }
 for(u32 i=0;i<d->nr;i++){
   red_range r=d->range[i];
   if(!subrange_valid(r.base,r.size,65536)||r.size<GICR_FRAME_BYTES||(r.size&0xffff)||
      overlaps(d->gicd,65536,r.base,r.size))return GIC_BAD_REDIST;
   for(u32 j=0;j<i;j++)if(overlaps(r.base,r.size,d->range[j].base,d->range[j].size))return GIC_BAD_REDIST;
 }
 return GIC_OK;
}
