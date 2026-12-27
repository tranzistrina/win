/* Deterministic bounded corpus perturbations of only our own original file.
 * No processes, host instructions, I/O callbacks or external files are run. */
#include "../ne.h"
#include "fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static ne_image im; static ne_workspace wk; static ne_loaded ld; static ne_mapping maps[NE_MAX_SEGMENTS];
static unsigned state=0x9e3779b9u;
static unsigned pick(void) { state^=state<<13;state^=state>>17;state^=state<<5;return state; }
static int accept(void *c,ne_view m,uint16_t ord,ne_view name,ne_far *t) {
    (void)c; if (!m.p || !m.n || (!!ord)==(name.p!=0)) abort();
    *t=(ne_far){0x7007,42};return 1;
}
int main(void) {
    static uint8_t raw[NF_SIZE],copy[NF_SIZE],arena[128*1024+8]; ne_error e;
    unsigned parsed=0,loaded=0;
    nf_make(raw);
    for(unsigned i=0;i<24000;i++) {
        memcpy(copy,raw,sizeof raw);
        unsigned edits=1+pick()%6;
        for(unsigned j=0;j<edits;j++) copy[pick()%NF_SIZE]^=(uint8_t)(1+pick()%255);
        size_t size=(i%11==0)?pick()%(NF_SIZE+1u):NF_SIZE;
        ne_status st=ne_parse(&im,copy,size,&e);
        if(st!=NE_OK) { if(im.valid || e.code!=st) abort(); continue; }
        ++parsed;
        for(unsigned j=0;j<im.resource_count;j++) {
            ne_resource r;
            if(ne_resource_at(&im,(uint16_t)j,&r)!=NE_OK ||
               r.bytes.p<copy || (size_t)(r.bytes.p-copy)>size ||
               r.bytes.n>size-(size_t)(r.bytes.p-copy)) abort();
        }
        size_t cap=sizeof arena-8; memset(arena+cap,0xa7,8);
        st=ne_load(&im,7,maps,NE_MAX_SEGMENTS,arena,cap,&wk,accept,0,&ld,&e);
        if(st==NE_OK) {
            if(ld.count!=im.segment_count || ld.bytes_used!=im.bytes_needed ||
               ld.bytes_used>cap) abort();
            ++loaded;
        } else if(ld.count || ld.maps || e.code!=st) abort();
        for(unsigned j=0;j<8;j++) if(arena[cap+j]!=0xa7) abort();
    }
    printf("NE corpus: 24000 synthetic mutations, %u parsed, %u loaded\n",parsed,loaded);
    return 0;
}
