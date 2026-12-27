#include "w16file.h"
#define READ 1u
#define WRITE 2u
#define MAX_FILE 0x7fffffffu

static void bytes_zero(void *p,size_t n){uint8_t *b=p;while(n--)*b++=0;}
static void str_copy(char *d,const char *s){while((*d++=*s++)){}}
static int str_same(const char *a,const char *b){while(*a&&*b&&*a==*b){a++;b++;}return *a==*b;}
static unsigned upper(unsigned c){return c>='a'&&c<='z'?c-32u:c;}
static int sep(unsigned c){return c=='/'||c=='\\';}
static int private_overlap(const void *p,size_t n,const void *q,size_t m){
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)q,top=(uintptr_t)-1;
    if(!n||!m)return 0;
    if(n-1>top-a||m-1>top-b)return 1;
    return a<=b?b-a<n:a-b<m;
}
static int private_span(w16_file_state *s,const void *p,size_t n){
    return private_overlap(p,n,s,sizeof *s) ||
           private_overlap(p,n,s->volume,sizeof *s->volume) ||
           private_overlap(p,n,s->staging,s->capacity);
}
static uint8_t *guest(w16_file_state *s,w16_far p,uint32_t n,uint8_t perm){
    /* Native caller must not bind private state/scratch into a guest segment.
     * Enforce this for every actual pointer use, also after later bindings. */
    uint8_t *q=w16_mem_map(s->vm,p,n,perm);
    return q && !private_span(s,q,n)?q:0;
}
static int pathname(w16_file_state *s,w16_far p,char out[W16F_PATH_MAX]){
    char raw[W16F_PATH_MAX];uint32_t i,j=0;uint16_t sel=w16_sel(p);
    for(i=0;i<sizeof raw;i++){
        uint32_t o=(uint32_t)w16_off(p)+i;const uint8_t *b;
        if(o>=W16_SEG_BYTES || !(b=guest(s,w16_ptr(sel,(uint16_t)o),1,W16_SEG_READ)))return 0;
        raw[i]=(char)upper(*b);if(!*b)break;
    }
    if(i==sizeof raw || !i)return 0;
    /* Only the supplied C: volume; absolute and relative are rooted there.
     * No host path, UNC, other drive, or DOS device escape. */
    i=raw[1]==':'?2u:0u;
    if(i && raw[0]!='C')return 0;
    if(sep((unsigned char)raw[i]))i++;
    if(!raw[i])return 0;
    out[j++]='/';
    for(;raw[i];i++){
        unsigned ch=(unsigned char)raw[i];
        if(ch<33 || ch>126 || ch==':' || ch=='*' || ch=='?')return 0;
        if(j>=W16F_PATH_MAX-1)return 0;
        out[j++]=(char)(sep(ch)?'/':ch);
    }
    out[j]=0;return 1;
}
static uint16_t task_id(w16_file_state *s){return s->vm->current;}
static int task_exists(w16_file_state *s,uint16_t owner){
    unsigned i;if(!owner)return 1;
    for(i=0;i<W16_MAX_TASKS;i++)if(s->vm->tasks[i].id==owner)return 1;
    return 0;
}
static w16f_handle *byid(w16_file_state *s,uint16_t id){
    unsigned i;
    if(id<5 || id==W16F_HFILE_ERROR)return 0;
    for(i=0;i<W16F_HANDLES;i++)if(s->handles[i].id==id && s->handles[i].owner==task_id(s))
        return s->handles+i;
    return 0;
}
static w16f_handle *reserve(w16_file_state *s){
    unsigned i;
    if(s->next>=W16F_HFILE_ERROR)return 0;
    /* Handle IDs are never recycled in this attachment; stale handles and
     * exited tasks cannot gain access to a later file. */
    for(i=0;i<W16F_HANDLES;i++)if(s->handles[i].id && !task_exists(s,s->handles[i].owner))
        s->handles[i].id=0;
    for(i=0;i<W16F_HANDLES;i++)if(!s->handles[i].id)return s->handles+i;
    return 0;
}
static int open_conflict(w16_file_state *s,const char *path,unsigned access,unsigned deny,int create){
    unsigned i;
    for(i=0;i<W16F_HANDLES;i++){
        w16f_handle *h=s->handles+i;
        if(h->id && str_same(path,h->path) && (create || (h->deny&access) || (deny&h->access)))return 1;
    }
    return 0;
}
static int canwrite(w16_file_state *s){return s->volume->mounted && s->volume->dev.write && !s->volume->blocked;}
static int mode(unsigned m,unsigned *access,unsigned *deny){
    if(m&~0x73u)return 0;
    switch(m&3){
    case W16F_OF_READ:*access=READ;break;
    case W16F_OF_WRITE:*access=WRITE;break;
    case W16F_OF_READWRITE:*access=READ|WRITE;break;
    default:return 0;
    }
    switch(m&0x70){
    case W16F_OF_SHARE_COMPAT:*deny=(*access&WRITE)?READ|WRITE:WRITE;break;
    case W16F_OF_SHARE_EXCLUSIVE:*deny=READ|WRITE;break;
    case W16F_OF_SHARE_DENY_WRITE:*deny=WRITE;break;
    case W16F_OF_SHARE_DENY_READ:*deny=READ;break;
    case W16F_OF_SHARE_DENY_NONE:*deny=0;break;
    default:return 0;
    }
    return 1;
}
static int get_regular(w16_file_state *s,const char *path,w31f_entry *en){
    return w31f_stat(s->volume,path,en)==W31F_OK && !(en->attr&W31F_ATTR_DIR) && en->size<=MAX_FILE;
}
static uint32_t doopen(w16_file_state *s,w16_far p,unsigned m,int create){
    char path[W16F_PATH_MAX];unsigned a,d;w16f_handle *h;w31f_entry e;
    if(!pathname(s,p,path))return W16F_HFILE_ERROR;
    if(create){
        if(m!=0 || !canwrite(s))return W16F_HFILE_ERROR;
        a=READ|WRITE;d=READ|WRITE;
    }else if(!mode(m,&a,&d))return W16F_HFILE_ERROR;
    if(!(h=reserve(s)) || open_conflict(s,path,a,d,create))return W16F_HFILE_ERROR;
    if(create){
        /* Reserve capacity BEFORE truncation, and publish handle only after
         * FAT put succeeds. Attributes other than ordinary fail explicitly. */
        if(w31f_put(s->volume,path,0,0,W31F_UPSERT))return W16F_HFILE_ERROR;
    }else{
        if(!get_regular(s,path,&e) ||
           ((a&WRITE) && (!canwrite(s)||(e.attr&W31F_ATTR_RDONLY))))return W16F_HFILE_ERROR;
    }
    str_copy(h->path,path);h->owner=task_id(s);h->access=(uint8_t)a;h->deny=(uint8_t)d;h->pos=0;
    h->id=(uint16_t)s->next++;return h->id;
}
static uint32_t doread(w16_file_state *s,w16f_handle *h,w16_far p,uint32_t cnt){
    uint8_t *out;uint32_t actual;w31f_entry e;size_t n=0;
    if(!(h->access&READ) || cnt>W16F_MAX_TRANSFER)return W16F_HFILE_ERROR;
    if(!cnt)return 0;
    /* Validate the caller's full requested destination span before any FAT IO.
     * Stage the read to avoid exposing a partial guest buffer on late errors. */
    if(!(out=guest(s,p,cnt,W16_SEG_WRITE)) || !get_regular(s,h->path,&e))return W16F_HFILE_ERROR;
    if(h->pos>=e.size)return 0;
    actual=e.size-h->pos;if(actual>cnt)actual=cnt;if(actual>s->capacity)actual=s->capacity;
    if(w31f_read(s->volume,h->path,h->pos,s->staging,actual,&n) || n!=actual)return W16F_HFILE_ERROR;
    if(w16_mem_write(s->vm,p,s->staging,actual)!=W16_OK)return W16F_HFILE_ERROR;
    h->pos+=actual;return actual;
}
static uint32_t dowrite(w16_file_state *s,w16f_handle *h,w16_far p,uint32_t cnt){
    w31f_entry en;const uint8_t *in=0;
    uint32_t new_size,end,keep,i;size_t nr=0;
    if(!(h->access&WRITE) || cnt>W16F_MAX_TRANSFER || !canwrite(s))return W16F_HFILE_ERROR;
    if(cnt && !(in=guest(s,p,cnt,W16_SEG_READ)))return W16F_HFILE_ERROR;
    if(cnt>MAX_FILE-h->pos || !get_regular(s,h->path,&en) || (en.attr&W31F_ATTR_RDONLY))return W16F_HFILE_ERROR;
    end=h->pos+cnt;
    /* DOS zero-length write changes EOF at the current file pointer.
     * A nonzero write preserves both the preceding and the following bytes. */
    new_size=cnt && en.size>end?en.size:end;
    if(new_size>s->capacity)return W16F_HFILE_ERROR;
    keep=en.size<new_size?en.size:new_size;
    /* No guest scratch aliases; preserve old bytes before overlay; pad holes. */
    if(keep && (w31f_read(s->volume,h->path,0,s->staging,keep,&nr) || nr!=keep))return W16F_HFILE_ERROR;
    bytes_zero(s->staging+keep,new_size-keep);
    for(i=0;i<cnt;i++)s->staging[h->pos+i]=in[i];
    if(w31f_put(s->volume,h->path,s->staging,new_size,W31F_REPLACE))return W16F_HFILE_ERROR;
    h->pos=end;return cnt;
}
static uint32_t doseek(w16_file_state *s,w16f_handle *h,uint32_t delta,unsigned origin){
    int64_t d=delta<=MAX_FILE?(int64_t)delta:(int64_t)delta-0x100000000LL;
    int64_t result;w31f_entry e;
    if(origin==0)result=d;
    else if(origin==1)result=(int64_t)h->pos+d;
    else if(origin==2){
        if(!get_regular(s,h->path,&e))return W16F_SEEK_ERROR;
        result=(int64_t)e.size+d;
    }else return W16F_SEEK_ERROR;
    if(result<0 || result>MAX_FILE)return W16F_SEEK_ERROR;
    h->pos=(uint32_t)result;return h->pos;
}
static w16_err filecall(void *cookie,w16_vm *v,const w16_call *c,uint32_t *r){
    w16_file_state *s=cookie;w16f_handle *h;
    if(!s || !v || !c || !r || s->vm!=v || !s->installed)return W16_E_ARGUMENT;
    *r=c->ordinal==W16F_ORD_SEEK?W16F_SEEK_ERROR:W16F_HFILE_ERROR;
    if(c->ordinal==W16F_ORD_CREATE || c->ordinal==W16F_ORD_OPEN){
        *r=doopen(s,c->value[0],(uint16_t)c->value[1],c->ordinal==W16F_ORD_CREATE);
        return W16_OK;
    }
    if(!(h=byid(s,(uint16_t)c->value[0])))return W16_OK;
    switch(c->ordinal){
    case W16F_ORD_CLOSE:h->id=0;*r=0;break;
    case W16F_ORD_READ:*r=doread(s,h,c->value[1],(uint16_t)c->value[2]);break;
    case W16F_ORD_WRITE:*r=dowrite(s,h,c->value[1],(uint16_t)c->value[2]);break;
    case W16F_ORD_SEEK:*r=doseek(s,h,c->value[1],(uint16_t)c->value[2]);break;
    default:return W16_E_UNSUPPORTED;
    }
    return W16_OK;
}
void w16_file_close_task(w16_file_state *s,uint16_t owner){
    unsigned i;if(!s || !s->installed || s->vm->busy)return;
    for(i=0;i<W16F_HANDLES;i++)if(s->handles[i].id && s->handles[i].owner==owner)s->handles[i].id=0;
}
w16_err w16_file_attach(w16_file_state *s,w16_vm *v,w31f_volume *fs,uint8_t *buf,uint32_t capacity){
    unsigned i,j;w16_err e;
    if(!s || !v || !fs || !fs->mounted || !buf || !capacity || capacity>MAX_FILE)return W16_E_ARGUMENT;
    if(v->busy || s->installed)return W16_E_BUSY;
    /* Reject overlap with VM/arena/currently mapped guest regions; no native
     * storage intended for this API may itself be visible as guest memory. */
    if(private_overlap(s,sizeof *s,v,sizeof *v)||private_overlap(s,sizeof *s,fs,sizeof *fs)||
       private_overlap(s,sizeof *s,buf,capacity)||private_overlap(fs,sizeof *fs,buf,capacity)||
       private_overlap(fs,sizeof *fs,v,sizeof *v)||private_overlap(buf,capacity,v,sizeof *v))
        return W16_E_ACCESS;
    s->vm=v;s->volume=fs;s->staging=buf;s->capacity=capacity;s->kernel=v->kernel;
    if(private_span(s,v->arena,v->arena_size)){s->vm=0;return W16_E_ACCESS;}
    for(i=0;i<W16_MAX_REGIONS;i++)if(v->seg[i].sel && private_span(s,v->seg[i].base,v->seg[i].size)){
        s->vm=0;return W16_E_ACCESS;
    }
    for(i=W16F_ORD_CLOSE;i<=W16F_ORD_WRITE;i++){
        e=w16_hook_known(v,v->kernel,(uint16_t)i,filecall,s);
        if(e!=W16_OK){
            for(j=W16F_ORD_CLOSE;j<i;j++)(void)w16_hook_remove(v,v->kernel,(uint16_t)j);
            s->vm=0;return e;
        }
    }
    bytes_zero(s->handles,sizeof s->handles);s->next=5;s->installed=1;return W16_OK;
}
w16_err w16_file_detach(w16_file_state *s){
    unsigned i;w16_err status=W16_OK,e;w16_vm *v;
    if(!s || !s->installed || !(v=s->vm))return W16_E_ARGUMENT;
    if(v->busy)return W16_E_BUSY;
    /* Only remove our own hooks if the native caller edited the hook table. */
    for(i=0;i<W16_MAX_HOOKS;i++){
        w16_hook *h=v->hooks+i;
        if(h->module==s->kernel && h->proc==filecall && h->cookie==s){
            e=w16_hook_remove(v,s->kernel,h->ordinal);
            if(e!=W16_OK)status=e;
        }
    }
    if(status!=W16_OK)return status;
    bytes_zero(s,sizeof *s);return W16_OK;
}
