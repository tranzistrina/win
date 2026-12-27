#include "../ne.h"
#include "fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ne_image im; static ne_loaded ld; static ne_mapping map[4]; static ne_workspace work;
static ne_error e; static uint8_t arena[66000], filebuf[0x10400]; static unsigned checks, calls;
#define CHECK(x) do { checks++; if (!(x)) { fprintf(stderr,"FAIL %s:%d: %s (%s at 0x%zx segment %u)\n",__FILE__,__LINE__,#x,ne_status_name(e.code),e.file_off,(unsigned)e.segment); exit(1); } } while (0)
static unsigned word(const uint8_t *p) { return p[0]+256u*p[1]; }
static int nameis(ne_view v,const char *s) { return v.n==strlen(s) && v.p && !memcmp(v.p,s,v.n); }
static int resolver(void *unused,ne_view mod,uint16_t ord,ne_view name,ne_far *target) {
    (void)unused; ++calls;
    if (nameis(mod,"KERNEL") && !name.p && ord==3) { *target=(ne_far){0x7007,0x158}; return 1; }
    if (nameis(mod,"USER") && nameis(name,"Ping") && !ord) { *target=(ne_far){0x7017,0x2468}; return 1; }
    return 0;
}
static ne_status load(void) {
    return ne_load(&im,0x1007,map,4,arena,sizeof arena,&work,resolver,0,&ld,&e);
}
static void init(void) { nf_make(filebuf); CHECK(ne_parse(&im,filebuf,NF_SIZE,&e)==NE_OK); }
static void valid(void) {
    init(); CHECK(im.valid); CHECK(im.segment_count==3); CHECK(im.resource_count==3);
    CHECK(im.module_count==2); CHECK(im.ordinal_count==4); CHECK(im.bytes_needed==216);
    ne_view name; ne_entry en; ne_resource r;
    CHECK(ne_module_name(&im,1,&name)==NE_OK && nameis(name,"KERNEL"));
    CHECK(ne_module_name(&im,2,&name)==NE_OK && nameis(name,"USER"));
    CHECK(ne_module_name(&im,3,&name)==NE_E_NOT_FOUND);
    CHECK(ne_entry_at(&im,1,&en)==NE_OK && en.segment==1 && !en.movable && !en.constant);
    CHECK(ne_entry_at(&im,2,&en)==NE_E_NOT_FOUND);
    CHECK(ne_entry_at(&im,3,&en)==NE_OK && en.movable && en.segment==2 && en.offset==12);
    CHECK(ne_entry_at(&im,4,&en)==NE_OK && en.constant && en.offset==0x1234);
    CHECK(ne_find_export(&im,(ne_view){(const uint8_t*)"moving",6},&en)==NE_OK && en.ordinal==3);
    CHECK(ne_find_export(&im,(ne_view){(const uint8_t*)"start",5},&en)==NE_OK && en.ordinal==1);
    CHECK(ne_find_export(&im,(ne_view){(const uint8_t*)"START",5},&en)==NE_E_NOT_FOUND);
    CHECK(ne_resource_at(&im,0,&r)==NE_OK && r.type.number==10 && r.id.number==1 && nameis(r.bytes,"ok"));
    CHECK(ne_resource_at(&im,1,&r)==NE_OK && nameis(r.id.name,"tip") && nameis(r.bytes,"test"));
    CHECK(ne_resource_at(&im,2,&r)==NE_OK && nameis(r.type.name,"kind") && r.id.number==3 && nameis(r.bytes,"rocks"));
    CHECK(ne_resource_at(&im,3,&r)==NE_E_NOT_FOUND);
    memset(arena,0xee,sizeof arena); calls=0; CHECK(load()==NE_OK); CHECK(calls==2);
    CHECK(ld.count==3 && ld.maps==map && ld.bytes_used==216);
    CHECK(ld.entry.selector==0x1007 && !ld.entry.offset && ld.stack.selector==0x100f && ld.stack.offset==80 && ld.ds==0x100f);
    CHECK(map[0].length==64 && map[1].length==88 && map[2].length==64);
    CHECK(word(map[0].bytes+1)==0x158 && word(map[0].bytes+3)==0x7007);
    CHECK(word(map[0].bytes+12)==0x100f && word(map[0].bytes+16)==0x100f);
    CHECK(word(map[0].bytes+22)==12 && word(map[0].bytes+24)==0x100f);
    CHECK(word(map[0].bytes+28)==13 && map[0].bytes[42]==10 && word(map[0].bytes+46)==10);
    CHECK(word(map[0].bytes+34)==0x2468 && word(map[0].bytes+36)==0x7017);
    CHECK(!memcmp(map[1].bytes,"0123456789ABCDEF",16));
    for (size_t n=16;n<map[1].length;n++) CHECK(map[1].bytes[n]==0);
    for (size_t n=0;n<map[2].length;n++) CHECK(map[2].bytes[n]==0);
    CHECK(arena[216]==0xee && word(filebuf+NF_CODE+1)==0xffff); /* original immutable */
    CHECK(ne_load(&im,0x1007,map,3,arena,215,&work,resolver,0,&ld,&e)==NE_E_NOMEM && !ld.count);
    CHECK(ne_load(&im,0x1007,map,2,arena,216,&work,resolver,0,&ld,&e)==NE_E_NOMEM && !ld.count);
    CHECK(ne_load(&im,0xfff7,map,3,arena,216,&work,resolver,0,&ld,&e)==NE_E_LIMIT);
    CHECK(ne_load(&im,0x1007,map,3,arena,216,&work,0,0,&ld,&e)==NE_E_IMPORT && !ld.maps);
}
struct patch { unsigned where,value,nbytes; ne_status error; };
static void invalid(void) {
    const struct patch bad[]={
        {0,'X',1,NE_E_MAGIC},{60,16,2,NE_E_RANGE},{NF_H,'Z',1,NE_E_MAGIC},
        {NF_H+54,1,1,NE_E_UNSUPPORTED},{NF_H+12,0x0800,2,NE_E_UNSUPPORTED},
        {NF_H+28,255,2,NE_E_LIMIT},{NF_H+30,534,2,NE_E_LIMIT},{NF_H+50,25,2,NE_E_UNSUPPORTED},
        {NF_H+14,4,2,NE_E_LAYOUT},{NF_H+22,2,2,NE_E_LAYOUT},{NF_H+20,64,2,NE_E_LAYOUT},
        {NF_H+24,100,2,NE_E_LAYOUT},{NF_H+26,1,2,NE_E_LAYOUT},{NF_H+34,63,2,NE_E_LAYOUT},
        {NF_H+38,NF_RT-NF_H-1,2,NE_E_LAYOUT},{NF_H+6,0xffff,2,NE_E_LAYOUT},
        {NF_H+44,0x208,2,NE_E_LAYOUT},{NF_H+32,0xffff,2,NE_E_RANGE},
        {NF_ST,0xfff0,2,NE_E_RANGE},{NF_ST+2,0xffef,2,NE_E_RANGE},
        {NF_ST+4,0x108,2,NE_E_UNSUPPORTED},{NF_ST+8,0x21,2,NE_E_LAYOUT},
        {NF_ST+16+2,1,2,NE_E_LAYOUT},{NF_ST+16+4,0x101,2,NE_E_LAYOUT},
        {NF_ST+14,0,2,NE_E_LIMIT},{NF_FIX-2,65535,2,NE_E_LIMIT},
        {NF_MT,0xfffe,2,NE_E_LAYOUT},{NF_IT+1,0,1,NE_E_LAYOUT},{NF_IT+8,100,1,NE_E_LAYOUT},
        {NF_ET+2+1,0xfff0,2,NE_E_LAYOUT},{NF_ET+10,0,1,NE_E_LAYOUT},
        {NF_ET+12,99,1,NE_E_LAYOUT},{NF_ET+20,1,1,NE_E_RANGE},
        {NF_RT,24,2,NE_E_UNSUPPORTED},{NF_RT+4,0,2,NE_E_LAYOUT},{NF_RT+4,6400,2,NE_E_LIMIT},
        {NF_RT+12,0xfffe,2,NE_E_RANGE},{NF_RT+16,1,2,NE_E_LAYOUT},{NF_RT+61,9,1,NE_E_LAYOUT},
        {NF_RN,200,1,NE_E_RANGE},{NF_RN+4,5,2,NE_E_LAYOUT},{NF_NR,64,1,NE_E_RANGE},
        {NF_FIX,11,1,NE_E_UNSUPPORTED},{NF_FIX+1,3,1,NE_E_UNSUPPORTED},
        {NF_FIX+1,0x80,1,NE_E_UNSUPPORTED},{NF_FIX+1,5,1,NE_E_UNSUPPORTED},
        {NF_FIX+2,63,2,NE_E_RANGE},{NF_FIX+4,0,2,NE_E_LAYOUT},{NF_FIX+6,0,2,NE_E_LAYOUT},
        {NF_FIX+8+4,4,2,NE_E_LAYOUT},{NF_FIX+8+5,1,1,NE_E_LAYOUT},
        {NF_FIX+16+6,2,2,NE_E_LAYOUT},{NF_FIX+16+6,4,2,NE_E_LAYOUT},
        {NF_FIX+32+6,0xfff0,2,NE_E_LAYOUT}
    };
    for (size_t k=0;k<sizeof bad/sizeof *bad;k++) {
        nf_make(filebuf); const struct patch *v=&bad[k];
        if(v->nbytes==2) nf_word(filebuf+v->where,v->value); else filebuf[v->where]=(uint8_t)v->value;
        ne_status st=ne_parse(&im,filebuf,NF_SIZE,&e);
        if (st!=v->error) fprintf(stderr,"case %zu at %x expected %s got %s\n",k,v->where,ne_status_name(v->error),ne_status_name(st));
        CHECK(st==v->error && !im.valid);
    }
    for (size_t n=0;n<NF_SIZE;n++) {
        nf_make(filebuf); CHECK(ne_parse(&im,filebuf,n,&e)!=NE_OK && !im.valid);
    }
    nf_make(filebuf); nf_word(filebuf+NF_CODE+16,12);
    CHECK(ne_parse(&im,filebuf,NF_SIZE,&e)==NE_OK); CHECK(load()==NE_E_CHAIN && !ld.count);
    nf_make(filebuf); nf_word(filebuf+NF_CODE+12,63);
    CHECK(ne_parse(&im,filebuf,NF_SIZE,&e)==NE_OK); CHECK(load()==NE_E_RANGE && e.segment==1 && !ld.count);
    nf_make(filebuf); nf_word(filebuf+NF_FIX+16+2,13);
    CHECK(ne_parse(&im,filebuf,NF_SIZE,&e)==NE_OK); CHECK(load()==NE_E_CHAIN);
}
static void unusual(void) {
    /* Header-only DLL and an exact 64 KiB segment at default alignment. */
    memset(filebuf,0,sizeof filebuf); filebuf[0]='M';filebuf[1]='Z';nf_word(filebuf+60,64);
    uint8_t *h=filebuf+64;h[0]='N';h[1]='E';h[54]=2;nf_word(h+12,0x8000);
    CHECK(ne_parse(&im,filebuf,128,&e)==NE_OK && im.bytes_needed==0);
    CHECK(ne_load(&im,0,0,0,0,0,&work,0,0,&ld,&e)==NE_OK && !ld.count);
    nf_word(h+34,64);nf_word(h+28,1);nf_word(h+22,1);nf_word(filebuf+128,1);
    CHECK(ne_parse(&im,filebuf,512+65536,&e)==NE_OK && im.bytes_needed==65536);
    CHECK(im.segments[0].file_off==512 && im.segments[0].file_len==65536);
    CHECK(load()==NE_OK && map[0].length==65536 && !map[0].bytes[65535]);
    CHECK(ne_parse(&im,filebuf,(size_t)NE_MAX_FILE+1,&e)==NE_E_LIMIT);
}
int main(void) {
    valid(); invalid(); unusual();
    printf("NE tests: %u checks passed\n",checks); return 0;
}
