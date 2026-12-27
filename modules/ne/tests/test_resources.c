#include "../ne_resources.h"
#include "fixture.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static unsigned checks;
#define R(q) do { checks++; if(!(q)) {fprintf(stderr,"resource failure at %d: %s\n",__LINE__,#q);exit(1);} } while(0)
static int equal(ne_view v,const char *s) { return v.p && v.n==strlen(s) && !memcmp(v.p,s,v.n); }
static ne_image im;
int main(void) {
    uint8_t img[1024]; nf_make(img);ne_error err; ne_resource r;
    ne_id raw={10,{0,0}}, n={1,{0,0}}, txt={0,{(const uint8_t *)"tip",3}};
    R(ne_parse(&im,img,NF_SIZE,&err)==NE_OK);R(ne_find_resource(&im,raw,n,&r)==NE_OK && equal(r.bytes,"ok"));
    R(ne_find_resource(&im,raw,txt,&r)==NE_OK && equal(r.bytes,"test"));
    txt.name.n=2;R(ne_find_resource(&im,raw,txt,&r)==NE_E_NOT_FOUND);
    nf_word(img+NF_RT+2,0x8006);nf_word(img+NF_RT+10,0x320);nf_word(img+NF_RT+12,21);
    memset(img+0x320,0,21);img[0x322]=5;memcpy(img+0x323,"hello",5); ne_view s;
    R(ne_parse(&im,img,0x335,&err)==NE_OK);
    R(ne_load_string(&im,0,&s)==NE_OK && s.n==0 && s.p);
    R(ne_load_string(&im,2,&s)==NE_OK && equal(s,"hello"));
    R(ne_load_string(&im,16,&s)==NE_E_NOT_FOUND);
    R(ne_string_slot((ne_view){img+0x320,20},2,&s)==NE_E_RANGE);
    R(ne_string_slot((ne_view){img+0x320,21},16,&s)==NE_E_ARGUMENT);

    /* A (popup, not last) -> child zero-id separator and B (last popup) ->
       nested Exit (last), then a top-level Help (last). Odd byte offsets included. */
    const uint8_t menu[]={0,0,0,0, 0x10,0,'A',0, 0,0,0,0,0,
                          0x90,0,'B',0, 0x80,0,4,0,'E','x','i','t',0,
                          0x80,0,5,0,'H','e','l','p',0};
    ne_menu_item items[6];size_t count=0;
    R(ne_menu_decode((ne_view){menu,sizeof menu},0,0,&count)==NE_OK && count==5);
    R(ne_menu_decode((ne_view){menu,sizeof menu},items,6,&count)==NE_OK && count==5);
    R(items[0].parent==NE_MENU_ROOT && equal(items[0].text,"A"));
    R(items[1].parent==0 && items[1].depth==1 && !items[1].command && !items[1].text.n);
    R(items[2].parent==0 && (items[2].flags&0x90)==0x90);
    R(items[3].parent==2 && items[3].depth==2 && items[3].command==4);
    R(items[4].parent==NE_MENU_ROOT && equal(items[4].text,"Help"));
    R(ne_menu_decode((ne_view){menu,sizeof menu},items,4,&count)==NE_E_NOMEM && count==0);
    for(size_t i=0;i<sizeof menu;i++) R(ne_menu_decode((ne_view){menu,i},0,0,&count)!=NE_OK);
    const uint8_t one[]={0,0,0,0,0x90,0,'F',0,0x80,0,42,0,'X',0};
    R(ne_menu_decode((ne_view){one,sizeof one},items,6,&count)==NE_OK && count==2 && items[1].parent==0);
    uint8_t deep[4+3*34];memset(deep,0,sizeof deep);
    for(unsigned i=4;i<sizeof deep;i+=3) deep[i]=0x90;
    R(ne_menu_decode((ne_view){deep,sizeof deep},0,0,&count)==NE_E_LIMIT);
    const uint8_t accel[]={9,'C',0,8,2, 0x81,0x70,0,1,0}; ne_accel ac[2];
    R(ne_accel_decode((ne_view){accel,sizeof accel},ac,2,&count)==NE_OK && count==2);
    R(ac[0].flags==9 && ac[0].key=='C' && ac[0].command==520);
    R(ac[1].key==0x70 && ac[1].command==1);
    R(ne_accel_decode((ne_view){accel,sizeof accel},ac,1,&count)==NE_E_NOMEM && !count);
    for(size_t i=0;i<sizeof accel;i++) R(ne_accel_decode((ne_view){accel,i},0,0,&count)!=NE_OK);
    printf("NE resource decoders: %u checks passed\n",checks);return 0;
}
