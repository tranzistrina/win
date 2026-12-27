/* Hosted entry point drives the real Program Manager and NE notes editor.
   Test backend never calls its procedures directly. */
#include "../src/shell.c"
#ifdef AARCH64_PROBE
#include "a64_runtime.h"
#define assert(x) do{if(!(x))probe_fail(#x);}while(0)
#define emit(s) probe_log(s)
#else
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define emit(s) fputs(s,stdout)
#endif
static hid_state input;static unsigned stage,painted,ready,closed;
void m2_log(const char*s){emit(s);if(!strcmp(s,"M3 GUEST WAIT "))++ready;if(!strcmp(s,"M3 RETURN "))++closed;}
bool m23_open_input(void){return hid_init(&input,M3_W,M3_H);}
bool m23_close_input(void){return true;}
void m3_wait_begin(bool guest){(void)guest;}
void m3_idle(void){}
uint32_t m5_ticks_ms(void){static uint32_t t;return ++t;}
void m3_present(const uint32_t*rgb,unsigned w,unsigned h){assert(rgb&&w==M3_W&&h==M3_H);if(e.running&&e.show_preview&&e.preview_w==210&&e.preview_h==84){
    for(unsigned y=8;y<15;++y)for(unsigned x=6;x<18;++x)if(e.preview[y*210+x]==0)++painted;}}
#define R(k) {0,0,k},{0,0,0},{0,0,0},{0,0,0},{0,0,0}
static const uint8_t reports[][8]={
    R(0x4d), /* End selects last item: NOTES */
    R(0x28), /* Enter launches */
    R(4),R(5),R(0x2a),R(6), /* a b Backspace c -> ac */
    R(0x3b),R(0x28), /* F2 menu, Save */
    R(0x3b),R(0x51),R(0x28), /* F2, Down, Exit */
    R(0x43) /* F10 exits shell */
};
int m3_poll_input(hid_event*out){
 const hid_event*q=hid_peek(&input);if(q){*out=*q;hid_pop(&input);return 1;}
 if(stage>=sizeof reports/sizeof reports[0])return -1;
 assert(hid_interrupt_in(&input,1,reports[stage++],8)==HID_OK);
 q=hid_peek(&input);if(!q)return 0;
 *out=*q;hid_pop(&input);return 1;
}
int main(void){
 assert(m3_desktop_run()==1);assert(ready&&closed==1&&painted);
 uint8_t buf[8];size_t n=0;assert(w31f_read(&e.volume,"NOTES.TXT",0,buf,sizeof buf,&n)==W31F_OK&&n==2&&!memcmp(buf,"ac",2));
 emit("PASS actual NOTES.EXE: type ab, Backspace, c, visible WM_PAINT pixels, resource menu Save wrote ac, Exit released resources\n");
 return 0;
}
