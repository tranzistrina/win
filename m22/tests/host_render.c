#include "../src/guest.h"
#include <stdio.h>
void m2_log(const char *s){fputs(s,stdout);}
int main(int argc,char **argv){
 if(argc!=2||!m2_guest_run())return 1;
 const uint32_t *fb=m2_guest_pixels();FILE *f=fopen(argv[1],"wb");if(!f)return 1;
 fprintf(f,"P6\n%d %d\n255\n",M2_FW,M2_FH);
 for(unsigned i=0;i<M2_FW*M2_FH;i++){
   unsigned char col[]={(unsigned char)(fb[i]>>16),(unsigned char)(fb[i]>>8),(unsigned char)fb[i]};
   if(fwrite(col,1,3,f)!=3){fclose(f);return 1;}
 }
 return fclose(f)!=0;
}
