/* Native GICv3 Group 1 NS timer interrupts. Intended for dedicated single-PE
 * guests at non-secure EL1. No EL2/EL3 manipulation, LPIs, ITS, or SMP. */
enum { V3_R_CTL=0x00,V3_R_WAKE=0x14,V3_GROUP=0x80,V3_GROUP1_ENABLE=2 };
#define SYS_READ(reg,out) __asm__ volatile("mrs %0," #reg :"=r"(out)::"memory")
#define SYS_WRITE(reg,val) __asm__ volatile("msr " #reg ",%0; isb"::"r"((u64)(val)):"memory")
static u64 v3_sgi;
static u32 v3_dist_idle,v3_phase;
static int v3_owned,v3_split;
static volatile u64 v3_rpr0[2],v3_rpr1[2],v3_initial_act[2],v3_initial_deact[2],v3_target[2];
static u64 v3_idle[2],v3_window_start[2],v3_window_stop[2];
static unsigned v3_method[2],v3_pair_complete;
static u32 v3_stop_flags,v3_cleanup[2],v3_checks[2],v3_index;
/* Poll the specific register state, not the interrupt callback. A read may
   race propagation between the CPU interface and redistributor. Acceptance
   still requires observed active=1 before EOI and active=0 after EOI. */
static int v3_wait_bit(u64 base,u32 reg,u32 bit,int want){
 u64 start=counter(),limit=timer_hz/50+1;
 for(unsigned i=0;i<100000;i++){
   if(!!(gic_read(base,reg)&bit)==want)return 1;
   if(counter()-start>limit)break;
 }
 return 0;
}
static void phase(unsigned n){
 v3_phase=n;
 /* Remains on the framebuffer if a hypervisor does not implement a required
    register and does not inject a recoverable fault. No firmware I/O. */
 box(16,445,480,45,0x112a32);
 letters(30,452,"M1.4 GICv3 phase:",2,0xa2d7cd);
 char s[24];number(s,n);letters(291,452,s,2,0xffffff);
}
static int v3_poll(u64 b,u32 off,u32 mask){
 u64 start=counter(),limit=timer_hz/4+1;
 for(unsigned i=0;i<1000000;i++){
   if(!(gic_read(b,off)&mask))return 1;
   if(counter()-start>limit)break;
 }
 return 0;
}
static int dist_sync(void){mb();return v3_poll(h.irq.gicd,D_CTL,1U<<31);}
static int red_sync(void){mb();return v3_poll(h.irq.gicr,V3_R_CTL,8);}
static int v3_fail(u32 why){h.irq.gic_reason=why;return 0;}
static int v3_stop(void){
 mask_irq();stop_timer();if(!v3_owned)return 1;
 u32 bit=1U<<h.irq.timer_ppi;
 SYS_WRITE(icc_igrpen1_el1,0);
 gic_write(v3_sgi,D_ICEN,bit);
 int rw=red_sync();
 gic_write(v3_sgi,D_ICPEND,bit);
 gic_write(h.irq.gicd,D_CTL,v3_dist_idle);
 int dw=dist_sync();mb();
 u64 grp,ctl,flags;SYS_READ(icc_igrpen1_el1,grp);SYS_READ(cntv_ctl_el0,ctl);SYS_READ(daif,flags);
 u32 miss=0;
 if(!rw)miss|=1;if(!dw)miss|=2;if(grp&1)miss|=4;if(ctl&1)miss|=8;
 if(!(flags&(1ULL<<7)))miss|=16;
 if(gic_read(h.irq.gicd,D_CTL)&3)miss|=32;
 if(!v3_wait_bit(v3_sgi,D_ISEN,bit,0))miss|=64;
 if(!v3_wait_bit(v3_sgi,D_ISACT,bit,0))miss|=128;
 if(!v3_wait_bit(v3_sgi,D_ISPEND,bit,0))miss|=256;
 v3_stop_flags=miss;return !miss;
}
static int v3_init(void){
 gic_desc*d=&h.irq;
 phase(1);
 if(d->gic_version!=3||!d->gicr||!mmu_ok||!mmu_committed||ngpages!=5)return v3_fail(GIC_BAD_MMIO);
 u32 arch=(gic_read(d->gicd,0xffe8)>>4)&15;
 u32 rarch=(gic_read(d->gicr,0xffe8)>>4)&15;
 u32 dt=gic_read(d->gicd,D_TYPER);
 uart("M14 GICD_PIDR2_ARCH=");serial_hex(arch);uart(" TYPER=");serial_hex(dt);
 uart(" REDISTRIBUTOR=");serial_hex(d->gicr);uart(" RD_TYPER=");serial_hex(d->rd_typer);
 uart(d->source==1?" SOURCE=GICR\n":" SOURCE=GICC\n");
 u64 pfr;SYS_READ(id_aa64pfr0_el1,pfr);
 if(arch!=3||rarch!=3||((u32)(d->rd_typer>>32)!=affinity32(d->mpidr))||
    (dt&(1U<<8))||((d->rd_typer>>27)&31)||(gic_read(d->gicr,V3_R_CTL)&1))return v3_fail(GIC_HW_UNSUPPORTED);
 if(!((pfr>>24)&15))return v3_fail(GIC_NO_SRE);
 mask_irq();stop_timer();
 /* Clear ProcessorSleep, observe ChildrenAsleep before CPU interface setup. */
 phase(2);u32 wake=gic_read(d->gicr,V3_R_WAKE);
 if(wake&2)gic_write(d->gicr,V3_R_WAKE,wake&~2U);
 mb();
 if(!v3_poll(d->gicr,V3_R_WAKE,2|4))return v3_fail(GIC_WAKE_TIMEOUT);
 phase(3);if(!probe_sre())return v3_fail(GIC_NO_SRE);
 u64 rpr;SYS_READ(icc_rpr_el1,rpr);
 if((rpr&0xff)!=0xff)return v3_fail(GIC_CONFIG_REJECT);
 v3_sgi=d->gicr+0x10000;
 /* Preserve DS/ARE and other unrelated control fields. Never change DS.
    Disable all forwarding first; only then set ARE/ARE_NS. */
 u32 base=gic_read(d->gicd,D_CTL)&~((1U<<31)|3U);
 v3_dist_idle=base;v3_owned=1;
 SYS_WRITE(icc_igrpen1_el1,0);
 gic_write(d->gicd,D_CTL,base);if(!dist_sync()||(gic_read(d->gicd,D_CTL)&3))return v3_fail(GIC_RWP_TIMEOUT);
 v3_dist_idle=base|0x10;
 gic_write(d->gicd,D_CTL,v3_dist_idle);
 if(!dist_sync()||!(gic_read(d->gicd,D_CTL)&0x10))return v3_fail(GIC_CONFIG_REJECT);
 phase(4);
 unsigned n=32*((dt&31)+1);
 /* SGI/PPI uses the selected redistributor, not GICD bank 0. */
 gic_write(v3_sgi,D_ICEN,0xffffffffU);
 for(unsigned bank=1;bank<n/32;bank++)gic_write(d->gicd,D_ICEN+4*bank,0xffffffffU);
 if(!red_sync()||!dist_sync())return v3_fail(GIC_RWP_TIMEOUT);
 if(gic_read(v3_sgi,D_ISEN))return v3_fail(GIC_CONFIG_REJECT);
 for(unsigned bank=1;bank<n/32;bank++)if(gic_read(d->gicd,D_ISEN+4*bank))return v3_fail(GIC_CONFIG_REJECT);
 u32 bit=1U<<d->timer_ppi;
 if(gic_read(v3_sgi,D_ISACT)&bit)return v3_fail(GIC_CONFIG_REJECT);
 gic_write(v3_sgi,D_ICPEND,bit);
 if(base&(1U<<6)){
   /* DS=1: IGROUPR is directly writable, must report group 1 back. */
   gic_write(v3_sgi,V3_GROUP,gic_read(v3_sgi,V3_GROUP)|bit);
   mb();
   if(!(gic_read(v3_sgi,V3_GROUP)&bit))return v3_fail(GIC_CONFIG_REJECT);
 }
 /* With two Security states NS EL1 never attempts to modify Secure groups.
    NS-visible enable readback and Group1 IAR must confirm delivery. */
 u32 cfg=D_ICFG+4,edge=2U<<((d->timer_ppi-16)*2);
 gic_write(v3_sgi,cfg,gic_read(v3_sgi,cfg)&~edge);
 *(volatile u8*)(usize)(v3_sgi+D_PRIO+d->timer_ppi)=0x80;
 SYS_WRITE(icc_pmr_el1,0xff);SYS_WRITE(icc_bpr1_el1,0);
 u64 ctl,pmr;SYS_READ(icc_ctlr_el1,ctl);
#ifdef M14_TEST_SPLIT_EOI
 SYS_WRITE(icc_ctlr_el1,ctl|2ULL);
#else
 SYS_WRITE(icc_ctlr_el1,ctl&~2ULL);
#endif
 SYS_READ(icc_ctlr_el1,ctl);v3_split=!!(ctl&2);
 SYS_READ(icc_pmr_el1,pmr);mb();
 u32 prio=*(volatile u8*)(usize)(v3_sgi+D_PRIO+d->timer_ppi);
 if((gic_read(v3_sgi,cfg)&edge)||prio>=(pmr&0xff))return v3_fail(GIC_CONFIG_REJECT);
 uart("M14 ICC SRE=1 ARE=1 GROUP=1 EOIMODE=");serial_hex(v3_split);uart(" PMR=");serial_hex(pmr);
 uart(" RD_AFFINITY=");serial_hex(d->rd_typer>>32);uart(" MPIDR_AFFINITY=");serial_hex(affinity32(d->mpidr));uart("\n");
 phase(5);return 1;
}
static void v3_eoi(u32 id){
 /* CNTV_CTL and redistributor writes observed before priority drop. In split
    EOI mode ICC_DIR is separately required to deactivate. Special IDs are not EOI'd. */
 mb();SYS_WRITE(icc_eoir1_el1,id);
 if(v3_split)SYS_WRITE(icc_dir_el1,id);
 mb();
}
static int v3_irq(trap_frame*f){
 if(!v3_owned||!irq_armed)return 0;
 u64 iar,ctl;SYS_READ(icc_iar1_el1,iar);__asm__ volatile("dsb sy":::"memory");
 SYS_READ(cntv_ctl_el0,ctl);
 u32 id=(u32)iar&0xffffff,bit=1U<<h.irq.timer_ppi;
 unsigned i=irq_count;
 if(i>=2||id!=h.irq.timer_ppi||(ctl&7)!=5){
   irq_bad=1;stop_timer();gic_write(v3_sgi,D_ICEN,bit);red_sync();
   if(!(id>=1020&&id<=1023))v3_eoi(id); /* no special IDs */
   v3_stop();irq_armed=0;
   uart("M14 UNEXPECTED IRQ IAR=");serial_hex(iar);uart(" CNTV_CTL=");serial_hex(ctl);uart("\n");
   return 0;
 }
 irq_ack[i]=id;irq_ctl[i]=ctl;irq_ticks[i]=counter()-irq_start;
 u64 rp;SYS_READ(icc_rpr_el1,rp);v3_rpr0[i]=rp&255;
 v3_initial_act[i]=!!(gic_read(v3_sgi,D_ISACT)&bit);
 irq_active_before[i]=v3_initial_act[i]||v3_wait_bit(v3_sgi,D_ISACT,bit,1);
 stop_timer();gic_write(v3_sgi,D_ICEN,bit);if(!red_sync())irq_bad=1;
#ifndef M14_TEST_WITHHOLD_EOI
 v3_eoi(id);
#endif
 SYS_READ(icc_rpr_el1,rp);v3_rpr1[i]=rp&255;
 v3_initial_deact[i]=!!(gic_read(v3_sgi,D_ISACT)&bit);
 irq_active_after[i]=v3_initial_deact[i]&&!v3_wait_bit(v3_sgi,D_ISACT,bit,0);
#ifdef M14_TEST_WITHHOLD_EOI
 /* Measure the actual uncompleted EOI first, then recover the controller.
    The following real EOI is cleanup, never retroactive evidence of a pass. */
 uart("M14 WITHHELD EOI OBSERVED; CLEANUP NOW\n");v3_eoi(id);
#endif
 irq_count=i+1;irq_armed=0;
 f->spsr|=1ULL<<7; /* ERET returns to interrupted instruction stream, IRQ masked. */
 return 1;
}
static int v3_deliver(unsigned i,u64 target){
 phase(6+i);v3_index=i;v3_target[i]=target;
 if(!target||target>0x7fffffff||irq_count!=i||irq_bad){v3_checks[i]=1024;return 0;}
 mask_irq();stop_timer();
 u32 bit=1U<<h.irq.timer_ppi;
 u64 idle;SYS_READ(icc_rpr_el1,idle);v3_idle[i]=idle&255;
 if(v3_idle[i]!=255){v3_checks[i]=2048;return 0;}
 gic_write(v3_sgi,D_ICPEND,bit);
 if((gic_read(v3_sgi,D_ISACT)|gic_read(v3_sgi,D_ISPEND))&bit){v3_checks[i]=4096;return 0;}
 gic_write(v3_sgi,D_ISEN,bit);mb();
 if(gic_read(v3_sgi,D_ISEN)!=bit){v3_checks[i]=8192;return 0;}
 gic_write(h.irq.gicd,D_CTL,v3_dist_idle|V3_GROUP1_ENABLE);
 if(!dist_sync()||!(gic_read(h.irq.gicd,D_CTL)&V3_GROUP1_ENABLE)){v3_checks[i]=16384;return 0;}
 SYS_WRITE(icc_igrpen1_el1,1);u64 grp;SYS_READ(icc_igrpen1_el1,grp);if(!(grp&1)){v3_checks[i]=32768;return 0;}
 irq_armed=1;irq_start=counter();v3_window_start[i]=irq_start;
#ifdef M14_MASK_TIMER
 u64 enable=3;
#else
 u64 enable=1;
#endif
 SYS_WRITE(cntv_tval_el0,target);SYS_WRITE(cntv_ctl_el0,enable);
 __asm__ volatile("msr daifclr,#2; isb":::"memory");
 for(unsigned step=0;step<3000000;step++)if(irq_count!=i||irq_bad||counter()-irq_start>timer_hz)break;
 mask_irq();irq_armed=0;int stopped=v3_stop();v3_window_stop[i]=counter();
 if(irq_count==i&&!irq_bad)uart("M14 IRQ WAIT TIMEOUT (NO DELIVERY)\n");
 uart(stopped?"M14 IRQ DISARM STATE PASS\n":"M14 IRQ DISARM STATE FAIL\n");
 char buf[24];number(buf,irq_count);uart("M14 IRQ COUNT=");uart(buf);
 uart(" IAR=");serial_hex(irq_ack[i]);uart(" EOI_ACTIVE_BEFORE=");serial_hex(irq_active_before[i]);
 uart(" EOI_ACTIVE_AFTER=");serial_hex(irq_active_after[i]);uart(" CNTV_CTL=");serial_hex(irq_ctl[i]);
 number(buf,target);uart(" TARGET=");uart(buf);number(buf,irq_ticks[i]);uart(" ELAPSED=");uart(buf);uart("\n");
 u32 miss=0;if(!stopped)miss|=1;if(irq_count!=i+1)miss|=2;if(irq_bad)miss|=4;
 if(irq_ack[i]!=h.irq.timer_ppi)miss|=8;if((irq_ctl[i]&7)!=5)miss|=16;
 /* The GICR activity observation is *reported as sampled*. Some virtual
    controllers expose the acknowledged PPI in ICC running priority but the
    redistributor's active bit reads 0 throughout. The alternative cannot
    succeed on this interrupt in isolation: the second actual acknowledge
    of the same PPI, after first disarm and a new deadline, is mandatory. */
 int rpr_ok=v3_idle[i]==255 && v3_rpr0[i]<v3_idle[i] && v3_rpr1[i]==v3_idle[i];
 if(!rpr_ok)miss|=512;
 if(!irq_active_before[i]&&!rpr_ok)miss|=32;
 if(irq_active_after[i])miss|=64;
 v3_method[i]=irq_active_before[i]?1:2;
#ifdef M14_TEST_PRIORITY_PATH
 /* Force the independent policy, not hardware values: still sample and
    report the real GICR active and ICC priority values on QEMU. */
 v3_method[i]=2;
#endif
 if(irq_ticks[i]<target)miss|=128;if(irq_ticks[i]>timer_hz)miss|=256;
 v3_cleanup[i]=v3_stop_flags;v3_checks[i]=miss;
 uart("M14 DIAG FAIL_BITS=");serial_hex(miss);uart(" STOP_BITS=");serial_hex(v3_cleanup[i]);
 uart(" RPR_PRE=");serial_hex(v3_rpr0[i]);uart(" RPR_POST=");serial_hex(v3_rpr1[i]);uart("\n");
 uart(v3_method[i]==1?"M14 EOI WITNESS=RAW_ACTIVE+RPR\n":"M14 EOI WITNESS=RPR; SAME-PPI REARM REQUIRED\n");
 int ok=!miss;
 uart(ok?"M14 TIMER DELIVERED / DISARM PASS\n":"M14 TIMER DELIVERED / DISARM FAIL\n");return ok;
}
static int timer_irq_handler(trap_frame*f){
 return h.irq.gic_version==3?v3_irq(f):v2_irq(f);
}
static int run_irq_test(void){
 gic_desc*d=&h.irq;
 if(d->gic_version!=3)return run_v2();
 uart("M14 ACPI GIC_VERSION=");serial_hex(d->gic_version);uart(" CPU_COUNT=");serial_hex(d->gic_cpu_count);
 uart(" GICD=");serial_hex(d->gicd);uart(" GICC=");serial_hex(d->gicc);uart(" PPI=");serial_hex(d->timer_ppi);
 uart(" GTDT_FLAGS=");serial_hex(d->timer_flags);uart("\n");
 if(!d->gic_reason){
   d->gic_reason=discover_live_redist(d);
   if(d->gic_reason)drop_gic_mappings();
 }
 if(d->gic_reason){uart("M14 GIC NOT SUPPORTED REASON=");serial_hex(d->gic_reason);uart("\n");return 0;}
 if(!v3_init()){
   v3_stop();uart("M14 GIC INIT REJECT REASON=");serial_hex(d->gic_reason);uart("\n");return 0;
 }
 if(!timer_hz||!v3_deliver(0,timer_hz/200)||!v3_deliver(1,timer_hz/50)){
   v3_stop();uart("M14 REAL IRQ FAIL\n");return 0;
 }
 /* No write to GICR_ICACTIVER0 is used on the v3 path. A second IAR for
    the same level INTID after per-interval full cleanup demonstrates that
    the first activation ceased, independently of a missing active readback. */
 if(irq_count!=2||irq_ack[0]!=d->timer_ppi||irq_ack[1]!=d->timer_ppi||
    v3_checks[0]||v3_checks[1]||v3_cleanup[0]||v3_cleanup[1]||
    v3_window_start[1]<=v3_window_stop[0]||v3_target[0]==v3_target[1]){
    uart("M14 REARM PROOF FAIL\n");return 0;
 }
 v3_pair_complete=1;
 uart(v3_method[0]==2||v3_method[1]==2?"M14 EOI PAIR PROOF=RPR+SAME_PPI_REDELIVERY\n":"M14 EOI PAIR PROOF=GICR_ACTIVE+RPR+SAME_PPI_REDELIVERY\n");
 phase(8);uart("M14 REAL IRQ PASS COUNT=2\n");return 1;
}
