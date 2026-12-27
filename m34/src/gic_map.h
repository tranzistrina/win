/* M1.4: GICv2 retains its validated inherited pages. GICv3 builds explicit
 * Device pages only inside our own live TTBR0, from checksum-checked MADT.
 * Firmware is not required to leave MMIO mapped on ExitBootServices. */
static u64 gpages[5],gdiag_addr,gdiag_par;
static unsigned ngpages,gdiag_step,gdiag_type=~0U;
static void prepare_gic_maps(void){
 gic_desc*d=&h.irq;if(d->gic_reason||d->gic_version!=2)return;
 gpages[0]=d->gicd;gpages[1]=d->gicc;ngpages=2;
 if(!device_page(gpages[0])||!device_page(gpages[1])){ngpages=0;d->gic_reason=GIC_BAD_MMIO;}
}
static int gpages_planned(void){
 for(unsigned i=0;i<ngpages;i++)if(!planned(gpages[i],1,0)||!planned(gpages[i]+4095,1,0))return 0;
 return 1;
}
static int gpages_identity(void){
 for(unsigned i=0;i<ngpages;i++)if(!identity(gpages[i],1))return 0;
 return 1;
}
static void flush_va(u64 va){
 u64 vpn=va>>12;
 __asm__ volatile("dsb ishst; tlbi vaae1is,%0; dsb ish; isb"::"r"(vpn):"memory");
}
static volatile u64*leaf_slot(u64 va){
 if(!page_fit(va))return (void*)0;
 u64 table=mmu_root;
 for(unsigned l=root_level;l<3;l++){
   u64 p=((volatile u64*)(usize)table)[(va>>(12+9*(3-l)))&511];
   if((p&3)!=3)return (void*)0;
   table=p&PAGE_MASK;
   if(table<h.pt_pool||table>=h.pt_pool+(u64)pt_used*PAGESIZE)return (void*)0;
 }
 return (volatile u64*)(usize)(table+((va>>12)&511)*8);
}
static void drop_gpage(u64 addr){
 for(unsigned i=0;i<ngpages;i++)if(gpages[i]==addr){
   volatile u64*p=leaf_slot(addr);
   if(p){*p=0;flush_va(addr);}
   gpages[i]=gpages[--ngpages];return;
 }
}
static void drop_gic_mappings(void){while(ngpages)drop_gpage(gpages[ngpages-1]);}
static int safe_device_phys(u64 addr){
 /* The MADT, not a hole in GetMemoryMap, is the device authority. Reject *all*
    RAM/ACPI/image/data types even if firmware's inherited VA happens to be MMIO.
    Only unreported, Reserved or explicit MMIO may back an ACPI device page. */
 if(!h.map_stride||h.map_stride<sizeof(desc)||h.descriptors>sizeof(mapbuf)/h.map_stride)return 0;
 gdiag_type=~0U;
 for(u64 j=0;j<h.descriptors;j++){
   const desc*m=(const desc*)(const void*)(mapbuf+j*h.map_stride);
   if(m->pages>(~0ULL-m->phys)/PAGESIZE)return 0;
   if(!m->pages||!overlaps(addr,PAGESIZE,m->phys,m->pages*PAGESIZE))continue;
   gdiag_type=m->type;
   if(m->type!=0&&m->type!=11)return 0;
 }
 return 1;
}
static int explicit_device_page(u64 addr){
 gdiag_addr=addr;gdiag_step=1;gdiag_par=0;
 if(!mmu_committed||!mmu_ok||reg_ttbr()!=new_ttbr||!page_fit(addr))return 0;
 for(unsigned i=0;i<ngpages;i++)if(gpages[i]==addr)return 1;
 if(ngpages==5){gdiag_step=2;return 0;}
 if(planned_leaf(addr)||!safe_device_phys(addr)){gdiag_step=3;return 0;}
 /* Prefer strict nGnRnE, then nGnRE if this firmware didn't define nGnRnE.
    Select an existing MAIR index; never change MAIR for running code. */
 int attr=-1;
 for(unsigned k=0;k<2&&attr<0;k++)for(unsigned i=0;i<8;i++)
   if(((old_mair>>(8*i))&255U)==4*k){attr=(int)i;break;}
 if(attr<0){gdiag_step=4;return 0;}
 if(!install_leaf(addr,1,0,attr,2)){gdiag_step=5;return 0;}
 gpages[ngpages++]=addr;flush_va(addr);
 gdiag_par=par_for(addr,1);
 u32 mem=(u32)(gdiag_par>>56);
 if((gdiag_par&1)||(gdiag_par&PAGE_MASK)!=addr||(mem&0xf0)||(mem&3)||!planned(addr,1,0)){
   gdiag_step=6;drop_gpage(addr);return 0;
 }
 gdiag_step=7;return 1;
}
static u32 discover_live_redist(gic_desc*d){
 u64 pid;
#ifdef M14_TEST_RAM
 /* Input fixture: replace the distributor with a real, otherwise unmapped EFI
    ConventionalMemory page. Must reject type 7 without touching its contents. */
 u64 test=0;
 for(u64 j=0;j<h.descriptors;j++){
   const desc*m=(const desc*)(const void*)(mapbuf+j*h.map_stride);
   if(m->type!=7||m->pages<32||m->phys>~0ULL-65536)continue;
   u64 a=(m->phys+65535)&~65535ULL;
   if(a && a+65536>=a && a+65536<=m->phys+m->pages*PAGESIZE && !planned_leaf(a)){test=a;break;}
 }
 if(!test)return GIC_MALFORMED;d->gicd=test;
#endif
 if(!explicit_device_page(d->gicd)||!explicit_device_page(d->gicd+0xf000))return GIC_BAD_MMIO;
 if(!guarded_read32(d->gicd+0xffe8,&pid)){gdiag_step=8;return GIC_BAD_MMIO;}
 if(((pid>>4)&15)!=3){gdiag_step=9;gdiag_par=pid;return GIC_HW_UNSUPPORTED;}
 unsigned seen=0,matches=0;
 u32 want=affinity32(d->mpidr);
#ifdef M14_BAD_AFFINITY
 want^=1;
#endif
 /* Keep D pages while scanning. Probe current R and PIDR pages, then unmap
    even a matching R until the scan establishes uniqueness. Thus at most
    five Device pages survive a success; zero survive a discovery rejection. */
 for(u32 i=0;i<d->nr;i++){
   red_range r=d->range[i];u64 off=0;
   while(off<r.size){
     u64 a=r.base+off,typer;
     if(r.size-off<GICR_FRAME_BYTES||++seen>RED_MAX_FRAMES){gdiag_step=10;return GIC_BAD_REDIST;}
     if(!explicit_device_page(a)||!explicit_device_page(a+0xf000))return GIC_BAD_MMIO;
     if(!guarded_read32(a+0xffe8,&pid)||((pid>>4)&15)!=3||!guarded_read64(a+8,&typer)){
       gdiag_step=11;gdiag_par=pid;return GIC_BAD_REDIST;
     }
     if((u32)(typer>>32)==want){matches++;d->gicr=a;d->rd_typer=typer;}
     drop_gpage(a+0xf000);drop_gpage(a);
     if(d->source==2||(typer&(1U<<4)))break;
     u64 step=(typer&(1U<<1))?2*GICR_FRAME_BYTES:GICR_FRAME_BYTES;
     if(step>r.size-off){gdiag_step=12;return GIC_BAD_REDIST;}
     off+=step;
   }
 }
 if(matches!=1){gdiag_step=13;return GIC_AFFINITY;}
 if(!explicit_device_page(d->gicr)||!explicit_device_page(d->gicr+0xf000)||
    !explicit_device_page(d->gicr+0x10000))return GIC_BAD_MMIO;
 gdiag_step=14;return GIC_OK;
}
