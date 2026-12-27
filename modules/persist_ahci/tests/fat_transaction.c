/* Same FAT transaction used by unit test and native ARM64 guest. */
#include "common.h"
#include "w31fat_ram.h"
#include "app.h"
#include "w16file.h"
#include "fileprobe_data.h"
static uint8_t image[FAT_BYTES], value[512];
static persist_store store;
static struct w31f_ram ram;
static w31f_volume vol;
static app_process process;
static w16_file_state fs;
static unsigned cleanup_error;
static uint8_t arena[16384],heap[65536],staging[4096],exe[4096];
static w16_err setup(void*ctx,w16_vm*vm){
    (void)ctx;return w16_file_attach(&fs,vm,&vol,staging,sizeof staging);
}
static void cleanup(void*ctx,w16_vm*vm){
    (void)ctx;if(fs.installed&&(fs.vm!=vm||w16_file_detach(&fs)!=W16_OK))cleanup_error=1;
}
static int original_file_app(void){
    if(w31f_put(&vol,"FILEPROB.EXE",fileprobe,sizeof fileprobe,W31F_CREATE)!=W31F_OK)return 0;
    size_t n=0;
    if(w31f_read(&vol,"FILEPROB.EXE",0,exe,sizeof exe,&n)!=W31F_OK||n!=sizeof fileprobe)return 0;
    if(app_init(&process,arena,sizeof arena,heap,sizeof heap)!=APP_OK)return 0;
    app_services hooks={setup,cleanup,NULL};
    if(app_load(&process,exe,n,"FILEPROBE",&hooks)!=APP_OK||process.import_count!=6)return 0;
    app_status r=APP_BUDGET;
    for(unsigned i=0;i<512&&r==APP_BUDGET;++i)r=app_run(&process,3,NULL);
    if(r!=APP_STOP||process.state!=APP_EXITED||process.exit_code!=42||process.api_calls!=10||
       process.cpu.r[X86_SP]!=process.loaded.stack.offset)return 0;
    const uint8_t *d=process.maps[1].bytes;
    for(unsigned j=0;j<14;++j)if(d[0xc0+j]!=(uint8_t)"ABCDWXYZIJKLMN"[j])return 0;
    if(app_unload(&process)!=APP_OK||cleanup_error||fs.installed)return 0;
    for(unsigned i=0;i<W16F_HANDLES;++i)if(fs.handles[i].id)return 0;
    return 1;
}
static const char text[]="ABCDWXYZIJKLMN";
static int match(const uint8_t*a,const char*b,size_t n){
    for(size_t i=0;i<n;++i)if(a[i]!=(uint8_t)b[i])return 0;
    return 1;
}
int fat_transaction(persist_device*d,int mode,uint64_t*newgen){
    persist_status e=persist_open(&store,d,test_id,PERSIST_M3_DISK_SECTORS,PERSIST_M3_FAT_SECTORS);
    if(e!=PERSIST_OK)return (int)e+100;
    if(persist_load(&store,image,sizeof image)!=PERSIST_OK)return 1;
    if(w31f_ram_mount(&vol,&ram,image,sizeof image,-1,1)!=W31F_OK||w31f_check(&vol)!=W31F_OK)return 2;
    uint64_t generation=store.generation;
    w31f_entry f;
    if(mode==0){
        if(generation!=1||w31f_stat(&vol,"LOG.TXT",&f)!=W31F_ENOENT)return 3;
        /* Actual interpreted NE; KERNEL file hooks are the only LOG writers. */
        if(!original_file_app()||w31f_check(&vol)!=W31F_OK)return 4;
        if(persist_commit(&store,image,sizeof image)!=PERSIST_OK||store.generation!=2)return 5;
    }else if(generation!=2)return 6;
    size_t nr=0;
    if(w31f_stat(&vol,"LOG.TXT",&f)!=W31F_OK||f.size!=sizeof text-1||
       w31f_read(&vol,"log.txt",0,value,sizeof value,&nr)!=W31F_OK||
       nr!=sizeof text-1||!match(value,text,nr))return 7;
    *newgen=store.generation;
    return 0;
}
