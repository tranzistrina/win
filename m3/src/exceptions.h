/* EL1-only synchronous exception test and architectural virtual timer, IRQ masked. */
typedef struct {
 u64 x[31],vector,elr,spsr,esr,far;
} trap_frame;
_Static_assert(sizeof(trap_frame)==288 && OFF(trap_frame,x[30])==240 &&
 OFF(trap_frame,vector)==248 && OFF(trap_frame,elr)==256 &&
 OFF(trap_frame,spsr)==264 && OFF(trap_frame,esr)==272 && OFF(trap_frame,far)==280,
 "assembly trap-frame ABI");
extern const u8 exception_vectors[],exception_vectors_end[],brk_site[];
extern int brk_probe(void);
static int timer_irq_handler(trap_frame*f);
extern int guarded_read32(u64 address,u64*out),guarded_read64(u64 address,u64*out),probe_sre(void);
extern const u8 gprobe_read32[],gprobe_read64[],gprobe_sre_read[],gprobe_sre_write[],gprobe_sre_check[],gprobe_failed[];
static volatile u64 trap_count,esr_last,elr_last,spsr_last;
static volatile int brk_armed,fatal_active;
static u64 timer_hz,timer_elapsed[2],timer_target[2];
static int vectors_ready,timer_ok;
static void serial_hex(u64 n){
 static const char*d="0123456789ABCDEF";
 for(unsigned i=0;i<16;i++)uart_put(d[(n>>((15-i)*4))&15]);
}
void trap_handler(trap_frame*f){
 if(f->vector==5&&timer_irq_handler(f))return;
 u64 ec=(f->esr>>26)&0x3f;
 if(f->vector==4 && (f->spsr&0x3cf)==0x3c5 &&
    ((ec==0x25 && !(f->esr&(1U<<6)) && (f->elr==(usize)gprobe_read32||f->elr==(usize)gprobe_read64)) ||
     ((ec==0||ec==0x18)&&(f->elr==(usize)gprobe_sre_read||f->elr==(usize)gprobe_sre_write||f->elr==(usize)gprobe_sre_check)))){
   f->elr=(usize)gprobe_failed;
   return;
 }
 /* Only one intentionally armed BRK at this specific instruction can resume. */
 if(!fatal_active && brk_armed && !trap_count && f->vector==4 && ec==0x3c &&
    (f->esr&(1ULL<<25)) && (f->esr&0xffff)==0x361 &&
    f->elr==(usize)brk_site && (f->spsr&0xf)==5 &&
    (f->spsr&0x3c0)==0x3c0 && ((usize)f&15)==0){
   trap_count=1;esr_last=f->esr;elr_last=f->elr;spsr_last=f->spsr;brk_armed=0;
   f->elr+=4;
   return;
 }
 if(!fatal_active){
   fatal_active=1;
   uart("M11 UNEXPECTED EXCEPTION VECTOR=");serial_hex(f->vector);
   uart(" ESR=");serial_hex(f->esr);uart(" ELR=");serial_hex(f->elr);uart(" FAR=");serial_hex(f->far);uart("\n");
 }
 for(;;)__asm__ volatile("wfe");
}
static int setup_vectors(void){
 u64 base=(usize)exception_vectors,readback=0,spselect,mask;
 if(base&2047||(u64)(usize)exception_vectors_end-base!=2048)return 0;
 __asm__ volatile("mrs %0,spsel":"=r"(spselect));
 __asm__ volatile("mrs %0,daif":"=r"(mask));
 if(spselect!=1||(mask&0x3c0)!=0x3c0)return 0;
 __asm__ volatile("msr vbar_el1,%1; isb; mrs %0,vbar_el1":"=r"(readback):"r"(base):"memory");
 if(readback!=base)return 0;
 uart("M11 VBAR_EL1=");serial_hex(readback);uart(" SIZE=2048 SPSEL=1 DAIF=MASKED\n");
 return 1;
}
static u64 counter(void){u64 n;__asm__ volatile("isb; mrs %0,cntvct_el0":"=r"(n)::"memory");return n;}
static void stop_timer(void){__asm__ volatile("msr cntv_ctl_el0,xzr; isb":::"memory");}
static int one_timer(unsigned i,u64 ticks){
 if(!ticks||ticks>0x7fffffff)return 0;
 stop_timer();
 u64 start=counter(),ctl=0,now=start,enable=3;
 timer_target[i]=ticks;
 /* ENABLE | IMASK; IRQ remains masked globally and at the timer. */
 __asm__ volatile("msr cntv_tval_el0,%0; msr cntv_ctl_el0,%1; isb"::"r"(ticks),"r"(enable):"memory");
 int expired=0;
 for(unsigned step=0;step<2000000;step++){
   now=counter();__asm__ volatile("mrs %0,cntv_ctl_el0":"=r"(ctl));
   if((ctl&7)==7){/* Count after observing status; host scheduling may interrupt between reads. */now=counter();expired=1;break;}
   if(now-start>timer_hz)break;
 }
 timer_elapsed[i]=now-start;
 stop_timer();u64 disabled;__asm__ volatile("mrs %0,cntv_ctl_el0":"=r"(disabled));
 return expired && timer_elapsed[i]>=ticks && timer_elapsed[i]<=timer_hz && !(disabled&1);
}
static int probe_once(const char*label){
 trap_count=0;brk_armed=1;
 int registers_ok=brk_probe();
 int ok=registers_ok && trap_count==1&&!brk_armed;
 uart(label);uart(ok?" BRK_ERET PASS ESR=":" BRK_ERET FAIL ESR=");
 serial_hex(esr_last);uart(" ELR=");serial_hex(elr_last);uart(" SPSR=");serial_hex(spsr_last);uart("\n");
 return ok;
}
static void run_timer_tests(void){
 __asm__ volatile("mrs %0,cntfrq_el0":"=r"(timer_hz));
 if(timer_hz<200||timer_hz>0xffffffffULL){uart("M11 TIMER INVALID FREQUENCY\n");return;}
 int short_ok=one_timer(0,timer_hz/200);
 int long_ok=one_timer(1,timer_hz/50);
 timer_ok=short_ok&&long_ok;
 char buf[24];number(buf,timer_hz);uart("M11 CNTFRQ_HZ=");uart(buf);uart("\n");
 for(unsigned i=0;i<2;i++){
   number(buf,timer_target[i]);uart("M11 TIMER TARGET_TICKS=");uart(buf);
   number(buf,timer_elapsed[i]);uart(" ELAPSED_TICKS=");uart(buf);uart("\n");
 }
 uart(timer_ok?"M11 MASKED_TIMER PASS (NO IRQ)\n":"M11 MASKED_TIMER FAIL\n");
}

