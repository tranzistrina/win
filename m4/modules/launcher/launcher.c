#include "launcher.h"
static void clear(void *ptr,size_t n){uint8_t *p=ptr;while(n--)*p++=0;}
static void copy(void *dst,const void *src,size_t n){uint8_t *d=dst;const uint8_t *s=src;while(n--)*d++=*s++;}
static int overlap(const void *p,size_t n,const void *q,size_t m){
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)q;
    return n&&m&&(a<=b?b-a<n:a-b<m);
}
static int safechar(char c){return (c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='$'||c=='~';}
static char upper(char c){return c>='a'&&c<='z'?(char)(c-'a'+'A'):c;}
static int exe(const char *s){
    size_t i=0;while(i<13u&&s[i]&&s[i]!='.')i++;
    return i>0&&i<9u&&s[i]=='.'&&s[i+1]=='E'&&s[i+2]=='X'&&s[i+3]=='E'&&!s[i+4];
}
static int normalize(const char *p,char out[LAUNCH_PATH_MAX+1u],int root){
    size_t n=0,base=0,ext=0;int dot=0;
    if(!p||!out)return 0;
    if(*p=='/')p++;
    if(!*p){if(!root)return 0;out[0]='/';out[1]=0;return 1;}
    while(*p){
        char c=upper(*p++);
        if(n>=LAUNCH_PATH_MAX)return 0;
        if(c=='/'){
            if(!base||(dot&&!ext)||!*p)return 0;
            base=0;ext=0;dot=0;
        }else if(c=='.'){
            if(dot||!base)return 0;
            dot=1;
        }else if(safechar(c)){
            if(dot){if(++ext>3)return 0;}else if(++base>8)return 0;
        }else return 0;
        out[n++]=c;
    }
    if(!base||(dot&&!ext))return 0;
    out[n]=0;return 1;
}
static int equal(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static const char *leaf(const char *p){const char *s=p;while(*p){if(*p=='/')s=p+1;p++;}return s;}
static int safe_entry(const launch_entry *e){
    char c[LAUNCH_PATH_MAX+1u];size_t n=0;
    while(n<13&&e->name[n])n++;
    if(n==13||!normalize(e->name,c,0))return 0;
    for(size_t i=0;i<n;i++)if(e->name[i]!=c[i]||c[i]=='/')return 0;
    return !(e->flags&~LAUNCH_DIRECTORY);
}
launch_status launch_init(launch_context *l,app_process *p,const launch_fs *fs,void *image,size_t cap){
    if(!l||!p||!fs||!fs->stat||!fs->read||!fs->list||!image||!cap||cap>UINT32_MAX||
       p->state!=APP_EMPTY||!p->arena||!p->heap||
       overlap(l,sizeof *l,p,sizeof *p)||overlap(l,sizeof *l,image,cap)||
       overlap(l,sizeof *l,p->arena,p->arena_size)||overlap(l,sizeof *l,p->heap,p->heap_size)||
       overlap(image,cap,p,sizeof *p)||overlap(image,cap,p->arena,p->arena_size)||
       overlap(image,cap,p->heap,p->heap_size))return LAUNCH_E_ARGUMENT;
    launch_fs f=*fs;clear(l,sizeof *l);l->fs=f;l->process=p;l->image=image;l->capacity=cap;
    return LAUNCH_OK;
}
typedef struct {launch_entry *entries;size_t cap,n,total;int invalid;} listing;
static void select_entry(void *ctx,const launch_entry *e){
    listing *v=ctx;
    if(!e||!safe_entry(e)){v->invalid=1;return;}
    if(!(e->flags&LAUNCH_DIRECTORY)&&!exe(e->name))return;
    if(v->total==SIZE_MAX){v->invalid=1;return;}
    v->total++;
    if(v->n<v->cap){copy(v->entries+v->n,e,sizeof *e);v->n++;}
}
launch_status launch_list(launch_context *l,const char *path,launch_entry *entries,size_t cap,size_t *written,size_t *total){
    char norm[LAUNCH_PATH_MAX+1u];
    if(!l||!l->process||!written||!total||written==total||(!entries&&cap)||cap>SIZE_MAX/sizeof *entries||
       overlap(entries,cap*sizeof *entries,l,sizeof *l)||
       overlap(entries,cap*sizeof *entries,l->process,sizeof *l->process)||
       overlap(entries,cap*sizeof *entries,l->image,l->capacity)||
       overlap(entries,cap*sizeof *entries,l->process->arena,l->process->arena_size)||
       overlap(entries,cap*sizeof *entries,l->process->heap,l->process->heap_size))return LAUNCH_E_ARGUMENT;
    *written=0;*total=0;
    if(l->busy||l->active)return LAUNCH_E_STATE;
    if(!normalize(path,norm,1))return LAUNCH_E_PATH;
    listing v={entries,cap,0,0,0};
    l->busy=1;
    launch_status r=l->fs.list(l->fs.ctx,norm,select_entry,&v);
    l->busy=0;
    if(r!=LAUNCH_OK||v.invalid){if(v.n)clear(entries,v.n*sizeof *entries);return r==LAUNCH_OK?LAUNCH_E_FORMAT:r;}
    *written=v.n;*total=v.total;return LAUNCH_OK;
}
launch_status launch_open(launch_context *l,const char *path,const app_services *services){
    char norm[LAUNCH_PATH_MAX+1u]={0},mod[9];
    launch_entry ent={0};
    if(!l||!l->process)return LAUNCH_E_ARGUMENT;
    if(l->busy||l->active||l->process->state!=APP_EMPTY)return LAUNCH_E_STATE;
    if(!normalize(path,norm,0)||!exe(leaf(norm)))return LAUNCH_E_PATH;
    l->busy=1;l->app_error=APP_OK;
    launch_status r=l->fs.stat(l->fs.ctx,norm,&ent);
    if(r!=LAUNCH_OK)goto fail;
    if(!safe_entry(&ent)||(ent.flags&LAUNCH_DIRECTORY)||!equal(ent.name,leaf(norm))){r=LAUNCH_E_FORMAT;goto fail;}
    if(!ent.size||ent.size>l->capacity){r=LAUNCH_E_SIZE;goto fail;}
    size_t got=0;
    l->loaded=ent.size; /* Clear full requested range even if backend fails after copying. */
    r=l->fs.read(l->fs.ctx,norm,0,l->image,ent.size,&got);
    if(r!=LAUNCH_OK||got!=ent.size){if(r==LAUNCH_OK)r=LAUNCH_E_IO;goto fail;}
    const char *name=leaf(norm);size_t i=0;
    while(i<8&&name[i]!='.'&&name[i]){mod[i]=name[i];i++;}mod[i]=0;
    l->app_error=app_load(l->process,l->image,l->loaded,mod,services);
    if(l->app_error!=APP_OK){r=LAUNCH_E_FORMAT;goto fail;}
    copy(l->path,norm,sizeof norm);l->active=1;l->busy=0;return LAUNCH_OK;
fail:
    if(l->loaded)clear(l->image,l->loaded);
    l->loaded=0;clear(l->path,sizeof l->path);l->busy=0;return r;
}
app_status launch_step(launch_context *l,uint32_t budget,uint32_t *used){
    if(!l||!used||!budget)return APP_E_ARGUMENT;
    *used=0;
    if(!l->active||l->busy)return APP_E_STATE;
    l->busy=1;app_status s=app_run(l->process,budget,used);l->busy=0;return s;
}
launch_status launch_close(launch_context *l){
    if(!l||!l->process)return LAUNCH_E_ARGUMENT;
    if(l->busy||!l->active)return LAUNCH_E_STATE;
    l->busy=1;l->app_error=app_unload(l->process);
    if(l->app_error!=APP_OK){l->busy=0;return LAUNCH_E_STATE;}
    clear(l->image,l->loaded);l->loaded=0;clear(l->path,sizeof l->path);
    l->active=0;l->busy=0;return LAUNCH_OK;
}
static launch_status map(int e){
    switch(e){case W31F_OK:return LAUNCH_OK;case W31F_ENOENT:return LAUNCH_E_NOTFOUND;
    case W31F_EFORMAT:case W31F_ECORRUPT:case W31F_EINVAL:case W31F_EISDIR:case W31F_ENOTDIR:return LAUNCH_E_FORMAT;
    default:return LAUNCH_E_IO;}
}
static void convert(launch_entry *e,const w31f_entry *f){
    copy(e->name,f->name,sizeof e->name);e->size=f->size;e->flags=(f->attr&W31F_ATTR_DIR)?LAUNCH_DIRECTORY:0;
}
static launch_status fstat(void *ctx,const char *p,launch_entry *e){
    w31f_entry f;int r=w31f_stat(ctx,p,&f);if(!r)convert(e,&f);return map(r);
}
static launch_status fread_(void *ctx,const char *p,uint32_t off,void *buf,size_t n,size_t *got){return map(w31f_read(ctx,p,off,buf,n,got));}
typedef struct{launch_visit fn;void *ctx;} fat_visit;
static void fvisit(void *c,const w31f_entry *f){
    fat_visit *v=c;launch_entry e={0};
    /* FAT dot/dotdot entries are not selectable directory children. */
    if(f->name[0]=='.')return;
    convert(&e,f);if(safe_entry(&e))v->fn(v->ctx,&e);
}
static launch_status flist(void *ctx,const char *p,launch_visit fn,void *u){
    fat_visit v={fn,u};return map(w31f_list(ctx,p,fvisit,&v));
}
launch_fs launch_fat_source(w31f_volume *v){launch_fs f={v,fstat,fread_,flist};return f;}
const char *launch_status_name(launch_status s){
    switch(s){case LAUNCH_OK:return "ok";case LAUNCH_E_ARGUMENT:return "argument";case LAUNCH_E_STATE:return "state";
    case LAUNCH_E_PATH:return "path";case LAUNCH_E_IO:return "I/O";case LAUNCH_E_NOTFOUND:return "not found";
    case LAUNCH_E_SIZE:return "size";case LAUNCH_E_FORMAT:return "format";default:return "unknown";}
}
