/* Restricted EL1 MMU handoff: new 4 KiB identity-mapped TTBR0, inherited MAIR/TCR.
 * Reject unsupported regimes BEFORE commit. No firmware service is involved.
 */
#define PT_PAGES 128U
#define PAGESIZE 4096ULL
#define PAGE_MASK 0x0000fffffffff000ULL
#define PXN (1ULL<<53)
#define UXN (1ULL<<54)
static u64 old_tcr,old_mair,old_ttbr,new_ttbr,ttbr_after,old_sctlr;
static u64 mmu_root,physical_limit,virtual_limit;
static unsigned root_level,pt_used,map_count,mmu_reason;
static int mmu_ok,mmu_committed;
static u64 par_for(u64 va,int write){
 u64 p;
 if(write)__asm__ volatile("at s1e1w,%0; isb"::"r"(va):"memory");
 else __asm__ volatile("at s1e1r,%0; isb"::"r"(va):"memory");
 __asm__ volatile("mrs %0,par_el1":"=r"(p));
 return p;
}
static int identity(u64 va,int wr){u64 par=par_for(va,wr);return !(par&1)&&(par&PAGE_MASK)==(va&PAGE_MASK);}
static int page_fit(u64 va){return va>=PAGESIZE&&!(va&(PAGESIZE-1))&&va<virtual_limit&&va<physical_limit;}
static int old_page(u64 va,int wr){return page_fit(va)&&identity(va,0)&&(!wr||identity(va,1));}
static u64 new_table(void){
 if(pt_used>=PT_PAGES)return 0;
 u64 addr=h.pt_pool+(u64)pt_used++*PAGESIZE;
 volatile u64*t=(volatile u64*)(usize)addr;
 for(unsigned i=0;i<512;i++)t[i]=0;
 return addr;
}
static int attr_index(u64 par){
 u32 attr=(u32)(par>>56);
 for(unsigned i=0;i<8;i++)if(((old_mair>>(8*i))&0xff)==attr)return (int)i;
 return -1;
}
static int install_leaf(u64 addr,int wr,int exec,int attr,u64 sh){
 if((wr&&exec)||!page_fit(addr)||attr<0||attr>7||sh==1||sh>3)return 0;
 /* Preserve memory type and shareability observed before switch. */
 u64 tbl=mmu_root;
 for(unsigned level=root_level;level<3;level++){
   unsigned idx=(unsigned)((addr>>(12+9*(3-level)))&511);
   volatile u64*p=(volatile u64*)(usize)(tbl+idx*8ULL);
   if(!*p){u64 next=new_table();if(!next)return 0;*p=next|3;}
   if((*p&3)!=3)return 0;
   tbl=*p&PAGE_MASK;
 }
 volatile u64*entry=(volatile u64*)(usize)(tbl+((addr>>12)&511)*8);
 u64 value=addr|3|((u64)attr<<2)|(sh<<8)|(1ULL<<10)|UXN;
 if(!wr)value|=1ULL<<7; /* AP[2:1]=10 => EL1 RO, EL0 none */
 if(!exec)value|=PXN;
 if(*entry && *entry!=value)return 0;
 if(!*entry){*entry=value;map_count++;}
 return 1;
}
static int addpage(u64 addr,int wr,int exec){
 if((wr&&exec)||!old_page(addr,wr))return 0;
 u64 par=par_for(addr,0);
 return install_leaf(addr,wr,exec,attr_index(par),(par>>7)&3);
}
static int span(u64 base,u64 length,int wr,int exec){
 if(!length||base>~0ULL-length)return 0;
 u64 last=(base+length-1)&~(PAGESIZE-1),first=base&~(PAGESIZE-1);
 if(!page_fit(first)||!page_fit(last))return 0;
 /* Bounds include partial pages, using old translations for entire page. */
 for(u64 addr=first;;addr+=PAGESIZE){if(!addpage(addr,wr,exec))return 0;if(addr==last)break;}
 return 1;
}
static u16 le16(const u8*p){return (u16)((u16)p[0]|((u16)p[1]<<8));}
static int image_pages(u64 base,u64 size){
 if(!size||size>32*1024*1024ULL||base%PAGESIZE||size%PAGESIZE||
    base>~0ULL-size||!old_page(base,0)||size<PAGESIZE)return 0;
 const u8*p=(const u8*)(usize)base;
 if(!eq(p,"MZ",2))return 0;u32 pe=le32(p+60);
 if(pe>PAGESIZE-24||!eq(p+pe,"PE\0\0",4)||le16(p+pe+4)!=0xaa64)return 0;
 u16 n=le16(p+pe+6), opt=le16(p+pe+20);
 u32 sh=pe+24+opt;
 if(!n||n>32||opt<112||sh>PAGESIZE||40U*n>PAGESIZE-sh)return 0;
 if(le16(p+pe+24)!=0x20b||le32(p+pe+24+32)!=PAGESIZE||le32(p+pe+24+56)!=size)return 0;
 for(u16 j=0;j<n;j++){
   const u8*s=p+sh+j*40;u64 va=le32(s+12),vs=le32(s+8),raw=le32(s+16);
   u64 extent=raw>vs?raw:vs;
   if(va%PAGESIZE||va>=size||extent>size-va)return 0;
 }
 for(u64 off=0;off<size;off+=PAGESIZE){
   int exec=0,wr=0,matches=0;
   for(u16 j=0;j<n;j++){
     const u8*s=p+sh+j*40;u64 va=le32(s+12),vs=le32(s+8),raw=le32(s+16);
     u64 extent=raw>vs?raw:vs;
     if(extent&&off>=va&&off<va+extent){u32 flags=le32(s+36);exec=!!(flags&0x20000000U);wr=!!(flags&0x80000000U);matches++;}
   }
   if(matches>1||!addpage(base+off,wr,exec))return 0;
 }
 return 1;
}
static u64 planned_leaf(u64 addr){
 if(addr>=virtual_limit||!mmu_root)return 0;
 u64 tbl=mmu_root;
 for(unsigned level=root_level;level<3;level++){
   if(tbl<h.pt_pool||tbl>=h.pt_pool+(u64)pt_used*PAGESIZE||tbl%PAGESIZE)return 0;
   unsigned idx=(unsigned)((addr>>(12+9*(3-level)))&511);
   u64 d=((volatile u64*)(usize)tbl)[idx];
   if((d&3)!=3)return 0;
   tbl=d&PAGE_MASK;
 }
 if(tbl<h.pt_pool||tbl>=h.pt_pool+(u64)pt_used*PAGESIZE||tbl%PAGESIZE)return 0;
 return ((volatile u64*)(usize)tbl)[(addr>>12)&511];
}
static int planned(u64 addr,int wr,int exec){
 u64 d=planned_leaf(addr);
 return (d&3)==3 && (d&PAGE_MASK)==(addr&PAGE_MASK) &&
   !!(d&(1ULL<<7))==!wr && !!(d&PXN)==!exec && (d&UXN) && (d&(1ULL<<10));
}
static u64 reg_ttbr(void){u64 v;__asm__ volatile("mrs %0,ttbr0_el1":"=r"(v));return v;}
static int supported_regime(void){
 __asm__ volatile("mrs %0,tcr_el1":"=r"(old_tcr));
 __asm__ volatile("mrs %0,mair_el1":"=r"(old_mair));
 __asm__ volatile("mrs %0,sctlr_el1":"=r"(old_sctlr));
 old_ttbr=reg_ttbr();
 uart("M12 OLD TCR=");serial_hex(old_tcr);uart(" MAIR=");serial_hex(old_mair);
 uart(" TTBR0=");serial_hex(old_ttbr);uart(" SCTLR=");serial_hex(old_sctlr);uart("\n");
 u64 features;__asm__ volatile("mrs %0,id_aa64mmfr0_el1":"=r"(features));
 unsigned ips=(unsigned)((old_tcr>>32)&7),sz=(unsigned)(old_tcr&63),gran=(unsigned)((features>>28)&15);
 static const u8 bits[]={32,36,40,42,44,48};
 /* Only classic 4KB granule, TTBR1 walks already disabled, existing enabled EL1 MMU.
    EPD0/unsupported TG0/DS excluded. Only AttrIndx 0..7 used. */
 if(!(old_sctlr&1)||!(old_tcr&(1ULL<<23))||(old_tcr&(1ULL<<7))||((old_tcr>>14)&3)||
    (old_tcr&(1ULL<<59))||gran==15||ips>5||sz<16||sz>39)return 0;
 unsigned va_bits=64-sz;
 unsigned levels=(va_bits-12+8)/9;
 if(levels<2||levels>4)return 0;
 root_level=4-levels;
 virtual_limit=1ULL<<va_bits;physical_limit=1ULL<<bits[ips];
 return 1;
}
static int device_page(u64 addr){
 if(!old_page(addr,1))return 0;
 u64 par=par_for(addr,0);u32 attr=(u32)(par>>56);
 return !(attr&0xf0) && !(attr&3) && attr_index(par)>=0;
}
#include "gic_map.h"
static int prepare_tables(void){
 if(!supported_regime()){mmu_reason=1;return 0;}
 if(!h.pt_pool||h.pt_pool>~0ULL-PT_PAGES*PAGESIZE||h.pt_pool%PAGESIZE||
    !h.arena||h.arena>~0ULL-h.pages*PAGESIZE){mmu_reason=2;return 0;}
 for(unsigned i=0;i<PT_PAGES;i++)if(!old_page(h.pt_pool+(u64)i*PAGESIZE,1)){mmu_reason=3;return 0;}
 mmu_root=new_table();if(!mmu_root){mmu_reason=4;return 0;}
#if defined(M12_NEGATIVE_TEST) && M12_NEGATIVE_TEST == 1
 /* Deliberately invalid proposal, only compiled into separate negative-test ISO. */
 if(!image_pages(h.image_base+1,h.image_size)){mmu_reason=5;return 0;}
 else {mmu_reason=99;return 0;}
#endif
 if(!image_pages(h.image_base,h.image_size)){mmu_reason=5;return 0;}
 if(!span(h.pt_pool,PT_PAGES*PAGESIZE,1,0)||!span(h.arena,h.pages*PAGESIZE,1,0)){mmu_reason=6;return 0;}
 u64 size=((u64)(h.fb.h-1)*h.fb.pitch+h.fb.w)*4;
 if(!span(h.fb.base,size,1,0)){mmu_reason=7;return 0;}
 if(h.uart&&!span(h.uart,0x1c,1,0)){mmu_reason=8;return 0;}
 /* Preserve the original attributes and RW/NX permissions of ONLY the dedicated
    controller aperture and one ECAM function. Neither the whole bus nor all RAM. */
 if(!m23_bar_span()||!span(m23_bar(),m23_bar_span(),1,0)||!span(m23_cfg(),4096,1,0)||
    !planned(m23_bar(),1,0)||!planned(m23_bar()+m23_bar_span()-1,1,0)||
    !planned(m23_cfg(),1,0)){mmu_reason=14;return 0;}
#ifndef M4_DISK_BOOT
 /* Native optical media: only the selected SATA PCI function, BAR and DMA allocation. */
 if(!m3_sata_bar_span()||!span(m3_sata_bar(),m3_sata_bar_span(),1,0)||
    !span(m3_sata_cfg(),4096,1,0)||!span(m3_sata_dma(),m3_sata_dma_span(),1,0)||
    !planned(m3_sata_bar(),1,0)||!planned(m3_sata_bar()+m3_sata_bar_span()-1,1,0)||
    !planned(m3_sata_cfg(),1,0)||!planned(m3_sata_dma(),1,0)||
    !planned(m3_sata_dma()+m3_sata_dma_span()-1,1,0)){mmu_reason=15;return 0;}
#endif
 if(m4_sata_persist_bar_span()&&(!span(m4_sata_persist_bar(),m4_sata_persist_bar_span(),1,0)||
    !span(m4_sata_persist_cfg(),4096,1,0)||!span(m4_sata_persist_dma(),m4_sata_persist_dma_span(),1,0)||
    !planned(m4_sata_persist_bar(),1,0)||!planned(m4_sata_persist_bar()+m4_sata_persist_bar_span()-1,1,0)||
    !planned(m4_sata_persist_cfg(),1,0)||!planned(m4_sata_persist_dma(),1,0)||
    !planned(m4_sata_persist_dma()+m4_sata_persist_dma_span()-1,1,0))){mmu_reason=16;return 0;}
 prepare_gic_maps();
 for(unsigned gi=0;gi<ngpages;gi++)if(!addpage(gpages[gi],1,0)){mmu_reason=11;return 0;}
#if defined(M12_NEGATIVE_TEST) && M12_NEGATIVE_TEST == 2
 /* Propose a writable and executable code page, which addpage must reject. */
 if(!addpage((usize)brk_site&~(PAGESIZE-1),1,1)){mmu_reason=10;return 0;}
 else {mmu_reason=99;return 0;}
#endif
 /* Verify critical addresses by walking our actual new descriptors, with W^X
    and identity permissions, while still running on old TTBR0. */
 u64 sp;__asm__ volatile("mov %0,sp":"=r"(sp));
 if(!map_count||!pt_used||mmu_root>=physical_limit||
    !planned((usize)prepare_tables,0,1)||!planned((usize)trap_handler,0,1)||
    !planned((usize)brk_site,0,1)||!planned((usize)exception_vectors,0,1)||
    !planned((usize)exception_vectors_end-1,0,1)||!planned(sp-16,1,0)||
    !planned((usize)stackbuf,1,0)||!planned((usize)stackbuf+sizeof(stackbuf)-1,1,0)||
    !planned((usize)&h,1,0)||!planned((usize)mapbuf,1,0)||
    !planned(h.pt_pool,1,0)||!planned(h.pt_pool+PT_PAGES*PAGESIZE-1,1,0)||
    !planned(h.arena,1,0)||!planned(h.arena+h.pages*PAGESIZE-1,1,0)||
    !planned(h.fb.base,1,0)||!planned(h.fb.base+size-1,1,0)||
    (h.uart&&(!planned(h.uart,1,0)||!planned(h.uart+0x1b,1,0)))||!gpages_planned()||planned_leaf(0)){
   mmu_reason=9;return 0;
 }
 uart("M12 PRECOMMIT CRITICAL LEAF CHECK PASS\n");
 return 1;
}
static int install_tables(void){
 if(!prepare_tables()){
   uart("M12 PREPARE REJECT REASON=");serial_hex(mmu_reason);uart("\n");
   ttbr_after=reg_ttbr();uart(ttbr_after==old_ttbr?"M12 TTBR0 UNCHANGED\n":"M12 TTBR0 UNEXPECTED CHANGE\n");
   return 0;
 }
 uart("M12 COMMIT TTBR0 BEGIN TABLES=");serial_hex(pt_used);uart(" PAGES=");serial_hex(map_count);uart("\n");
 new_ttbr=(old_ttbr&0xffff000000000000ULL)|mmu_root;
 /* Preserve ASID, drop CnP. New mappings use global descriptors; invalidate EL1
    translations after replacing base. Identical VA/PA + attrs during the switch.
    Keep the already-validated TCR/MAIR/SCTLR and disabled TTBR1 walks unchanged. */
 __asm__ volatile("dsb ishst; msr ttbr0_el1,%0; isb; tlbi vmalle1is; dsb ish; isb"::"r"(new_ttbr):"memory");
 mmu_committed=1;
 ttbr_after=reg_ttbr();u64 new_tcr,new_mair,new_sctlr;
 __asm__ volatile("mrs %0,tcr_el1":"=r"(new_tcr));
 __asm__ volatile("mrs %0,mair_el1":"=r"(new_mair));
 __asm__ volatile("mrs %0,sctlr_el1":"=r"(new_sctlr));
 uart("M12 TTBR0 READBACK=");serial_hex(ttbr_after);uart("\n");
 if(ttbr_after!=new_ttbr||ttbr_after==old_ttbr||new_tcr!=old_tcr||new_mair!=old_mair||new_sctlr!=old_sctlr){
   uart("M12 SWITCH REGISTER FAIL\n");return 0;
 }
 /* Independently probe permissions and the new table base, before claiming OK. */
 u64 pc=(usize)brk_site,sp=(usize)&pc;
#ifdef M4_DISK_BOOT
 int tr=identity(pc,0)&&identity(sp,1)&&identity(h.pt_pool,1)&&identity(h.arena,1)&&identity(h.fb.base,1)&&
       (!h.uart||identity(h.uart,1))&&identity(m23_bar(),1)&&identity(m23_cfg(),1)&&gpages_identity();
 if(m4_sata_persist_bar_span())tr=tr&&identity(m4_sata_persist_bar(),1)&&identity(m4_sata_persist_cfg(),1)&&identity(m4_sata_persist_dma(),1)&&
    identity(m4_sata_persist_bar()+m4_sata_persist_bar_span()-1,1)&&identity(m4_sata_persist_dma()+m4_sata_persist_dma_span()-1,1);
#else
 int tr=identity(pc,0)&&identity(sp,1)&&identity(h.pt_pool,1)&&identity(h.arena,1)&&identity(h.fb.base,1)&&
       (!h.uart||identity(h.uart,1))&&identity(m3_sata_bar(),1)&&identity(m3_sata_cfg(),1)&&identity(m3_sata_dma(),1)&&identity(m23_bar(),1)&&identity(m23_cfg(),1)&&gpages_identity();
#endif
 int guard=(par_for(0,0)&1)!=0,ro=(par_for(pc,1)&1)!=0;
 uart(tr?"M12 TRANSLATION PASS\n":"M12 TRANSLATION FAIL\n");
 uart(guard?"M12 GUARD VA0 FAULT PASS\n":"M12 GUARD VA0 FAULT FAIL\n");
 uart(ro?"M12 CODE WRITE FAULT PASS\n":"M12 CODE WRITE FAULT FAIL\n");
 volatile u64*test=(volatile u64*)(usize)h.arena;
 u64 previous=*test;*test=0x5a5a1234cafe5678ULL;__asm__ volatile("dsb ish":::"memory");
 int mem=*test==0x5a5a1234cafe5678ULL;*test=previous;
 uart(mem?"M12 POST_SWITCH MEMORY PASS\n":"M12 POST_SWITCH MEMORY FAIL\n");
 int ok=tr&&guard&&ro&&mem;
 uart(ok?"M12 OWN TTBR0 PASS\n":"M12 OWN TTBR0 FAIL\n");
 return ok;
}

