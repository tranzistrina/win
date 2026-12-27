/* Host-only test backend; absent from the bootable EFI.
 * Drives real shell input state, with no calls to launch or WndProc directly. */
#include "shell.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned pc,presents;
static unsigned launch_count,return_count,paint_count,exit42,exit37,exit77,stop_count,char_A;
static char logs[16384];static size_t pos;
void m2_log(const char *s){
    fputs(s,stdout);size_t n=strlen(s);assert(n<sizeof logs-pos);memcpy(logs+pos,s,n+1);pos+=n;
    if(!strcmp(s,"\n")){
        size_t i=pos-1;while(i&&logs[i-1]!='\n')--i;const char*p=logs+i;
        if(strstr(p,"M3 LAUNCH "))++launch_count;
        if(strstr(p,"M3 RETURN "))++return_count;
        if(strstr(p,"M3 EXIT FILEPROB.EXE Exit 42"))++exit42;
        if(strstr(p,"M3 EXIT GDITEST.EXE Exit 37"))++exit37;
        if(strstr(p,"M3 EXIT MSGDEMO.EXE Exit 77"))++exit77;
    }
    if(strstr(s,"REAL PAINT PASS"))++paint_count;
    if(strstr(s,"WM_CHAR HEX 41"))++char_A;
}
bool m23_open_input(void){return true;}
bool m23_close_input(void){return true;}
void m3_idle(void){}
uint32_t m5_ticks_ms(void){static uint32_t t;return ++t;}
void m3_wait_begin(bool guest){(void)guest;}
void m3_present(const uint32_t*rgb,unsigned w,unsigned h){assert(rgb&&w==M3_W&&h==M3_H);++presents;}
static hid_state input;
/* Every row is a real USB boot keyboard report; idle gaps let an app run
   independently and verify that no automatic dispatch happened at startup. */
static const uint8_t reports[][8]={
 {0,0,0},{0,0,0},{0,0,0},
 {0,0,0x20},{0,0,0},{0,0,0x28},{0,0,0}, /* numeric key 3 selects FILEPROB */
 {0,0,0},{0,0,0},{0,0,0},{0,0,0},
 {0,0,0x51},{0,0,0},{0,0,0x28},{0,0,0}, /* GDITEST */
 {0,0,0},{0,0,0},{0,0,0},{0,0,0},
 {0,0,0x51},{0,0,0},{0,0,0x28},{0,0,0}, /* MSGDEMO */
 {0,0,0},{0,0,0},{0,0,0},{0,0,0},
 {2,0,0},{2,0,4},{0,0,0},{0,0,0},{0,0,0},{0,0,0},
 {0,0,0x28},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0}, /* reopen MSGDEMO */
 {0,0,0x29},{0,0,0},{0,0,0},{0,0,0}
};
int m3_poll_input(hid_event*out){
    const hid_event *q=hid_peek(&input);
    if(q){*out=*q;hid_pop(&input);return 1;}
    if(pc==3)assert(launch_count==0&&presents==1);
    if(pc>=sizeof reports/sizeof reports[0])return -1;
    assert(hid_interrupt_in(&input,1,reports[pc++],8)==HID_OK);
    q=hid_peek(&input);if(!q)return 0;
    *out=*q;hid_pop(&input);return 1;
}
int main(void){
    assert(hid_init(&input,M3_W,M3_H));
    assert(!m3_desktop_run()); /* test backend ends input stream */
    stop_count=return_count-exit42-exit37-exit77;
    assert(launch_count==4&&return_count==4&&exit42==1&&exit37==1&&exit77==1&&stop_count==1);
    assert(paint_count==2&&char_A==1&&presents>10);
    puts("PASS desktop: idle, 3 selected NE apps, Shift+A guest, return, reopen, Escape cleanup");
    return 0;
}
