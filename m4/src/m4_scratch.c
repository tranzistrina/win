#include "m4_scratch.h"
#include "mini_runtime.h"
/* The independent provisioning receipt for the designated 1 MiB LAB image.
   A platform adapter must additionally select only the designated device,
   not scan/write arbitrary disks. Never infer expected UUID from discovered media. */
const uint8_t m4_designated_disk_id[PERSIST_ID_BYTES]={0x39,0x33,0x24,0x38,0x2d,0xc0,0x4e,0x49,0x87,0x27,0xdf,0x53,0x12,0x3e,0xab,0xc1};
static void wr(uint8_t*p,unsigned n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static bool fat_mount(m4_scratch*s){
    return w31f_ram_mount(s->volume,s->ram,s->image,M4_SCRATCH_BYTES,W31F_SUPERFLOPPY,1)==W31F_OK&&
           s->volume->bits==12&&s->volume->total==PERSIST_M3_FAT_SECTORS&&w31f_check(s->volume)==W31F_OK;
}
static bool blank(m4_scratch*s){
    uint8_t*b=s->image;
    memset(b,0,M4_SCRATCH_BYTES);wr(b+11,512);b[13]=1;wr(b+14,1);b[16]=2;
    wr(b+17,32);wr(b+19,256);b[21]=0xf0;wr(b+22,1);wr(b+510,0xaa55);
    b[512]=0xf0;b[513]=0xff;b[514]=0xff;memcpy(b+1024,b+512,3);
    return fat_mount(s);
}
bool m4_scratch_open(m4_scratch*s,const persist_device*d,uint8_t image[M4_SCRATCH_BYTES],w31f_volume*v,struct w31f_ram*r){
    if(!s||!image||!v||!r)return false;
    memset(s,0,sizeof *s);s->image=image;s->volume=v;s->ram=r;s->reason=PERSIST_ARGUMENT;
    if(d){
        bool write=d->write&&d->flush;
        s->reason=write?persist_open(&s->store,d,m4_designated_disk_id,PERSIST_M3_DISK_SECTORS,PERSIST_M3_FAT_SECTORS):
            persist_open_readonly(&s->store,d,m4_designated_disk_id,PERSIST_M3_DISK_SECTORS,PERSIST_M3_FAT_SECTORS);
        if(s->reason==PERSIST_OK)s->reason=persist_load(&s->store,image,M4_SCRATCH_BYTES);
        if(s->reason==PERSIST_OK){
            if(fat_mount(s)){s->mode=write?M4_PERSISTENT:M4_READ_ONLY;return true;}
            s->reason=PERSIST_CORRUPT;
        }
    }
    s->mode=M4_RAM_ONLY;
    return blank(s);
}
bool m4_scratch_begin(m4_scratch*s){
    if(!s||!s->image||s->running||w31f_check(s->volume)!=W31F_OK)return false;
    memcpy(s->snapshot,s->image,M4_SCRATCH_BYTES);s->running=true;
    return true;
}
m4_finish m4_scratch_finish(m4_scratch*s,bool normal){
    if(!s||!s->running)return M4_FINISH_BROKEN;
    s->running=false;
    if(!normal||w31f_check(s->volume)!=W31F_OK){
        memcpy(s->image,s->snapshot,M4_SCRATCH_BYTES);
        return fat_mount(s)?M4_FINISH_ROLLBACK:M4_FINISH_BROKEN;
    }
    if(!memcmp(s->image,s->snapshot,M4_SCRATCH_BYTES))return M4_FINISH_UNCHANGED;
    if(s->mode!=M4_PERSISTENT)return M4_FINISH_RAM;
    s->reason=persist_commit(&s->store,s->image,M4_SCRATCH_BYTES);
    if(s->reason==PERSIST_OK)return M4_FINISH_SAVED;
    s->mode=M4_SAVE_FAILED; /* RAM changes deliberately retained, never silently saved. */
    return M4_FINISH_UNSAVED;
}
bool m4_scratch_fixture_log(const m4_scratch*s){
    if(!s||!s->volume)return false;
    w31f_entry f;uint8_t data[14];size_t n=0;
    return w31f_stat(s->volume,"LOG.TXT",&f)==W31F_OK&&f.size==14&&
           w31f_read(s->volume,"LOG.TXT",0,data,sizeof data,&n)==W31F_OK&&n==14&&
           !memcmp(data,"ABCDWXYZIJKLMN",14);
}
/* Exact public integration fixture only; never export arbitrary note text. */
bool m4_scratch_fixture_notes(const m4_scratch*s){
    if(!s||!s->volume)return false;
    w31f_entry f;uint8_t data[2];size_t n=0;
    return w31f_stat(s->volume,"NOTES.TXT",&f)==W31F_OK&&f.size==2&&
           w31f_read(s->volume,"NOTES.TXT",0,data,sizeof data,&n)==W31F_OK&&n==2&&
           !memcmp(data,"ac",2);
}
const char*m4_scratch_label(const m4_scratch*s){
    switch(s->mode){
    case M4_PERSISTENT:return "STORE ON";
    case M4_READ_ONLY:return "READONLY";
    case M4_SAVE_FAILED:return "UNSAVED";
    default:return "RAM ONLY";
    }
}
