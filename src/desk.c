/* inh Desk. All UI paths, glyphs and artwork are original and local. */
#include "efi.h"
#include "font.h"
#include "fb.h"

#define W 800
#define H 600
#define INK 0x152e35U
#define NAVY 0x203e46U
#define DARK 0x2d4d52U
#define TEAL 0x087c73U
#define PALE 0xf6f2deU
#define PAPER 0xfffcf0U
#define MILK 0xe7e5cdU
#define GRAY 0x61716cU
#define GOLD 0xf4bc6aU
#define SKY 0xa2d7cdU
#define SEA 0x45827dU
#define MAXNOTE 120
static u32 pix[H][W], *scaled;
static u32 sw,sh,dw,dh;
static gop *video;
static system_table *sys;
static framebuffer direct_fb;
static int direct;
typedef struct serial_io {
 u32 version; void *reset,*set_attr,*set_ctl,*get_ctl;
 status (*write)(struct serial_io*,usize*,void*);
} serial_io;
static serial_io *serial;
static const guid serial_id={0xbb25cf6f,0xf1d4,0x11d2,{0x9a,0x0c,0x00,0x90,0x27,0x3f,0xc1,0xfd}};
static void mark(const char*s){
 if(!serial||!serial->write)return;
 const char*p=s;while(*p)p++;
 usize len=(usize)(p-s);serial->write(serial,&len,(void*)s);
 char crlf[2]={'\r','\n'};len=2;serial->write(serial,&len,crlf);
}
static void hexdigits(char *out,u64 n){static const char*d="0123456789ABCDEF";for(int i=0;i<16;i++)out[i]=d[(n>>((15-i)*4))&15];out[16]=0;}

