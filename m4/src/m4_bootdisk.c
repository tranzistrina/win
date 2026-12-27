/* A dedicated GPT/ESP test boot image. Read only the loaded-image device's
 * SimpleFileSystem before ExitBootServices, never enumerate/write other disks. */
#include "m4_bootdisk.h"
#include "w31fat_ram.h"
#include "guest.h"
#define BUNDLE_BYTES (512U*512U)
static _Alignas(4096) u8 bundle[BUNDLE_BYTES];
static w31f_volume volume;static struct w31f_ram ram;
static unsigned stage,prepared,mounted;
typedef struct file file;
struct file { u64 revision;status(*open)(file*,file**,const u16*,u64,u64);
    status(*close)(file*);void*delete;status(*read)(file*,usize*,void*); };
typedef struct fs fs;
struct fs {u64 revision;status(*root)(fs*,file**);};
_Static_assert(OFF(file,read)==32&&OFF(fs,root)==8,"UEFI file ABI");
static const guid sfs_guid={0x964e5b22,0x6459,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
static const guid path_guid={0x09576e91,0x6d3f,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
static const u8 part_id[16]={0x55,0xbc,0xa4,0x52,0x06,0x9c,0xd8,0x4e,0x90,0x1a,0x49,0x4e,0x48,0x45,0x53,0x50};
static int eq(const void*a,const void*b,unsigned n){const u8*x=a,*y=b;while(n--)if(*x++!=*y++)return 0;return 1;}
static u32 le32(const u8*p){return (u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);}
static u64 le64(const u8*p){return le32(p)|((u64)le32(p+4)<<32);}
static int mapped(u64 a){
 u64 el,par,c;__asm__ volatile("mrs %0,CurrentEL":"=r"(el));
 if(el==4){__asm__ volatile("mrs %0,sctlr_el1":"=r"(c));if(!(c&1))return 1;__asm__ volatile("at s1e1r,%0; isb"::"r"(a):"memory");}
 else if(el==8){__asm__ volatile("mrs %0,sctlr_el2":"=r"(c));if(!(c&1))return 1;__asm__ volatile("at s1e2r,%0; isb"::"r"(a):"memory");}
 else return 0;
 __asm__ volatile("mrs %0,par_el1":"=r"(par));return !(par&1);
}
static int range(const void*p,unsigned n){
 u64 a=(usize)p;if(a<4096||!n||a>~0ULL-n)return 0;
 for(u64 x=a&~4095ULL;;x+=4096){if(!mapped(x))return 0;if(a+n-1-x<4096)break;}return 1;
}
static int expected_partition(system_table*s,handle dev){
 const u8*p=0;if(EFI_ERROR(s->bs->handle_protocol(dev,&path_guid,(void**)&p))||!p)return 0;
 unsigned off=0,seen=0;
 for(unsigned i=0;i<64;i++){
   if(off>4092||!range(p+off,4))return 0;
   const u8*n=p+off;unsigned len=(unsigned)n[2]|((unsigned)n[3]<<8);
   if(len<4||len>4096-off||!range(n,len))return 0;
   if(n[0]==0x7f)return n[1]==0xff&&len==4&&seen==1;
   if(n[0]==4&&n[1]==1){
     if(++seen!=1||len!=42||le32(n+4)!=1||le64(n+8)!=2048||le64(n+16)!=131072||
        !eq(n+24,part_id,16)||n[40]!=2||n[41]!=2)return 0;
   }else if(n[0]==4&&n[1]==2)return 0; /* not an optical boot handle */
   off+=len;
 }
 return 0;
}
int m4_bootdisk_prepare(system_table*s,handle dev){
 stage=1;if(prepared||!s||!s->bs||!dev||!expected_partition(s,dev))return 0;
 stage=2;fs*v=0;
 if(EFI_ERROR(s->bs->handle_protocol(dev,&sfs_guid,(void**)&v))||!v||!v->root)return 0;
 stage=3;file*r=0,*f=0;
 if(EFI_ERROR(v->root(v,&r))||!r||!r->open||!r->close)return 0;
 static const u16 path[]={'\\','A','P','P','S','.','I','M','G',0};
 stage=4;int ok=0;
 if(EFI_ERROR(r->open(r,&f,path,1,0))||!f||!f->read||!f->close)goto done;
 stage=5;unsigned pos=0;
 while(pos<BUNDLE_BYTES){
   usize n=BUNDLE_BYTES-pos;if(n>65536)n=65536;
   usize wanted=n;
   if(EFI_ERROR(f->read(f,&n,bundle+pos))||n!=wanted)goto done;
   pos+=(unsigned)n;
 }
 stage=6;u8 extra;usize n=1;
 if(EFI_ERROR(f->read(f,&n,&extra))||n!=0)goto done;
 stage=7;ok=1;
done:
 if(f&&f->close&&EFI_ERROR(f->close(f)))ok=0;
 if(EFI_ERROR(r->close(r)))ok=0;
 if(ok){prepared=1;stage=8;}return ok;
}
int m4_bootdisk_mount(void){
 stage=9;if(!prepared||mounted)return 0;
 /* Ram device has no write callback; normal guest FILEPROB writes only its
    separate volatile scratch FAT. Audit manifest/geometry before launcher. */
 if(w31f_ram_mount(&volume,&ram,bundle,sizeof bundle,W31F_SUPERFLOPPY,0)!=W31F_OK||
    volume.total!=BUNDLE_BYTES/512||volume.bits!=12||volume.dev.write||w31f_check(&volume)!=W31F_OK)return 0;
 stage=10;static const char marker[]="INH DESK BOOT APPS V1\n";
 w31f_entry meta;usize got=0;char buf[sizeof marker];
 if(w31f_stat(&volume,"/DISK.ID",&meta)!=W31F_OK||meta.size!=sizeof marker-1||
    w31f_read(&volume,"/DISK.ID",0,buf,sizeof buf,&got)!=W31F_OK||
    got!=sizeof marker-1||!eq(buf,marker,(unsigned)got))return 0;
 stage=11;mounted=1;
 m2_log("M4 BOOT ESP APPS PREFETCH READONLY FAT12 MOUNT PASS AFTER OWN TTBR0\n");return 1;
}
int m4_bootdisk_source(launch_fs*d){
 if(!d||!mounted||!volume.mounted||volume.dev.write)return 0;*d=launch_fat_source(&volume);return 1;
}
int m4_bootdisk_close(void){mounted=0;prepared=0;volume.mounted=0;m2_log("M4 BOOT DISK SOURCE CLOSED (READONLY)\n");return 1;}
unsigned m4_bootdisk_stage(void){return stage;}
