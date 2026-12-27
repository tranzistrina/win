/* Hosted reference only. Excluded entirely from tools/build.sh/BOOTAA64.EFI. */
#include "m23_input.h"
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
static hid_state s;static unsigned stage;static bool active;
bool m23_open_input(void){if(active)return false;active=true;stage=0;return hid_init(&s,32,24);}
void m23_show_wait(const uint32_t*p){assert(p&&p[2*18+1]==0x332211);}
bool m23_next_input(hid_event*out){
 if(!active)return false;
 for(;;){
  const hid_event*e=hid_peek(&s);if(e){*out=*e;hid_pop(&s);return true;}
  if(stage++)return false;
  uint8_t p[8]={2,0,4};const char*mode=getenv("M23_HOST_KEY");
  if(mode && !strcmp(mode,"plain"))p[0]=0;
  if(mode && !strcmp(mode,"unplug"))return false;
  if(hid_interrupt_in(&s,1,p,sizeof p)!=HID_OK)return false;
 }
}
bool m23_close_input(void){active=false;return true;}
