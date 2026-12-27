/* Minimal bindings for the published UEFI AArch64 ABI; not a firmware implementation. */
#ifndef DESK_EFI_H
#define DESK_EFI_H
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef u64 usize;
typedef u64 status;
typedef void *handle;
typedef void *event;
#define ERR(n) (0x8000000000000000ULL | (n))
#define EFI_ERROR(s) (((s)>>63)!=0)
#define OFF(s,f) __builtin_offsetof(s,f)
typedef struct { u32 a; u16 b,c; u8 d[8]; } guid;
typedef struct { u64 sig; u32 rev, size, crc, zero; } header;
typedef struct { u16 scan, ch; } key;
typedef struct input { void *reset; status (*read)(struct input*,key*); event ready; } input;
typedef struct output { void *reset; status (*puts)(struct output*,const u16*); void *skip[6]; status (*cursor)(struct output*,u8); void *mode; } output;
typedef struct {
 header hdr; void *raise, *restore; status (*alloc_pages)(u32,u32,usize,u64*); void *free_pages; status (*get_map)(usize*,void*,usize*,usize*,u32*);
 status (*alloc)(u32,usize,void**); status (*free)(void*);
 void *create_event,*set_timer; status (*wait)(usize,event*,usize*);
 void *signal,*close,*check,*install,*reinstall,*uninstall;
 status (*handle_protocol)(handle,const guid*,void**);
 void *reserved,*register_notify,*locate_handle,*locate_path,*install_table,*load_image,*start_image,*exit_image,*unload_image; status (*exit_bs)(handle,usize); void *monotonic,*stall;
 status (*watchdog)(usize,u64,usize,u16*);
 void *connect,*disconnect,*open_proto,*close_proto,*info_proto,*protos_per_handle,*locate_buffer;
 status (*locate)(const guid*,void*,void**);
} boot;
typedef struct { header hdr; void *t[10]; void (*reset)(u32,status,usize,void*); } runtime;
typedef struct {
 header hdr; u16 *vendor; u32 fw_rev; handle in_h; input *in;
 handle out_h; output *out; handle err_h; output *err; runtime *rt; boot *bs;
 usize tables; void *table;
} system_table;
typedef struct { u32 version,w,h,format,mask[4],pitch; } mode_info;
typedef struct { u32 count,current; mode_info*info; usize info_sz; u64 fb; usize fb_size; } gfx_mode;
typedef struct gop {
 status (*query)(struct gop*,u32,usize*,mode_info**);
 status (*set)(struct gop*,u32);
 status (*blt)(struct gop*,void*,u32,usize,usize,usize,usize,usize,usize,usize);
 gfx_mode *mode;
} gop;
_Static_assert(sizeof(void*)==8 && sizeof(u16)==2 && sizeof(u32)==4, "AArch64 ABI");
_Static_assert(OFF(boot,watchdog)==256 && OFF(boot,locate)==320 && OFF(boot,wait)==96,"UEFI boot ABI");
_Static_assert(OFF(system_table,bs)==96 && OFF(runtime,reset)==104 && OFF(output,cursor)==64,"UEFI table ABI");
#endif