static const guid gop_id={0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
static const char *apps[]={"System info","Notes","Tally"};
static const char *menu_names[]={"System info","Notes","Tally","Return to firmware","Restart VM"};
static int app, menu, choice, confirm, val, nl;
static char notes[MAXNOTE+1], vendor[26];

static void rect(int x,int y,int w,int h,u32 c){
 int x0=x<0?0:x,y0=y<0?0:y,x1=x+w>W?W:x+w,y1=y+h>H?H:y+h;
 for(int j=y0;j<y1;++j) for(int i=x0;i<x1;++i) pix[j][i]=c;
}
static void border(int x,int y,int w,int h,u32 c){
 rect(x,y,w,1,c); rect(x,y+h-1,w,1,c); rect(x,y,1,h,c); rect(x+w-1,y,1,h,c);
}
static void glyph(int x,int y,char ch,int z,u32 c){
 unsigned a=(unsigned char)ch; if(a<32||a>126) a='?';
 for(int j=0;j<7;j++){u8 row=font[a-32][j]; for(int i=0;i<5;i++) if(row&(1<<(4-i))) rect(x+i*z,y+j*z,z,z,c);}
}
static void txt(int x,int y,const char*s,int z,u32 c){ for(;*s;s++,x+=6*z)glyph(x,y,*s,z,c); }
static int dec(char*out,int n){
 char rev[12]; int k=0, p=0; unsigned u;
 if(n<0){out[p++]='-';u=(unsigned)(-n);} else u=(unsigned)n;
 do {rev[k++]=(char)('0'+u%10); u/=10;}while(u);
 while(k) out[p++]=rev[--k]; out[p]=0; return p;
}
static void pill(int x,int y,int w,const char*s,u32 back,u32 front){
 rect(x,y,w,20,back); txt(x+7,y+6,s,1,front);
}
static void logo(int x,int y){
 /* Three parallel lengths on a single spine, like tabs in a paper index. */
 rect(x,y,4,22,GOLD); rect(x+4,y,16,4,GOLD);
 rect(x+4,y+9,11,4,GOLD); rect(x+4,y+18,20,4,GOLD);
}
static void window(int x,int y,int w,int h,const char*title,int active){
 rect(x+7,y+8,w,h,INK); rect(x,y,w,h,active?PAPER:MILK); border(x,y,w,h,INK);
 rect(x+1,y+1,w-2,33,active?INK:GRAY); txt(x+14,y+10,title,2,active?PAPER:MILK);
 rect(x+w-28,y+12,12,10,active?GOLD:MILK); border(x+w-28,y+12,12,10,INK);
}
static void paint_desktop(void){
 char num[14],mode[32]; int k;
 rect(0,0,W,H,SEA);
 for(int y=74;y<565;y+=12)for(int x=6;x<800;x+=12)rect(x,y,1,1,0x79a69b);
 rect(0,0,W,48,INK); rect(0,47,W,1,GOLD);
 logo(20,12); txt(60,12,"inh Desk",3,PAPER);
 txt(234,20,"SYSTEM LAB / EXPERIMENT 001",1,SKY);
 pill(638,14,66,"AARCH64",TEAL,PAPER); pill(715,14,64,"V 0.1.1",DARK,GOLD);
 txt(20,71,"Workbench",4,PAPER); txt(21,111,"SESSION 01  /  PERSONAL COMPUTING LAB",1,PAPER);
 rect(20,139,760,1,SKY);
 /* The left launch list remains visible at any focus. */
 rect(24,166,183,244,INK); rect(20,162,183,244,PALE); border(20,162,183,244,INK);
 txt(33,179,"LAUNCHPAD",2,INK); rect(33,209,155,1,GRAY);
 for(int i=0;i<3;i++){
   int y=225+i*45; rect(30,y,163,36,i==app?TEAL:MILK);
   char digit[2]={(char)('1'+i),0}; txt(39,y+14,digit,1,i==app?GOLD:GRAY);
   txt(56,y+10,apps[i],2,i==app?PAPER:INK);
 }
 txt(33,379,"TAB   NEXT WINDOW",1,GRAY);
 /* Stacked frame outlines, offset from the focused window. */
 window(238,164,535,299,apps[(app+2)%3],0);
 window(230,180,535,299,apps[(app+1)%3],0);
 int x=222,y=196;
 window(x,y,535,300,apps[app],1);
 if(app==0){
   txt(x+19,y+54,"System profile",3,INK);
   txt(x+20,y+89,direct?"DIRECT FRAMEBUFFER / LIVE":"GOP BLT / LIVE",1,TEAL);
   rect(x+18,y+111,499,1,GRAY);
   const char *labels[]={"Processor","Display","Firmware","Environment"};
   k=dec(mode,(int)sw); mode[k++]=' ';mode[k++]='x';mode[k++]=' ';dec(mode+k,(int)sh);
   const char *values[]={"ARM64 / native",mode,vendor,"UEFI boot services"};
   for(int i=0;i<4;i++){int a=y+127+32*i;txt(x+20,a,labels[i],2,GRAY);txt(x+198,a,values[i],2,INK);}
   pill(x+18,y+264,148,"NO X86 EMULATION",TEAL,PAPER);
   txt(x+184,y+270,"Clean-room prototype",1,GRAY);
 }else if(app==1){
   txt(x+19,y+54,"Scratch pad",3,INK);txt(x+20,y+87,"ASCII / TRANSIENT MEMORY",1,TEAL);
   rect(x+18,y+106,499,148,PALE); border(x+18,y+106,499,148,GRAY);
   for(int i=0;i<nl;i++)glyph(x+30+12*(i%39),y+122+30*(i/39),notes[i],2,INK);
   if(nl<MAXNOTE)rect(x+30+12*(nl%39),y+137+30*(nl/39),10,2,TEAL);
   txt(x+20,y+272,"Type to write. Backspace erases.",1,GRAY);
   k=dec(num,nl); num[k++]='/'; num[k++]='1';num[k++]='2';num[k++]='0';num[k]=0;
   txt(x+423,y+272,num,1,TEAL);
 }else{
   txt(x+19,y+54,"Click counter",3,INK);
   txt(x+20,y+89,"LOCAL STATE / -9999 TO 9999",1,TEAL);
   rect(x+18,y+111,499,113,INK); dec(num,val);txt(x+36,y+139,num,7,GOLD);
   txt(x+20,y+247,"Up / + adds one. Down / - subtracts.",2,INK);
   txt(x+20,y+279,"Press 0 to reset.",1,GRAY);
 }
 rect(20,526,760,1,SKY);
 txt(21,544,"FIELD NOTES / BOOT SERVICES EDITION",1,PALE);
 txt(557,544,"INDEPENDENT IMPLEMENTATION",1,PALE);
 rect(0,569,W,31,INK); pill(16,575,85,"ESC  MENU",TEAL,PAPER);
 txt(123,581,"TAB  NEXT WINDOW",1,SKY);txt(302,581,"F1  MENU",1,SKY);
 txt(547,581,"VOLATILE SESSION / NO DISK WRITES",1,SKY);
 if(menu){
   window(235,152,344,265,"Workspace menu",1);
   for(int i=0;i<5;i++){int y0=198+i*33;rect(249,y0,315,30,i==choice?TEAL:PALE);
     char id[2]={(char)('1'+i),0};txt(260,y0+11,id,1,i==choice?GOLD:GRAY);
     txt(282,y0+8,menu_names[i],2,i==choice?PAPER:INK);}
   txt(250,385,"ARROWS + ENTER / ESC CANCEL",1,GRAY);
 }
 if(confirm){
   window(220,221,382,146,confirm==1?"Leave session?":"Restart machine?",1);
   txt(236,279,"Unsaved notes will be lost.",2,INK);
   pill(236,323,132,"ENTER  CONFIRM",TEAL,PAPER); txt(387,329,"ESC  CANCEL",1,GRAY);
 }
}
static status present(void){
 paint_desktop();
 if(direct){
   volatile u32 *dst=(volatile u32*)(usize)direct_fb.base;
   u32 x0=(sw-dw)/2,y0=(sh-dh)/2;
   u32 fill=fb_pixel(&direct_fb,INK);
   for(u32 y=0;y<sh;y++){
     volatile u32 *row=dst+(u64)y*direct_fb.pitch;
     if(y<y0||y>=y0+dh){for(u32 x=0;x<sw;x++)row[x]=fill;continue;}
     const u32*src=pix[(u64)(y-y0)*H/dh];
     for(u32 x=0;x<x0;x++) row[x]=fill;
     for(u32 x=0;x<dw;x++) row[x0+x]=fb_pixel(&direct_fb,src[(u64)x*W/dw]);
     for(u32 x=x0+dw;x<sw;x++) row[x]=fill;
   }
   __asm__ volatile("dsb sy" ::: "memory");
   return 0;
 }
 if(dw==W&&dh==H) return video->blt(video,pix,2,0,0,(sw-dw)/2,(sh-dh)/2,dw,dh,W*4);
 for(u32 j=0;j<dh;j++){ const u32*row=pix[(u64)j*H/dh]; for(u32 i=0;i<dw;i++) scaled[j*dw+i]=row[(u64)i*W/dw]; }
 return video->blt(video,scaled,2,0,0,(sw-dw)/2,(sh-dh)/2,dw,dh,dw*4);
}
static void msg(const char*s){
 u16 line[100]; int i=0; while(*s && i<96)line[i++]=(u8)*s++;line[i++]='\r';line[i++]='\n';line[i]=0;
 if(sys->out)sys->out->puts(sys->out,line);
}
static int input_key(key k){
 int esc=k.scan==23 || k.ch==27;
 if(confirm){if(esc){confirm=0;return 0;} if(k.ch==13){int r=confirm;confirm=0;return r;}return 0;}
 if(esc||k.scan==11){menu=!menu;choice=app;return 0;}
 if(menu){
   if(k.scan==1)choice=(choice+4)%5;
   else if(k.scan==2||k.ch==9)choice=(choice+1)%5;
   else if((k.ch>='1'&&k.ch<='5')||k.ch==13){
     if(k.ch!=13)choice=k.ch-'1';menu=0;
     if(choice<3) app=choice; else confirm=choice-2;
   }
 }else if(k.ch==9){app=(app+1)%3;}
 else if(app==1){
   if((k.ch==8||k.ch==127||k.scan==8)&&nl>0)notes[--nl]=0;
   else if(k.ch>=32&&k.ch<=126&&nl<MAXNOTE){notes[nl++]=(char)k.ch;notes[nl]=0;}
 }else if(app==2){
   if((k.scan==1||k.ch=='+')&&val<9999)val++;
   if((k.scan==2||k.ch=='-')&&val> -9999)val--;
   if(k.ch=='0')val=0;
 }
 return 0;
}
status efi_main(handle image, system_table*s){
 (void)image; sys=s; boot *b=s->bs; status st;
 if(!b||!s->in||!s->in->ready) return ERR(3);
 b->watchdog(0,0,0,(void*)0);
 st=b->handle_protocol(s->out_h,&gop_id,(void**)&video);
 if(EFI_ERROR(st)||!video)st=b->locate(&gop_id,(void*)0,(void**)&video);
 if(EFI_ERROR(st)||!video||!video->mode){msg("inh Desk: firmware did not provide graphics (GOP).");return ERR(3);}
 u32 restore=video->mode->current;
 /* Start with 800x600 where available. Always free firmware-owned QueryMode results. */
 for(u32 i=0;i<video->mode->count;i++){
   mode_info *m=(void*)0; usize size=0;
   if(!EFI_ERROR(video->query(video,i,&size,&m)) && m){
      int match=size>=sizeof(*m)&&m->w==W&&m->h==H; b->free(m);
      if(match){if(i!=video->mode->current)video->set(video,i); break;}
   }
 }
 if(!video->mode->info){msg("inh Desk: no active video mode.");return ERR(3);}
 sw=video->mode->info->w; sh=video->mode->info->h;
 if(sw<320||sh<240||sw>16384||sh>16384){msg("inh Desk: unsupported firmware video dimensions.");return ERR(3);}
 dw=sw>1600?1600:sw; dh=(u32)((u64)dw*H/W);
 if(dh>sh){dh=sh;dw=(u32)((u64)dh*W/H);}
 direct=fb_init(&direct_fb,video->mode);
#ifdef FORCE_BLT
 direct=0;
#endif
 if(!direct && !video->blt){msg("inh Desk: no supported graphics path.");return ERR(3);}
 if(!direct && (dw!=W||dh!=H)){st=b->alloc(2,(usize)dw*dh*4,(void**)&scaled);if(EFI_ERROR(st)){msg("inh Desk: framebuffer allocation failed.");return st;}}
 int vi=0; if(s->vendor)for(;vi<24&&s->vendor[vi];vi++){u16 c=s->vendor[vi];vendor[vi]=(char)((c>=32&&c<=126)?c:'?');}vendor[vi]=0;
 if(!vi){vendor[0]='?';vendor[1]=0;}
 b->locate(&serial_id,(void*)0,(void**)&serial);
 msg("INH DESK 0.1.1 / NATIVE AARCH64 / GOP READY");
 char hex[17], geometry[96]; int q=0;
 const char *fields[]={"FB base "," size "," pitch "," format "};
 u64 values[]={video->mode->fb,video->mode->fb_size,video->mode->info->pitch,video->mode->info->format};
 for(int i=0;i<4;i++){const char*f=fields[i];while(*f)geometry[q++]=*f++;hexdigits(hex,values[i]);int start=i<2?0:8;for(int j=start;j<16;j++)geometry[q++]=hex[j];}
 geometry[q]=0;msg(geometry);
 msg(direct?"PRESENT BEGIN / DIRECT":"PRESENT BEGIN / BLT");
 mark(geometry);mark(direct?"M01 BEGIN DIRECT":"M01 BEGIN BLT");
 int first=1;
 for(;;){
   st=present(); if(EFI_ERROR(st)){hexdigits(hex,st);msg("PRESENT FAILED");msg(hex);mark("M01 PRESENT FAILED");mark(hex);break;}
   if(first){mark(direct?"M01 PRESENT OK DIRECT":"M01 PRESENT OK BLT");first=0;}
   usize index=0; key k={0}; st=b->wait(1,&s->in->ready,&index);
   if(EFI_ERROR(st))break;
   st=s->in->read(s->in,&k); if(st==ERR(6))continue; if(EFI_ERROR(st))break;
   mark("M01 KEY RECEIVED");int result=input_key(k); if(result==1)break;
   if(result==2){if(s->rt&&s->rt->reset)s->rt->reset(0,0,0,(void*)0); break;}
 }
 if(scaled)b->free(scaled);
 if(restore<video->mode->count)video->set(video,restore);
 
 msg(EFI_ERROR(st)?"inh Desk: firmware I/O error.":"inh Desk: returned to firmware.");
 return st;
}
