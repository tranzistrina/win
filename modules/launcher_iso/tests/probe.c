#include "launcher_iso.h"
static app_process process;
static uint8_t arena[4096],heap[65536],image[2048];
static iso_fs volume;
static launch_iso adapter;
static launch_context launcher;
int iso_ne_probe(iso_sector_reader reader,void *ctx,uint32_t blocks){
    if(iso_mount(&volume,reader,ctx,blocks)!=ISO_OK)return 1;
    if(app_init(&process,arena,sizeof arena,heap,sizeof heap)!=APP_OK)return 2;
    launch_fs f=launch_iso_source(&adapter,&volume);
    if(launch_init(&launcher,&process,&f,image,sizeof image)!=LAUNCH_OK)return 3;
    launch_entry list[4];size_t n,t;
    if(launch_list(&launcher,"/APPS",list,4,&n,&t)!=LAUNCH_OK||n!=1||t!=1||list[0].size!=539)return 4;
    if(launch_open(&launcher,"/APPS/NOFILE.EXE",0)!=LAUNCH_E_NOTFOUND)return 5;
    if(launch_open(&launcher,"/APPS/../PROBE.EXE",0)!=LAUNCH_E_PATH)return 6;
    if(launch_open(&launcher,"/apps/probe.exe",0)!=LAUNCH_OK)return 7;
    app_status s=APP_BUDGET;
    for(unsigned q=0;q<16&&s==APP_BUDGET;q++){uint32_t used=0;s=launch_step(&launcher,2,&used);if(used>2)return 8;}
    if(s!=APP_STOP||process.state!=APP_EXITED||process.exit_code||process.api_calls!=1||process.instructions!=6)return 9;
    const uint8_t *dg=process.maps[1].bytes;
    uint32_t version=(uint32_t)dg[0]|((uint32_t)dg[1]<<8)|((uint32_t)dg[2]<<16)|((uint32_t)dg[3]<<24);
    if(version!=w16_version(&process.vm))return 10;
    if(launch_close(&launcher)!=LAUNCH_OK||process.state!=APP_EMPTY)return 11;
    for(size_t i=0;i<sizeof image;i++)if(image[i])return 12;
    return 0;
}
