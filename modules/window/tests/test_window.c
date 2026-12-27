#include "../wm.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks;
static unsigned groups;
#define T(e) do{++checks;if(!(e)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#e);exit(1);}}while(0)
#define RUN(f) do{unsigned long before=checks;f();printf("PASS %-25s %lu checks\n",#f,checks-before);++groups;}while(0)

static uint32_t rng=UINT32_C(0xb362f102);
static uint32_t step(void){rng=rng*UINT32_C(1664525)+UINT32_C(1013904223);return rng;}
static int pick(int a,int b){return a+(int)((step()>>8)%(uint32_t)(b-a+1));}
static bool eq(wm_rect a,wm_rect b){return a.l==b.l && a.t==b.t && a.r==b.r && a.b==b.b;}
static bool inside(wm_rect r,int x,int y){return x>=r.l && x<r.r && y>=r.t && y<r.b;}
static wm_rect rr(int x,int y,int width,int height){return (wm_rect){x,y,x+width,y+height};}
static wm_state ctx;
enum {W=26,H=19,P=32};
static uint32_t frame[P*H+2];
static const uint32_t sentinel=UINT32_C(0xface2714);
static wm_surface board(void){return (wm_surface){frame+1,P*H,P,W,H};}
static wm_handle win(wm_handle parent,wm_rect r,uint32_t color,uint32_t flags){
    wm_info d={parent,r,color,flags,color}; wm_handle h=0;
    T(wm_create(&ctx,&d,&h)==WM_OK && h); return h;
}
static void reset(void){
    for(size_t i=0;i<sizeof(frame)/sizeof(*frame);++i) frame[i]=sentinel;
    wm_surface s=board();T(wm_init(&ctx,&s,0)==WM_OK);
}
static void guards(void){
    T(frame[0]==sentinel && frame[P*H+1]==sentinel);
    for(int y=0;y<H;++y) for(int x=W;x<P;++x) T(frame[1+y*P+x]==sentinel);
}
static wm_message pop(wm_event type,wm_handle target){
    wm_message e; T(wm_poll(&ctx,&e)==WM_OK);T(e.kind==type && e.target==target); return e;
}
static void surfaces_and_limits(void){
    reset(); wm_canvas c; wm_surface s=board(); T(wm_surface_valid(&s)); T(wm_canvas_for(&c,&s));
    T(!wm_canvas_for(NULL,&s)); T(!wm_surface_valid(NULL));
    s.words=(H-1)*P+W;T(wm_surface_valid(&s));--s.words;T(!wm_surface_valid(&s));
    s=board();s.stride=W-1;T(!wm_surface_valid(&s)); s=board();s.stride=SIZE_MAX;T(!wm_surface_valid(&s));
    s=board();s.words=SIZE_MAX;T(!wm_surface_valid(&s));s=board();s.w=WM_MAX_DIM+1;T(!wm_surface_valid(&s));
    s=board();s.h=0;T(!wm_surface_valid(&s));s=board();s.pixels=NULL;T(!wm_surface_valid(&s));
    T(wm_init(&ctx,&s,0)==WM_INVALID);
    wm_handle o=999;wm_info bad={0,{INT32_MIN,0,INT32_MAX,1},2,WM_VISIBLE,0};
    T(wm_create(&ctx,&bad,&o)==WM_INVALID && o==999);
    bad.bounds=rr(1,1,1,1);bad.flags=8;T(wm_create(&ctx,&bad,&o)==WM_INVALID);
    bad.flags=0;bad.parent=1234;T(wm_create(&ctx,&bad,&o)==WM_INVALID);
    wm_handle hs[WM_MAX_WINDOWS];
    for(size_t i=0;i<WM_MAX_WINDOWS;++i) hs[i]=win(i?hs[i-1]:0,rr(32767,32767,32,28),1,WM_VISIBLE);
    bad.parent=0;T(wm_create(&ctx,&bad,&o)==WM_FULL && o==999);
    wm_rect a,v;T(wm_screen_bounds(&ctx,hs[WM_MAX_WINDOWS-1],&a,&v)==WM_OK);
    T(a.l==(int32_t)WM_MAX_WINDOWS*32767 && eq(v,(wm_rect){0,0,0,0}));
    T(wm_destroy(&ctx,hs[0])==WM_OK);
    for(size_t i=0;i<WM_MAX_WINDOWS;++i) T(wm_query(&ctx,hs[i],&bad)==WM_INVALID);
    wm_handle newh=win(0,rr(0,0,3,3),0,WM_VISIBLE);
    T(newh!=hs[0] && (newh&255u)==(hs[0]&255u));
    /* White-box only: ensure a generation reaching its last representable value retires. */
    unsigned idx=(newh&255u)-1u;ctx.slots[idx].generation=UINT32_C(0xffffff);
    wm_handle last=UINT32_C(0xffffff00)|(idx+1u);T(wm_destroy(&ctx,last)==WM_OK);
    T((win(0,rr(0,0,3,3),0,WM_VISIBLE)&255u)!=idx+1u);
    guards();
}
static void hierarchy_and_stacking(void){
    reset();unsigned f=WM_VISIBLE|WM_FOCUSABLE;
    wm_handle a=win(0,rr(2,2,12,10),1,f),b=win(0,rr(7,5,12,12),2,f);
    wm_handle c=win(a,rr(-4,1,10,7),3,f),d=win(a,rr(1,2,7,5),4,f);
    wm_handle e=win(c,rr(2,2,9,3),5,f);
    T(wm_order_at(&ctx,0)==a && wm_order_at(&ctx,1)==c && wm_order_at(&ctx,2)==e &&
      wm_order_at(&ctx,3)==d && wm_order_at(&ctx,4)==b && wm_order_at(&ctx,5)==0);
    wm_rect raw,vis;T(wm_screen_bounds(&ctx,e,&raw,&vis)==WM_OK);
    T(eq(raw,rr(0,5,9,3)) && eq(vis,rr(2,5,6,3)));
    T(wm_at(&ctx,1,5)==0 && wm_at(&ctx,2,5)==e && wm_at(&ctx,4,6)==d && wm_at(&ctx,7,6)==b);
    T(wm_raise(&ctx,c)==WM_OK && wm_at(&ctx,4,6)==e);
    T(wm_order_at(&ctx,2)==c && wm_order_at(&ctx,3)==e && wm_order_at(&ctx,4)==b);
    T(wm_raise(&ctx,a)==WM_OK && wm_at(&ctx,7,6)==e && wm_at(&ctx,8,6)==d);
    T(wm_lower(&ctx,a)==WM_OK && wm_at(&ctx,7,6)==b);
    T(wm_lower(&ctx,c)==WM_OK && wm_at(&ctx,4,6)==d);
    T(wm_set_focus(&ctx,e)==WM_OK && wm_set_capture(&ctx,e)==WM_OK);pop(WM_EV_FOCUS_IN,e);
    T(wm_show(&ctx,a,false)==WM_OK && wm_at(&ctx,4,6)==0);
    T(wm_get_focus(&ctx)==0 && wm_get_capture(&ctx)==0);pop(WM_EV_FOCUS_OUT,e);
    T(wm_set_focus(&ctx,e)==WM_INVALID && wm_set_capture(&ctx,e)==WM_INVALID);
    T(wm_show(&ctx,a,true)==WM_OK && wm_show(&ctx,c,false)==WM_OK);
    T(wm_at(&ctx,2,6)==a && wm_at(&ctx,4,6)==d);
    T(wm_set_bounds(&ctx,d,rr(10,8,10,10))==WM_OK);
    T(wm_screen_bounds(&ctx,d,&raw,&vis)==WM_OK && eq(vis,rr(12,10,2,2)));
    T(wm_destroy(&ctx,a)==WM_OK && wm_order_at(&ctx,0)==b && wm_order_at(&ctx,1)==0);
    T(wm_post(&ctx,e,1,2)==WM_INVALID && wm_destroy(&ctx,a)==WM_INVALID);
}
static void queue_and_input(void){
    reset();unsigned f=WM_VISIBLE|WM_FOCUSABLE;
    wm_handle a=win(0,rr(1,1,12,10),11,f), b=win(0,rr(7,1,9,10),12,f);
    wm_handle n=win(a,rr(2,2,3,3),22,WM_VISIBLE);
    T(wm_input_key(&ctx,true,1,0)==WM_NO_TARGET);
    T(wm_input_pointer(&ctx,WM_EV_BUTTON_DOWN,3,4,1,2)==WM_OK);
    T(wm_get_focus(&ctx)==a && wm_order_at(&ctx,0)==b);
    pop(WM_EV_FOCUS_IN,a);wm_message e=pop(WM_EV_BUTTON_DOWN,n);T(e.x==0 && e.y==1 && e.a==1 && e.b==2);
    T(wm_input_key(&ctx,true,42,4)==WM_OK && wm_input_text(&ctx,0x44f,2)==WM_OK &&
      wm_input_key(&ctx,false,42,4)==WM_OK);
    T(wm_input_text(&ctx,0xd800,0)==WM_INVALID && wm_input_text(&ctx,0x110000,0)==WM_INVALID);
    T(pop(WM_EV_KEY_DOWN,a).a==42 && pop(WM_EV_TEXT,a).a==0x44f && pop(WM_EV_KEY_UP,a).b==4);
    T(wm_set_capture(&ctx,n)==WM_OK);
    T(wm_input_pointer(&ctx,WM_EV_POINTER_MOVE,200,-10,0,0)==WM_OK);
    T(wm_input_pointer(&ctx,WM_EV_POINTER_MOVE,201,-15,0,0)==WM_OK && wm_pending(&ctx)==1);
    e=pop(WM_EV_POINTER_MOVE,n);T(e.x==198 && e.y==-18);
    T(wm_input_pointer(&ctx,WM_EV_BUTTON_UP,INT32_MIN,INT32_MAX,1,0)==WM_OK);
    e=pop(WM_EV_BUTTON_UP,n);T(e.x==INT32_MIN && e.y==INT32_MAX-3);
    T(wm_set_capture(&ctx,0)==WM_OK);
    for(unsigned i=0;i<WM_QUEUE_CAPACITY;++i) T(wm_post(&ctx,a,i,42)==WM_OK);
    T(wm_post(&ctx,a,888,0)==WM_FULL);
    T(wm_input_pointer(&ctx,WM_EV_BUTTON_DOWN,15,2,1,0)==WM_FULL);
    T(wm_get_focus(&ctx)==a && wm_order_at(&ctx,0)==b && wm_pending(&ctx)==WM_QUEUE_CAPACITY);
    T(wm_show(&ctx,a,false)==WM_FULL && wm_get_focus(&ctx)==a);
    T(wm_rejected(&ctx)==3);
    for(unsigned i=0;i<2;++i) T(pop(WM_EV_USER,a).a==i);
    T(wm_input_pointer(&ctx,WM_EV_BUTTON_DOWN,15,2,1,0)==WM_FULL && wm_get_focus(&ctx)==a);
    T(pop(WM_EV_USER,a).a==2);
    T(wm_input_pointer(&ctx,WM_EV_BUTTON_DOWN,15,2,1,0)==WM_OK && wm_get_focus(&ctx)==b);
    for(unsigned i=3;i<WM_QUEUE_CAPACITY;++i) T(pop(WM_EV_USER,a).a==i);
    T(pop(WM_EV_FOCUS_OUT,a).a==b && pop(WM_EV_FOCUS_IN,b).a==a);
    e=pop(WM_EV_BUTTON_DOWN,b);T(e.x==8 && e.y==1);
    /* Drop only events directed at destroyed handles; clear dead related-focus handle. */
    T(wm_set_focus(&ctx,a)==WM_OK);
    T(wm_post(&ctx,b,4,1)==WM_OK && wm_post(&ctx,n,5,1)==WM_OK && wm_post(&ctx,b,6,1)==WM_OK);
    T(wm_set_capture(&ctx,n)==WM_OK && wm_destroy(&ctx,a)==WM_OK);
    T(wm_get_capture(&ctx)==0 && wm_get_focus(&ctx)==0);
    T(pop(WM_EV_FOCUS_OUT,b).a==0 && pop(WM_EV_USER,b).a==4 && pop(WM_EV_USER,b).a==6);
    pop(WM_EV_REPAINT,0);
    T(wm_poll(&ctx,&e)==WM_EMPTY && wm_render(&ctx,NULL,NULL)==WM_OK);
    T(wm_poll(&ctx,&e)==WM_EMPTY && wm_render(&ctx,NULL,NULL)==WM_EMPTY);
    T(wm_input_pointer(&ctx,WM_EV_KEY_UP,1,1,0,0)==WM_INVALID);
    T(wm_input_pointer(&ctx,WM_EV_BUTTON_DOWN,-9,-8,2,0)==WM_OK);
    e=pop(WM_EV_BUTTON_DOWN,0);T(e.x==-9 && e.y==-8);
    /* Only consecutive matching MOVE events may coalesce; preserve button/key boundaries. */
    T(wm_input_pointer(&ctx,WM_EV_POINTER_MOVE,8,2,0,0)==WM_OK);
    T(wm_input_pointer(&ctx,WM_EV_POINTER_MOVE,9,2,0,1)==WM_OK);
    T(wm_post(&ctx,b,9,9)==WM_OK);
    T(wm_input_pointer(&ctx,WM_EV_POINTER_MOVE,9,2,0,1)==WM_OK);
    T(wm_pending(&ctx)==4);
}
static void paint_callback(void *arg,wm_handle h,const wm_info *d,wm_canvas *c){
    unsigned *calls=arg;++*calls;
    T(wm_render(&ctx,NULL,NULL)==WM_BUSY && wm_invalidate(&ctx,h,NULL)==WM_BUSY);
    T(wm_show(&ctx,h,false)==WM_BUSY && wm_destroy(&ctx,h)==WM_BUSY);
    T(wm_raise(&ctx,h)==WM_BUSY && wm_set_color(&ctx,h,0)==WM_BUSY);
    wm_fill(c,(wm_rect){INT32_MIN,INT32_MIN,INT32_MAX,INT32_MAX},d->tag+100);
}
static void paint_and_damage(void){
    reset();unsigned calls=0;
    wm_handle a=win(0,rr(3,4,9,9),5,WM_VISIBLE), b=win(0,rr(8,9,9,8),8,WM_VISIBLE);
    T(wm_render(&ctx,paint_callback,&calls)==WM_OK && calls==2 && !wm_damage(&ctx,NULL));
    T(frame[1+8*P+3]==105 && frame[1+10*P+9]==108 && frame[1+1*P+1]==0);
    wm_rect local=rr(1,2,2,3),d;
    T(wm_invalidate(&ctx,a,&local)==WM_OK && wm_damage(&ctx,&d) && eq(d,rr(4,6,2,3)));
    uint32_t prev=frame[1+4*P+3];frame[1+4*P+3]=999;
    wm_message e=pop(WM_EV_REPAINT,0);T(e.x==4 && e.y==6 && e.a==2 && e.b==3);
    calls=0;T(wm_render(&ctx,paint_callback,&calls)==WM_OK && calls==1);
    T(frame[1+4*P+3]==999);frame[1+4*P+3]=prev;
    T(wm_set_bounds(&ctx,b,rr(15,9,9,8))==WM_OK && wm_damage(&ctx,&d) && eq(d,rr(8,9,16,8)));
    T(wm_render(&ctx,paint_callback,&calls)==WM_OK && frame[1+10*P+9]==105 && frame[1+10*P+17]==108);
    T(wm_destroy(&ctx,a)==WM_OK && wm_render(&ctx,paint_callback,&calls)==WM_OK && frame[1+10*P+9]==0);
    guards();
}
static bool glyph(void *opaque,uint32_t cp,wm_glyph *g){
    unsigned *calls=opaque;++*calls;
    if(cp=='?') {g->w=40;g->h=1;g->advance=9;return true;}
    if(cp!=0x25a3) return false;
    g->w=3;g->h=3;g->advance=4;g->rows[0]=7;g->rows[1]=5;g->rows[2]=7;return true;
}
static void raster_primitives(void){
    reset();wm_surface s=board();wm_canvas c;T(wm_canvas_for(&c,&s));
    wm_fill(&c,rr(0,0,W,H),0);
    c.ox=3;c.oy=2;wm_clip(&c,rr(1,1,7,6));T(eq(c.clip,rr(4,3,7,6)));
    wm_fill(&c,(wm_rect){INT32_MIN,INT32_MIN,INT32_MAX,INT32_MAX},12);
    wm_frame(&c,rr(1,1,7,6),4);
    for(int y=0;y<H;++y) for(int x=0;x<W;++x){
        uint32_t exp=!inside(rr(4,3,7,6),x,y)?0u:!inside(rr(5,4,5,4),x,y)?4u:12u;
        T(frame[1+y*P+x]==exp);
    }
    wm_line(&c,INT32_MIN,INT32_MIN,INT32_MAX,INT32_MAX,44);
    T(frame[1+4*P+5]==44 && frame[1+3*P+4]==44 && frame[1+3*P+3]==0);
    wm_line(&c,INT32_MIN,3,INT32_MAX,3,43);
    for(int x=4;x<11;++x) T(frame[1+5*P+x]==43);
    wm_frame(&c,(wm_rect){INT32_MAX,INT32_MAX,INT32_MIN,INT32_MIN},33);
    wm_pixel(&c,INT32_MIN,INT32_MAX,33);
    wm_clip(&c,rr(15,15,2,2));T(eq(c.clip,(wm_rect){0,0,0,0}));
    T(wm_canvas_for(&c,&s));wm_fill(&c,rr(0,0,W,H),0);wm_clip(&c,rr(2,1,5,3));
    const uint32_t text[]={0x25a3,'?',0,'!',0x25a3,0x25a3};unsigned calls=0;
    wm_text(&c,1,1,text,6,glyph,&calls,55);T(calls==5);
    for(int y=0;y<H;++y) for(int x=0;x<W;++x){
        bool ink=(inside(rr(2,1,2,3),x,y) && !(x==2 && y==2)) ||
                 (inside(rr(5,1,2,3),x,y) && !(x==6 && y==2));
        T(frame[1+y*P+x]==(ink?55u:0u));
    }
    /* Malformed externally supplied clip must still not touch outside actual pixels. */
    c.clip=(wm_rect){INT32_MIN,INT32_MIN,INT32_MAX,INT32_MAX};
    wm_fill(&c,c.clip,77);guards();
}
static void il_swap(int *a,int *b){int t=*a;*a=*b;*b=t;}
static void ref_line(uint32_t *p,wm_rect clip,int x,int y,int ex,int ey){
    bool steep=abs(ey-y)>abs(ex-x);
    if(steep){il_swap(&x,&y);il_swap(&ex,&ey);}
    if(x>ex){il_swap(&x,&ex);il_swap(&y,&ey);}
    int len=ex-x,dy=abs(ey-y),sgn=ey>=y?1:-1,err=len/2;
    for(int t=x;t<=ex;++t){
        int px=steep?y:t, py=steep?t:y;
        if(inside(clip,px,py)) p[py*W+px]=1;
        err+=dy;
        if(len && err>=len){err-=len;y+=sgn;}
    }
}
static void line_oracle(void){
    reset();wm_surface s=board();uint32_t expected[W*H];
    for(int j=0;j<3200;++j){
        wm_canvas c;T(wm_canvas_for(&c,&s));wm_fill(&c,rr(0,0,W,H),0);
        int x0=pick(-50,70),y0=pick(-50,70),x1=pick(-50,70),y1=pick(-50,70);
        c.ox=pick(-10,10);c.oy=pick(-10,10);
        int l=pick(0,W-1),t=pick(0,H-1);c.clip=rr(l,t,pick(1,W-l),pick(1,H-t));
        memset(expected,0,sizeof(expected));ref_line(expected,c.clip,x0+c.ox,y0+c.oy,x1+c.ox,y1+c.oy);
        wm_line(&c,x0,y0,x1,y1,1);
        for(int y=0;y<H;++y)for(int x=0;x<W;++x) T(frame[1+y*P+x]==expected[y*W+x]);
    }
    guards();
}
static void blit_oracle(void){
    enum{BW=9,BH=8,BS=12};uint32_t p[BS*BH+2],snap[BS*BH+2],ref[BS*BH+2],other[BS*BH+2];
    wm_surface dest={p+1,BS*BH,BS,BW,BH},src={other+1,BS*BH,BS,BW,BH};
    for(int trial=0;trial<2600;++trial){
        for(int i=0;i<BS*BH+2;++i){p[i]=(uint32_t)i+500;other[i]=7000u+(uint32_t)i;}
        memcpy(snap,p,sizeof(p));memcpy(ref,p,sizeof(p));
        bool same=(trial%2)==0;const uint32_t *inp=same?snap:other;
        wm_canvas c;T(wm_canvas_for(&c,&dest));
        int left=pick(-6,8),top=pick(-6,7),ww=pick(1,13),hh=pick(1,12),xx=pick(-4,7),yy=pick(-4,6);
        c.ox=pick(-3,3);c.oy=pick(-3,3);
        int l=pick(0,BW-1),t=pick(0,BH-1);c.clip=rr(l,t,pick(1,BW-l),pick(1,BH-t));
        for(int j=0;j<hh;++j) for(int i=0;i<ww;++i){
            int dx=c.ox+xx+i,dy=c.oy+yy+j,sx=left+i,sy=top+j;
            if(inside(c.clip,dx,dy) && sx>=0 && sx<BW && sy>=0 && sy<BH)
                ref[1+dy*BS+dx]=inp[1+sy*BS+sx];
        }
        T(wm_blit(&c,xx,yy,same?&dest:&src,rr(left,top,ww,hh)));
        T(memcmp(p,ref,sizeof(p))==0);
    }
    /* Directed cases ensure both copy directions for every overlapping 4x4 offset. */
    for(int dy=-3;dy<=3;++dy) for(int dx=-3;dx<=3;++dx){
        wm_canvas c;T(wm_canvas_for(&c,&dest));
        for(int i=0;i<BS*BH+2;++i)p[i]=(uint32_t)i;
        memcpy(snap,p,sizeof(p));memcpy(ref,p,sizeof(p));
        for(int y=0;y<4;++y)for(int x=0;x<4;++x){
            int tx=x+3+dx,ty=y+3+dy;
            if(tx>=0 && tx<BW && ty>=0 && ty<BH)ref[1+ty*BS+tx]=snap[1+(3+y)*BS+3+x];
        }
        T(wm_blit(&c,3+dx,3+dy,&dest,rr(3,3,4,4)) && memcmp(p,ref,sizeof(p))==0);
    }
    wm_canvas c;T(wm_canvas_for(&c,&dest));wm_surface alias=dest;alias.pixels++;
    T(!wm_blit(&c,0,0,&alias,rr(0,0,1,1)));
    alias=dest;alias.stride=BS-1;T(!wm_blit(&c,0,0,&alias,rr(0,0,1,1)));
    T(wm_blit(&c,INT32_MAX,INT32_MIN,&src,(wm_rect){INT32_MIN,INT32_MIN,INT32_MAX,INT32_MAX}));
}
typedef struct {wm_handle h;wm_rect r;uint32_t color;bool visible;} shadow;
static void retained_scene_oracle(void){
    enum{N=8};shadow z[N];reset();unsigned bg=0;
    for(int i=0;i<N;++i){
        z[i]=(shadow){0,rr(i+2,i,11,8),(uint32_t)i+1,true};
        z[i].h=win(0,z[i].r,z[i].color,WM_VISIBLE);
    }
    for(int t=0;t<1000;++t){
        int i=pick(0,N-1),op=pick(0,6);shadow a=z[i];
        if(op==0){
            z[i].r=rr(pick(-8,24),pick(-6,18),pick(1,18),pick(1,14));
            T(wm_set_bounds(&ctx,a.h,z[i].r)==WM_OK);
        } else if(op==1){T(wm_show(&ctx,a.h,!a.visible)==WM_OK);z[i].visible=!a.visible;}
        else if(op==2){
            T(wm_raise(&ctx,a.h)==WM_OK);for(int k=i+1;k<N;++k) z[k-1]=z[k];z[N-1]=a;
        } else if(op==3){
            T(wm_lower(&ctx,a.h)==WM_OK);for(int k=i;k>0;--k) z[k]=z[k-1];z[0]=a;
        } else if(op==4){
            z[i].color=(uint32_t)pick(1,65536);T(wm_set_color(&ctx,a.h,z[i].color)==WM_OK);
        } else if(op==5){
            bg=(unsigned)pick(1,65536);T(wm_set_color(&ctx,0,bg)==WM_OK);
        } else {wm_rect r=rr(-2,-4,9,7);T(wm_invalidate(&ctx,a.h,&r)==WM_OK);}
        wm_status q=wm_render(&ctx,NULL,NULL);T(q==WM_OK || q==WM_EMPTY);
        for(int y=0;y<H;++y)for(int x=0;x<W;++x){
            uint32_t color=bg;wm_handle h=0;
            for(int j=0;j<N;++j) if(z[j].visible && inside(z[j].r,x,y)) {color=z[j].color;h=z[j].h;}
            T(frame[1+y*P+x]==color && wm_at(&ctx,x,y)==h);
        }
    }
    guards();
}
int main(void){
    RUN(surfaces_and_limits); RUN(hierarchy_and_stacking); RUN(queue_and_input); RUN(paint_and_damage);
    RUN(raster_primitives); RUN(line_oracle); RUN(blit_oracle); RUN(retained_scene_oracle);
    printf("PASS %u groups; %lu checks; deterministic seed 0xb362f102\n",groups,checks);
    return 0;
}
