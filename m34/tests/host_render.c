#include "../src/guest.h"
#include <stdio.h>
#include "../src/m3_sata.h"
#include "iso9660.h"
#include "launcher_iso.h"
static FILE *iso;static iso_fs vol;static launch_iso src;
static int sector(void *c,uint32_t lba,uint8_t out[ISO_BLOCK]){FILE *f=c;return fseek(f,(long)((uint64_t)lba*ISO_BLOCK),SEEK_SET)||fread(out,1,ISO_BLOCK,f)!=ISO_BLOCK;}
int m3_sata_source(launch_fs *d){if(!iso||!d)return 0;*d=launch_iso_source(&src,&vol);return 1;}
void m2_log(const char *s){fputs(s,stdout);}
int main(int argc,char **argv){
 if(argc!=3)return 1;
 iso=fopen(argv[2],"rb");if(!iso||fseek(iso,0,SEEK_END))return 1;
 long len=ftell(iso);if(len<=0||len%ISO_BLOCK||iso_mount(&vol,sector,iso,(uint32_t)(len/ISO_BLOCK))!=ISO_OK||!m2_guest_run())return 1;
 fclose(iso);
 const uint32_t *fb=m2_guest_pixels();FILE *f=fopen(argv[1],"wb");if(!f)return 1;
 fprintf(f,"P6\n%d %d\n255\n",M2_FW,M2_FH);
 for(unsigned i=0;i<M2_FW*M2_FH;i++){
   unsigned char col[]={(unsigned char)(fb[i]>>16),(unsigned char)(fb[i]>>8),(unsigned char)fb[i]};
   if(fwrite(col,1,3,f)!=3){fclose(f);return 1;}
 }
 return fclose(f)!=0;
}
