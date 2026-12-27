#include "hid.h"
static const uint8_t letters[26]={
 0x1e,0x30,0x2e,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,
 0x31,0x18,0x19,0x10,0x13,0x1f,0x14,0x16,0x2f,0x11,0x2d,0x15,0x2c
};
uint16_t hid_scan1(uint8_t k) {
    if(k>=4 && k<=0x1d) return letters[k-4];
    if(k>=0x1e && k<=0x27) return (uint16_t)(k-0x1c);
    if(k>=0x3a && k<=0x43) return (uint16_t)(k+1);
    if(k==0x44 || k==0x45) return (uint16_t)(k+0x13);
    if(k>=0x28 && k<=0x39) {
        static const uint8_t t[]={0x1c,0x01,0x0e,0x0f,0x39,0x0c,0x0d,0x1a,0x1b,
                                  0x2b,0x2b,0x27,0x28,0x29,0x33,0x34,0x35,0x3a};
        return t[k-0x28];
    }
    if(k>=0x49 && k<=0x52){
        static const uint8_t t[]={0x52,0x47,0x49,0x53,0x4f,0x51,0x4d,0x4b,0x50,0x48};
        return (uint16_t)(0xe000|t[k-0x49]);
    }
    if(k>=0xe0 && k<=0xe7){
        static const uint16_t t[]={0x1d,0x2a,0x38,0xe05b,0xe01d,0x36,0xe038,0xe05c};
        return t[k-0xe0];
    }
    return 0;
}
uint8_t hid_ascii_us(uint8_t k, uint8_t mods, bool caps){
    if(mods & 0xdd) return 0; /* Ctrl/Alt/GUI on either side belongs to shortcut handler */
    const bool shift=(mods & 0x22)!=0;
    if(k>=4 && k<=0x1d)return (uint8_t)((shift != caps ? 'A':'a') + k-4);
    if(k>=0x1e && k<=0x27){
        static const uint8_t digits[2][11]={"1234567890","!@#$%^&*()"};
        return digits[shift?1:0][(unsigned)k-0x1e];
    }
    switch(k){
        case 0x28:return '\r'; case 0x2a:return '\b'; case 0x2b:return '\t'; case 0x2c:return ' ';
        case 0x2d:return shift?'_':'-'; case 0x2e:return shift?'+':'=';
        case 0x2f:return shift?'{':'['; case 0x30:return shift?'}':']';
        case 0x31:return shift?'|':'\\'; case 0x33:return shift?':':';';
        case 0x34:return shift?'"':'\''; case 0x35:return shift?'~':'`';
        case 0x36:return shift?'<':','; case 0x37:return shift?'>':'.';
        case 0x38:return shift?'?':'/'; default:return 0;
    }
}
bool hid_init(hid_state*s,int32_t w,int32_t h){
    if(!s || w<1 || h<1) return false;
    s->first=s->count=0;s->x=s->y=0;s->xmax=w-1;s->ymax=h-1;
    s->buttons=s->mods=0;s->caps=false;for(unsigned i=0;i<6;++i)s->keys[i]=0;
    return true;
}
const hid_event *hid_peek(const hid_state*s){return s&&s->count?&s->q[s->first]:0;}
void hid_pop(hid_state*s){if(s&&s->count){s->first=(s->first+1)%HID_QUEUE;--s->count;}}
static bool has(const uint8_t *keys,uint8_t k){for(unsigned i=0;i<6;++i)if(keys[i]==k)return true;return false;}
static void post(hid_state*s,const hid_event *e,unsigned n){
    for(unsigned i=0;i<n;++i){s->q[(s->first+s->count)%HID_QUEUE]=e[i];++s->count;}
}
static hid_event key(bool down,uint8_t usage,uint8_t mods){
    return (hid_event){.kind=down?HID_KEY_DOWN:HID_KEY_UP,.usage=usage,.mods=mods,.scan=hid_scan1(usage)};
}
static enum hid_status keyboard(hid_state*s,const uint8_t*p){
    uint8_t next[6]={0};unsigned nk=0;
    for(unsigned i=2;i<8;++i){
        uint8_t k=p[i];if(!k)continue;
        if(k<=3)return HID_ROLLOVER;
        if(k>=0xe0&&k<=0xe7)return HID_BAD; /* modifiers are bitmap fields, not array members */
        if(!has(next,k))next[nk++]=k;
    }
    const uint8_t mods=p[0];uint8_t working=s->mods;
    /* 6 releases + 8 modifier edges + 6 keydowns + 6 chars. */
    hid_event e[26];unsigned n=0;bool caps=s->caps;
    for(unsigned i=0;i<6;++i)if(s->keys[i]&&!has(next,s->keys[i]))e[n++]=key(false,s->keys[i],working);
    for(unsigned i=0;i<8;++i)if((s->mods^mods)&(1u<<i)){
        working^=(uint8_t)(1u<<i);e[n++]=key((working&(1u<<i))!=0,(uint8_t)(0xe0+i),working);
    }
    /* Caps state for printable keys in this report is independent of slot order. */
    if(has(next,0x39)&&!has(s->keys,0x39))caps=!caps;
    for(unsigned i=0;i<nk;++i)if(!has(s->keys,next[i])){
        e[n++]=key(true,next[i],mods);uint8_t ch=hid_ascii_us(next[i],mods,caps);
        if(ch)e[n++]=(hid_event){.kind=HID_CHAR,.usage=next[i],.mods=mods,.ch=ch,.scan=hid_scan1(next[i])};
    }
    if(n>HID_QUEUE-s->count)return HID_FULL;
    post(s,e,n);s->mods=mods;s->caps=caps;for(unsigned i=0;i<6;++i)s->keys[i]=next[i];
    return HID_OK;
}
static int32_t move(int32_t v,uint8_t b,int32_t lim){
    /* signed 8-bit decoding without implementation-defined casts or signed overflow */
    int d=b<128?(int)b:(int)b-256;
    int64_t p=(int64_t)v+d;return p<0?0:p>lim?lim:(int32_t)p;
}
enum hid_status hid_pointer(hid_state*s,int32_t x,int32_t y,uint8_t buttons){
 if(!s||x<0||y<0||x>s->xmax||y>s->ymax)return HID_BAD;
    uint8_t mask=buttons&7;hid_event e[4];unsigned n=0;
    if(x!=s->x || y!=s->y)e[n++]=(hid_event){.kind=HID_MOVE,.mods=s->mods,.x=x,.y=y};
    for(unsigned i=0;i<3;++i)if((s->buttons^mask)&(1u<<i))
        e[n++]=(hid_event){.kind=(mask&(1u<<i))?HID_BUTTON_DOWN:HID_BUTTON_UP,
            .button=(uint8_t)(i+1),.mods=s->mods,.x=x,.y=y};
    if(n>HID_QUEUE-s->count)return HID_FULL;
    post(s,e,n);s->x=x;s->y=y;s->buttons=mask;return HID_OK;
}
static enum hid_status mouse(hid_state*s,const uint8_t*p){
 return hid_pointer(s,move(s->x,p[1],s->xmax),move(s->y,p[2],s->ymax),p[0]);
}
enum hid_status hid_interrupt_in(hid_state*s,unsigned protocol,const uint8_t*p,size_t n){
    if(!s || !p)return HID_BAD;
    if(protocol==HID_KBD_BOOT && n>=8)return keyboard(s,p);
    if(protocol==HID_MOUSE_BOOT && n>=3)return mouse(s,p);
    return HID_BAD;
}
enum hid_status hid_disconnect(hid_state*s,unsigned proto){
    static const uint8_t zero[8]={0};
    enum hid_status r=hid_interrupt_in(s,proto,zero,sizeof zero);
    if(r==HID_OK && proto==HID_KBD_BOOT)s->caps=false;
    return r;
}
