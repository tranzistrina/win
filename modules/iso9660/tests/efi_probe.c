/* CD-only UEFI test program. This does not start the inh Desk GUI or change
   any host disk. Printing and returning to firmware are the only side effects. */
#include "efi.h"
#include "iso_blockio.h"
#include "probe.h"
static iso_efi_reader reader;
typedef status (*locate_fn)(u32,const guid*,void*,usize*,handle**);
static const guid blockio={0x964e5b21u,0x6459,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
static void say(system_table *st,const char *s){
    u16 w[160];unsigned i=0;
    while(s[i] && i<sizeof w/sizeof *w-3){w[i]=(u16)(unsigned char)s[i];++i;}
    w[i++]='\r'; w[i++]='\n'; w[i]=0;st->out->puts(st->out,w);
}
status efi_main(handle image,system_table *st){
    (void)image;
    if(!st || !st->bs || !st->out)return ERR(2);
    locate_fn locate;__builtin_memcpy(&locate,&st->bs->locate_buffer,sizeof locate);
    usize count=0;handle *handles=NULL;
    if(EFI_ERROR(locate(2,&blockio,NULL,&count,&handles))){say(st,"ISO-EFI FAIL: no Block I/O");return ERR(14);}
    int found=0;
    for(usize i=0;i<count && i<64;++i){
        iso_efi_blockio *b=NULL;
        if(EFI_ERROR(st->bs->handle_protocol(handles[i],&blockio,(void**)&b)) ||
           iso_efi_bind(&reader,b)!=ISO_OK)continue;
        /* Test VM exposes one selected read-only optical device. */
        int code=iso_ne_probe(iso_efi_sector,&reader,reader.sectors);
        if(code==0){found=1;break;}
    }
    st->bs->free(handles);
    if(!found){say(st,"ISO-EFI FAIL: original NE was not loaded from the expected optical image");return ERR(14);}
    say(st,"ISO-EFI PASS: CD Block I/O -> APPS/PROBE.EXE -> KERNEL.GetVersion -> exit 0");
    return 0;
}
