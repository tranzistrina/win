#include "local_assets.h"
#include <assert.h>
#include <stdio.h>
#define BG UINT32_C(0x102030)
static void clear(uint32_t *p,size_t n){for(size_t i=0;i<n;++i)p[i]=BG;}
static void win_paint(void*ctx,wm_handle h,const wm_info*q,wm_canvas*c){(void)ctx;(void)h;(void)q;wm_fill(c,(wm_rect){0,0,4,3},0x222222);}
int main(void){
    uint32_t guarded[32];clear(guarded,32);
    wm_surface s={guarded+1,28,7,5,4};wm_canvas c;
    assert(wm_canvas_for(&c,&s));
    assert(local_image_valid(inh_asset_find_image("TEST"),256));
    assert(!local_image_valid(inh_asset_find_image("COUNT"),256));
    assert(!local_image_valid(inh_asset_find_image("MASK"),256));
    assert(!local_image_valid(inh_asset_find_image("HOT"),256));
    assert(!local_image_valid(inh_asset_find_image("SIZE"),LOCAL_MAX_SIDE));
    assert(!local_asset_bitmap(&c,0,0,3,2,"MISSING"));
    for(size_t i=0;i<32;++i)assert(guarded[i]==BG);
    c.ox=1;c.oy=1;wm_clip(&c,(wm_rect){0,0,3,2});
    assert(local_asset_bitmap(&c,-1,0,3,2,"TEST"));
    #define PIX(x,y) (guarded[1+(y)*7+(x)])
    assert(PIX(0,1)==BG&&PIX(1,1)==BG&&PIX(2,1)==(BG^0xffffff));
    assert(PIX(1,2)==0x22ff99&&PIX(2,2)==0x123456);
    assert(guarded[0]==BG&&guarded[31]==BG&&guarded[1+6]==BG);
    clear(guarded,32);assert(wm_canvas_for(&c,&s));
    assert(local_asset_cursor(&c,0,0));
    assert(PIX(0,0)==0x22ff99&&PIX(1,0)==0x123456);
    assert(PIX(2,0)==BG&&guarded[0]==BG&&guarded[31]==BG);
    clear(guarded,32);assert(wm_canvas_for(&c,&s));
    assert(local_asset_icon(&c,3,2,"TEST"));
    assert(local_asset_icon(&c,INT32_MAX,INT32_MAX,"TEST"));
    assert(local_asset_cursor(&c,INT32_MIN,INT32_MIN));
    assert(guarded[0]==BG&&guarded[31]==BG&&guarded[1+6]==BG);
    wm_glyph g;
    assert(local_asset_glyph("SHELL_FONT",'A',&g,2,2,3));
    assert(g.w==2&&g.h==2&&g.advance==3&&g.rows[0]==1&&g.rows[1]==2);
    assert(!local_asset_glyph("SHELL_FONT",'B',&g,8,11,8));
    assert(!local_asset_glyph("SHELL_FONT",'Z',&g,8,11,8));
    clear(guarded,32);wm_state wm;assert(wm_init(&wm,&s,BG)==WM_OK);
    wm_info q={0,{1,1,5,4},0x111111,WM_VISIBLE,0};wm_handle h;
    assert(wm_create(&wm,&q,&h)==WM_OK);
    assert(wm_render_with_background(&wm,win_paint,0,local_asset_background)==WM_OK);
    assert(PIX(0,0)==0xff00ff&&PIX(2,0)==(BG^0xffffff));
    assert(PIX(1,1)==0x222222&&PIX(4,3)==0x222222);assert(guarded[0]==BG&&guarded[31]==BG&&guarded[1+6]==BG);
    puts("PASS local asset size/count/mask/hotspot validation, clipped AND/XOR, cursor hotspot, font normalization, wallpaper-before-window, fallback");return 0;
}
