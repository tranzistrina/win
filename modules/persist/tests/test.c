#include "common.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define DISK_BYTES (PERSIST_M3_DISK_SECTORS*512u)
#define SMALL_N 32u
#define SMALL_P 5u
#define SB (SMALL_P*512u)
static unsigned checks, writes, reads;
#define C(x) do{++checks;if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
static uint8_t original[DISK_BYTES],disk[DISK_BYTES],stable[DISK_BYTES],old[SB],next[SB],got[SB];
typedef struct {
    uint32_t n,p;
    unsigned op,fail,style,crashed;
    unsigned writes,flushes;
    unsigned forbid;
} model;
static uint32_t bitcrc(const uint8_t*p,size_t n){
    uint32_t c=0xffffffff;
    for(size_t i=0;i<n;++i){
        c^=p[i];
        for(unsigned j=0;j<8;++j)c=(c&1)?((c>>1)^0xedb88320u):c>>1;
    }
    return c^0xffffffff;
}
static void put(uint8_t*p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(i*8));}
static void seal(uint8_t*p){put(p+508,bitcrc(p,508),4);}
static void initialize(model*m){
    memset(m,0,sizeof *m);
    m->n=SMALL_N;m->p=SMALL_P;
    memset(disk,0,sizeof disk);
    memset(disk+(3+2*SMALL_P)*512,0x4f,(SMALL_N-(3+2*SMALL_P))*512);
    memcpy(disk,"INHPST01",8);put(disk+8,1,4);put(disk+12,512,4);put(disk+16,m->n,4);put(disk+20,m->p,4);
    memcpy(disk+24,test_id,16);seal(disk);
    uint8_t *h=disk+512;
    memcpy(h,"INHSNP01",8);put(h+8,1,4);memcpy(h+16,test_id,16);
    put(h+32,m->n,4);put(h+36,m->p,4);put(h+40,1,8);
    for(unsigned i=0;i<SB;++i){old[i]=(uint8_t)(i/512*7+i);next[i]=(uint8_t)(i/512*99-i*13);}
    memcpy(disk+1024,old,SB);put(h+48,bitcrc(old,SB),4);seal(h);
    memcpy(stable,disk,sizeof disk);
}
static int read_cb(void*ctx,uint64_t lba,uint8_t*p){
    model*m=ctx;
    C(lba<m->n);++reads;
    if(m->crashed)return 1;
    memcpy(p,disk+lba*512,512);return 0;
}
static int dying(model*m){
    if(++m->op!=m->fail)return 0;
    m->crashed=1;return 1;
}
static int write_cb(void*ctx,uint64_t lba,const uint8_t*p){
    model*m=ctx;
    C(!m->crashed&&!m->forbid&&lba>0&&lba<3+2*m->p&&lba<m->n);
    ++writes;++m->writes;
    if(dying(m)){
        if(m->style==1)memcpy(stable+lba*512,p,251); /* sector tear at arbitrary byte */
        else if(m->style==2)memcpy(stable+lba*512+251,p+251,261);
        else if(m->style==3)memcpy(stable+lba*512,p,512);
        return 1;
    }
    memcpy(disk+lba*512,p,512);return 0;
}
static int flush_cb(void*ctx){
    model*m=ctx;C(!m->crashed&&!m->forbid);++m->flushes;
    if(dying(m)){
        if(m->style==1)memcpy(stable,disk,(m->n/2)*512+17);
        if(m->style==2)memcpy(stable+(m->n/3)*512+7,disk+(m->n/3)*512+7,(m->n-m->n/3)*512-7);
        if(m->style==3)memcpy(stable,disk,m->n*512);
        return 1;
    }
    memcpy(stable,disk,m->n*512);
    return 0;
}
static persist_device device(model*m){persist_device d={m,m->n,read_cb,write_cb,flush_cb};return d;}
static persist_status openit(persist_store*s,model*m){persist_device d=device(m);return persist_open(s,&d,test_id,m->n,m->p);}
static void crash(model*m){
    memcpy(disk,stable,m->n*512);m->crashed=0;m->fail=0;m->op=0;
}
static void fault_sweep(void){
    persist_store s;model m;
    for(unsigned round=0;round<2;++round){
        for(unsigned event=1;event<=SMALL_P+5;++event)for(unsigned style=0;style<4;++style){
            initialize(&m);C(openit(&s,&m)==PERSIST_OK);
            if(round){
                C(persist_commit(&s,next,SB)==PERSIST_OK&&s.generation==2);
            }
            m.op=0;m.fail=event;m.style=style;
            uint8_t expected_active[SB]; memcpy(expected_active,round?next:old,SB);
            const uint8_t *candidate=round?old:next;
            unsigned initial_writes=m.writes;
            C(persist_commit(&s,candidate,SB)==PERSIST_IO&&s.blocked);
            unsigned last_writes=m.writes;
            C(persist_commit(&s,candidate,SB)==PERSIST_STATE&&m.writes==last_writes&&last_writes>=initial_writes);
            crash(&m);
            C(openit(&s,&m)==PERSIST_OK);
            C(s.generation==round+1u||s.generation==round+2u);
            C(persist_load(&s,got,SB)==PERSIST_OK);
            C(!memcmp(got,(s.generation==round+1u)?expected_active:candidate,SB));
            C(!memcmp(disk,"INHPST01",8));
            for(unsigned i=(3+2*SMALL_P)*512;i<SMALL_N*512;++i)C(disk[i]==0x4f);
        }
    }
    printf("crash model: %u generations/events/tear modes, all recovered exact old or new snapshot\n",2*(SMALL_P+5)*4);
}
static void controls(void){
    persist_store s;model m;persist_device d;
    initialize(&m);m.forbid=1;d=device(&m);
    C(persist_open(&s,&d,test_id,SMALL_N+1,SMALL_P)==PERSIST_GEOMETRY);
    C(persist_open(&s,&d,test_id,SMALL_N,0)==PERSIST_GEOMETRY);
    C(persist_open(&s,&d,test_id,SMALL_N,UINT32_MAX)==PERSIST_GEOMETRY);
    uint8_t id[16]={1};
    C(persist_open(&s,&d,id,SMALL_N,SMALL_P)==PERSIST_IDENTITY);
    memset(id,0,16);C(persist_open(&s,&d,id,SMALL_N,SMALL_P)==PERSIST_ARGUMENT);
    d.write=NULL;C(persist_open(&s,&d,test_id,SMALL_N,SMALL_P)==PERSIST_READ_ONLY);
    d=device(&m);d.flush=NULL;C(persist_open(&s,&d,test_id,SMALL_N,SMALL_P)==PERSIST_READ_ONLY);
    disk[0]^=1;C(openit(&s,&m)==PERSIST_IDENTITY);
    disk[0]^=1;disk[508]^=1;C(openit(&s,&m)==PERSIST_CORRUPT);
    disk[508]^=1;disk[55]=1;seal(disk);C(openit(&s,&m)==PERSIST_CORRUPT);
    initialize(&m);m.forbid=1;put(disk+12,4096,4);seal(disk);C(openit(&s,&m)==PERSIST_GEOMETRY);
    initialize(&m);m.forbid=1;disk[1024]^=1;C(openit(&s,&m)==PERSIST_CORRUPT);
    initialize(&m);C(openit(&s,&m)==PERSIST_OK&&persist_commit(&s,next,SB)==PERSIST_OK);
    C(s.active_bank==1&&s.generation==2&&m.writes==SMALL_P+2&&m.flushes==3);
    C(openit(&s,&m)==PERSIST_OK&&persist_load(&s,got,SB)==PERSIST_OK&&!memcmp(got,next,SB));
    int offset=(3+SMALL_P)*512;
    disk[offset]^=1;C(openit(&s,&m)==PERSIST_OK&&s.generation==1);
    C(persist_load(&s,got,SB)==PERSIST_OK&&!memcmp(got,old,SB));
    disk[offset]^=1;
    /* Equal valid generations and non-consecutive pairs are refused. */
    uint8_t*h=disk+(2+SMALL_P)*512;put(h+40,1,8);seal(h);
    C(openit(&s,&m)==PERSIST_AMBIGUOUS);put(h+40,99,8);seal(h);
    C(openit(&s,&m)==PERSIST_AMBIGUOUS);
    initialize(&m);put(disk+512+40,UINT64_MAX,8);seal(disk+512);
    C(openit(&s,&m)==PERSIST_OK&&persist_commit(&s,next,SB)==PERSIST_LIMIT&&!m.writes);
    initialize(&m);C(openit(&s,&m)==PERSIST_OK);
    C(persist_commit(&s,next,SB-1)==PERSIST_ARGUMENT&&!m.writes);
    disk[24]^=1;C(persist_commit(&s,next,SB)==PERSIST_IDENTITY&&!m.writes&&s.blocked);
    initialize(&m);C(openit(&s,&m)==PERSIST_OK);disk[1024]^=1;
    C(persist_commit(&s,next,SB)==PERSIST_CORRUPT&&!m.writes&&s.blocked);
}
static void integration(const char*image){
    FILE*f=fopen(image,"rb");C(f&&fread(original,1,sizeof original,f)==sizeof original&&fgetc(f)==EOF&&!fclose(f));
    memcpy(disk,original,sizeof disk);memcpy(stable,original,sizeof stable);
    model m={PERSIST_M3_DISK_SECTORS,PERSIST_M3_FAT_SECTORS,0,0,0,0,0,0,0};
    persist_device d=device(&m);uint64_t gen=0;C(fat_transaction(&d,0,&gen)==0&&gen==2);
    C(m.writes==PERSIST_M3_FAT_SECTORS+2&&m.flushes==3);
    C(!memcmp(disk,original,(PERSIST_M3_FAT_SECTORS+2)*512)); /* marker and bank A intact */
    crash(&m);unsigned w=m.writes;
    C(fat_transaction(&d,1,&gen)==0&&gen==2&&m.writes==w);
    C(!memcmp(disk+(3+2*m.p)*512,original+(3+2*m.p)*512,(m.n-3-2*m.p)*512));
    puts("Original NE FILEPROB (10 KERNEL calls), FAT12 snapshot: LOG.TXT survived reopen, 14 bytes ABCDWXYZIJKLMN; active bank/guard region intact");
}
int main(int argc,char**argv){
    C(argc==2);controls();fault_sweep();integration(argv[1]);
    printf("persist host: %u checks, %u bounded reads, %u bounded writes\n",checks,reads,writes);
    return 0;
}
