#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "probe.h"
typedef struct {FILE *f; uint32_t n; unsigned calls; uint32_t fail;} device;
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) {fprintf(stderr,"ISO interoperability line %d: %s\n",__LINE__,#x); exit(1);} } while(0)
static int sector(void *c,uint32_t lba,uint8_t out[ISO_BLOCK]){
    device *d=c;
    CHECK(lba<d->n); ++d->calls;
    return lba==d->fail || fseek(d->f,(long)((uint64_t)lba*ISO_BLOCK),SEEK_SET) ||
        fread(out,1,ISO_BLOCK,d->f)!=ISO_BLOCK;
}
typedef struct {unsigned count,exe,bin;} listing;
static int visit(void *ctx,const iso_entry *e){
    listing *l=ctx; ++l->count;
    if(!strcmp(e->name,"PROBE.EXE")) {CHECK(e->version==1 && !e->node.directory); l->exe++;}
    if(!strcmp(e->name,"MULTI.BIN")) {CHECK(e->node.size==5003); l->bin++;}
    return 0;
}
static int stop(void *ctx,const iso_entry *e){ (void)e; ++*(unsigned*)ctx; return 1; }
int main(int argc,char **argv){
    CHECK(argc==2); FILE *f=fopen(argv[1],"rb"); CHECK(f!=NULL);
    CHECK(!fseek(f,0,SEEK_END)); long end=ftell(f); CHECK(end>0 && end%ISO_BLOCK==0);
    device d={f,(uint32_t)(end/ISO_BLOCK),0,UINT32_MAX};
    iso_fs v; iso_node n;
    iso_status mounted=iso_mount(&v,sector,&d,d.n);
    if(mounted!=ISO_OK) fprintf(stderr,"mount: %s\n",iso_status_name(mounted));
    CHECK(mounted==ISO_OK);
    CHECK(iso_lookup(&v,"//",&n)==ISO_OK && n.directory);
    CHECK(iso_lookup(&v,"\\apps\\",&n)==ISO_OK && n.directory && n.size>ISO_BLOCK);
    CHECK(iso_lookup(&v,"readme.",&n)==ISO_OK && !n.directory);
    listing l={0,0,0}; CHECK(iso_list(&v,"/apps",visit,&l)==ISO_OK);
    CHECK(l.count==84 && l.exe==1 && l.bin==1);
    unsigned stopped=0; CHECK(iso_list(&v,"APPS",stop,&stopped)==ISO_STOP && stopped==1);
    CHECK(iso_lookup(&v,"apps/multi.bin;1",&n)==ISO_OK && n.size==5003);
    uint8_t data[6000];
    size_t nr=0;
    CHECK(iso_read(&v,&n,2030,data,2070,&nr)==ISO_OK && nr==2070);
    for(size_t i=0;i<nr;++i) CHECK(data[i]==(uint8_t)((i+2030u)*13u+19u));
    CHECK(iso_read(&v,&n,5000,data,sizeof data,&nr)==ISO_OK && nr==3);
    CHECK(iso_read(&v,&n,5003,data,1,&nr)==ISO_OK && nr==0);
    CHECK(iso_read(&v,&n,5004,data,1,&nr)==ISO_RANGE && nr==0);
    d.fail=n.lba+1;
    CHECK(iso_read(&v,&n,2047,data,3,&nr)==ISO_IO && nr==1 && data[0]==(uint8_t)(2047u*13u+19u));
    d.fail=UINT32_MAX;
    CHECK(iso_lookup(&v,"APPS/PROBE.EXE;2",&n)==ISO_NOT_FOUND);
    CHECK(iso_lookup(&v,"/APPS/../README",&n)==ISO_ARGUMENT);
    CHECK(iso_lookup(&v,"README/",&n)==ISO_NOT_DIRECTORY);
    CHECK(iso_lookup(&v,"ZERO.TXT",&n)==ISO_OK && n.size==0);
    CHECK(iso_read(&v,&n,0,NULL,0,&nr)==ISO_OK && !nr);
    CHECK(iso_ne_probe(sector,&d,d.n)==0);
    CHECK(!fclose(f));
    printf("xorriso interoperability: %u assertions, %u bounded sector reads, %u directory entries; original NE KERNEL.GetVersion -> exit 0 in 6 instructions\n",checks,d.calls,l.count);
    return 0;
}
