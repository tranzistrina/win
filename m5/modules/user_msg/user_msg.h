#ifndef INHDESK_USER_MSG_H
#define INHDESK_USER_MSG_H
/* Per-application USER16 message pump; all storage owned by the caller.
   Never call plain app_run() on a process with this adapter installed. */
#include "../app/app.h"
#include "../usergdi/usergdi.h"
#include "ui16.h"
#define UM_CLASSES 12u
#define UM_WINDOWS 24u
#define UM_QUEUE 64u
#define UM_NEST 8u
#define UM_TIMERS 8u
#define UM_CLASS_LEN 32u
#define UM_TITLE_LEN 128u
#define UM_CREATE_BYTES (34u + UM_CLASS_LEN + UM_TITLE_LEN)
enum { UM_CREATE=1, UM_DESTROY=2, UM_PAINT=15, UM_CLOSE=16, UM_QUIT=18,
       UM_NCCREATE=129, UM_NCDESTROY=130, UM_KEYDOWN=256, UM_KEYUP=257, UM_CHAR=258 };
typedef struct { uint16_t hwnd,msg,wp; uint32_t lp,time; int16_t x,y; } um_msg;
typedef struct { char name[UM_CLASS_LEN]; w16_far proc; uint16_t ds,atom,brush; w16_far menu_name; } um_class;
typedef struct {
    uint16_t hwnd,cls,dc,menu,sysmenu,minw,minh; uint32_t style; wm_handle native; int16_t width,height;
    bool creating,dying,dirty,painting,erase; w16_far paintptr;
} um_window;
typedef struct {uint16_t hwnd,id,period;uint32_t due;} um_timer;
typedef struct { uint8_t phase; um_msg msg; } um_call;
typedef struct { x86_cpu resume; um_call call; } um_frame;
typedef struct {
    /* Optional. The host can lend a distinct RAM surface per native window.
       Must not call back into the guest; release invoked exactly once after
       each successful loan. Without this interface BeginPaint has no HDC. */
    bool (*lend)(void *ctx,uint16_t hwnd,int16_t width,int16_t height,wm_surface *surface);
    void (*release)(void *ctx,uint16_t hwnd); void *ctx;
} um_surfaces;
typedef enum { UM_SLICE,UM_WAIT,UM_EXIT,UM_FAULT } um_result;
typedef struct {
    app_process *p; ug_state *ug; um_surfaces surfaces;
    uint16_t user,scratch_sel,gate_sel,info_sel; uint8_t info[UM_NEST][20]; uint8_t gatebyte;
    uint8_t scratch[UM_NEST][UM_CREATE_BYTES]; um_class classes[UM_CLASSES]; um_window wins[UM_WINDOWS];
    um_msg queue[UM_QUEUE]; unsigned count;
    uint8_t key_mods; bool caps_down,caps_on;
    bool quit; uint16_t quitcode;
    bool waiting; w16_far waitptr; uint16_t waithwnd,waitlo,waithi;
    um_frame frames[UM_NEST]; unsigned depth; um_call pending;
    w16_err fault; uint32_t callbacks; bool installed;
    ui_menu menus[UI_MENUS]; uint16_t menu_next;
    ui_accel accel[UI_ACCELS]; unsigned accel_count;
    ui_dialog dialog; um_timer timers[UM_TIMERS];
    w16_proc title_proc; void *title_cookie;
} um_state;
/* From app_services.configure AFTER ug_init + ug_install. um_install replaces
   only that adapter's DestroyWindow and PostQuitMessage hooks. */
w16_err um_install(um_state *,app_process *,ug_state *,um_surfaces);
/* Call in app_services.cleanup before disposing ug/wm, including fault exit. */
void um_cleanup(um_state *);
/* Sole scheduler entry for this task. Budget counts actual guest instructions.
   A blocked task uses zero instructions until a matching message arrives. */
um_result um_run(um_state *,uint32_t budget,uint32_t *used);
bool um_post(um_state *,uint16_t hwnd,uint16_t msg,uint16_t wp,uint32_t lp);
bool um_invalidate(um_state *,uint16_t hwnd);
/* Monotonic wrapping millisecond clock supplied by the kernel/scheduler. */
void um_tick(um_state *,uint32_t ms);
/* Host-initiated geometry change queues WM_MOVE/WM_SIZE, subject to class
   min-track size and backing reservation. Guest MoveWindow is synchronous. */
bool um_move_resize(um_state *,uint16_t hwnd,int16_t x,int16_t y,int16_t width,int16_t height,bool repaint);
const ui_menu *um_window_menu(const um_state *,uint16_t hwnd,bool system);
const ui_dialog *um_active_dialog(const um_state *);
bool um_menu_command(um_state *,uint16_t hwnd,bool system,unsigned index);
bool um_dialog_command(um_state *,uint16_t id);
/* Decode a validated resource-group icon into 16x16 native RGB; transparent pixels use bg. */
bool um_icon(um_state *,uint16_t resource_id,uint32_t bg,uint32_t pixels[256]);
void um_post_quit(um_state *,uint16_t code);
/* Host input: only a resolved target in this application's HWND namespace. */
bool um_key(um_state *,uint16_t hwnd,bool down,uint16_t virtual_key,uint32_t keydata);
#endif
