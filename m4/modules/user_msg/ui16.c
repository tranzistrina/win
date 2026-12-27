#include "ui16.h"
typedef struct {const uint8_t*p;size_t n,i;} reader;
static void zero(void *a,size_t n){uint8_t*p=a;while(n--)*p++=0;}
static bool u8(reader*r,uint8_t*v){if(r->i==r->n)return false;*v=r->p[r->i++];return true;}
static bool u16(reader*r,uint16_t*v){uint8_t a,b;if(!u8(r,&a)||!u8(r,&b))return false;*v=(uint16_t)(a|((uint16_t)b<<8));return true;}
static bool u32(reader*r,uint32_t*v){uint16_t a,b;if(!u16(r,&a)||!u16(r,&b))return false;*v=a|((uint32_t)b<<16);return true;}
static bool text(reader*r,char*s,size_t n){
    uint8_t c;size_t j=0;while(u8(r,&c)){if(!c){if(j>=n)return false;s[j]=0;return true;}if(j+1>=n)return false;s[j++]=(char)(c<128?c:'?');}return false;
}
static void cp(char*d,const char*s){do{*d++=*s;}while(*s++);}
static bool menu_level(reader*r,ui_menu*m,const char*group,unsigned depth){
    if(depth>2)return false;
    for(unsigned tried=0;tried<UI_ITEMS;++tried){
        uint16_t f,id=0;if(!u16(r,&f))return false;
        if(f&~UINT16_C(0x089b))return false; /* text, checked/disabled, popup, end, separator */
        if(f&0x10){char sub[24];if(!text(r,sub,sizeof sub)||depth||!menu_level(r,m,sub,depth+1))return false;}
        else {
            if(m->count==UI_ITEMS||!u16(r,&id))return false;
            ui_item *t=&m->items[m->count++];t->id=id;t->flags=f;cp(t->group,group);
            if(!text(r,t->text,sizeof t->text))return false;
        }
        if(f&0x80)return true;
    }return false;
}
bool ui_menu_parse(ui_menu*m,ne_view v){
    if(!m||!v.p||!v.n)return false;
    ui_menu temp={0};reader r={v.p,v.n,0};uint16_t version,offset;
    /* Version-0 ANSI menu resource: header followed by items. */
    if(u16(&r,&version)&&u16(&r,&offset)&&!version){
        if(offset>r.n-r.i)return false;
        r.i+=offset;if(menu_level(&r,&temp,"Menu",0)&&temp.count){*m=temp;return true;}
        return false; /* explicit version-0 header: never reinterpret malformed body as legacy */
    }
    /* Legacy raw Win16 item stream has no template header. */
    zero(&temp,sizeof temp);r.i=0;
    if(menu_level(&r,&temp,"Menu",0)&&temp.count){*m=temp;return true;}return false;
}
static bool field(reader*r,char *s,size_t n,uint16_t*ord){
    if(r->i==r->n)return false;
    *ord=0;
    if(r->p[r->i]==0xff){++r->i;s[0]=0;return u16(r,ord);}
    return text(r,s,n);
}
bool ui_dialog_parse(ui_dialog*d,ne_view v){
    if(!d||!v.p||!v.n)return false;
    reader r={v.p,v.n,0};ui_dialog tmp={0};uint32_t style;uint8_t count;uint16_t x,y,cx,cy,ord,pts;char scratch[96];
    if(!u32(&r,&style)||!u8(&r,&count)||count>UI_DIALOG_CONTROLS||
       !u16(&r,&x)||!u16(&r,&y)||!u16(&r,&cx)||!u16(&r,&cy)||!cx||!cy||cx>512||cy>512)return false;
    if(!field(&r,scratch,sizeof scratch,&ord)||scratch[0]||ord||!field(&r,scratch,sizeof scratch,&ord)||scratch[0]||ord||
       !text(&r,tmp.title,sizeof tmp.title))return false;
    if((style&0x40)&&(!u16(&r,&pts)||!text(&r,scratch,sizeof scratch)))return false;
    tmp.w=(int16_t)cx;tmp.h=(int16_t)cy;
    for(unsigned i=0;i<count;++i){
        ui_control*c=&tmp.item[i];uint8_t klass,extra;uint16_t id;
        if(!u16(&r,&x)||!u16(&r,&y)||!u16(&r,&cx)||!u16(&r,&cy)||!u16(&r,&id)||!u32(&r,&c->style)||!u8(&r,&klass))return false;
        if(klass!=0x80&&klass!=0x82)return false; /* BUTTON/STATIC only */
        c->kind=klass;c->id=id;c->x=(int16_t)x;c->y=(int16_t)y;c->w=(int16_t)cx;c->h=(int16_t)cy;
        if(c->x<0||c->y<0||c->w<=0||c->h<=0||!field(&r,c->text,sizeof c->text,&ord)||!u8(&r,&extra)||extra>r.n-r.i)return false;
        /* ICON static names are numeric; keep resource ordinal for renderer. */
        if(ord&&klass==0x82)c->id=ord;
        r.i+=extra;
    }
    tmp.n=count;*d=tmp;return true;
}
bool ui_accel_parse(ui_accel*a,unsigned*n,ne_view v){
    if(!a||!n||!v.p)return false;
    reader r={v.p,v.n,0};ui_accel tmp[UI_ACCELS];
    for(unsigned i=0;i<UI_ACCELS;++i){uint8_t f;uint16_t key,id;
        if(!u8(&r,&f)||!u16(&r,&key)||!u16(&r,&id)||(f&~0x9fu))return false;
        tmp[i]=(ui_accel){f,key,id};
        if(f&0x80){for(unsigned j=0;j<=i;++j)a[j]=tmp[j];*n=i+1;return true;}
    }return false;
}
