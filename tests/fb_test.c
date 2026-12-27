#include <assert.h>
#include "efi.h"
#include "fb.h"
int main(void){
 framebuffer f;
 mode_info i={0,7,3,0,{0},9};
 gfx_mode mode={1,0,&i,sizeof(i),0x1000,((3-1)*9+7)*4};
 assert(fb_init(&f,&mode)&&f.pitch==9);
 assert(fb_pixel(&f,0x123456)==0x563412);
 i.format=1;assert(fb_init(&f,&mode)&&fb_pixel(&f,0x123456)==0x123456);
 i.format=2;i.mask[0]=0xf800;i.mask[1]=0x7e0;i.mask[2]=0x1f;i.mask[3]=0;assert(fb_init(&f,&mode));assert(fb_pixel(&f,0xffffff)==0xffff);assert(fb_pixel(&f,0xff0000)==0xf800);assert(fb_pixel(&f,0x00ff00)==0x7e0);assert(fb_pixel(&f,0x0000ff)==0x1f);assert(fb_pixel(&f,0x808080)==0x8410);
 i.mask[0]=0x11;i.mask[1]=0x22;i.mask[2]=0x44;i.mask[3]=0x88;assert(fb_init(&f,&mode));assert(fb_pixel(&f,0xff0000)==0x11);assert(fb_pixel(&f,0x00ff00)==0x22);
 i.mask[1]=0x11;assert(!fb_init(&f,&mode)); i.mask[1]=0x22;i.mask[2]=0;assert(!fb_init(&f,&mode));
 i.format=3;assert(!fb_init(&f,&mode));i.format=1;
 mode.fb=0;assert(!fb_init(&f,&mode));mode.fb=0x1000;
 mode.fb_size--;assert(!fb_init(&f,&mode));mode.fb_size++;
 i.pitch=6;assert(!fb_init(&f,&mode));i.pitch=9;
 mode.info_sz=0;assert(!fb_init(&f,&mode));mode.info_sz=sizeof(i);
 mode.fb=0xfffffffffffffff0ULL;assert(!fb_init(&f,&mode));
}

