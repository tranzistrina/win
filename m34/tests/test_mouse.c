/* Compile the pristine mouse-enabled shell with a hosted transport.
   Test backend alone inspects admission; real guest interpreter consumes it. */
#include "shell.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static hid_state input;
static unsigned stage,seen_move,seen_down,seen_up,launches,ready,callbacks_before,callbacks_after,chars;
void m2_log(const char *s){
    fputs(s,stdout);
    if(!strcmp(s,"M3 LAUNCH "))++launches;
    if(!strcmp(s,"M3 GUEST WAIT "))++ready;
    if(strstr(s,"WM_CHAR HEX 61"))++chars;
}
bool m23_open_input(void){return hid_init(&input,M3_W,M3_H);}
bool m23_close_input(void){return true;}
void m3_wait_begin(bool guest){(void)guest;}
void m3_idle(void){}
void m3_present(const uint32_t *rgb,unsigned w,unsigned h){
    assert(rgb&&w==M3_W&&h==M3_H);
    if(e.um.count){
        const um_msg *m=&e.um.queue[e.um.count-1];
        if(m->msg==0x200||m->msg==0x201||m->msg==0x202){
            unsigned y=m->lp>>16,x=m->lp&65535u;
            assert(m->hwnd==e.preview_hwnd && y==2u);
            if(m->msg==0x200){++seen_move;assert(x<=1);}
            if(m->msg==0x201){++seen_down;assert((m->wp&1u)&&x==1u);}
            if(m->msg==0x202){++seen_up;assert(!(m->wp&1u)&&x==0u);}
        }
    }
}
int m3_poll_input(hid_event *out){
    const hid_event*q=hid_peek(&input);if(q){*out=*q;hid_pop(&input);return 1;}
    /* USB transport reports (button mask, signed dx, signed dy). */
    static const uint8_t mouse[][3]={
      {0,30,125},{1,0,0},{0,0,0}, /* select third row by mouse */
      {0,5,(uint8_t)-93},{1,0,0},{0,0,0}, /* Open */
      {0,0,0},{0,0,0},{0,0,0},{0,0,0},
      {0,127,80},{0,14,0},{1,0,0}, /* guest viewport */
      {1,(uint8_t)-127,0},{0,0,0}, /* paired release outside client */
      {0,127,0}
    };
    if(stage==10){assert(launches==1&&ready==1&&e.running&&e.waiting);callbacks_before=e.um.callbacks;}
    if(stage==16){callbacks_after=e.um.callbacks;const uint8_t keys[8]={0,0,4};assert(hid_interrupt_in(&input,1,keys,8)==HID_OK);}
    else if(stage==17){const uint8_t keys[8]={0};assert(hid_interrupt_in(&input,1,keys,8)==HID_OK);}
    else if(stage>=18&&stage<=21){const uint8_t zero[3]={0};assert(hid_interrupt_in(&input,2,zero,3)==HID_OK);}
    else if(stage==22){uint8_t last[3]={0,(uint8_t)-86,(uint8_t)-80};assert(!e.running&&chars==1);assert(hid_interrupt_in(&input,2,last,3)==HID_OK);}
    else if(stage==23){const uint8_t last[3]={1};assert(hid_interrupt_in(&input,2,last,3)==HID_OK);}
    else if(stage>=24)return -1;
    else assert(hid_interrupt_in(&input,2,mouse[stage],3)==HID_OK);
    ++stage;q=hid_peek(&input);
    if(!q)return 0;
    *out=*q;hid_pop(&input);return 1;
}
int main(void){
    assert(m3_desktop_run()==1);
    assert(launches==1&&chars==1&&seen_move>=3&&seen_down==1&&seen_up==1);
    assert(callbacks_after>=callbacks_before+5);
    puts("PASS mouse selects actual MSGDEMO, opens app, routes scaled client LP and button WP, real callbacks, typed key, exits desktop via mouse");
    return 0;
}
