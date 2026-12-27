#include "minic.h"
#include <stdarg.h>
#include <stdint.h>

extern uint64_t test_semihost(uint64_t op,uintptr_t arg);
void *memset(void *dst,int c,size_t n) {
    unsigned char *p=dst;
    while(n--) *p++=(unsigned char)c;
    return dst;
}
void *memcpy(void *dst,const void *src,size_t n) {
    unsigned char *d=dst;const unsigned char *s=src;
    while(n--) *d++=*s++;
    return dst;
}
int memcmp(const void *x,const void *y,size_t n) {
    const unsigned char *a=x,*b=y;
    while(n--) {if(*a!=*b)return (int)*a-(int)*b;++a;++b;}
    return 0;
}
static void append(char *buf,unsigned *n,char ch) {
    if(*n<510)buf[(*n)++]=ch;
}
static void fmt_number(char *buf,unsigned *n,unsigned long v,unsigned base,unsigned width) {
    char scratch[32]; unsigned pos=0;
    do {unsigned digit=(unsigned)(v%base);scratch[pos++]=(char)(digit<10?'0'+digit:'a'+digit-10);v/=base;}while(v);
    while(width>pos) {append(buf,n,'0');--width;}
    while(pos)append(buf,n,scratch[--pos]);
}
static int vprint(const char *p,va_list args) {
    char buf[512];unsigned n=0;
    while(*p) {
        char ch=*p++;
        unsigned width=0,l=0;
        if(ch!='%') {append(buf,&n,ch);continue;}
        while(*p>='0'&&*p<='9'){width=width*10u+(unsigned)(*p-'0');++p;}
        if(*p=='l'){++p;l=1;}
        ch=*p++;
        if(ch=='s'){const char *s=va_arg(args,const char *);while(*s)append(buf,&n,*s++);}
        else if(ch=='u'||ch=='x'){unsigned long u=l?va_arg(args,unsigned long):va_arg(args,unsigned int);
             fmt_number(buf,&n,u,ch=='x'?16u:10u,width);}
        else if(ch=='d'){int v=va_arg(args,int);unsigned u=(unsigned)v;
            if(v<0) {append(buf,&n,'-');u=0u-u;} fmt_number(buf,&n,u,10,width);}
        else if(ch=='%')append(buf,&n,'%');
        else {append(buf,&n,'?');break;}
    }
    buf[n]=0;(void)test_semihost(4,(uintptr_t)buf);return (int)n;
}
int printf(const char *fmt,...) {
    int n;va_list args;va_start(args,fmt);n=vprint(fmt,args);va_end(args);return n;
}
int fprintf(void *unused,const char *fmt,...) {
    int n;va_list args;(void)unused;va_start(args,fmt);n=vprint(fmt,args);va_end(args);return n;
}
_Noreturn void exit(int code) {
    const uint64_t args[2]={0x20026u,(uint32_t)code};
    (void)test_semihost(0x20,(uintptr_t)args);
    for(;;) {}
}
