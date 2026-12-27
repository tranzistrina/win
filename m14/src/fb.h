/* Strict checks and pixel packing for UEFI linear framebuffer. */
#ifndef DESK_FB_H
#define DESK_FB_H
typedef struct { u32 w,h,pitch,format,masks[4]; u64 base,size; } framebuffer;
static int fb_init(framebuffer *f,const gfx_mode *mode){
 if(!mode||!mode->info||mode->info_sz<sizeof(mode_info))return 0;
 const mode_info*m=mode->info;
 if(m->format>2||!mode->fb||mode->fb%4||!m->w||!m->h||m->pitch<m->w||
    m->w>16384||m->h>16384||m->pitch>65536)return 0;
 u64 needed=((u64)(m->h-1)*m->pitch+m->w)*4;
 if(mode->fb_size<needed||mode->fb>~0ULL-mode->fb_size)return 0;
 f->w=m->w;f->h=m->h;f->pitch=m->pitch;f->format=m->format;f->base=mode->fb;f->size=mode->fb_size;
 if(m->format==0){f->masks[0]=0xff;f->masks[1]=0xff00;f->masks[2]=0xff0000;f->masks[3]=0xff000000;}
 else if(m->format==1){f->masks[0]=0xff0000;f->masks[1]=0xff00;f->masks[2]=0xff;f->masks[3]=0xff000000;}
 else {u32 seen=0;for(int i=0;i<4;i++){u32 mask=m->mask[i];if((i<3&&!mask)||(mask&seen))return 0;f->masks[i]=mask;seen|=mask;}}
 return 1;
}
static u32 component(u32 channel,u32 mask){
 if(!mask)return 0;
 unsigned n=0;for(unsigned i=0;i<32;i++)if(mask&(1U<<i))n++;
 u64 v=((u64)channel*((1ULL<<n)-1)+127)/255;
 u32 r=0;unsigned j=0;for(unsigned i=0;i<32;i++)if(mask&(1U<<i)){if(v&(1ULL<<j))r|=1U<<i;j++;}
 return r;
}
static u32 fb_pixel(const framebuffer*f,u32 rgb){
 if(f->format==1)return rgb&0xffffff;
 if(f->format==0)return ((rgb&0xff)<<16)|(rgb&0xff00)|((rgb>>16)&0xff);
 return component((rgb>>16)&255,f->masks[0])|component((rgb>>8)&255,f->masks[1])|component(rgb&255,f->masks[2]);
}
#endif

