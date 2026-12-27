#include "../ne.h"
#include <stdio.h>
#include <string.h>
static ne_image im; static ne_loaded ld; static ne_mapping maps[2]; static ne_workspace ws;
static int version(void *ctx,ne_view mod,uint16_t ord,ne_view name,ne_far *t) {
    (void)ctx;
    if (ord!=3 || name.p || mod.n!=6 || memcmp(mod.p,"KERNEL",6)) return 0;
    *t=(ne_far){0x7777,0x3344}; return 1;
}
int main(int argc,char **argv) {
    if (argc!=2) return 2;
    uint8_t bytes[2048],arena[256]; FILE *f=fopen(argv[1],"rb"); if (!f) return 1;
    size_t n=fread(bytes,1,sizeof bytes,f); int bad=ferror(f); fclose(f);
    if(bad || n==sizeof bytes) return 1;
    ne_error e;
    if(ne_parse(&im,bytes,n,&e)!=NE_OK ||
       ne_load(&im,0x1007,maps,2,arena,sizeof arena,&ws,version,0,&ld,&e)!=NE_OK) {
        fprintf(stderr,"%s at %zu (segment %u)\n",ne_status_name(e.code),e.file_off,(unsigned)e.segment);
        return 1;
    }
    const uint8_t patched[]={0x9a,0x44,0x33,0x77,0x77,0xa3,0,0,0x89,0x16,2,0,0xb8,0,0x4c,0xcd,0x21};
    if(ld.count!=2 || ld.entry.selector!=0x1007 || ld.entry.offset ||
       ld.stack.selector!=0x100f || ld.stack.offset!=160 || ld.ds!=ld.stack.selector ||
       maps[0].length!=sizeof patched || memcmp(maps[0].bytes,patched,sizeof patched)) return 1;
    puts("PROBE.EXE: two mapped segments, KERNEL.3 relocated, stack and DGROUP ready (no execution)");
    return 0;
}
