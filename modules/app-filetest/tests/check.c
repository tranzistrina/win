#include "app.h"
#include "w16file.h"
#include "w31fat_ram.h"
#include "fileprobe_data.h"
static app_process p;
static w16_file_state files;
static w31f_volume fs;
static struct w31f_ram ram;
static uint8_t seg_arena[8192],guest_heap[65536],disk[2880u*512u],staging[4096],invalid[sizeof fileprobe];
static unsigned checks,setup,cleanup;
static int cleanup_error;
#define CHECK(x) do{checks++;if(!(x))return __LINE__;}while(0)
static void copy(void *d,const void *s,size_t n){uint8_t *a=d;const uint8_t *b=s;while(n--)*a++=*b++;}
static int same(const void *d,const void *s,size_t n){const uint8_t *a=d,*b=s;while(n--)if(*a++!=*b++)return 0;return 1;}
static unsigned word(const uint8_t *p){return (unsigned)p[0]+((unsigned)p[1]<<8);}
static void wr16(uint8_t *p,unsigned x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
static void format(void){
    wr16(disk+11,512);disk[13]=1;wr16(disk+14,1);disk[16]=2;
    wr16(disk+17,224);wr16(disk+19,2880);disk[21]=0xf0;wr16(disk+22,9);wr16(disk+510,0xaa55);
    disk[512]=0xf0;disk[513]=0xff;disk[514]=0xff;copy(disk+10*512,disk+512,3);
}
static w16_err configure(void *ctx,w16_vm *vm){
    w16_file_state *s=ctx;setup++;
    return w16_file_attach(s,vm,&fs,staging,sizeof staging);
}
static void teardown(void *ctx,w16_vm *vm){
    w16_file_state *s=ctx;cleanup++;
    if(s->installed){
        if(vm!=s->vm || w16_file_detach(s)!=W16_OK)cleanup_error=1;
    }
}
static const app_services services={configure,teardown,&files};
static int count_live(void){
    unsigned i;int total=0;for(i=0;i<W16F_HANDLES;i++)if(files.handles[i].id)total++;
    return total;
}
static app_status run(void){
    unsigned slice;
    for(slice=0;slice<256;slice++){
        uint32_t used=0;app_status e=app_run(&p,3,&used);
        if(used>3)return APP_E_STATE;
        if(e!=APP_BUDGET)return e;
        if(used!=3)return APP_E_STATE;
    }
    return APP_BUDGET;
}
static int ensure_fat(void){
    w31f_entry ent;uint8_t b[32];size_t n;
    CHECK(w31f_stat(&fs,"LOG.TXT",&ent)==W31F_OK && ent.size==14);
    CHECK(w31f_read(&fs,"LOG.TXT",0,b,sizeof b,&n)==W31F_OK && n==14);
    CHECK(same(b,"ABCDWXYZIJKLMN",14));CHECK(w31f_check(&fs)==W31F_OK);return 0;
}
static int run_write(void){
    const uint8_t *d;app_status status;uint16_t initial_stack;
    CHECK(app_load(&p,fileprobe,sizeof fileprobe,"FILEPROBE",&services)==APP_OK);
    CHECK(p.import_count==6);CHECK(files.installed && count_live()==0);
    initial_stack=p.cpu.r[X86_SP];
    status=run();CHECK(status==APP_STOP && p.state==APP_EXITED && p.exit_code==42);
    CHECK(p.api_calls==10 && p.cpu.r[X86_SP]==initial_stack);
    d=p.maps[1].bytes;
    CHECK(word(d)==5 && word(d+2)==14);CHECK(word(d+4)==4 && word(d+6)==0);
    CHECK(word(d+8)==4 && word(d+10)==0);CHECK(word(d+12)==6 && word(d+14)==14);
    CHECK(word(d+16)==65535 && word(d+18)==0 && word(d+20)==7);
    CHECK(same(d+0xc0,"ABCDWXYZIJKLMN",14));
    CHECK(count_live()==1 && files.handles[0].owner==p.guest_task);
    CHECK(ensure_fat()==0);
    CHECK(app_unload(&p)==APP_OK && !cleanup_error);
    CHECK(!files.installed && !count_live() && p.state==APP_EMPTY);
    CHECK(!w16_mem_map(&p.vm,w16_ptr(APP_FIRST_SEL,0),1,W16_SEG_READ));
    CHECK(ensure_fat()==0);return 0;
}
static int run_readonly(void){
    const uint8_t *d;
    CHECK(w31f_ram_mount(&fs,&ram,disk,sizeof disk,-1,0)==W31F_OK);
    CHECK(app_load(&p,fileprobe,sizeof fileprobe,"FILEPROBE",&services)==APP_OK);
    CHECK(run()==APP_STOP && p.api_calls==10);
    d=p.maps[1].bytes;
    CHECK(word(d)==65535 && word(d+2)==65535);
    CHECK(word(d+4)==65535 && word(d+6)==65535 && word(d+8)==65535 && word(d+10)==65535);
    CHECK(word(d+12)==5 && word(d+14)==14 && word(d+16)==65535 && word(d+18)==0 && word(d+20)==6);
    CHECK(same(d+0xc0,"ABCDWXYZIJKLMN",14));
    CHECK(count_live()==1 && ensure_fat()==0);
    CHECK(app_unload(&p)==APP_OK && !files.installed && !count_live() && !cleanup_error);
    return 0;
}
static int reject_import(void){
    /* Structurally valid NE with unavailable KERNEL ordinal. It must invoke
     * configure then cleanup while unwinding load, before any guest executes. */
    copy(invalid,fileprobe,sizeof invalid);invalid[FILEPROBE_FIRST_FIXUP+1]=1;
    wr16(invalid+FILEPROBE_FIRST_FIXUP+6,999);
    CHECK(app_load(&p,invalid,sizeof invalid,"FILEPROBE",&services)==APP_E_IMPORTS);
    CHECK(p.diag.abi==W16_E_UNSUPPORTED && p.state==APP_EMPTY);
    CHECK(!files.installed && !count_live() && !cleanup_error);
    return 0;
}
int file_probe(void){
    int e;
    format();CHECK(w31f_ram_mount(&fs,&ram,disk,sizeof disk,-1,1)==W31F_OK);
    CHECK(app_init(&p,seg_arena,sizeof seg_arena,guest_heap,sizeof guest_heap)==APP_OK);
    if((e=run_write()) || (e=run_readonly()) || (e=reject_import()))return e;
    CHECK(setup==3 && cleanup==3);
    return 0;
}
unsigned probe_checks(void){return checks;}
