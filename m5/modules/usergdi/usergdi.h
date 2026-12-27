#ifndef INH_USERGDI_H
#define INH_USERGDI_H
#include "../window/wm.h"
#include "../win16/win16.h"
#define UG_WINDOWS 64u
#define UG_DCS 32u
#define UG_TITLE_MAX 255u
#define UG_TEXT_MAX 255u
#define UG_COLOR_INVALID UINT32_C(0xffffffff)
/* One trusted host, one VM lifetime, one native wm_state lifetime. Never modify
 * pool fields directly or reinitialize this state while guest handles survive. */
typedef struct {
    uint16_t id;
    wm_handle native;
    char title[UG_TITLE_MAX+1u];
} ug_window;
typedef struct {
    uint16_t id,hwnd;
    wm_surface target;         /* caller-owned packed 0x00RRGGBB RAM pixels */
    uint32_t pen,brush,text;    /* same packed native format */
    int32_t x,y;
} ug_dc;
typedef struct { uint16_t task,code; } ug_quit;
typedef struct {
    wm_state *wm;
    w16_vm *vm;
    uint16_t user,gdi;
    uint32_t next_id,ticks;
    wm_glyph_fn glyph;
    void *font;
    ug_window windows[UG_WINDOWS];
    ug_dc dc[UG_DCS];
    ug_quit quit[W16_MAX_TASKS];
} ug_state;

/* Install registered USER/GDI imports atomically, minus MessageBox. The caller
 * adds named USER and GDI modules to w16_vm first. No CreateWindow/GetDC hooks
 * yet: a trusted loader/application host explicitly binds these resources. */
bool ug_init(ug_state *,w16_vm *,wm_state *);
w16_err ug_install(ug_state *,uint16_t user_module,uint16_t gdi_module);
void ug_set_ticks(ug_state *,uint32_t uptime_ms); /* platform's wrapping clock */
void ug_set_font(ug_state *,wm_glyph_fn,void *);
uint16_t ug_bind_window(ug_state *,wm_handle);
wm_handle ug_native_window(ug_state *,uint16_t hwnd);
const char *ug_title(ug_state *,uint16_t hwnd); /* borrowed until next call; NULL on invalid */
bool ug_unbind_window(ug_state *,uint16_t);    /* forget only; not native destruction */
uint16_t ug_bind_dc(ug_state *,uint16_t hwnd,const wm_surface *); /* hwnd=0 for memory DC */
bool ug_release_dc(ug_state *,uint16_t hdc);
/* Move/resize a window and its sole backing DC using the reserved capacity.
   Keeps overlap pixels and fills new exposed pixels. No allocation. */
bool ug_move_resize(ug_state *,uint16_t hwnd,wm_rect bounds,uint32_t fill);
bool ug_clear_dc(ug_state *,uint16_t hdc,uint32_t rgb);
bool ug_dc_colors(ug_state *,uint16_t hdc,uint32_t pen,uint32_t brush,uint32_t text); /* 0x00RRGGBB */
bool ug_take_quit(ug_state *,uint16_t task,uint16_t *exit_code); /* one per task; last wins */
void ug_paint(void *ug,wm_handle,const wm_info *,wm_canvas *); /* compose backing surfaces */
#endif
