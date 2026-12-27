#include "ne.h"
#include "x86.h"
#include "win16.h"
#include "wm.h"
#include "task.h"
#include "ne_fixture.h"
#ifdef AARCH64_PROBE
#include "a64_runtime.h"
#define assert(x) do { if(!(x)) probe_fail(#x); } while(0)
#else
#include <assert.h>
#include <stdio.h>
#include <string.h>
#endif
/* The original inh Desk 5x7 bitmap glyphs (not original Windows assets). */
typedef uint8_t u8;
#include "test_font.h"
#define FW 240
#define FH 135
#define THUNK_VERSION 0u
#define THUNK_BOX 2u
#define THUNK_SELECTOR 0x5007u

typedef struct {
 w16_vm vm; x86_cpu cpu; x86_bus bus; uint8_t heap[65536],arena[4096],thunk[4];
 ne_image im; ne_mapping maps[2];ne_workspace scratch;ne_loaded loaded;
 uint8_t fixture[FIXTURE_SIZE];
 uint32_t fb[FW*FH]; wm_state window; wm_handle dialog; w16_handle user;
 char message[64],caption[32]; unsigned calls,guest_steps,slices; x86_result last;
} env;
static env e;
static uint8_t *map(void *opaque,uint16_t s,uint16_t o,uint32_t n,x86_access access){
 env*q=opaque;uint8_t perm=access==X86_READ?W16_SEG_READ:access==X86_WRITE?W16_SEG_WRITE:W16_SEG_EXEC;
 return w16_mem_map(&q->vm,w16_ptr(s,o),n,perm);
}
static int string_guest(w16_vm *vm,w16_far p,char*out,size_t max){
 for(size_t i=0;i<max;i++){if((unsigned)w16_off(p)+i>65535u)return 0;uint8_t v;if(w16_mem_read(vm,w16_ptr(w16_sel(p),(uint16_t)(w16_off(p)+i)),&v,1)!=W16_OK)return 0;out[i]=(char)v;if(!v)return 1;}return 0;
}
static bool glyph_fn(void* unused,uint32_t cp,wm_glyph*g){(void)unused;if(cp<32||cp>126)return false;g->w=5;g->h=7;g->advance=6;for(int y=0;y<7;y++){uint32_t r=0;for(int x=0;x<5;x++)if(font[cp-32][y]&(1u<<(4-x)))r|=1u<<x;g->rows[y]=r;}return true;}
static void label(wm_canvas*c,int x,int y,const char *s,uint32_t rgb){uint32_t a[64];size_t n=0;while(s[n]&&n<64){a[n]=(uint8_t)s[n];n++;}wm_text(c,x,y,a,n,glyph_fn,0,rgb);}
static void paint(void*opaque,wm_handle win,const wm_info *info,wm_canvas*c){
 env*q=opaque;if(win!=q->dialog)return;(void)info;
 wm_fill(c,(wm_rect){0,0,180,76},0x00F2F1DF);wm_frame(c,(wm_rect){0,0,180,76},0x00152e35);
 wm_fill(c,(wm_rect){1,1,179,15},0x00203e46);label(c,4,4,q->caption,0x00ffffff);label(c,7,30,q->message,0x00152e35);
 wm_frame(c,(wm_rect){72,54,112,71},0x00152e35);label(c,87,59,"OK",0x00152e35);
}
static w16_err msgbox(void*opaque,w16_vm*vm,const w16_call *call,uint32_t *ret){
 env*q=opaque;if(call->argc!=4||call->value[0]||call->value[3]||q->dialog)return W16_E_ARGUMENT;
 if(!string_guest(vm,call->value[1],q->message,sizeof q->message)||!string_guest(vm,call->value[2],q->caption,sizeof q->caption))return W16_E_STRING;
 wm_info in={.parent=WM_DESKTOP,.bounds={30,26,210,102},.color=0x00f2f1df,.flags=WM_VISIBLE|WM_FOCUSABLE,.tag=1};
 if(wm_create(&q->window,&in,&q->dialog)!=WM_OK)return W16_E_NOMEM;
 if(wm_set_focus(&q->window,q->dialog)!=WM_OK || wm_render(&q->window,paint,q)!=WM_OK)return W16_E_UNSUPPORTED;
 /* Test host acknowledges the synthetic modal box with IDOK; no real modal loop yet. */
 *ret=1;return W16_OK;
}
static x86_result intr(void *opaque,x86_cpu*c,uint8_t vector){
 env*q=opaque;if(vector==0xf0)return X86_STOP;if(vector!=0x80||c->s[X86_CS]!=THUNK_SELECTOR)return X86_INTERRUPT;
 uint16_t at=(uint16_t)(c->ip-2);w16_handle module;uint16_t ordinal;
 if(at==THUNK_VERSION){module=q->vm.kernel;ordinal=3;}else if(at==THUNK_BOX){module=q->user;ordinal=1;}else return X86_INTERRUPT;
 w16_regs r={.ax=c->r[X86_AX],.dx=c->r[X86_DX],.ss=c->s[X86_SS],.sp=c->r[X86_SP],.cs=c->s[X86_CS],.ip=c->ip,.ds=c->s[X86_DS]};
 w16_err er=w16_dispatch_ord(&q->vm,&r,module,ordinal);if(er!=W16_OK){
#ifndef AARCH64_PROBE
 fprintf(stderr,"dispatch %u: %s\n",ordinal,w16_error_name(er));
#endif
 return X86_INTERRUPT;}
 c->r[X86_AX]=r.ax;c->r[X86_DX]=r.dx;c->r[X86_SP]=r.sp;c->s[X86_CS]=r.cs;c->ip=r.ip;q->calls++;return X86_OK;
}
static int equal_view(ne_view v,const char*s){return v.n==strlen(s)&&memcmp(v.p,s,v.n)==0;}
static int resolve(void *opaque,ne_view module,uint16_t ord,ne_view name,ne_far *target){(void)opaque;if(name.p)return 0;if(equal_view(module,"KERNEL")&&ord==3){*target=(ne_far){THUNK_SELECTOR,THUNK_VERSION};return 1;}if(equal_view(module,"USER")&&ord==1){*target=(ne_far){THUNK_SELECTOR,THUNK_BOX};return 1;}return 0;}
static task_action run_guest(task_scheduler*s,task_handle h,void*data,task_wake why,uint32_t bits){(void)s;(void)h;(void)why;(void)bits;env*q=data;uint32_t used=0;q->slices++;q->last=x86_run(&q->cpu,&q->bus,3,&used);q->guest_steps+=used;if(q->last==X86_BUDGET)return task_yield();return task_exit(q->last==X86_STOP?0:(int32_t)q->last);}
#ifndef AARCH64_PROBE
static void put_ppm(const uint32_t*fb,const char*path){FILE*f=fopen(path,"wb");assert(f);fprintf(f,"P6\n%d %d\n255\n",FW,FH);for(int i=0;i<FW*FH;i++){uint8_t c[3]={(uint8_t)(fb[i]>>16),(uint8_t)(fb[i]>>8),(uint8_t)fb[i]};assert(fwrite(c,1,3,f)==3);}assert(fclose(f)==0);}
#endif
int main(void){
 fixture_build(e.fixture);ne_error err={0};ne_status ns=ne_parse(&e.im,e.fixture,sizeof e.fixture,&err);
#ifndef AARCH64_PROBE
 if(ns!=NE_OK)fprintf(stderr,"ne_parse failed %s at %zu\n",ne_status_name(ns),err.file_off);
#endif
 assert(ns==NE_OK);assert(e.im.segment_count==2&&e.im.module_count==2);
 ns=ne_load(&e.im,0x1007,e.maps,2,e.arena,sizeof e.arena,&e.scratch,resolve,&e,&e.loaded,&err);
#ifndef AARCH64_PROBE
 if(ns!=NE_OK)fprintf(stderr,"ne_load failed %s at %zu\n",ne_status_name(ns),err.file_off);
#endif
 assert(ns==NE_OK);
 assert(w16_init(&e.vm,e.heap,sizeof e.heap)==W16_OK);e.user=w16_module_add(&e.vm,"USER");assert(e.user);assert(w16_hook_known(&e.vm,e.user,1,msgbox,&e)==W16_OK);
 for(unsigned i=0;i<2;i++){ne_mapping*m=&e.maps[i];uint8_t p=(uint8_t)(W16_SEG_READ|((m->flags&NE_SEG_DATA)?W16_SEG_WRITE:W16_SEG_EXEC));assert(w16_seg_bind_at(&e.vm,m->selector,m->bytes,m->length,p)==W16_OK);}
 e.thunk[0]=0xcd;e.thunk[1]=0x80;e.thunk[2]=0xcd;e.thunk[3]=0x80;assert(w16_seg_bind_at(&e.vm,THUNK_SELECTOR,e.thunk,4,W16_SEG_READ|W16_SEG_EXEC)==W16_OK);
 /* The test registers a guest instance/task so guest API last-error state is local. */
 w16_handle app=w16_module_add(&e.vm,"INHTEST"),inst=w16_instance_add(&e.vm,app,e.loaded.ds),gt=w16_task_add(&e.vm,inst);assert(app&&inst&&gt&&w16_task_switch(&e.vm,gt)==W16_OK);
 wm_surface sf={e.fb,FW*FH,FW,FW,FH};assert(wm_init(&e.window,&sf,0x0080A580)==WM_OK);
 x86_reset(&e.cpu);e.cpu.s[X86_CS]=e.loaded.entry.selector;e.cpu.ip=e.loaded.entry.offset;e.cpu.s[X86_DS]=e.loaded.ds;e.cpu.s[X86_ES]=e.loaded.ds;e.cpu.s[X86_SS]=e.loaded.stack.selector;e.cpu.r[X86_SP]=e.loaded.stack.offset;e.bus=(x86_bus){.opaque=&e,.map=map,.interrupt=intr,.fault=0};
 task_scheduler s;task_slot slots[2];task_handle h,ran;assert(task_init(&s,slots,2,0)==TASK_OK);assert(task_create(&s,0,run_guest,&e,&h)==TASK_OK);unsigned rounds=0;while(task_run_one(&s,&ran)==TASK_OK){assert(ran==h&&++rounds<32);}int32_t exit_code=-1;assert(task_reap(&s,h,&exit_code)==TASK_OK&&exit_code==0);assert(e.last==X86_STOP&&e.calls==2&&e.slices>=2);
 uint8_t out[6];assert(w16_mem_read(&e.vm,w16_ptr(e.loaded.ds,0),out,sizeof out)==W16_OK);uint32_t ver=(uint32_t)out[0]|((uint32_t)out[1]<<8)|((uint32_t)out[2]<<16)|((uint32_t)out[3]<<24);assert(ver==w16_version(&e.vm));assert(out[4]==1&&out[5]==0);assert(e.cpu.r[X86_SP]==e.loaded.stack.offset);assert(!strcmp(e.message,"HELLO FROM WIN16")&&!strcmp(e.caption,"INH TEST"));assert(e.dialog&&wm_at(&e.window,40,40)==e.dialog&&wm_get_focus(&e.window)==e.dialog);assert(e.fb[10*FW+10]==0x0080A580&&e.fb[28*FW+31]==0x00203e46);
 #ifndef AARCH64_PROBE
 printf("PASS original NE program: %u guest instructions, %u cooperative slices, KERNEL.GetVersion=0x%08x, USER.MessageBox=IDOK\n",e.guest_steps,e.slices,ver);
 printf("PASS guest memory, Pascal stack restored, window focus/pixels, text='%s'\n",e.message);
 put_ppm(e.fb,"evidence/integration.ppm");
#else
 probe_log("INH_ARM64: NE load + far call + KERNEL.GetVersion + USER.MessageBox + framebuffer + scheduler PASS\n");
 assert(e.guest_steps==14&&e.slices==5);
 probe_log("INH_ARM64: 14 x86 guest instructions, 5 cooperative slices, stack restored, 2 imports, pixel checks PASS\n");
#endif
 return 0;
}
