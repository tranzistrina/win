#include "w16file.h"
#define SECS 2880u
#define C 0x1030u
#define S 0x1028u
#define X 0x1020u
#define R 0x1038u
#define N 0x1040u
static uint8_t disk[SECS*512],stage[2150],arena[4096],code[32],stack[128],data[65536],
    readonly[20],writeonly[20];
static w31f_volume fs;
static w16_vm vm;
static w16_file_state files;
static int failsec=-1,failwrite;
static unsigned writes,oob,checks;
static w16_regs reg;
static uint16_t task1,task2;
static void zero(void *p,size_t n){uint8_t *b=p;while(n--)*b++=0;}
static void copy(void *p,const void *q,size_t n){uint8_t *b=p;const uint8_t *a=q;while(n--)*b++=*a++;}
static int same(const void *p,const void *q,size_t n){const uint8_t *b=p,*a=q;while(n--)if(*a++!=*b++)return 0;return 1;}
static size_t len(const char *p){size_t n=0;while(p[n])n++;return n;}
static void str(unsigned off,const char *p){copy(data+off,p,len(p)+1);}
static void wr16(uint8_t *p,unsigned x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
static int rd(void *ctx,uint64_t lba,uint8_t *out){
    (void)ctx;
    if(lba>=SECS){oob++;return 1;}if((int)lba==failsec)return 1;
    copy(out,disk+lba*512,512);return 0;
}
static int wr(void *ctx,uint64_t lba,const uint8_t *in){
    (void)ctx;if(lba>=SECS){oob++;return 1;}writes++;
    if(failwrite)return 1;
    copy(disk+lba*512,in,512);return 0;
}
static void format(void){
    zero(disk,sizeof disk);
    wr16(disk+11,512);disk[13]=1;wr16(disk+14,1);disk[16]=2;
    wr16(disk+17,224);wr16(disk+19,SECS);disk[21]=0xf0;wr16(disk+22,9);wr16(disk+510,0xaa55);
    disk[512]=0xf0;disk[513]=0xff;disk[514]=0xff;copy(disk+10*512,disk+512,3);
}
static uint32_t invoke(unsigned ord,uint32_t a,uint32_t b,uint32_t c,int use_name){
    static const char *names[]={"_lclose","_lread","_lcreat","_llseek","_lopen","_lwrite"};
    unsigned pos=8,frameend;w16_err e;
    if(ord==81){wr16(stack+pos+4,a);frameend=pos+6;}
    else if(ord==83 || ord==85){wr16(stack+pos+4,b);wr16(stack+pos+6,a);wr16(stack+pos+8,a>>16);frameend=pos+10;}
    else { /* final WORD argument first; then FAR/DWORD; then HFILE */
        wr16(stack+pos+4,c);wr16(stack+pos+6,b);wr16(stack+pos+8,b>>16);wr16(stack+pos+10,a);
        frameend=pos+12;
    }
    wr16(stack+pos,3);wr16(stack+pos+2,X);
    reg.ax=0x1234;reg.dx=0x5a5a;reg.ss=S;reg.ds=C;reg.sp=(uint16_t)pos;reg.cs=X;reg.ip=7;
    e=use_name?w16_dispatch_name(&vm,&reg,vm.kernel,names[ord-81]):
               w16_dispatch_ord(&vm,&reg,vm.kernel,(uint16_t)ord);
    if(e!=W16_OK || reg.sp!=frameend || reg.cs!=X || reg.ip!=3 || reg.ss!=S || reg.ds!=C ||
       (ord!=84 && reg.dx!=0x5a5a))return 0xdeadbeefu;
    checks++;
    return ord==84?(uint32_t)reg.ax+((uint32_t)reg.dx<<16):reg.ax;
}
#define XCHK(x) do{checks++;if(!(x))return __LINE__;}while(0)
#define ERR 65535u
#define SEEKERR 0xffffffffu
#define CREATE(p,a) invoke(83,w16_ptr(C,p),a,0,1)
#define OPEN(p,m) invoke(85,w16_ptr(C,p),m,0,0)
#define CLOSE(h) invoke(81,h,0,0,1)
#define READ(h,sel,o,n) invoke(82,h,w16_ptr(sel,o),n,0)
#define WRITE(h,sel,o,n) invoke(86,h,w16_ptr(sel,o),n,1)
#define SEEK(h,d,o) invoke(84,h,(uint32_t)(d),o,0)
static w16_err dummy(void *c,w16_vm *v,const w16_call *call,uint32_t *r){
    (void)c;(void)v;(void)call;*r=123;return W16_OK;
}
unsigned file_test_checks(void){return checks;}
int file_probe(void){
    w31f_dev dev;unsigned i,h,h2,old,before,fat_offset,next_cluster,ids[W16F_HANDLES];size_t got;w31f_entry en;
    uint16_t module,instance,tmp;
    dev.ctx=0;dev.sectors=SECS;dev.read=rd;dev.write=wr;dev.sync=0;dev.timestamp=0;
    checks=0;format();XCHK(!w31f_mount(&fs,&dev,-1));XCHK(!w31f_mkdir(&fs,"WORK"));
    XCHK(w16_init(&vm,arena,sizeof arena)==W16_OK);
    XCHK(w16_seg_bind_at(&vm,X,code,sizeof code,W16_SEG_READ|W16_SEG_EXEC)==W16_OK);
    XCHK(w16_seg_bind_at(&vm,S,stack,sizeof stack,3)==W16_OK);
    XCHK(w16_seg_bind_at(&vm,C,data,sizeof data,3)==W16_OK);
    XCHK(w16_seg_bind_at(&vm,R,readonly,sizeof readonly,W16_SEG_READ)==W16_OK);
    XCHK(w16_seg_bind_at(&vm,N,writeonly,sizeof writeonly,W16_SEG_WRITE)==W16_OK);
    module=w16_module_add(&vm,"TEST");XCHK(module);
    instance=w16_instance_add(&vm,module,C);XCHK(instance);
    task1=w16_task_add(&vm,instance);task2=w16_task_add(&vm,instance);XCHK(task1 && task2);
    XCHK(w16_task_switch(&vm,task1)==W16_OK);
    /* Registration rollback preserves existing hooks and does not leave partial install. */
    XCHK(w16_hook_known(&vm,vm.kernel,84,dummy,0)==W16_OK);
    XCHK(w16_file_attach(&files,&vm,&fs,stage,sizeof stage)==W16_E_DUPLICATE);
    XCHK(w16_export_resolve(&vm,vm.kernel,"_lclose",0,&tmp)==W16_E_UNSUPPORTED);
    XCHK(w16_export_resolve(&vm,vm.kernel,"_llseek",0,&tmp)==W16_OK && tmp==84);
    XCHK(w16_hook_remove(&vm,vm.kernel,84)==W16_OK);
    XCHK(w16_file_attach(&files,&vm,&fs,data,10)==W16_E_ACCESS);
    XCHK(w16_file_attach(&files,&vm,&fs,stage,sizeof stage)==W16_OK);
    XCHK(w16_file_attach(&files,&vm,&fs,stage,sizeof stage)==W16_E_BUSY);
    for(i=81;i<=86;i++)XCHK(w16_export_resolve(&vm,vm.kernel,0,(uint16_t)i,&tmp)==W16_OK && tmp==i);
    str(0,"c:\\work\\Note.txt");h=CREATE(0,0);XCHK(h==5);
    copy(data+500,"hello world",11);
    XCHK(WRITE(h,C,500,11)==11);XCHK(SEEK(h,0,1)==11);XCHK(READ(h,C,700,7)==0);
    XCHK(SEEK(h,0,0)==0);XCHK(READ(h,C,700,30)==11 && same(data+700,"hello world",11));
    XCHK(SEEK(h,-5,2)==6);copy(data+500,"guest",5);
    XCHK(WRITE(h,C,500,5)==5);XCHK(SEEK(h,0,0)==0);
    XCHK(READ(h,C,700,30)==11 && same(data+700,"hello guest",11));
    XCHK(SEEK(h,3,0)==3);XCHK(WRITE(h,0,0,0)==0);XCHK(SEEK(h,0,2)==3);
    XCHK(SEEK(h,10,0)==10);XCHK(WRITE(h,0,0,0)==0);XCHK(SEEK(h,0,2)==10);
    XCHK(SEEK(h,12,0)==12);XCHK(WRITE(h,C,500,5)==5);
    XCHK(SEEK(h,0,0)==0);XCHK(READ(h,C,700,30)==17 && same(data+700,"hel",3)&&same(data+712,"guest",5));
    for(i=3;i<12;i++)XCHK(data[700+i]==0);
    /* Error handling, no disk writes, no position changes. */
    before=writes;
    XCHK(SEEK(h,-1,0)==SEEKERR);XCHK(SEEK(h,0,3)==SEEKERR);
    XCHK(SEEK(h,0,1)==17);XCHK(SEEK(h,0x7fffffffu,0)==0x7fffffffu);
    XCHK(SEEK(h,1,1)==SEEKERR);XCHK(WRITE(h,C,500,1)==ERR);
    XCHK(SEEK(h,0,1)==0x7fffffffu);XCHK(SEEK(h,0,0)==0);
    XCHK(WRITE(h,C,65535,2)==ERR);XCHK(WRITE(h,N,0,1)==ERR);
    XCHK(WRITE(h,C,500,65535)==ERR);XCHK(READ(h,R,0,3)==ERR);
    XCHK(READ(h,C,65535,2)==ERR);XCHK(READ(h,C,700,65535)==ERR);
    XCHK(READ(h,0,0,0)==0);XCHK(SEEK(h,0,1)==0);XCHK(writes==before);
    XCHK(SEEK(h,sizeof stage,0)==sizeof stage);
    XCHK(WRITE(h,C,500,1)==ERR);XCHK(SEEK(h,0,1)==sizeof stage);XCHK(writes==before);
    XCHK(CLOSE(h)==0);XCHK(CLOSE(h)==ERR && READ(h,C,700,3)==ERR);
    /* Distinct handles + access modes + shared-open rules. */
    str(100,"/WORK/note.TXT");h=OPEN(100,0x40);XCHK(h==6);
    h2=OPEN(0,0x42);XCHK(h2==7);
    XCHK(OPEN(0,0x10)==ERR && CREATE(0,0)==ERR);
    XCHK(SEEK(h,1,0)==1);XCHK(SEEK(h2,0,1)==0);
    XCHK(WRITE(h,C,500,1)==ERR && READ(h2,C,700,2)==2);
    XCHK(CLOSE(h2)==0);
    h2=OPEN(0,0x41);XCHK(h2==8);
    XCHK(READ(h2,C,700,1)==ERR && WRITE(h2,C,500,1)==1);
    XCHK(READ(h,C,700,3)==3 && data[700]=='e');XCHK(CLOSE(h2)==0);XCHK(CLOSE(h)==0);
    h=OPEN(0,0);XCHK(h!=ERR);h2=OPEN(100,0);XCHK(h2!=ERR);
    XCHK(OPEN(0,1)==ERR && OPEN(0,0x42)==ERR);
    XCHK(CLOSE(h)==0 && CLOSE(h2)==0);
    h=OPEN(0,0x31);XCHK(h!=ERR);XCHK(OPEN(100,0x40)==ERR);XCHK(CLOSE(h)==0);
    /* Guest pathname bounds/policies & table full before _lcreat truncate. */
    before=writes;XCHK(CREATE(0,1)==ERR && OPEN(0,3)==ERR && OPEN(0,0x50)==ERR);
    str(100,"D:\\work\\note.txt");XCHK(OPEN(100,0)==ERR);
    str(100,"../../other.txt");XCHK(CREATE(100,0)==ERR);
    str(100,"WORK");XCHK(OPEN(100,0)==ERR);
    str(100,"*/other");XCHK(CREATE(100,0)==ERR);
    data[65535]='x';XCHK(CREATE(65535,0)==ERR);
    XCHK(invoke(85,w16_ptr(0x1234,0),0,0,0)==ERR);
    XCHK(invoke(85,w16_ptr(N,0),0,0,0)==ERR);
    for(i=0;i<W16F_HANDLES;i++){ids[i]=OPEN(0,0x40);XCHK(ids[i]>=5 && ids[i]<ERR);}
    str(150,"new.txt");XCHK(CREATE(150,0)==ERR);XCHK(writes==before);
    for(i=0;i<W16F_HANDLES;i++)XCHK(CLOSE(ids[i])==0);
    XCHK(w31f_stat(&fs,"new.txt",&en)==W31F_ENOENT);
    /* Task owner isolation and teardown. */
    h=OPEN(0,2);XCHK(h!=ERR);
    XCHK(w16_task_switch(&vm,task2)==W16_OK);
    XCHK(READ(h,C,700,1)==ERR && CLOSE(h)==ERR);
    XCHK(OPEN(0,0x40)==ERR);w16_file_close_task(&files,task1);
    h2=OPEN(0,0x40);XCHK(h2!=ERR && h2!=h);
    XCHK(w16_task_switch(&vm,task1)==W16_OK);XCHK(CLOSE(h2)==ERR);
    XCHK(w16_task_drop(&vm,task2)==W16_OK);
    h=OPEN(0,2);XCHK(h!=ERR);XCHK(CLOSE(h)==0);
    h=OPEN(0,2);XCHK(h!=ERR);old=h;
    /* A larger direct FAT file permits short staged reads, refuses large writes.
     * Prepare external fixture only while no live handle targets that file. */
    XCHK(!w31f_put(&fs,"BIG.DAT",data+10000,3000,W31F_CREATE));str(200,"BIG.DAT");
    h2=OPEN(200,2);XCHK(h2!=ERR);
    XCHK(READ(h2,C,10000,3000)==sizeof stage);
    XCHK(READ(h2,C,10000,3000)==3000-sizeof stage);XCHK(READ(h2,C,10000,3000)==0);
    XCHK(SEEK(h2,0,0)==0);XCHK(WRITE(h2,C,500,1)==ERR);
    XCHK(SEEK(h2,1,0)==1);XCHK(WRITE(h2,0,0,0)==0);
    XCHK(w31f_stat(&fs,"BIG.DAT",&en)==0 && en.size==1);XCHK(CLOSE(h2)==0);
    /* Inject FAT read failure while staged (after stat and chain validation).
     * Verify no partial guest writes or position advancement. */
    str(200,"WORK/LONG.DAT");h2=CREATE(200,0);XCHK(h2!=ERR);
    for(i=0;i<1100;i++)data[2000+i]=(uint8_t)(i*19u+7u);
    XCHK(WRITE(h2,C,2000,1100)==1100 && SEEK(h2,0,0)==0);
    XCHK(w31f_stat(&fs,"WORK/LONG.DAT",&en)==0);
    /* Locate its second cluster independently via the packed FAT12 entry. */
    fat_offset=512+en.cluster+en.cluster/2;
    next_cluster=(unsigned)disk[fat_offset]|((unsigned)disk[fat_offset+1]<<8);
    next_cluster=en.cluster&1u?next_cluster>>4:next_cluster&4095;
    XCHK(next_cluster>=2 && next_cluster<0xff0);
    failsec=(int)(fs.data_start+(next_cluster-2u)*fs.spc);
    data[4000]=0x7e;data[5000]=0x8e;XCHK(READ(h2,C,4000,1100)==ERR);
    XCHK(data[4000]==0x7e && data[5000]==0x8e);XCHK(SEEK(h2,0,1)==0);failsec=-1;
    XCHK(READ(h2,C,4000,1100)==1100 && same(data+4000,data+2000,1100));XCHK(CLOSE(h2)==0);
    /* Rebind private staging accidentally: late binding doesn't let a guest
     * use native scratch as its FAT transfer buffer. */
    tmp=w16_seg_bind(&vm,stage,sizeof stage,3);XCHK(tmp);
    XCHK(READ(h,tmp,0,1)==ERR && WRITE(h,tmp,0,1)==ERR);XCHK(w16_seg_unbind(&vm,tmp)==W16_OK);
    XCHK(SEEK(h,0,0)==0);XCHK(w31f_check(&fs)==0);
    before=writes;wr16(stack+8,65535);wr16(stack+10,X);
    reg.ss=S;reg.sp=8;reg.ds=C;reg.ax=0x99;
    XCHK(w16_dispatch_ord(&vm,&reg,vm.kernel,81)==W16_E_RETURN && reg.sp==8 && writes==before);
    XCHK(CLOSE(h)==0);
    /* Readonly on disk and media. FAT root contains WORK and BIG.DAT. */
    XCHK(w31f_stat(&fs,"BIG.DAT",&en)==0);disk[19*512+32+11]|=1;
    str(200,"BIG.DAT");XCHK(OPEN(200,2)==ERR);
    h=OPEN(200,0);XCHK(h!=ERR && WRITE(h,C,500,1)==ERR);XCHK(CLOSE(h)==0);
    h=OPEN(0,2);XCHK(h!=ERR);
    XCHK(w31f_read(&fs,"WORK/NOTE.TXT",0,data+12000,17,&got)==0 && got==17);
    /* Backend failed before directory publication; API reports error and position
     * stays unchanged. Underlying FAT latches read-only after write failure. */
    failwrite=1;XCHK(WRITE(h,C,500,1)==ERR && SEEK(h,0,1)==0);
    failwrite=0;XCHK(CLOSE(h)==0);
    dev.write=0;XCHK(w31f_mount(&fs,&dev,-1)==0);
    XCHK(OPEN(0,2)==ERR);h=OPEN(0,0);XCHK(h!=ERR);
    XCHK(READ(h,C,1000,17)==17 && same(data+1000,data+12000,17));XCHK(CLOSE(h)==0);
    XCHK(CREATE(150,0)==ERR);XCHK(!oob && old>=5);
    /* A readonly C: mount cannot allocate new files. Re-mount writable and
     * simulate the last non-sentinel ID on a drained handle table. */
    dev.write=wr;XCHK(w31f_mount(&fs,&dev,-1)==0);
    files.next=65534u;h=OPEN(0,0x40);XCHK(h==65534u && CLOSE(h)==0);
    before=writes;XCHK(OPEN(0,0)==ERR && CREATE(150,0)==ERR && writes==before);
    XCHK(w16_file_detach(&files)==W16_OK && !files.installed);
    XCHK(w16_export_resolve(&vm,vm.kernel,"_lopen",0,&tmp)==W16_E_UNSUPPORTED);
    return 0;
}
