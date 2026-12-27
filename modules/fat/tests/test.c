/* Original synthetic, RAM-only behavioral tests. Optional interop fixture
 * exporter creates NEW regular files exclusively, never opens a device. */
#define _POSIX_C_SOURCE 200809L
#include "w31fat.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

typedef struct {
    uint8_t *img;uint32_t count,base,tot,fat,root,rs,spc,nfat,dat,rootsec;
    unsigned bits,reads,writes,syncs,oob;
    int64_t fail_lba;unsigned failwrite,failflush;
} disk;
static w31f_volume vol;
static unsigned checks,groups;
static void check_(int b,const char *expr,int l){
    checks++;if(!b){fprintf(stderr,"FAIL line %d: %s\n",l,expr);exit(1);}
}
#define T(x) check_(!!(x),#x,__LINE__)
static void eq_(int a,int b,const char *expr,int l){
    checks++;if(a!=b){fprintf(stderr,"FAIL line %d: %s -> %d (%s), expected %d\n",l,expr,a,w31f_strerror(a),b);exit(1);}
}
#define E(expr,expected) eq_((expr),(expected),#expr,__LINE__)
static void w16(uint8_t *p,uint32_t x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
static void w32(uint8_t *p,uint32_t x){w16(p,x);w16(p+2,x>>16);}
static unsigned rd16(const uint8_t *p){return (unsigned)p[0]+((unsigned)p[1]<<8);}
static uint8_t *sect(disk *d,uint32_t rel){return d->img+(size_t)(d->base+rel)*512u;}
static uint8_t *fatp(disk *d,unsigned idx){return sect(d,d->rs+idx*d->fat);}
static unsigned rf(disk *d,unsigned cl){unsigned off=d->bits==12?cl+cl/2:2*cl,x=rd16(fatp(d,0)+off);
    return d->bits==12?((cl&1)?x>>4:x&4095):x;
}
static void sf(disk *d,unsigned cl,unsigned value){
    unsigned i,off=d->bits==12?cl+cl/2:cl*2;
    for(i=0;i<d->nfat;i++){uint8_t *p=fatp(d,i)+off;unsigned x=rd16(p);
        if(d->bits==12)x=cl&1 ? (x&15)|(value<<4) : (x&0xf000u)|(value&4095);
        else x=value;
        w16(p,x);}
}
static int readcb(void *ctx,uint64_t s,uint8_t b[512]){
    disk *d=ctx;d->reads++;if(s>=d->count){d->oob++;return -1;}
    if((int64_t)s==d->fail_lba)return -1;
    memcpy(b,d->img+(size_t)s*512,512);return 0;
}
static int writecb(void *ctx,uint64_t s,const uint8_t b[512]){
    disk *d=ctx;d->writes++;if(s>=d->count){d->oob++;return -1;}
    if(d->writes==d->failwrite)return -1;
    memcpy(d->img+(size_t)s*512,b,512);return 0;
}
static int synccb(void *ctx){disk *d=ctx;return ++d->syncs==d->failflush?-1:0;}
static uint32_t clockcb(void *ctx){(void)ctx;return 0x5ca7a235u;}
static w31f_dev dev(disk *d){
    w31f_dev r={d,d->count,readcb,writecb,synccb,clockcb};return r;
}
static int mountd(disk *d){w31f_dev v=dev(d);return w31f_mount(&vol,&v,d->base?0:-1);}
static void init(disk *d,unsigned bits,unsigned base,unsigned root){
    uint8_t *b;memset(d,0,sizeof *d);d->bits=bits;d->tot=bits==12?2880:16384;
    d->spc=bits==12?1:2;d->fat=bits==12?9:32;d->rs=1;d->nfat=2;
    d->root=root?root:(bits==12?224:128);d->base=base;d->count=base+d->tot+(base?4:0);
    d->rootsec=1+2*d->fat;d->dat=d->rootsec+(d->root+15)/16;
    d->img=calloc(d->count,512);T(d->img!=NULL);d->fail_lba=-1;
    if(base){uint8_t *p=d->img+446;p[4]=(uint8_t)(bits==12?1:6);w32(p+8,base);w32(p+12,d->tot);w16(d->img+510,0xaa55);}
    b=sect(d,0);b[0]=0xeb;b[1]=0x3c;b[2]=0x90;memcpy(b+3,"W31FTEST",8);w16(b+11,512);
    b[13]=(uint8_t)d->spc;w16(b+14,1);b[16]=2;w16(b+17,d->root);w16(b+19,d->tot);
    b[21]=bits==12?0xf0:0xf8;w16(b+22,d->fat);w16(b+24,18);w16(b+26,2);w32(b+28,base);
    b[36]=bits==12?0:0x80;b[38]=0x29;w32(b+39,0x317fa7);memcpy(b+43,"NO NAME    ",11);
    memcpy(b+54,bits==12?"FAT12   ":"FAT16   ",8);w16(b+510,0xaa55);
    sf(d,0,((bits==12?0xf00u:0xff00u)|b[21]));sf(d,1,bits==12?0xfffu:0xffffu);
}
static void done(disk *d){T(!d->oob);free(d->img);d->img=NULL;}
static void group(const char *s){printf("ok %u: %s\n",++groups,s);}
static void nochange(disk *d,unsigned writes){T(d->writes==writes);}
static void capture(void *ctx,const w31f_entry *e){
    unsigned *count=ctx;T(e->name[0]!='.' && e->name[0]!=0);(*count)++;
}
static uint8_t payload[2419],out[3000];
static void rawfile(uint8_t *p,const char *name,uint16_t cl,uint32_t size,uint8_t attrs){
    memset(p,0,32);memcpy(p,name,11);p[11]=attrs;w16(p+26,cl);w32(p+28,size);
}
static void basic(unsigned bits,unsigned base){
    disk d;unsigned count=0,i,w;size_t n;w31f_entry ent;int e;
    init(&d,bits,base,0);E(mountd(&d),0);T(vol.bits==bits && vol.base==base);E(w31f_check(&vol),0);
    E(w31f_stat(&vol,"/",&ent),0);T((ent.attr&16)!=0);E(w31f_list(&vol,"/",capture,&count),0);T(count==0);
    E(w31f_mkdir(&vol,"/Work"),0);E(w31f_mkdir(&vol,"\\work\\sub"),0);
    E(w31f_put(&vol,"work/sub/data.bin",payload,sizeof payload,W31F_CREATE),0);
    E(w31f_stat(&vol,"/WORK/SUB/DATA.BIN",&ent),0);T(ent.size==sizeof payload && !strcmp(ent.name,"DATA.BIN"));
    T(ent.modified==clockcb(0) && ent.attr==32 && ent.cluster>=2);
    memset(out,0,sizeof out);E(w31f_read(&vol,"work/SuB/data.bin",0,out,sizeof out,&n),0);
    T(n==sizeof payload && !memcmp(out,payload,n));
    E(w31f_read(&vol,"work/sub/data.bin",497,out,721,&n),0);T(n==721 && !memcmp(out,payload+497,n));
    E(w31f_read(&vol,"work/sub/data.bin",2402,out,sizeof out,&n),0);T(n==17 && !memcmp(out,payload+2402,n));
    E(w31f_read(&vol,"work/sub/data.bin",UINT32_MAX,NULL,0,&n),0);T(n==0);
    E(w31f_put(&vol,"work/sub/data.bin",NULL,0,W31F_CREATE),W31F_EEXIST);
    E(w31f_put(&vol,"work/sub/no.txt",NULL,0,W31F_REPLACE),W31F_ENOENT);
    E(w31f_rmdir(&vol,"work/sub"),W31F_ENOTEMPTY);
    E(w31f_put(&vol,"work/sub/empty",NULL,0,W31F_UPSERT),0);
    E(w31f_rename(&vol,"work/sub/data.bin","empty"),W31F_EEXIST);
    E(w31f_rename(&vol,"work/sub/data.bin","NEW.DAT"),0);
    E(w31f_stat(&vol,"work/sub/data.bin",&ent),W31F_ENOENT);
    E(w31f_rename(&vol,"work/sub","ARCHIVE"),0);
    E(w31f_put(&vol,"work/archive/new.dat",payload+7,513,W31F_REPLACE),0);
    E(w31f_read(&vol,"work/archive/new.dat",0,out,sizeof out,&n),0);T(n==513 && !memcmp(out,payload+7,n));
    E(w31f_put(&vol,"work/archive/new.dat",NULL,0,W31F_UPSERT),0);
    E(w31f_stat(&vol,"work/archive/new.dat",&ent),0);T(!ent.cluster && !ent.size);
    E(w31f_unlink(&vol,"work/archive"),W31F_EISDIR);
    E(w31f_read(&vol,"work/archive",0,out,1,&n),W31F_EISDIR);
    E(w31f_rmdir(&vol,"work/archive/new.dat"),W31F_ENOTDIR);
    E(w31f_stat(&vol,"work/archive/new.dat/foo",&ent),W31F_ENOTDIR);
    E(w31f_unlink(&vol,"work/archive/empty"),0);E(w31f_unlink(&vol,"work/archive/new.dat"),0);
    E(w31f_rmdir(&vol,"work/archive"),0);E(w31f_rmdir(&vol,"work"),0);
    E(w31f_check(&vol),0);E(w31f_list(&vol,"",capture,&count),0);T(count==0);
    E(w31f_read(&vol,"none",0,0,1,&n),W31F_EINVAL);
    {const char *bad[]={"con.txt","LPT9","../DATA","./file","x..t","bad name",
        "toolong9999","bad.exe1","//f","dir/","a/b//x","a[0]"};
        w=d.writes;
        for(i=0;i<sizeof bad/sizeof bad[0];i++){
            e=w31f_put(&vol,bad[i],0,0,W31F_CREATE);T(e==W31F_EINVAL || e==W31F_ENOENT);
        }nochange(&d,w);}
    E(mountd(&d),0);E(w31f_check(&vol),0);T(!memcmp(fatp(&d,0),fatp(&d,1),d.fat*512));
    done(&d);group(bits==12?"FAT12 superfloppy, nested file lifecycle, COW and paths":"FAT16 primary partition, nested file lifecycle, COW and paths");
}
static void growdirs(void){
    disk d;w31f_entry x;unsigned i,count=0,w;size_t n;char path[32];uint8_t *r;
    init(&d,12,0,16);E(mountd(&d),0);E(w31f_mkdir(&vol,"sub"),0);
    for(i=0;i<40;i++){snprintf(path,sizeof path,"sub/f%02u.bin",i);
      E(w31f_put(&vol,path,payload+i,1,W31F_CREATE),0);}
    E(w31f_list(&vol,"SUB",capture,&count),0);T(count==40);E(w31f_stat(&vol,"sub",&x),0);
    T(rf(&d,x.cluster)>=2 && rf(&d,x.cluster)<0xff0);
    for(i=0;i<40;i++){snprintf(path,sizeof path,"sub/f%02u.bin",i);E(w31f_read(&vol,path,0,out,1,&n),0);
        T(n==1 && out[0]==payload[i]);}
    for(i=1;i<16;i++){snprintf(path,sizeof path,"R%02u",i);E(w31f_put(&vol,path,0,0,W31F_CREATE),0);}
    w=d.writes;E(w31f_put(&vol,"FULL",0,0,W31F_CREATE),W31F_ENOSPC);nochange(&d,w);
    E(w31f_unlink(&vol,"R04"),0);E(w31f_put(&vol,"new",0,0,W31F_CREATE),0);
    r=sect(&d,d.rootsec);T(!memcmp(r+4*32,"NEW        ",11));
    E(w31f_check(&vol),0);done(&d);group("subdirectory chain growth, root capacity, deleted-slot reuse");
}
static void boundary(unsigned cross){
    disk d;unsigned i;w31f_entry ent;
    init(&d,12,0,0);for(i=2;i<cross;i++)sf(&d,i,0xff7);
    E(mountd(&d),0);E(w31f_put(&vol,"ODD.BIN",payload,800,W31F_CREATE),0);
    E(w31f_stat(&vol,"ODD.BIN",&ent),0);T(ent.cluster==cross);
    T(rf(&d,cross-1)==0xff7 && rf(&d,cross)==cross+1 && rf(&d,cross+1)==0xfff && rf(&d,cross+2)==0);
    E(w31f_unlink(&vol,"odd.bin"),0);T(!rf(&d,cross) && !rf(&d,cross+1) && rf(&d,cross-1)==0xff7);
    T(!memcmp(fatp(&d,0),fatp(&d,1),d.fat*512));E(w31f_check(&vol),0);
    done(&d);group(cross==341?"FAT12 odd entry crosses sector preserving both neighbors and mirrors":
              "FAT12 even entry crosses sector preserving both neighbors and mirrors");
}
static void faults(void){
    disk d;w31f_dev dv;w31f_entry ent;uint8_t *r;unsigned i,w,c,corrupt[]={0,1,0xfff0,0xfff7,40000,2};
    size_t n;init(&d,16,63,0);E(mountd(&d),0);
    E(w31f_put(&vol,"a",payload,1024,W31F_CREATE),0);
    E(w31f_stat(&vol,"a",&ent),0);c=ent.cluster;T(c==2);w=d.writes;
    for(i=0;i<sizeof corrupt/sizeof corrupt[0];i++){
        sf(&d,c,corrupt[i]);E(mountd(&d),0);E(w31f_read(&vol,"a",0,out,sizeof out,&n),W31F_ECORRUPT);T(n==0);
        E(w31f_check(&vol),W31F_ECORRUPT);E(w31f_unlink(&vol,"a"),W31F_ECORRUPT);nochange(&d,w);}
    sf(&d,c,3);sf(&d,3,c);E(mountd(&d),0);E(w31f_check(&vol),W31F_ECORRUPT);
    E(w31f_read(&vol,"a",0,out,1,&n),W31F_ECORRUPT);T(n==0);
    sf(&d,c,0xffff);sf(&d,3,0xffff);E(mountd(&d),0);E(w31f_check(&vol),W31F_ECORRUPT);sf(&d,3,0);
    r=sect(&d,d.rootsec);rawfile(r+32,"B          ",(uint16_t)c,1024,32);
    E(mountd(&d),0);E(w31f_check(&vol),W31F_ECORRUPT);E(w31f_unlink(&vol,"a"),W31F_ECORRUPT);nochange(&d,w);
    memset(r+32,0,32);w32(r+28,2048);E(w31f_check(&vol),W31F_ECORRUPT);w32(r+28,1024);
    fatp(&d,1)[50]^=0x40;E(w31f_check(&vol),W31F_ECORRUPT);fatp(&d,1)[50]^=0x40;
    dv=dev(&d);dv.write=NULL;E(w31f_mount(&vol,&dv,0),0);E(w31f_put(&vol,"r",0,0,W31F_CREATE),W31F_EROFS);
    sf(&d,1,0x7fff);E(mountd(&d),0);E(w31f_check(&vol),W31F_EROFS);E(w31f_unlink(&vol,"a"),W31F_EROFS);
    E(w31f_read(&vol,"a",0,out,1024,&n),0);T(n==1024);sf(&d,1,0xffff);E(mountd(&d),0);
    r[11]|=1;E(w31f_unlink(&vol,"a"),W31F_EROFS);E(w31f_rename(&vol,"a","b"),W31F_EROFS);
    E(w31f_put(&vol,"a",0,0,W31F_REPLACE),W31F_EROFS);r[11]&=(uint8_t)~1u;
    d.fail_lba=(int64_t)(d.base+d.dat+1);E(w31f_read(&vol,"a",0,out,sizeof out,&n),W31F_EIO);T(n==512 && !memcmp(out,payload,512));
    nochange(&d,w);done(&d);group("bad/free/reserved/out-of-range/loop/cross-linked FAT chains, mirror, readonly and partial I/O");
}
static void geometry(void){
    disk d;w31f_dev dv;uint8_t *b,*p;
    init(&d,16,63,0);b=sect(&d,0);p=d.img+446;
    dv=dev(&d);E(w31f_mount(&vol,&dv,4),W31F_EINVAL);E(w31f_mount(&vol,&dv,1),W31F_EUNSUPPORTED);
    dv.sectors=100;E(w31f_mount(&vol,&dv,0),W31F_EFORMAT);
    w32(p+8,0xffffffff);E(mountd(&d),W31F_EFORMAT);w32(p+8,63);
    w32(p+12,1);E(mountd(&d),W31F_EFORMAT);w32(p+12,d.tot);
    p[4]=0xee;E(mountd(&d),W31F_EUNSUPPORTED);p[4]=6;
    b[510]=0;E(mountd(&d),W31F_EFORMAT);b[510]=0x55;
    w16(b+11,1024);E(mountd(&d),W31F_EUNSUPPORTED);w16(b+11,512);
    b[13]=3;E(mountd(&d),W31F_EFORMAT);b[13]=(uint8_t)d.spc;
    b[16]=0;E(mountd(&d),W31F_EFORMAT);b[16]=2;
    w16(b+22,1);E(mountd(&d),W31F_EFORMAT);w16(b+22,d.fat);
    w16(b+17,0);E(mountd(&d),W31F_EUNSUPPORTED);w16(b+17,d.root);
    w32(b+32,999);E(mountd(&d),W31F_EFORMAT);w32(b+32,0);
    sf(&d,0,9);E(mountd(&d),W31F_ECORRUPT);sf(&d,0,0xfff8);
    d.fail_lba=63;E(mountd(&d),W31F_EIO);d.fail_lba=-1;
    E(mountd(&d),0);E(w31f_check(&vol),0);T(!d.writes);
    done(&d);group("explicit MBR layout, truncated geometry, invalid BPB/headers and bounded reads");
}
static void markers(void){
    disk d;uint8_t *r;unsigned w;w31f_entry ent;size_t n;
    init(&d,12,0,0);r=sect(&d,d.rootsec);
    rawfile(r+32,"GHOST      ",13,80,32);
    E(mountd(&d),0);E(w31f_put(&vol,"new",0,0,W31F_CREATE),0);
    E(w31f_stat(&vol,"GHOST",&ent),W31F_ENOENT);T(r[32]==0);
    /* A synthetic in-use LFN record preceding a valid short alias. */
    rawfile(r+32,"NEW        ",0,0,32);memset(r,0,32);r[0]=0x41;r[11]=15;
    E(w31f_check(&vol),0);w=d.writes;
    E(w31f_unlink(&vol,"new"),W31F_ELFN);E(w31f_rename(&vol,"new","bad"),W31F_ELFN);nochange(&d,w);
    E(w31f_put(&vol,"new",payload,25,W31F_REPLACE),0);
    E(w31f_read(&vol,"new",0,out,sizeof out,&n),0);T(n==25 && !memcmp(out,payload,25));
    memcpy(r+64,r+32,32);E(w31f_stat(&vol,"new",&ent),W31F_ECORRUPT);memset(r+64,0,32);
    r[32]=0;E(w31f_check(&vol),W31F_ECORRUPT);done(&d);
    group("end marker, LFN alias protection, duplicate target name and dangling LFN");
}
static void spacefault(void){
    disk d;w31f_entry ent;unsigned i,w;size_t n;uint16_t c;
    init(&d,12,0,0);E(mountd(&d),0);E(w31f_put(&vol,"keep",payload,511,W31F_CREATE),0);
    E(w31f_stat(&vol,"KEEP",&ent),0);c=ent.cluster;
    for(i=2;i<=vol.last;i++)if(i!=c)sf(&d,i,0xff7);
    E(mountd(&d),0);w=d.writes;
    E(w31f_put(&vol,"keep",payload+33,333,W31F_REPLACE),W31F_ENOSPC);
    E(w31f_mkdir(&vol,"d"),W31F_ENOSPC);nochange(&d,w);
    E(w31f_read(&vol,"keep",0,out,sizeof out,&n),0);T(n==511 && !memcmp(out,payload,511));
    E(w31f_put(&vol,"keep",NULL,0,W31F_REPLACE),0);E(w31f_check(&vol),0);
    d.failwrite=d.writes+2;
    E(w31f_put(&vol,"fail",payload,42,W31F_CREATE),W31F_EIO);T(vol.blocked);
    w=d.writes;E(w31f_unlink(&vol,"keep"),W31F_EROFS);nochange(&d,w);
    E(mountd(&d),0);E(w31f_check(&vol),W31F_ECORRUPT);done(&d);
    init(&d,12,0,0);E(mountd(&d),0);E(w31f_put(&vol,"old",payload,42,W31F_CREATE),0);
    d.failflush=d.syncs+1;
    E(w31f_put(&vol,"old",payload+33,100,W31F_REPLACE),W31F_EIO);
    E(w31f_read(&vol,"old",0,out,sizeof out,&n),0);T(n==42 && !memcmp(out,payload,42));
    T(vol.blocked);done(&d);group("ENOSPC preserves old data; injected mirrored-write and sync failures stop mutations");
}
static void stress(void){
    enum {FILES=23,CAP=2030};char name[16];disk d;uint32_t rand=0x284595ad,u;
    static uint8_t expected[FILES][CAP];unsigned lengths[FILES]={0};int have[FILES]={0};
    unsigned i,k,n,step;size_t got;w31f_entry en;
    init(&d,16,0,0);E(mountd(&d),0);
    for(step=0;step<256;step++){
        rand=rand*1664525u+1013904223u;k=rand%FILES;snprintf(name,sizeof name,"F%02u.DAT",k);
        if((rand>>26)%5==0 && have[k]){
            E(w31f_unlink(&vol,name),0);have[k]=0;lengths[k]=0;
        }else{
            n=(rand>>9)%CAP;u=rand;
            for(i=0;i<n;i++){u=u*1664525u+1013904223u;expected[k][i]=(uint8_t)(u>>24);}
            E(w31f_put(&vol,name,expected[k],n,W31F_UPSERT),0);have[k]=1;lengths[k]=n;
        }
        if(!(step%17)){E(mountd(&d),0);E(w31f_check(&vol),0);}
        for(i=0;i<FILES;i++){
            snprintf(name,sizeof name,"F%02u.DAT",i);
            if(!have[i]){E(w31f_stat(&vol,name,&en),W31F_ENOENT);continue;}
            E(w31f_read(&vol,name,0,out,sizeof out,&got),0);T(got==lengths[i] && !memcmp(out,expected[i],got));
        }
    }
    done(&d);group("256 deterministic mixed edits/remounts against a 23-file independent content model");
}
static int emit(const char *dir,const char *name,const uint8_t *data,size_t len){
    char path[2048];int fd,ret=0;FILE *f;int k=snprintf(path,sizeof path,"%s/%s",dir,name);
    if(k<0 || (size_t)k>=sizeof path)return 1;
    fd=open(path,O_WRONLY|O_EXCL|O_CREAT,0600);if(fd<0){perror(path);return 1;}
    f=fdopen(fd,"wb");if(!f){close(fd);return 1;}
    if(fwrite(data,1,len,f)!=len)ret=1;
    if(fclose(f)!=0)ret=1;
    return ret;
}
static void fixtures(const char *dir){
    disk d;unsigned bits;
    T(!emit(dir,"payload.bin",payload,sizeof payload));
    for(bits=12;bits<=16;bits+=4){
        init(&d,bits,0,0);E(mountd(&d),0);E(w31f_mkdir(&vol,"WORK"),0);E(w31f_mkdir(&vol,"WORK/SUB"),0);
        E(w31f_put(&vol,"WORK/SUB/CHECK.DAT",payload,sizeof payload,W31F_CREATE),0);
        E(w31f_check(&vol),0);T(!emit(dir,bits==12?"fat12.img":"fat16.img",d.img,(size_t)d.count*512));
        done(&d);
    }
    group("exported new regular FAT12/16 fixture files");
}
/* Opens regular file non-blockingly and read-only; never writes input files. */
static void import(const char *path,const char *checkpath,int compare){
    disk d;struct stat st;FILE *f;int fd;
    size_t n;w31f_entry en;
    memset(&d,0,sizeof d);d.fail_lba=-1;
    fd=open(path,O_RDONLY|O_NONBLOCK);T(fd>=0);
    T(fstat(fd,&st)==0 && S_ISREG(st.st_mode) && st.st_size>=512 &&
      !(st.st_size%512) && st.st_size<=128*1024*1024);
    d.count=(uint32_t)(st.st_size/512);d.img=malloc((size_t)st.st_size);T(d.img!=NULL);
    f=fdopen(fd,"rb");T(f!=NULL);T(fread(d.img,512,d.count,f)==d.count);T(!fclose(f));
    E(mountd(&d),0);E(w31f_check(&vol),0);E(w31f_stat(&vol,checkpath,&en),0);
    T(en.size>0);E(w31f_read(&vol,checkpath,0,out,sizeof out,&n),0);
    if(compare)T(n==sizeof payload && !memcmp(out,payload,n));
    else T(n>=2 && out[0]=='M' && out[1]=='Z');
    done(&d);group(compare?"imported independent mtools file and matched every byte":"mounted independent boot image and verified EFI header");
}
int main(int argc,char **argv){
    unsigned i;for(i=0;i<sizeof payload;i++)payload[i]=(uint8_t)((i*79u+(i>>2)*13u+11u)&255);
    if(argc==3 && !strcmp(argv[1],"--fixtures"))fixtures(argv[2]);
    else if(argc==4 && !strcmp(argv[1],"--import"))import(argv[2],argv[3],1);
    else if(argc==4 && !strcmp(argv[1],"--boot"))import(argv[2],argv[3],0);
    else if(argc==1){
        basic(12,0);basic(16,63);growdirs();boundary(341);boundary(682);
        faults();geometry();markers();spacefault();stress();
    }else{fprintf(stderr,"usage: %s [--fixtures DIR | --import regular.img FILE | --boot regular.img EFI_PATH]\n",argv[0]);return 2;}
    printf("PASS %u groups; %u checks\n",groups,checks);return 0;
}
