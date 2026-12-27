/* One dedicated architectural timer IRQ, after M1.4's two-delivery proof.
 * USB/AHCI use polling, not interrupt callbacks. No guest or renderer in IRQ. */
static volatile unsigned periodic_armed,periodic_bad,periodic_count;
static volatile u64 periodic_deadline,periodic_delta,periodic_last;
static volatile unsigned periodic_active_seen;
static unsigned periodic_wait_begin,periodic_waiting,periodic_wait_logged;

static int m3_disarm(void){
 mask_irq();stop_timer();
 if(h.irq.gic_version==3)return v3_stop();
 gic_disable();
 if(!irq_hw_ready)return 1;
 u32 bit=1U<<h.irq.timer_ppi;u64 ctl,flags;
 SYS_READ(cntv_ctl_el0,ctl);SYS_READ(daif,flags);
 return !(ctl&1)&&(flags&128)&&!(gic_read(h.irq.gicd,D_CTL)&1)&&!(gic_read(h.irq.gicc,C_CTL)&1)&&
 !((gic_read(h.irq.gicd,D_ISEN)|gic_read(h.irq.gicd,D_ISACT)|gic_read(h.irq.gicd,D_ISPEND))&bit);
}
static void periodic_program(void){
 /* Signed TVAL limit was checked at init. CVAL is absolute: the very same
    deadline is checked on interrupt entry, avoiding timer-write races. */
 u64 now=counter();periodic_deadline=now+periodic_delta;
 SYS_WRITE(cntv_cval_el0,periodic_deadline);SYS_WRITE(cntv_ctl_el0,1);
}
static int periodic_irq(trap_frame*f){
 int v3=h.irq.gic_version==3;
 u64 iar,ctl,prior,after;
 u64 bank=v3?v3_sgi:h.irq.gicd;
 u32 bit=1U<<h.irq.timer_ppi;
 if(v3){SYS_READ(icc_iar1_el1,iar);mb();SYS_READ(icc_rpr_el1,prior);}
 else {iar=gic_read(h.irq.gicc,C_IAR);mb();prior=gic_read(h.irq.gicc,C_RPR);}
 SYS_READ(cntv_ctl_el0,ctl);
 u32 id=(u32)iar&(v3?0xffffffU:0x3ffU);
 int active=!!(gic_read(bank,D_ISACT)&bit);
 u64 now=counter();
 /* Valid source, actual expired timer and current-EL, unmasked previous context.
    No software interrupt or manual handler entry can increment the count. */
 int ok=id==h.irq.timer_ppi&&(ctl&7)==5&&(prior&255)<255&&
     ((f->spsr&0x8f)==5)&&now>=periodic_deadline&&now>=periodic_last&&(v3||active);
 stop_timer();
 if(v3){if(!(id>=1020&&id<=1023))v3_eoi(id);SYS_READ(icc_rpr_el1,after);}
 else {if(id<1020)gic_write(h.irq.gicc,C_EOIR,(u32)iar);mb();after=gic_read(h.irq.gicc,C_RPR);}
 ok=ok&&(after&255)==255&&!(gic_read(bank,D_ISACT)&bit);
 if(!ok||periodic_count==~0U){
   periodic_bad=1;periodic_armed=0;
   (void)m3_disarm();
   uart("M3 PERIODIC IRQ REJECT IAR=");serial_hex(iar);uart(" CTL=");serial_hex(ctl);uart("\n");
   return 0; /* fatal unexpected vector; preserve trap frame and diagnostics. */
 }
 periodic_active_seen+=!!active;periodic_last=now;periodic_count++;
 periodic_program();
 return 1; /* No PC or SPSR edit, ordinary asynchronous ERET. */
}
static int timer_irq_handler(trap_frame*f){
 if(periodic_armed)return periodic_irq(f);
 return h.irq.gic_version==3?v3_irq(f):v2_irq(f);
}
static int periodic_start(void){
 u32 bit=1U<<h.irq.timer_ppi;mask_irq();stop_timer();
 periodic_delta=timer_hz/50;
 if(!periodic_delta||periodic_delta>0x7fffffff)return 0;
 if(h.irq.gic_version==3){
   u64 rpr,grp;SYS_READ(icc_rpr_el1,rpr);
   if(!v3_owned||(rpr&255)!=255||((gic_read(v3_sgi,D_ISACT)|gic_read(v3_sgi,D_ISPEND))&bit))return 0;
   gic_write(v3_sgi,D_ISEN,bit);mb();
   if(gic_read(v3_sgi,D_ISEN)!=bit)return 0;
   gic_write(h.irq.gicd,D_CTL,v3_dist_idle|V3_GROUP1_ENABLE);
   if(!dist_sync()||!(gic_read(h.irq.gicd,D_CTL)&V3_GROUP1_ENABLE))return 0;
   SYS_WRITE(icc_igrpen1_el1,1);SYS_READ(icc_igrpen1_el1,grp);if(!(grp&1))return 0;
 }else{
   if(!irq_hw_ready||(gic_read(h.irq.gicc,C_RPR)&255)!=255||
      ((gic_read(h.irq.gicd,D_ISACT)|gic_read(h.irq.gicd,D_ISPEND))&bit))return 0;
   gic_write(h.irq.gicd,D_ISEN,bit);mb();
   if((gic_read(h.irq.gicd,D_ISEN)&0xffff0000U)!=bit)return 0;
   gic_write(h.irq.gicd,D_CTL,1);gic_write(h.irq.gicc,C_CTL,1);mb();
   if(!(gic_read(h.irq.gicd,D_CTL)&1)||!(gic_read(h.irq.gicc,C_CTL)&1))return 0;
 }
 periodic_count=periodic_bad=periodic_waiting=periodic_wait_logged=periodic_active_seen=0;
 periodic_last=0;periodic_armed=1;periodic_program();
 __asm__ volatile("msr daifclr,#2; isb":::"memory");
 uart("M3 PERIODIC 20MS TIMER ARMED FOR POLLING GUEST\n");return 1;
}
/* Returns 1 = periodic active; 0 = deliberately masked fallback with safe
 * cleanup; -1 = cannot establish safe cleanup, do not start a guest. */
