/* Compare a named primary-tree file, block by block, with a second trusted
   file on the host. This tests an existing release rather than regenerating it. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "iso9660.h"
static int rd(void *ctx,uint32_t lba,uint8_t out[ISO_BLOCK]){
    FILE *f=ctx;
    return fseek(f,(long)((uint64_t)lba*ISO_BLOCK),SEEK_SET) || fread(out,1,ISO_BLOCK,f)!=ISO_BLOCK;
}
int main(int argc,char **argv){
    if(argc!=4){fprintf(stderr,"usage: iso-compare IMAGE /PATH REFERENCE\n");return 2;}
    FILE *iso=fopen(argv[1],"rb"),*ref=fopen(argv[3],"rb"); if(!iso||!ref)return 2;
    if(fseek(iso,0,SEEK_END))return 2;
    long l=ftell(iso); if(l<=0 || l%ISO_BLOCK || (uint64_t)l/ISO_BLOCK>UINT32_MAX)return 2;
    iso_fs v; iso_node n;
    iso_status st=iso_mount(&v,rd,iso,(uint32_t)(l/ISO_BLOCK));
    if(st==ISO_OK)st=iso_lookup(&v,argv[2],&n);
    if(st!=ISO_OK){fprintf(stderr,"ISO error: %s\n",iso_status_name(st));return 1;}
    uint8_t a[ISO_BLOCK],b[ISO_BLOCK];
    uint32_t off=0;
    while(off<n.size){
        size_t got=0;
        if(iso_read(&v,&n,off,a,sizeof a,&got)!=ISO_OK || !got ||
           fread(b,1,got,ref)!=got || memcmp(a,b,got))return 1;
        off+=(uint32_t)got;
    }
    if(fgetc(ref)!=EOF || ferror(ref) || fclose(ref) || fclose(iso))return 1;
    printf("existing media PASS: %s = reference byte-for-byte, %u bytes\n",argv[2],(unsigned)n.size);
    return 0;
}
