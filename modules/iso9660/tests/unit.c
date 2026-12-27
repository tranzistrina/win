/* Hand-assembled fixtures: independent of xorriso and of the parser. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "iso9660.h"
#define N 128u
static uint8_t bytes[N][ISO_BLOCK], dst[2*ISO_BLOCK+64];
static unsigned checks, reads, greatest, failures;
static uint32_t fail_at;
#define CHECK(e) do{++checks;if(!(e)){fprintf(stderr,"ISO unit line %d: %s\n",__LINE__,#e);exit(1);}}while(0)
static int rd(void *ctx,uint32_t lba,uint8_t out[ISO_BLOCK]){
    (void)ctx;
    if(lba>=N) { fprintf(stderr,"OUTSIDE physical provider: %u\n",lba); exit(1); }
    ++reads; if(lba>greatest) greatest=lba;
    if(lba==fail_at)return 1;
    memcpy(out,bytes[lba],ISO_BLOCK);return 0;
}
static void dual16(uint8_t *p,unsigned v){
    p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=p[1];p[3]=p[0];
}
static void dual32(uint8_t *p,uint32_t v){
    for(unsigned i=0;i<4;i++){p[i]=(uint8_t)(v>>(i*8));p[7-i]=p[i];}
}
static unsigned rec(uint8_t *p,uint32_t lba,uint32_t size,unsigned flags,
                    const void *name,unsigned len){
    unsigned n=33+len+((len&1u)==0); memset(p,0,n);p[0]=(uint8_t)n;
    dual32(p+2,lba); dual32(p+10,size);p[25]=(uint8_t)flags;
    dual16(p+28,1);p[32]=(uint8_t)len;memcpy(p+33,name,len);return n;
}
static unsigned special(uint8_t *p,unsigned type,uint32_t lba,uint32_t size){
    uint8_t id=(uint8_t)type;return rec(p,lba,size,2,&id,1);
}
static unsigned named(uint8_t *p,const char *s,uint32_t lba,uint32_t size,unsigned flags){
    return rec(p,lba,size,flags,s,(unsigned)strlen(s));
}
static void descriptor(uint8_t *p,unsigned kind){
    memset(p,0,ISO_BLOCK);p[0]=(uint8_t)kind;memcpy(p+1,"CD001",5);p[6]=1;
}
static unsigned child_at, first_at, root_end, file_at;
static void init(void){
    memset(bytes,0,sizeof bytes); fail_at=UINT32_MAX;greatest=0;reads=0;
    uint8_t *p=bytes[16];descriptor(p,1);dual32(p+80,40);dual16(p+120,1);dual16(p+124,1);
    dual16(p+128,ISO_BLOCK);dual32(p+132,10);p[140]=18;p[151]=19;p[881]=1;
    special(p+156,0,20,2*ISO_BLOCK);
    descriptor(bytes[17],255);
    /* Parent/root is a two-sector directory, with zero padding to next sector. */
    unsigned o=special(bytes[20],0,20,2*ISO_BLOCK);
    o+=special(bytes[20]+o,1,20,2*ISO_BLOCK);
    child_at=o; o+=named(bytes[20]+o,"SUB",22,ISO_BLOCK,2);
    first_at=o; o+=named(bytes[20]+o,"THING.TXT;1",23,10,0);
    root_end=o;
    o=named(bytes[21],"THING.TXT;2",24,11,0);
    o+=named(bytes[21]+o,"EMPTY.;1",0,0,0);
    named(bytes[21]+o,"HIDDEN.BIN;3",25,1,1);
    o=special(bytes[22],0,22,ISO_BLOCK);o+=special(bytes[22]+o,1,20,2*ISO_BLOCK);
    file_at=o;named(bytes[22]+o,"BIG.BIN;1",26,4097,0);
    for(unsigned i=0;i<4097;i++)bytes[26+i/ISO_BLOCK][i%ISO_BLOCK]=(uint8_t)(i*19+3);
}
static iso_status mount(iso_fs *v){return iso_mount(v,rd,0,N);}
#define BAD(expr,status) do{init();expr;iso_status actual_=mount(&v);if(actual_!=(status)){fprintf(stderr,"line %d: expected %s got %s\n",__LINE__,iso_status_name(status),iso_status_name(actual_));exit(1);}CHECK(!v.live);++failures;}while(0)
static int gather(void *ctx,const iso_entry *e){
    unsigned *n=ctx;n[0]++;if(e->node.hidden)n[1]++;
    if(!strcmp(e->name,"EMPTY"))CHECK(!e->node.size&&e->version==1);
    if(!strcmp(e->name,"SUB"))CHECK(e->node.directory&&!e->version);
    return 0;
}
static void basics(void){
    iso_fs v;iso_node f={0,0,0,0},before;size_t nr;
    init();CHECK(mount(&v)==ISO_OK && v.blocks==40 && v.root.lba==20);
    CHECK(iso_lookup(&v,"\\",&f)==ISO_OK && f.size==2*ISO_BLOCK && f.directory);
    CHECK(iso_read(&v,&f,0,dst,1,&nr)==ISO_IS_DIRECTORY && !nr);
    CHECK(iso_lookup(&v,"sUb//bIg.BiN;01",&f)==ISO_OK && f.lba==26 && f.size==4097);
    CHECK(iso_read(&v,&f,16,dst,sizeof dst,&nr)==ISO_OK && nr==4081);
    for(size_t i=0;i<nr;++i)CHECK(dst[i]==(uint8_t)((i+16)*19+3));
    CHECK(iso_read(&v,&f,4097,NULL,0,&nr)==ISO_OK && !nr);
    CHECK(iso_read(&v,&f,UINT32_MAX,NULL,0,&nr)==ISO_RANGE && !nr);
    CHECK(iso_read(&v,&f,0,NULL,1,&nr)==ISO_ARGUMENT && !nr);
    CHECK(iso_read(&v,&f,0,dst,1,NULL)==ISO_ARGUMENT);
    CHECK(iso_read(&v,NULL,0,dst,1,&nr)==ISO_ARGUMENT);
    CHECK(iso_lookup(&v,"Thing.txt",&f)==ISO_OK && f.lba==24);
    CHECK(iso_lookup(&v,"THING.TXT;00001",&f)==ISO_OK && f.lba==23);
    CHECK(iso_lookup(&v,"THING.TXT;3",&f)==ISO_NOT_FOUND);
    CHECK(iso_lookup(&v,"EMPTY",&f)==ISO_OK && !f.size);
    CHECK(iso_lookup(&v,"EMPTY.;1",&f)==ISO_OK);
    CHECK(iso_lookup(&v,"hidden.bin",&f)==ISO_OK && f.hidden);
    unsigned list[2]={0,0};CHECK(iso_list(&v,"/",gather,list)==ISO_OK && list[0]==5 && list[1]==1);
    CHECK(iso_list(&v,"thing.txt",gather,list)==ISO_NOT_DIRECTORY);
    CHECK(iso_list(&v,"/",NULL,list)==ISO_ARGUMENT);
    before=f;
    const char *illegal[]={"",".","..","sub/..","sub/.","x;0","x;32768","x;12x","xy*z","x?y","x;y","x;000001","X.Y.Z","::","\xc3\xa9"};
    for(size_t j=0;j<sizeof illegal/sizeof *illegal;j++)CHECK(iso_lookup(&v,illegal[j],&f)==ISO_ARGUMENT);
    CHECK(f.lba==before.lba && f.size==before.size && f.hidden==before.hidden);
    CHECK(iso_lookup(&v,"THING.TXT/FOO",&f)==ISO_NOT_DIRECTORY);
    char path[ISO_PATH_MAX+2];memset(path,'X',sizeof path);path[sizeof path-1]=0;
    CHECK(iso_lookup(&v,path,&f)==ISO_LIMIT);
    iso_node forged={UINT32_MAX,UINT32_MAX,0,0};
    unsigned r=reads;CHECK(iso_read(&v,&forged,0,dst,17,&nr)==ISO_RANGE && reads==r);
    fail_at=22; CHECK(iso_lookup(&v,"SUB/BIG.BIN",&f)==ISO_IO);
    CHECK(iso_lookup(&v,NULL,&f)==ISO_ARGUMENT);
    CHECK(iso_lookup(&v,"/",NULL)==ISO_ARGUMENT);
}
static void defects(void){
    iso_fs v; iso_node f;
    BAD(bytes[16][5]='X',ISO_FORMAT);
    BAD(bytes[16][6]=2,ISO_FORMAT);
    BAD(bytes[16][7]=1,ISO_FORMAT);
    BAD(bytes[16][881]=0,ISO_FORMAT);
    BAD(bytes[16][0]=42,ISO_UNSUPPORTED);
    BAD(bytes[16][0]=255,ISO_FORMAT);
    BAD(memcpy(bytes[17],bytes[16],ISO_BLOCK),ISO_FORMAT);
    BAD(dual32(bytes[16]+80,N+1),ISO_RANGE);
    BAD(dual32(bytes[16]+80,17),ISO_RANGE);
    BAD(bytes[16][84]^=1,ISO_FORMAT);
    BAD(bytes[16][123]^=1,ISO_FORMAT);
    BAD(dual16(bytes[16]+120,2),ISO_UNSUPPORTED);
    BAD(dual16(bytes[16]+124,2),ISO_UNSUPPORTED);
    BAD(dual16(bytes[16]+128,512),ISO_UNSUPPORTED);
    BAD(bytes[16][135]^=1,ISO_FORMAT);
    BAD(dual32(bytes[16]+132,0),ISO_FORMAT);
    BAD(bytes[16][140]=0,ISO_FORMAT);
    BAD(bytes[16][151]=0,ISO_FORMAT);
    BAD(bytes[16][140]=16,ISO_RANGE);
    BAD(bytes[16][144]=40,ISO_RANGE);
    BAD(bytes[16][151]=40,ISO_RANGE);
    BAD(dual32(bytes[16]+132,UINT32_MAX),ISO_RANGE);
    BAD(bytes[16][156]=36,ISO_FORMAT);
    BAD(bytes[16][189]=1,ISO_FORMAT);
    BAD(dual32(bytes[16]+158,17),ISO_RANGE);
    BAD(fail_at=17,ISO_IO);
    BAD(fail_at=20,ISO_IO);
    BAD(bytes[20][1]=1,ISO_UNSUPPORTED);
    BAD(bytes[20][0]=33,ISO_FORMAT);
    BAD(bytes[20][33]=1,ISO_FORMAT);
    BAD(dual32(bytes[20]+10,ISO_BLOCK),ISO_FORMAT);
    BAD(bytes[20][34+33]=0,ISO_FORMAT);
    BAD(dual32(bytes[20]+34+2,22),ISO_FORMAT);
    BAD(bytes[20][child_at+26]=1,ISO_UNSUPPORTED);
    BAD(bytes[20][child_at+27]=2,ISO_UNSUPPORTED);
    BAD(bytes[20][first_at+25]=128,ISO_UNSUPPORTED);
    BAD(bytes[20][first_at+25]=4,ISO_UNSUPPORTED);
    BAD(dual16(bytes[20]+first_at+28,2),ISO_UNSUPPORTED);
    BAD(bytes[20][first_at+31]^=1,ISO_FORMAT);
    BAD(bytes[21][32]=0,ISO_FORMAT);
    BAD(bytes[21][32]=250,ISO_FORMAT);
    BAD(bytes[21][33]='t',ISO_FORMAT);
    BAD(bytes[20][root_end+2]=0xee,ISO_FORMAT); /* bad zero padding after an intact first match */
    BAD(dual32(bytes[20]+first_at+2,39);dual32(bytes[20]+first_at+10,ISO_BLOCK+1),ISO_RANGE);
    BAD(dual32(bytes[20]+first_at+2,UINT32_MAX),ISO_RANGE);
    BAD(dual32(bytes[20]+first_at+10,UINT32_MAX),ISO_RANGE);
    BAD(dual32(bytes[20]+first_at+2,16),ISO_RANGE);
    BAD(dual32(bytes[20]+first_at+2,20),ISO_FORMAT);
    BAD(dual32(bytes[20]+child_at+2,21),ISO_FORMAT);
    BAD(dual32(bytes[20]+child_at+10,0),ISO_FORMAT);
    BAD(dual32(bytes[20]+child_at+10,ISO_BLOCK-1),ISO_FORMAT);
    init();CHECK(iso_mount(&v,NULL,NULL,N)==ISO_ARGUMENT && !v.live);
    CHECK(iso_mount(NULL,rd,NULL,N)==ISO_ARGUMENT);
    CHECK(iso_mount(&v,rd,NULL,17)==ISO_RANGE);
    init();for(unsigned i=16;i<16+ISO_DESCRIPTOR_MAX;i++)descriptor(bytes[i],0);
    CHECK(mount(&v)==ISO_LIMIT && reads==ISO_DESCRIPTOR_MAX);
    init();memcpy(bytes[17],bytes[16],ISO_BLOCK);descriptor(bytes[16],0);descriptor(bytes[18],2);descriptor(bytes[19],255);
    bytes[17][140]=30;bytes[17][151]=31;CHECK(mount(&v)==ISO_OK);
    init();named(bytes[21]+bytes[21][0],"THING.TXT;2",24,11,0);
    /* Discard the old suffix after replacing its first descriptor. */
    memset(bytes[21]+2*bytes[21][0],0,ISO_BLOCK-2*bytes[21][0]);
    CHECK(mount(&v)==ISO_OK);CHECK(iso_lookup(&v,"thing.txt",&f)==ISO_AMBIGUOUS);
    CHECK(iso_lookup(&v,"thing.txt;1",&f)==ISO_OK && f.lba==23);
    init(); memset(bytes[21],0,ISO_BLOCK);named(bytes[21],"THING.TXT",22,ISO_BLOCK,2);
    CHECK(mount(&v)==ISO_OK && iso_lookup(&v,"thing.txt",&f)==ISO_AMBIGUOUS);
    init();CHECK(mount(&v)==ISO_OK);
    dual32(bytes[22]+34+2,22);CHECK(iso_lookup(&v,"sub",&f)==ISO_FORMAT);
    init();CHECK(mount(&v)==ISO_OK);
    named(bytes[22]+file_at,"RECURSE",20,2*ISO_BLOCK,2);
    CHECK(iso_lookup(&v,"sub/recurse",&f)==ISO_FORMAT);
    init();CHECK(mount(&v)==ISO_OK);
    bytes[22][file_at+12]^=1;
    unsigned list[2]={0,0};CHECK(iso_list(&v,"sub",gather,list)==ISO_FORMAT && !list[0]);
    init();
    /* Leave exactly 20 bytes in this sector, all preceding entries valid. */
    memset(bytes[20],0,ISO_BLOCK); unsigned o=special(bytes[20],0,20,2*ISO_BLOCK);
    o+=special(bytes[20]+o,1,20,2*ISO_BLOCK);
    unsigned target=ISO_BLOCK-20;
    while(target-o>64)o+=named(bytes[20]+o,"A.B;1",24,1,0);
    char id[ISO_NAME_MAX];memset(id,'A',sizeof id);unsigned last=target-o;
    CHECK(last>=34 && last<=64 && !(last&1));
    o+=rec(bytes[20]+o,24,1,0,id,last-33);CHECK(o==target);
    bytes[20][o]=34; CHECK(mount(&v)==ISO_FORMAT);
    init();dual32(bytes[16]+80,1000);dual32(bytes[16]+166,(ISO_DIR_BLOCK_MAX+1u)*ISO_BLOCK);
    CHECK(iso_mount(&v,rd,0,1000)==ISO_LIMIT && greatest==16);
    init();dual32(bytes[16]+80,N);
    named(bytes[20]+child_at,"SUB",30,ISO_BLOCK,2);
    char deep[100]="/SUB";
    for(unsigned d=0;d<18;d++){
        uint8_t *sector=bytes[30+d];
        unsigned z=special(sector,0,30+d,ISO_BLOCK);
        z+=special(sector+z,1,d?29+d:20,d?ISO_BLOCK:2*ISO_BLOCK);
        named(sector+z,"S",31+d,ISO_BLOCK,2);
        if(d<16)strcat(deep,"/S");
    }
    CHECK(mount(&v)==ISO_OK && iso_lookup(&v,deep,&f)==ISO_LIMIT);

}
static void continuation_record(uint8_t *p,unsigned lba,unsigned off,unsigned len){
    p[0]='C';p[1]='E';p[2]=28;p[3]=1;dual32(p+4,lba);dual32(p+12,off);dual32(p+20,len);
}
static void susp_tests(void){
    iso_fs v;iso_node f;
    init();memset(bytes[21],0,ISO_BLOCK);unsigned n=named(bytes[21],"RRFILE.BIN;1",25,1,0);
    uint8_t *p=bytes[21]+n;bytes[21][0]=(uint8_t)(n+28);
    continuation_record(p,30,7,4);uint8_t *q=bytes[30]+7;
    memcpy(q,"ST\4\1",4);
    CHECK(mount(&v)==ISO_OK && iso_lookup(&v,"rrfile.bin",&f)==ISO_OK);
    fail_at=30;CHECK(mount(&v)==ISO_IO);fail_at=UINT32_MAX;
    memcpy(q,"SL\4\1",4);CHECK(mount(&v)==ISO_UNSUPPORTED);
    memcpy(q,"RE\4\1",4);CHECK(mount(&v)==ISO_UNSUPPORTED);
    q[2]=0;CHECK(mount(&v)==ISO_FORMAT);
    continuation_record(p,40,0,4);CHECK(mount(&v)==ISO_RANGE);
    continuation_record(p,30,2047,2);CHECK(mount(&v)==ISO_RANGE);
    continuation_record(p,30,0,28);continuation_record(bytes[30],30,0,28);CHECK(mount(&v)==ISO_FORMAT);
    continuation_record(bytes[30],31,0,28);continuation_record(bytes[31],32,0,28);CHECK(mount(&v)==ISO_LIMIT);
}
static uint32_t random_state=0x45734a21u;
static uint32_t next32(void){random_state=random_state*1664525u+1013904223u;return random_state;}
static void mutations(void){
    iso_fs v;iso_node f;const char *paths[]={"/","SUB","thing.txt;1","SUB/BIG.BIN","empty","sub/nope"};
    const unsigned sectors[]={16,17,20,21,22};
    unsigned accepted=0,rejected=0;
    init();
    for(unsigned iteration=0;iteration<4096;iteration++){
        unsigned lba=sectors[(next32()>>8)%5u], off=(next32()>>8)%320u;
        uint8_t old=bytes[lba][off], old2=bytes[lba][off+1];
        bytes[lba][off]^=(uint8_t)(1u+(next32()>>13)%255u);
        if(iteration%3==0)bytes[lba][off+1]^=(uint8_t)(next32()>>16);
        reads=0;greatest=0;iso_status st=mount(&v);
        if(st==ISO_OK){
            ++accepted;st=iso_lookup(&v,paths[(next32()>>16)%6u],&f);
            if(st==ISO_OK && !f.directory){
                size_t got=888;uint32_t off2=(next32()>>11)%8192u;
                st=iso_read(&v,&f,off2,dst,sizeof dst,&got);CHECK(got<=sizeof dst);
                if(st==ISO_OK)CHECK(off2<=f.size && got<=f.size-off2);
            }
        }else{++rejected;CHECK(!v.live);}
        CHECK(reads<1024 && greatest<N);
        bytes[lba][off]=old;bytes[lba][off+1]=old2;
    }
    CHECK(accepted&&rejected);
    printf("Guided layout mutations: 4096 (%u mounts accepted, %u refused); no physical out-of-range block request\n",accepted,rejected);
}
int main(void){
    basics();defects();susp_tests();mutations();
    printf("ISO unit: %u passed assertions (%u direct malformed mount cases plus policy, traversal, I/O and metadata cases)\n",checks,failures);
    return 0;
}
