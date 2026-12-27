#include "launcher.h"
#include "w31fat_ram.h"
#include "w16file.h"
#include "fileprobe_data.h"
#include "probe_data.h"
static app_process p;
static launch_context lc;
static w16_file_state files;
static w31f_volume fs;
static struct w31f_ram ram;
static uint8_t seg_arena[8192],guest_heap[65536],disk[2880u*512u],staging[4096],image[4096],bad[sizeof fileprobe];
static unsigned checks,setup,cleanup;
static int cleanup_error;
#define CHECK(x) do{checks++;if(!(x))return __LINE__;}while(0)
static void copy(void *d,const void *s,size_t n){uint8_t *a=d;const uint8_t *b=s;while(n--)*a++=*b++;}
static int same(const void *d,const void *s,size_t n){const uint8_t *a=d,*b=s;while(n--)if(*a++!=*b++)return 0;return 1;}
static int blank(const uint8_t *p,size_t n){while(n--)if(*p++)return 0;return 1;}
static unsigned word(const uint8_t *b){return (unsigned)b[0]+((unsigned)b[1]<<8);}
static void wr16(uint8_t *b,unsigned x){b[0]=(uint8_t)x;b[1]=(uint8_t)(x>>8);}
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
    if(s->installed&&(vm!=s->vm || w16_file_detach(s)!=W16_OK))cleanup_error=1;
}
static const app_services services={configure,teardown,&files};
static app_status run(void){
    for(unsigned i=0;i<256;i++){
        uint32_t used=0;app_status e=launch_step(&lc,3,&used);
        if(used>3)return APP_E_STATE;
        if(e!=APP_BUDGET)return e;
        if(used!=3)return APP_E_STATE;
    }
    return APP_BUDGET;
}
static launch_status failing_read(void *c,const char *path,uint32_t off,void *b,size_t n,size_t *got){
    (void)c;(void)path;(void)off;uint8_t *dst=b;
    for(size_t i=0;i<n/2;i++)dst[i]=0xAA;
    *got=n/2;return LAUNCH_E_IO;
}
static launch_status short_read(void *c,const char *path,uint32_t off,void *b,size_t n,size_t *got){
    (void)failing_read(c,path,off,b,n,got);return LAUNCH_OK;
}
int launcher_probe(void){
    launch_entry listing[4];size_t n,t;
    format();CHECK(w31f_ram_mount(&fs,&ram,disk,sizeof disk,-1,1)==W31F_OK);
    CHECK(w31f_mkdir(&fs,"APPS")==W31F_OK);
    CHECK(w31f_put(&fs,"APPS/FILEPROB.EXE",fileprobe,sizeof fileprobe,W31F_CREATE)==W31F_OK);
    CHECK(w31f_put(&fs,"PROBE.EXE",probe_data,sizeof probe_data,W31F_CREATE)==W31F_OK);
    CHECK(w31f_put(&fs,"README.TXT","readme",6,W31F_CREATE)==W31F_OK);
    CHECK(w31f_put(&fs,"EMPTY.EXE","",0,W31F_CREATE)==W31F_OK);
    copy(bad,fileprobe,sizeof bad);bad[0]='X';
    CHECK(w31f_put(&fs,"BAD.EXE",bad,sizeof bad,W31F_CREATE)==W31F_OK);
    CHECK(w31f_check(&fs)==W31F_OK);
    CHECK(app_init(&p,seg_arena,sizeof seg_arena,guest_heap,sizeof guest_heap)==APP_OK);
    launch_fs f=launch_fat_source(&fs);
    CHECK(launch_init(&lc,&p,&f,guest_heap,64)==LAUNCH_E_ARGUMENT);
    CHECK(launch_init(&lc,&p,&f,image,sizeof image)==LAUNCH_OK);
    CHECK(launch_list(&lc,"/",listing,4,&n,&t)==LAUNCH_OK&&n==4&&t==4);
    CHECK(launch_list(&lc,"/",listing,1,&n,&t)==LAUNCH_OK&&n==1&&t==4);
    CHECK(launch_list(&lc,"/apps",listing,4,&n,&t)==LAUNCH_OK&&n==1&&t==1&&same(listing[0].name,"FILEPROB.EXE",13));
    CHECK(launch_list(&lc,"/APPS",0,0,&n,&t)==LAUNCH_OK&&n==0&&t==1);
    CHECK(launch_list(&lc,"APPS/..",listing,4,&n,&t)==LAUNCH_E_PATH);
    CHECK(launch_open(&lc,"../PROBE.EXE",0)==LAUNCH_E_PATH);
    CHECK(launch_open(&lc,"/APPS//FILEPROB.EXE",0)==LAUNCH_E_PATH);
    CHECK(launch_open(&lc,"C:/PROBE.EXE",0)==LAUNCH_E_PATH);
    CHECK(launch_open(&lc,"README.TXT",0)==LAUNCH_E_PATH);
    CHECK(launch_open(&lc,"NOFILE.EXE",0)==LAUNCH_E_NOTFOUND);
    CHECK(launch_open(&lc,"EMPTY.EXE",0)==LAUNCH_E_SIZE);
    CHECK(launch_open(&lc,"BAD.EXE",0)==LAUNCH_E_FORMAT&&lc.app_error==APP_E_NE&&p.state==APP_EMPTY);
    CHECK(blank(image,sizeof bad)&&lc.loaded==0);
    CHECK(launch_open(&lc,"/probe.exe",0)==LAUNCH_OK&&p.state==APP_RUNNABLE);
    CHECK(lc.active&&same(lc.path,"PROBE.EXE",10)&&same(image,probe_data,sizeof probe_data));
    CHECK(launch_open(&lc,"APPS/FILEPROB.EXE",&services)==LAUNCH_E_STATE);
    CHECK(launch_list(&lc,"/",listing,4,&n,&t)==LAUNCH_E_STATE);
    CHECK(run()==APP_STOP&&p.exit_code==0&&p.api_calls==1);
    CHECK(word(p.maps[1].bytes)==0x0a03&&word(p.maps[1].bytes+2)==0x0500);
    CHECK(launch_close(&lc)==LAUNCH_OK&&!lc.active&&p.state==APP_EMPTY&&blank(image,sizeof probe_data));
    CHECK(launch_close(&lc)==LAUNCH_E_STATE);
    CHECK(launch_open(&lc,"/APPS/fileprob.exe",&services)==LAUNCH_OK&&files.installed);
    CHECK(run()==APP_STOP&&p.exit_code==42&&p.api_calls==10);
    CHECK(same(p.maps[1].bytes+0xc0,"ABCDWXYZIJKLMN",14));
    CHECK(launch_close(&lc)==LAUNCH_OK&&!files.installed&&!cleanup_error&&setup==1&&cleanup==1);
    CHECK(blank(image,sizeof fileprobe));
    uint8_t b[14];size_t got=0;
    CHECK(w31f_read(&fs,"LOG.TXT",0,b,sizeof b,&got)==W31F_OK&&got==14&&same(b,"ABCDWXYZIJKLMN",14));
    CHECK(w31f_check(&fs)==W31F_OK);
    f.read=failing_read;CHECK(launch_init(&lc,&p,&f,image,sizeof image)==LAUNCH_OK);
    CHECK(launch_open(&lc,"PROBE.EXE",0)==LAUNCH_E_IO&&p.state==APP_EMPTY&&blank(image,sizeof probe_data));
    f.read=short_read;CHECK(launch_init(&lc,&p,&f,image,sizeof image)==LAUNCH_OK);
    CHECK(launch_open(&lc,"PROBE.EXE",0)==LAUNCH_E_IO&&p.state==APP_EMPTY&&blank(image,sizeof probe_data));
    return 0;
}
unsigned probe_checks(void){return checks;}
