#include <stdio.h>
#include "iso9660.h"
extern int iso_ne_probe(iso_sector_reader,void *,uint32_t);
static int sector(void *c,uint32_t lba,uint8_t out[ISO_BLOCK]){
    FILE *f=c;return fseek(f,(long)((uint64_t)lba*ISO_BLOCK),SEEK_SET)||fread(out,1,ISO_BLOCK,f)!=ISO_BLOCK;
}
int main(int argc,char **argv){
    if(argc!=2)return 1;
    FILE *f=fopen(argv[1],"rb");if(!f)return 1;
    if(fseek(f,0,SEEK_END)){fclose(f);return 1;}long n=ftell(f);
    if(n<=0||n%ISO_BLOCK){fclose(f);return 1;}
    int s=iso_ne_probe(sector,f,(uint32_t)(n/ISO_BLOCK));fclose(f);
    printf("ISO LAUNCHER %s, step %d\n",s?"FAIL":"PASS",s);return !!s;
}