static int m3_timer_setup(void){
 irq_ok=run_irq_test();
 if(irq_ok&&probe_once("M3 POST_PROBE")&&periodic_start())return 1;
 if(!m3_disarm())return -1;
 uart("M3 PERIODIC DISABLED: MASKED POLLING FALLBACK\n");return 0;
}
void m3_timer_wait_begin(void){
 periodic_waiting=1;periodic_wait_begin=periodic_count;periodic_wait_logged=0;
}
/* Called by the original USB polling loop, outside interrupt context. */
void m3_timer_observe_input(void){
 unsigned n=periodic_count;
 if(periodic_armed&&periodic_waiting&&!periodic_wait_logged&&n-periodic_wait_begin>=3){
   periodic_wait_logged=1;uart("M3 WHILE GETMESSAGE BLOCKED IRQ DELTA=");
   char s[24];number(s,n-periodic_wait_begin);uart(s);uart("\n");
 }
}
static int m3_timer_finish(int ready){
 mask_irq();periodic_armed=0;
 int clean=m3_disarm();
 if(ready!=1){uart(clean?"M3 MASKED POLLING CLEANUP PASS\n":"M3 MASKED POLLING CLEANUP FAIL\n");return clean;}
 u64 rpr;if(h.irq.gic_version==3){SYS_READ(icc_rpr_el1,rpr);}
 else rpr=gic_read(h.irq.gicc,C_RPR);
 clean=clean&&(rpr&255)==255;
 int brk=clean&&probe_once("M3 POST_PERIODIC");
 char s[24];uart("M3 PERIODIC DISARM ");uart(clean?"PASS":"FAIL");
 uart(" COUNT=");number(s,periodic_count);uart(s);uart(" RAW_ACTIVE_SEEN=");number(s,periodic_active_seen);uart(s);
 uart(" WAIT_DELTA=");number(s,periodic_waiting?periodic_count-periodic_wait_begin:0);uart(s);uart("\n");
 int ok=clean&&brk&&!periodic_bad;
 uart(ok?"M3 PERIODIC IRQ CLEANUP PASS\n":"M3 PERIODIC IRQ CLEANUP FAIL\n");return ok;
}
static void m3_timer_status(int ready,int done){
 char s[24];box(30,302,540,10,0x112a32);
 if(ready!=1){letters(30,302,"Timer IRQ unavailable; DAIF-masked fallback",1,0xf4bc6a);return;}
 letters(30,302,done?"Periodic GIC timer / disarmed:":"Periodic GIC timer running:",1,done?0x65ef9b:0xf4bc6a);
 number(s,periodic_count);letters(228,302,s,1,0xffffff);
}
