#include "launcher_iso.h"
static int chars(char c){return (c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='$'||c=='~';}
static int eq(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static int dos_name(const char *name,char out[13]){
    size_t i=0,base=0,ext=0;int dot=0;
    while(name[i]&&i<12){
        char c=name[i];
        if(c=='.'){if(dot||!base)return 0;dot=1;}
        else if(chars(c)){if(dot){if(++ext>3)return 0;}else if(++base>8)return 0;}
        else return 0;
        out[i++]=c;
    }
    out[i]=0;return i&&base&&(!dot||ext)&&!name[i];
}
static launch_status map(iso_status s){
    switch(s){case ISO_OK:return LAUNCH_OK;case ISO_NOT_FOUND:return LAUNCH_E_NOTFOUND;case ISO_IO:return LAUNCH_E_IO;
    case ISO_LIMIT:case ISO_RANGE:return LAUNCH_E_SIZE;default:return LAUNCH_E_FORMAT;}
}
static const char *leaf(const char *p){const char *n=p;while(*p){if(*p=='/')n=p+1;p++;}return n;}
static launch_status stat_(void *ctx,const char *p,launch_entry *entry){
    launch_iso *a=ctx;iso_node f;
    if(!a||!a->volume||!p||!entry)return LAUNCH_E_ARGUMENT;
    iso_status s=iso_lookup(a->volume,p,&f);if(s!=ISO_OK)return map(s);
    *entry=(launch_entry){0};
    if(!dos_name(leaf(p),entry->name))return LAUNCH_E_PATH;
    entry->size=f.size;entry->flags=f.directory?LAUNCH_DIRECTORY:0;return LAUNCH_OK;
}
static launch_status read_(void *ctx,const char *p,uint32_t off,void *dst,size_t cap,size_t *got){
    launch_iso *a=ctx;iso_node f;
    if(!a||!a->volume||!p||!got)return LAUNCH_E_ARGUMENT;
    *got=0;
    iso_status s=iso_lookup(a->volume,p,&f);if(s!=ISO_OK)return map(s);
    return map(iso_read(a->volume,&f,off,dst,cap,got));
}
static int visit(void *ctx,const iso_entry *r){
    launch_iso *a=ctx;launch_entry f={0};
    if(!dos_name(r->name,f.name))return 0;
    f.size=r->node.size;f.flags=r->node.directory?LAUNCH_DIRECTORY:0;
    for(size_t i=0;i<a->n;i++)if(eq(f.name,a->items[i].entry.name)){
        if(f.flags!=a->items[i].entry.flags||r->version==a->items[i].version){
            a->ambiguous=1;return 1;
        }
        if(r->version>a->items[i].version){
            a->items[i].entry=f;a->items[i].version=r->version;
        }
        return 0;
    }
    if(a->n==LAUNCH_ISO_LIST_MAX){a->stopped=1;return 1;}
    a->items[a->n].entry=f;a->items[a->n].version=r->version;a->n++;return 0;
}
static launch_status list_(void *ctx,const char *p,launch_visit fn,void *u){
    launch_iso *a=ctx;if(!a||!a->volume||!p||!fn)return LAUNCH_E_ARGUMENT;
    a->n=0;a->stopped=0;a->ambiguous=0;
    iso_status s=iso_list(a->volume,p,visit,a);
    if(a->ambiguous)return LAUNCH_E_FORMAT;
    if(a->stopped)return LAUNCH_E_SIZE;
    if(s!=ISO_OK)return map(s);
    /* Underlying enumeration completed; the snapshot is now safe to visit. */
    for(size_t i=0;i<a->n;i++)fn(u,&a->items[i].entry);
    return LAUNCH_OK;
}
launch_fs launch_iso_source(launch_iso *a,iso_fs *v){
    if(a){a->volume=v;a->n=0;a->stopped=0;a->ambiguous=0;}
    launch_fs f={a,stat_,read_,list_};return f;
}
