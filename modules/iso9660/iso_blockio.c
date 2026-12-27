#include "iso_blockio.h"
_Static_assert(sizeof(void*)==8 && sizeof(size_t)==8, "EFI AA64 ABI");
_Static_assert(offsetof(iso_efi_media,block_size)==12 && offsetof(iso_efi_media,last_block)==24,"EFI_BLOCK_IO_MEDIA ABI");
_Static_assert(offsetof(iso_efi_blockio,read_blocks)==24,"EFI_BLOCK_IO_PROTOCOL ABI");
iso_status iso_efi_bind(iso_efi_reader *r,iso_efi_blockio *b){
    if (!r) return ISO_ARGUMENT;
    r->protocol=NULL; r->sectors=0;
    if (!b || !b->media || !b->read_blocks) return ISO_ARGUMENT;
    iso_efi_media *m=b->media;
    if (!m->present) return ISO_IO;
    if (!m->read_only || m->logical_partition) return ISO_UNSUPPORTED;
    uint32_t bs=m->block_size, align=m->io_align;
    if ((bs!=512 && bs!=1024 && bs!=2048 && bs!=4096) ||
        align>4096 || (align && (align&(align-1)))) return ISO_UNSUPPORTED;
    /* Check before adding to LastBlock or multiplying. */
    uint64_t maxblocks=((uint64_t)UINT32_MAX*ISO_BLOCK)/bs;
    if (m->last_block>=maxblocks) return ISO_RANGE;
    uint64_t bytes=(m->last_block+1)*bs;
    if (bytes%ISO_BLOCK || bytes/ISO_BLOCK<18) return ISO_RANGE;
    r->media_id=m->media_id; r->io_align=align; r->block_size=bs;
    r->last_block=m->last_block; r->sectors=(uint32_t)(bytes/ISO_BLOCK);
    if(!align) align=1;
    uintptr_t slack=((uintptr_t)0-(uintptr_t)r->scratch)&(uintptr_t)(align-1);
    r->aligned=r->scratch+slack; r->protocol=b;
    return ISO_OK;
}
int iso_efi_sector(void *ctx,uint32_t lba,uint8_t out[ISO_BLOCK]){
    iso_efi_reader *r=ctx;
    if (!r || !r->protocol || !out || lba>=r->sectors) return 1;
    iso_efi_media *m=r->protocol->media;
    if (!m || !m->present || !m->read_only || m->logical_partition ||
        m->media_id!=r->media_id || m->block_size!=r->block_size ||
        m->last_block!=r->last_block || m->io_align!=r->io_align) return 1;
    uint64_t byte=(uint64_t)lba*ISO_BLOCK;
    uint64_t phys=byte/r->block_size;
    size_t off=(size_t)(byte%r->block_size);
    size_t len=r->block_size>ISO_BLOCK ? r->block_size : ISO_BLOCK;
    if(r->protocol->read_blocks(r->protocol,r->media_id,phys,len,r->aligned)!=0) return 1;
    for(size_t i=0;i<ISO_BLOCK;++i) out[i]=r->aligned[off+i];
    return 0;
}
