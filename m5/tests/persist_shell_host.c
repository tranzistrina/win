/* Host-only: drive genuine M3.4 shell input and application runtime, while
   persistence backend sees only a private 1MiB byte array. */
#include "shell.h"
#include "m4_scratch.h"
#include "fileprobe_data.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define DISK (PERSIST_M3_DISK_SECTORS*512u)
static uint8_t bytes[DISK],base[DISK],apps[M4_SCRATCH_BYTES];
static m4_scratch source_store;
static w31f_volume volume;
static struct w31f_ram ram;
static unsigned writes,reads,flushes,fail_flush,launched,returned,exact,cold,saved,failed,mode_ro,mode_ram,frames,pc;
static hid_state input;
static int rw(void*ctx,uint64_t lba,uint8_t out[512]){
    (void)ctx;assert(lba<PERSIST_M3_DISK_SECTORS);++reads;
    memcpy(out,bytes+lba*512,512);return 0;
}
static int ww(void*ctx,uint64_t lba,const uint8_t in[512]){
    (void)ctx;assert(lba>0&&lba<515);++writes;
    memcpy(bytes+lba*512,in,512);return 0;
}
static int sync(void*ctx){(void)ctx;return ++flushes==fail_flush?-1:0;}
void m2_log(const char*s){
    fputs(s,stdout);
    if(!strcmp(s,"M3 LAUNCH "))++launched;
    if(!strcmp(s,"M3 RETURN "))++returned;
    if(strstr(s,"FILEPROB RAM LOG VERIFIED"))++exact;
    if(strstr(s,"COLD LOG.TXT EXACT"))++cold;
    if(strstr(s,"SNAPSHOT COMMIT PASS"))++saved;
    if(strstr(s,"SAVE FAILED"))++failed;
    if(!strcmp(s,"READONLY"))++mode_ro;
    if(!strcmp(s,"RAM ONLY"))++mode_ram;
}
bool m23_open_input(void){return true;}bool m23_close_input(void){return true;}
void m3_idle(void){}
uint32_t m5_ticks_ms(void){static uint32_t t;return ++t;}void m3_wait_begin(bool g){(void)g;}
void m3_present(const uint32_t*p,unsigned w,unsigned h){assert(p&&w==M3_W&&h==M3_H);++frames;}
static int read_only_run;
int m3_poll_input(hid_event*out){
    const hid_event*q=hid_peek(&input);if(q){*out=*q;hid_pop(&input);return 1;}
    uint8_t b[8]={0};
    assert(pc<500);
    if(pc==0){assert(!launched);b[2]=read_only_run?0x43:0x28;}
    if(!read_only_run&&returned&&pc>2)b[2]=0x43; /* F10 after return */
    ++pc;
    assert(hid_interrupt_in(&input,1,b,sizeof b)==HID_OK);
    q=hid_peek(&input);if(!q)return 0;*out=*q;hid_pop(&input);return 1;
}
static void read_image(const char*path){
    FILE*f=fopen(path,"rb");assert(f&&fread(bytes,1,DISK,f)==DISK&&fgetc(f)==EOF&&!fclose(f));
    memcpy(base,bytes,DISK);
}
int main(int argc,char**argv){
    assert(argc==4);
    const char*mode=argv[1];
    read_image(argv[2]);
    assert(m4_scratch_open(&source_store,NULL,apps,&volume,&ram));
    assert(w31f_put(&volume,"FILEPROB.EXE",fileprobe,sizeof fileprobe,W31F_CREATE)==W31F_OK);
    launch_fs source=launch_fat_source(&volume);
    persist_device d={NULL,PERSIST_M3_DISK_SECTORS,rw,ww,sync};
    if(!strcmp(mode,"readonly"))d.write=NULL;
    else if(!strcmp(mode,"restore"))read_only_run=1;
    else if(!strcmp(mode,"fail"))fail_flush=1;
    assert(hid_init(&input,M3_W,M3_H));
    assert(m4_desktop_run_with_storage(&source,"/",&d));
    if(!strcmp(mode,"save")){
        assert(launched==1&&returned==1&&exact==1&&saved==1&&!cold&&writes==258&&flushes==3);
        assert(!memcmp(base,bytes,258*512));
        assert(!memcmp(base+515*512,bytes+515*512,DISK-515*512));
    }else if(!strcmp(mode,"restore")){
        assert(!launched&&!writes&&!flushes&&cold==1&&!memcmp(base,bytes,DISK));
    }else if(!strcmp(mode,"readonly")){
        assert(launched==1&&returned==1&&exact==1&&mode_ro==1&&!writes&&!flushes&&cold==1&&!memcmp(base,bytes,DISK));
    }else if(!strcmp(mode,"wrong")){
        assert(launched==1&&returned==1&&exact==1&&mode_ram==1&&!writes&&!flushes&&!cold&&!memcmp(base,bytes,DISK));
    }else if(!strcmp(mode,"fail")){
        assert(launched==1&&returned==1&&exact==1&&failed==1&&writes==1&&flushes==1);
    }else assert(0);
    FILE*f=fopen(argv[3],"wbx");assert(f&&fwrite(bytes,1,DISK,f)==DISK&&!fclose(f));
    printf("SHELL STORAGE %s PASS: reads=%u writes=%u flushes=%u\n",mode,reads,writes,flushes);
    return 0;
}
