/* This adapter is freestanding and cannot see any OS disk. The caller owns an
 * existing, formatted FAT12/FAT16 image and its lifetime. */
#include "w31fat_ram.h"

static int ram_read(void *ctx,uint64_t lba,uint8_t dst[512]){
    struct w31f_ram *r=ctx;size_t i;const uint8_t *src;
    if(lba>=r->sectors || lba>SIZE_MAX/512)return -1;
    src=r->image+(size_t)lba*512;
    for(i=0;i<512;i++)dst[i]=src[i];
    return 0;
}
static int ram_write(void *ctx,uint64_t lba,const uint8_t src[512]){
    struct w31f_ram *r=ctx;size_t i;uint8_t *dst;
    if(lba>=r->sectors || lba>SIZE_MAX/512)return -1;
    dst=r->image+(size_t)lba*512;
    for(i=0;i<512;i++)dst[i]=src[i];
    return 0;
}
int w31f_ram_mount(w31f_volume *volume,struct w31f_ram *ram,
                   uint8_t *image,size_t bytes,int partition,int writable){
    w31f_dev dev;
    if(!ram || !image || !bytes || bytes%512)return W31F_EINVAL;
    ram->image=image;ram->sectors=bytes/512;
    dev.ctx=ram;dev.sectors=ram->sectors;dev.read=ram_read;
    dev.write=writable?ram_write:0;dev.sync=0;dev.timestamp=0;
    return w31f_mount(volume,&dev,partition);
}
