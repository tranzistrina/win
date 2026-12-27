/* Direct wrapper assertions for abnormal-stop and failed-write rollback. */
#include "m4_scratch.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#define DISK (PERSIST_M3_DISK_SECTORS*512u)
static m4_scratch s;
static w31f_volume vol;
static struct w31f_ram ram;
static uint8_t disk[DISK],base[DISK],image[M4_SCRATCH_BYTES];
static unsigned writes,flushes,fail;
static int read_cb(void*ctx,uint64_t lba,uint8_t out[512]){
    (void)ctx;assert(lba<PERSIST_M3_DISK_SECTORS);memcpy(out,disk+lba*512,512);return 0;
}
static int write_cb(void*ctx,uint64_t lba,const uint8_t in[512]){
    (void)ctx;assert(lba>0&&lba<515);++writes;memcpy(disk+lba*512,in,512);return 0;
}
static int flush_cb(void*ctx){(void)ctx;++flushes;return fail?-1:0;}
static void put(const char*name){assert(w31f_put(&vol,name,"ABCDWXYZIJKLMN",14,W31F_UPSERT)==W31F_OK);}
static int exists(const char*name){w31f_entry f;return w31f_stat(&vol,name,&f)==W31F_OK;}
int main(int argc,char**argv){
    assert(argc==2);FILE*f=fopen(argv[1],"rb");assert(f&&fread(base,1,DISK,f)==DISK&&!fclose(f));memcpy(disk,base,DISK);
    persist_device dev={NULL,PERSIST_M3_DISK_SECTORS,read_cb,write_cb,flush_cb};
    assert(m4_scratch_open(&s,&dev,image,&vol,&ram)&&s.mode==M4_PERSISTENT&&!writes);
    assert(m4_scratch_begin(&s)&&!m4_scratch_begin(&s));put("LOG.TXT");assert(exists("LOG.TXT"));
    assert(m4_scratch_finish(&s,false)==M4_FINISH_ROLLBACK&&!exists("LOG.TXT")&&!writes&&!memcmp(disk,base,DISK));
    assert(m4_scratch_begin(&s));image[512]^=0xff;
    assert(m4_scratch_finish(&s,true)==M4_FINISH_ROLLBACK&&!writes&&w31f_check(&vol)==W31F_OK);
    assert(m4_scratch_begin(&s)&&m4_scratch_finish(&s,true)==M4_FINISH_UNCHANGED&&!writes);
    assert(m4_scratch_begin(&s));put("LOG.TXT");fail=1;
    assert(m4_scratch_finish(&s,true)==M4_FINISH_UNSAVED&&s.mode==M4_SAVE_FAILED&&writes==1&&flushes==1&&m4_scratch_fixture_log(&s));
    fail=0;assert(m4_scratch_begin(&s));put("OTHER.TXT");
    assert(m4_scratch_finish(&s,true)==M4_FINISH_RAM&&writes==1&&flushes==1&&exists("OTHER.TXT"));
    assert(m4_scratch_open(&s,&dev,image,&vol,&ram)&&!exists("LOG.TXT"));
    assert(m4_scratch_begin(&s));put("LOG.TXT");assert(m4_scratch_finish(&s,true)==M4_FINISH_SAVED&&writes==259&&flushes==4);
    persist_device ro=dev;ro.flush=NULL;
    assert(m4_scratch_open(&s,&ro,image,&vol,&ram)&&s.mode==M4_READ_ONLY&&m4_scratch_fixture_log(&s));
    assert(m4_scratch_begin(&s));put("OTHER.TXT");assert(m4_scratch_finish(&s,true)==M4_FINISH_RAM&&writes==259);
    persist_store readonly;
    assert(persist_open_readonly(&readonly,&dev,m4_designated_disk_id,PERSIST_M3_DISK_SECTORS,PERSIST_M3_FAT_SECTORS)==PERSIST_OK);
    assert(persist_commit(&readonly,image,sizeof image)==PERSIST_READ_ONLY&&writes==259);
    puts("PASS scratch transactions: stop and corrupted RAM rollback; unchanged no-op; failed save blocks future writes; read-only snapshot read/volatile edit");
    return 0;
}
