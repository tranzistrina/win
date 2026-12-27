/* Strict single-CPU GICv2 backend without security extensions. No hardcoded MMIO base. */
enum {
 D_CTL=0x000,D_TYPER=0x004,D_ISEN=0x100,D_ICEN=0x180,D_ISPEND=0x200,
 D_ICPEND=0x280,D_ISACT=0x300,D_ICACT=0x380,D_PRIO=0x400,D_ICFG=0xc00,
 D_CPENDSGI=0xf10,D_PIDR2=0xfe8,
 C_CTL=0x000,C_PMR=0x004,C_BPR=0x008,C_IAR=0x00c,C_EOIR=0x010,C_RPR=0x014
};
static int irq_ok,irq_hw_ready;
static unsigned irq_lines;
static volatile unsigned irq_armed,irq_count,irq_bad;
static volatile u64 irq_start;
static volatile u64 irq_ticks[2],irq_ack[2],irq_ctl[2],irq_active_before[2],irq_active_after[2];
static u32 gic_read(u64 base,u32 off){return *(volatile u32*)(usize)(base+off);}
static void gic_write(u64 base,u32 off,u32 v){*(volatile u32*)(usize)(base+off)=v;}
static void mb(void){__asm__ volatile("dsb sy":::"memory");}
static void mask_irq(void){__asm__ volatile("msr daifset,#2; isb":::"memory");}
static void gic_disable(void){
 mask_irq();stop_timer();
 if(!irq_hw_ready)return;
 gic_write(h.irq.gicd,D_ICEN,1U<<h.irq.timer_ppi);
 gic_write(h.irq.gicd,D_ICPEND,1U<<h.irq.timer_ppi);
 gic_write(h.irq.gicc,C_CTL,0);gic_write(h.irq.gicd,D_CTL,0);mb();
}
static int v2_irq(trap_frame*f){
 if(!irq_hw_ready||!irq_armed)return 0;
 u32 ack=gic_read(h.irq.gicc,C_IAR),id=ack&0x3ffU;
 u64 ctl;__asm__ volatile("mrs %0,cntv_ctl_el0":"=r"(ctl));
 unsigned i=irq_count;u32 bit=1U<<h.irq.timer_ppi;
 if(i>=2||id!=h.irq.timer_ppi||(ctl&7)!=5){
   irq_bad=1;stop_timer();gic_write(h.irq.gicd,D_ICEN,bit);mb();
   if(id<1020)gic_write(h.irq.gicc,C_EOIR,ack);
   mb();gic_disable();irq_armed=0;
   uart("M14 UNEXPECTED IRQ IAR=");serial_hex(ack);uart(" CNTV_CTL=");serial_hex(ctl);uart("\n");
   return 0;
 }
 irq_ack[i]=ack;irq_ctl[i]=ctl;irq_ticks[i]=counter()-irq_start;
 irq_active_before[i]=!!(gic_read(h.irq.gicd,D_ISACT)&bit);
 stop_timer();gic_write(h.irq.gicd,D_ICEN,bit);
 mb();gic_write(h.irq.gicc,C_EOIR,ack);mb();
 irq_active_after[i]=!!(gic_read(h.irq.gicd,D_ISACT)&bit);
 irq_count=i+1;irq_armed=0;
 /* IRQ masked after ERET; no advance of ELR for asynchronous interrupts. */
 f->spsr|=1ULL<<7;
 return 1;
}
static int gic_init(void){
 if(h.irq.gic_reason)return 0;
 /* Safe, previously checked MMIO mappings; read hardware identity first. */
 u32 arch=(gic_read(h.irq.gicd,D_PIDR2)>>4)&15;
 u32 typer=gic_read(h.irq.gicd,D_TYPER);
 uart("M14 GICD_PIDR2_ARCH=");serial_hex(arch);uart(" TYPER=");serial_hex(typer);uart("\n");
 irq_lines=32*((typer&31)+1);if(irq_lines>1020)irq_lines=1020;
 /* Version 2 only, exactly 1 CPU interface, one security state (no group alias assumptions). */
 if(arch!=2||((typer>>5)&7)||(typer&(1U<<10))||irq_lines<32){
   h.irq.gic_reason=GIC_HW_UNSUPPORTED;return 0;
 }
 irq_hw_ready=1;mask_irq();stop_timer();
 gic_write(h.irq.gicc,C_CTL,0);gic_write(h.irq.gicd,D_CTL,0);mb();
 /* Quiesce previously enabled local and shared IRQs; SGIs can be fixed-enabled
    by hardware but no peer CPU exists. Clear SGI pending state explicitly. */
 for(unsigned bank=0;bank<(irq_lines+31)/32;bank++){
   gic_write(h.irq.gicd,D_ICEN+4*bank,0xffffffffU);
   gic_write(h.irq.gicd,D_ICPEND+4*bank,0xffffffffU);
 }
 for(unsigned i=0;i<4;i++)gic_write(h.irq.gicd,D_CPENDSGI+4*i,0xffffffffU);
 u32 bit=1U<<h.irq.timer_ppi;
 gic_write(h.irq.gicd,D_ICACT,bit);mb();
 unsigned shift=(h.irq.timer_ppi%16)*2;u32 off=D_ICFG+4*(h.irq.timer_ppi/16);
 u32 cfg=gic_read(h.irq.gicd,off);gic_write(h.irq.gicd,off,cfg&~(2U<<shift));
 *(volatile u8*)(usize)(h.irq.gicd+D_PRIO+h.irq.timer_ppi)=0x80;
 gic_write(h.irq.gicc,C_PMR,0xff);gic_write(h.irq.gicc,C_BPR,0);mb();
 if(gic_read(h.irq.gicd,off)&(2U<<shift))return 0;
 if((gic_read(h.irq.gicd,D_ISEN)&0xffff0000U)!=0)return 0;
 for(unsigned bank=1;bank<(irq_lines+31)/32;bank++)if(gic_read(h.irq.gicd,D_ISEN+4*bank))return 0;
 if((gic_read(h.irq.gicc,C_PMR)&0xff)<=0x80)return 0;
 return 1;
}
static int deliver_one(unsigned i,u64 target){
 if(!target||target>0x7fffffff||irq_count!=i||irq_bad)return 0;
 mask_irq();stop_timer();
 u32 bit=1U<<h.irq.timer_ppi;
 gic_write(h.irq.gicd,D_ICPEND,bit);gic_write(h.irq.gicd,D_ICACT,bit);
 gic_write(h.irq.gicd,D_ISEN,bit);mb();
 if((gic_read(h.irq.gicd,D_ISEN)&0xffff0000U)!=bit)return 0;
 gic_write(h.irq.gicd,D_CTL,1);gic_write(h.irq.gicc,C_CTL,1);mb();
 if(!(gic_read(h.irq.gicd,D_CTL)&1)||!(gic_read(h.irq.gicc,C_CTL)&1))return 0;
 irq_armed=1;irq_start=counter();
#ifdef M14_MASK_TIMER
 u64 enable=3; /* Separate negative-test ISO: timer IMASK prevents delivery. */
#else
 u64 enable=1;
#endif
 __asm__ volatile("msr cntv_tval_el0,%0; msr cntv_ctl_el0,%1; isb"::"r"(target),"r"(enable):"memory");
 __asm__ volatile("msr daifclr,#2; isb":::"memory");
 for(unsigned step=0;step<3000000;step++){
   if(irq_count!=i||irq_bad||counter()-irq_start>timer_hz)break;
 }
 mask_irq();irq_armed=0;gic_disable();
 u64 ctl,daif;__asm__ volatile("mrs %0,cntv_ctl_el0; mrs %1,daif":"=r"(ctl),"=r"(daif));
 int disarmed=!(ctl&1)&&(daif&(1U<<7))&&!(gic_read(h.irq.gicd,D_ISEN)&bit)&&
     !(gic_read(h.irq.gicd,D_ISACT)&bit)&&!(gic_read(h.irq.gicd,D_ISPEND)&bit)&&
     !(gic_read(h.irq.gicc,C_CTL)&1)&&!(gic_read(h.irq.gicd,D_CTL)&1);
 int ok=irq_count==i+1&&!irq_bad&&(irq_ack[i]&0x3ff)==h.irq.timer_ppi&&(irq_ctl[i]&7)==5&&
     irq_active_before[i]&&!irq_active_after[i]&&irq_ticks[i]>=target&&irq_ticks[i]<=timer_hz&&disarmed;
 if(irq_count==i&&!irq_bad)uart("M14 IRQ WAIT TIMEOUT (NO DELIVERY)\n");
 uart(disarmed?"M14 IRQ DISARM STATE PASS\n":"M14 IRQ DISARM STATE FAIL\n");
 char buf[24];number(buf,irq_count);uart("M14 IRQ COUNT=");uart(buf);
 uart(" IAR=");serial_hex(irq_ack[i]);uart(" EOI_ACTIVE_BEFORE=");serial_hex(irq_active_before[i]);
 uart(" EOI_ACTIVE_AFTER=");serial_hex(irq_active_after[i]);uart(" CNTV_CTL=");serial_hex(irq_ctl[i]);
 number(buf,target);uart(" TARGET=");uart(buf);number(buf,irq_ticks[i]);uart(" ELAPSED=");uart(buf);uart("\n");
 uart(ok?"M14 TIMER DELIVERED / DISARM PASS\n":"M14 TIMER DELIVERED / DISARM FAIL\n");
 return ok;
}
static int run_v2(void){
 uart("M14 ACPI GIC_VERSION=");serial_hex(h.irq.gic_version);uart(" CPU_COUNT=");serial_hex(h.irq.gic_cpu_count);
 uart(" GICD=");serial_hex(h.irq.gicd);uart(" GICC=");serial_hex(h.irq.gicc);uart(" PPI=");serial_hex(h.irq.timer_ppi);
 uart(" GTDT_FLAGS=");serial_hex(h.irq.timer_flags);uart("\n");
 if(h.irq.gic_reason){uart("M14 GIC NOT SUPPORTED REASON=");serial_hex(h.irq.gic_reason);uart("\n");return 0;}
 if(!gic_init()){
   gic_disable();uart("M14 GIC INIT REJECT REASON=");serial_hex(h.irq.gic_reason);uart("\n");return 0;
 }
 if(!timer_hz||!deliver_one(0,timer_hz/200)||!deliver_one(1,timer_hz/50)){
   gic_disable();uart("M14 REAL IRQ FAIL\n");return 0;
 }
 uart("M14 REAL IRQ PASS COUNT=2\n");return 1;
}

