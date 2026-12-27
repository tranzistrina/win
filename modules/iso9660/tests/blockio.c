#include "iso_blockio.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static unsigned checks, calls, error;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"EFI block adapter line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static uint8_t medium[64*ISO_BLOCK],out[ISO_BLOCK];
static uint64_t fake(iso_efi_blockio*b,uint32_t id,uint64_t lba,size_t n,void*buf){
    iso_efi_media *m=b->media; ++calls;
    CHECK(id==7 && m->block_size && lba<=m->last_block);
    CHECK((uint64_t)n<=(m->last_block-lba+1)*m->block_size && n%m->block_size==0);
    CHECK(!m->io_align || (uintptr_t)buf%m->io_align==0);
    if(error)return 0x8000000000000007ULL;
    memcpy(buf,medium+lba*m->block_size,n);return 0;
}
int main(void){
    for(size_t i=0;i<sizeof medium;++i) medium[i]=(uint8_t)(i/ISO_BLOCK*17u+i%1021u);
    iso_efi_reader r;
    iso_efi_media m={0};m.media_id=7;m.present=1;m.read_only=1;
    iso_efi_blockio b={0,&m,0,fake};
    const uint32_t sizes[]={512,1024,2048,4096},aligns[]={0,1,2,64,512,4096},lbas[]={0,1,2,63};
    for(size_t s=0;s<sizeof sizes/sizeof *sizes;s++) for(size_t a=0;a<sizeof aligns/sizeof *aligns;a++){
        m.block_size=sizes[s];m.io_align=aligns[a];m.last_block=sizeof medium/sizes[s]-1;
        CHECK(iso_efi_bind(&r,&b)==ISO_OK && r.sectors==64);
        for(size_t l=0;l<sizeof lbas/sizeof *lbas;l++){
            CHECK(!iso_efi_sector(&r,lbas[l],out));
            CHECK(!memcmp(out,medium+lbas[l]*ISO_BLOCK,sizeof out));
        }
    }
    unsigned good=calls;
    CHECK(iso_efi_sector(&r,64,out)==1 && calls==good);
    CHECK(iso_efi_sector(&r,UINT32_MAX,out)==1 && calls==good);
    m.media_id++;CHECK(iso_efi_sector(&r,0,out)==1 && calls==good);m.media_id--;
    m.io_align=1;CHECK(iso_efi_sector(&r,0,out)==1 && calls==good);m.io_align=4096;
    m.block_size=512;CHECK(iso_efi_sector(&r,0,out)==1 && calls==good);m.block_size=4096;
    m.last_block++;CHECK(iso_efi_sector(&r,0,out)==1 && calls==good);m.last_block--;
    m.logical_partition=1;CHECK(iso_efi_sector(&r,0,out)==1 && calls==good);m.logical_partition=0;
    m.read_only=0;CHECK(iso_efi_sector(&r,0,out)==1 && calls==good);m.read_only=1;
    m.present=0;CHECK(iso_efi_sector(&r,0,out)==1 && calls==good);m.present=1;
    memset(out,99,sizeof out);error=1;CHECK(iso_efi_sector(&r,0,out)==1 && calls==good+1);
    for(size_t i=0;i<sizeof out;++i)if(out[i]!=99)return 1;
    error=0;
    m.logical_partition=1;CHECK(iso_efi_bind(&r,&b)==ISO_UNSUPPORTED && !r.protocol);m.logical_partition=0;
    m.read_only=0;CHECK(iso_efi_bind(&r,&b)==ISO_UNSUPPORTED);m.read_only=1;
    m.present=0;CHECK(iso_efi_bind(&r,&b)==ISO_IO);m.present=1;
    m.io_align=3;CHECK(iso_efi_bind(&r,&b)==ISO_UNSUPPORTED);
    m.io_align=8192;CHECK(iso_efi_bind(&r,&b)==ISO_UNSUPPORTED);m.io_align=1;
    m.block_size=1000;CHECK(iso_efi_bind(&r,&b)==ISO_UNSUPPORTED);
    m.block_size=512;m.last_block=UINT64_MAX;CHECK(iso_efi_bind(&r,&b)==ISO_RANGE);
    m.last_block=72;CHECK(iso_efi_bind(&r,&b)==ISO_RANGE); /* incomplete logical sector */
    m.last_block=67;CHECK(iso_efi_bind(&r,&b)==ISO_RANGE); /* fewer than 18 logical blocks */
    b.media=NULL;CHECK(iso_efi_bind(&r,&b)==ISO_ARGUMENT);
    CHECK(iso_efi_bind(NULL,&b)==ISO_ARGUMENT && iso_efi_sector(NULL,0,out)==1);
    printf("EFI block adapter: %u checks, %u successful reads, 4 block sizes and 6 alignments; medium changes rejected\n",checks,good);
    return 0;
}
