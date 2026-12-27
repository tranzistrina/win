#ifdef M4_QEMU_PERSIST_TEST
#include "m4_sata_persist.h"
#include "guest.h"
#include "common.h"
static persist_store store;
static uint64_t gen;
int m4_persist_test_run(void){
    persist_device d={0};int ok=0;
    if(!m4_sata_persist_device(&d))goto done;
    if(persist_open(&store,&d,test_id,2048,256)!=PERSIST_OK)goto done;
    int mode=store.generation==1?0:1;
    if((mode&&store.generation!=2)||fat_transaction(&d,mode,&gen))goto done;
    if(gen!=2)goto done;
    m2_log(mode?"M4 PERSIST SECOND BOOT LOG.TXT MATCH PASS\n":"M4 PERSIST FIRST BOOT FILEPROB EXIT42 COMMIT PASS\n");ok=1;
done:
    return m4_sata_persist_close()&&ok;
}
#endif
