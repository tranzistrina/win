#include "hid_report.h"
/* HID 1.11 short item grammar, Usage Tables Generic Desktop and Button pages.
   All arrays and offsets bounded independently from the device descriptor. */
#define MAX_BITS (8u*HR_MAX_REPORT)
typedef struct{uint32_t page,size,count,id;int64_t min,max;bool min_set,max_set;} globals;
typedef struct{uint32_t u[16],lo,hi;unsigned n;bool have_lo,have_hi;} locals;
static uint32_t datum(const uint8_t*p,unsigned n){uint32_t x=0;for(unsigned i=0;i<n;++i)x|=(uint32_t)p[i]<<(8*i);return x;}
static int64_t signval(uint32_t x,unsigned bits){
 if(!bits)return 0;uint64_t mask=UINT64_C(1)<<bits;
 return ((uint64_t)x&(mask>>1))?(int64_t)x-(int64_t)mask:x;
}
static uint32_t usage(uint32_t u,unsigned sz,uint32_t page){return sz==4?u:(page<<16)|u;}
static uint32_t local_usage(const locals*l,unsigned i){
 if(i<l->n)return l->u[i];
 if(l->have_lo&&l->have_hi&&l->hi>=l->lo){
  uint64_t k=(uint64_t)l->lo+(i-l->n);return k<=l->hi?(uint32_t)k:l->hi;
 }
 return l->n?l->u[l->n-1]:0;
}
static hr_id* slot(hr_mouse*p,unsigned id){
 for(unsigned i=0;i<p->count;++i)if(p->ids[i].id==id)return &p->ids[i];
 if(p->count==HR_IDS)return NULL;
 hr_id*r=&p->ids[p->count++];*r=(hr_id){.id=(uint8_t)id};return r;
}
static enum hr_result setfield(hr_field*f,const globals*g,unsigned bit,bool rel){
 if(f->width||!g->min_set||!g->max_set||!g->size||g->size>32||g->max<=g->min)return HR_UNSUPPORTED;
 /* A signed field uses two's-complement; an unsigned field may have a 32-bit max. */
 int64_t lo=g->min<0?-(INT64_C(1)<<(g->size-1)):0;
 int64_t hi=g->min<0?(INT64_C(1)<<(g->size-1))-1:(INT64_C(1)<<g->size)-1;
 if(g->min<lo||g->max>hi)return HR_BAD;
 *f=(hr_field){(uint16_t)bit,(uint8_t)g->size,rel,g->min,g->max};return HR_OK;
}
enum hr_result hr_parse(hr_mouse*out,const uint8_t*p,size_t n,unsigned packet){
 if(!out||!p||!n||n>1024||!packet||packet>HR_MAX_REPORT)return HR_BAD;
 hr_mouse m={0};globals g={0},stack[4];locals l={0};bool mouse[12]={0};
 unsigned gs=0,depth=0,applications=0;bool zero=false;
 for(size_t i=0;i<n;){
  unsigned h=p[i++],len=h&3;if(len==3)len=4;unsigned type=(h>>2)&3,tag=h>>4;
  if(h==0xfe||type==3)return HR_UNSUPPORTED;
  if(len>n-i)return HR_BAD;uint32_t a=datum(p+i,len);i+=len;
  if(type==1){
   switch(tag){
    case 0:if(a>65535)return HR_LIMIT;g.page=a;break;
    case 1:g.min=signval(a,len*8);g.min_set=true;g.max_set=false;break;
    case 2:g.max=g.min<0?signval(a,len*8):(int64_t)a;g.max_set=true;break;
    case 3:case 4:case 5:case 6:break; /* Physical min/max, unit exponent and unit irrelevant */
    case 7:g.size=a;if(a>32)return HR_LIMIT;break;
    case 8:if(!a||a>255||zero)return HR_BAD;g.id=a;m.numbered=true;break;
    case 9:g.count=a;if(a>MAX_BITS)return HR_LIMIT;break;
    case 10:if(gs==4)return HR_LIMIT;stack[gs++]=g;break;
    case 11:if(!gs)return HR_BAD;g=stack[--gs];break;
    default:return HR_UNSUPPORTED;
   }
  }else if(type==2){
   if(tag==0){if(l.n==16)return HR_LIMIT;l.u[l.n++]=usage(a,len,g.page);}
   else if(tag==1){l.have_lo=true;l.lo=usage(a,len,g.page);}
   else if(tag==2){l.have_hi=true;l.hi=usage(a,len,g.page);}
   else if(tag==10)return HR_UNSUPPORTED; /* delimiter sets not guessed */
   /* String/designator items do not change report data positions. */
  }else{
   if(tag==10){
    if(depth==12)return HR_LIMIT;
    bool inherited=depth&&mouse[depth-1],found=a==1&&local_usage(&l,0)==0x00010002;
    if(found&&++applications>1)return HR_UNSUPPORTED;
    mouse[depth++]=inherited||found;
   }else if(tag==12){if(!depth||len)return HR_BAD;--depth;}
   else if(tag==8){
    if(!depth||!g.size||!g.count||!len)return HR_BAD;
    if(!g.id){if(m.numbered)return HR_BAD;zero=true;}
    hr_id*r=slot(&m,g.id);if(!r)return HR_LIMIT;
    unsigned span=g.count*g.size;if(span>MAX_BITS-r->bits)return HR_LIMIT;
    if(mouse[depth-1]&&!(a&1)){
     if(!(a&2)||(a&0x100))return HR_UNSUPPORTED; /* array/buffered-byte mouse data */
     if(l.have_lo!=l.have_hi||(l.have_lo&&l.hi<l.lo))return HR_BAD;
     for(unsigned j=0;j<g.count;++j){
      uint32_t u=local_usage(&l,j);hr_field*f=NULL;bool rel=(a&4)!=0;
      if(u==0x00010030)f=&r->x;
      else if(u==0x00010031)f=&r->y;
      else if(u>=0x00090001&&u<=0x00090003){
       if(rel||g.size!=1||g.min!=0||g.max!=1)return HR_UNSUPPORTED;
       f=&r->button[u-0x00090001];
      }
      if(f){enum hr_result e=setfield(f,&g,r->bits+j*g.size,rel);if(e!=HR_OK)return e;}
     }
    }
    r->bits=(uint16_t)(r->bits+span);
   }else if(tag!=9&&tag!=11)return HR_UNSUPPORTED; /* Output & Feature independent */
   l=(locals){0};
  }
 }
 if(depth||gs)return HR_BAD;if(!applications)return HR_NO_POINTER;
 unsigned axes=0,buttons=0;
 for(unsigned i=0;i<m.count;++i){
  hr_id*r=&m.ids[i];if((unsigned)(r->bits+7)/8+(m.numbered?1u:0u)>packet)return HR_LIMIT;
  if(r->x.width||r->y.width){
   if(!r->x.width||!r->y.width||r->x.relative!=r->y.relative||++axes>1)return HR_UNSUPPORTED;
  }
  for(unsigned j=0;j<3;++j)if(r->button[j].width){
   if(buttons&(1u<<j))return HR_UNSUPPORTED;buttons|=1u<<j;
  }
 }
 if(!axes||!(buttons&1))return HR_NO_POINTER;
 *out=m;return HR_OK;
}
static int64_t field(const hr_field*f,const uint8_t*p){
 uint32_t x=0;for(unsigned i=0;i<f->width;++i){unsigned k=f->bit+i;x|=((uint32_t)((p[k/8]>>(k%8))&1u))<<i;}
 return f->minimum<0?signval(x,f->width):(int64_t)x;
}
static int32_t axis(const hr_field*f,int64_t raw,int32_t previous,int32_t lim){
 if(f->relative){int64_t n=(int64_t)previous+raw;return n<0?0:n>lim?lim:(int32_t)n;}
 /* max 32-bit value times INT32_MAX < INT64_MAX, even signed full range */
 int64_t n=(raw-f->minimum)*lim/(f->maximum-f->minimum);
 return n<0?0:n>lim?lim:(int32_t)n;
}
enum hid_status hr_read(const hr_mouse*m,const hid_state*s,const uint8_t*p,size_t n,int32_t absmax_x,int32_t absmax_y,hr_update*out){
 if(!m||!s||!p||!out||!n||n>HR_MAX_REPORT||absmax_x<0||absmax_y<0)return HID_BAD;unsigned id=0;
 if(m->numbered){id=*p++;--n;}
 const hr_id*r=NULL;for(unsigned i=0;i<m->count&&i<HR_IDS;++i)if(m->ids[i].id==id){r=&m->ids[i];break;}
 if(!r||n!=(size_t)(r->bits+7)/8)return HID_BAD;
 hr_update u={.x=s->x,.y=s->y};
 if(r->x.width){int64_t a=field(&r->x,p),b=field(&r->y,p);
   if(a<r->x.minimum||a>r->x.maximum||b<r->y.minimum||b>r->y.maximum)return HID_BAD;
   u.motion=true;u.absolute=!r->x.relative;
   u.x=axis(&r->x,a,s->x,u.absolute?absmax_x:s->xmax);
   u.y=axis(&r->y,b,s->y,u.absolute?absmax_y:s->ymax);}
 for(unsigned i=0;i<3;++i)if(r->button[i].width){
   u.mask|=(uint8_t)(1u<<i);if(field(&r->button[i],p))u.buttons|=(uint8_t)(1u<<i);}
 *out=u;return HID_OK;
}
enum hid_status hr_feed(const hr_mouse*m,hid_state*s,const uint8_t*p,size_t n){
 if(!s)return HID_BAD;hr_update u;enum hid_status r=hr_read(m,s,p,n,s->xmax,s->ymax,&u);if(r!=HID_OK)return r;
 return hid_pointer(s,u.x,u.y,(uint8_t)((s->buttons&~u.mask)|u.buttons));
}
unsigned hr_find_pipes(const uint8_t*p,size_t n,hr_pipe out[HR_PIPES]){
 if(!p||!out||n<9||p[0]<9||p[1]!=2||!p[4]||!p[5])return false;
 size_t end=p[2]|((size_t)p[3]<<8);if(end>n||end<p[0])return false;
 unsigned matches=0;hr_pipe best[HR_PIPES]={0},candidate={0};bool eligible=false,selected=false;
 for(size_t i=p[0];i<end;){
  if(end-i<2)return false;size_t l=p[i];if(l<2||l>end-i)return false;
  unsigned t=p[i+1];
  if(t==4){
   if(l<9)return false;eligible=p[i+3]==0&&p[i+4]&&p[i+5]==3&&
     ((p[i+6]==0&&p[i+7]==0)||(p[i+6]==1&&p[i+7]==2));
   candidate=(hr_pipe){.config=p[5],.iface=p[i+2],.subclass=p[i+6],.proto=p[i+7]};selected=false;
  }else if(t==0x21&&eligible){
   if(l<9||l<6u+3u*p[i+5])return false;
   for(unsigned j=0;j<p[i+5];++j)if(p[i+6+3*j]==0x22){
    if(candidate.report_length)return false;candidate.report_length=(uint16_t)(p[i+7+3*j]|((unsigned)p[i+8+3*j]<<8));
   }
  }else if(t==5){
   if(l<7)return false;
   unsigned adr=p[i+2],size=p[i+4]|((unsigned)p[i+5]<<8);
   if(eligible&&candidate.report_length&&candidate.report_length<=1024&&(adr&0xf0)==0x80&&(adr&15)&&
      (p[i+3]&3)==3&&p[i+6]&&size&&size<=64){
    if(selected||matches==HR_PIPES)return 0;selected=true;
    candidate.address=(uint8_t)adr;candidate.interval=p[i+6];candidate.max_packet=(uint16_t)size;
    for(unsigned j=0;j<matches;++j)if(best[j].iface==candidate.iface||best[j].address==candidate.address)return 0;
    best[matches++]=candidate;
   }
  }else if(t==2)return false;
  i+=l;
 }
 if(!matches)return 0;for(unsigned i=0;i<matches;++i)out[i]=best[i];return matches;
}

bool hr_find_pipe(const uint8_t*p,size_t n,hr_pipe*out){
 if(!out)return false;hr_pipe pipes[HR_PIPES];if(hr_find_pipes(p,n,pipes)!=1)return false;*out=pipes[0];return true;
}
