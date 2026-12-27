#ifndef INH_WM_H
#define INH_WM_H
/*
 * Native window/raster ABI. This is not a binary Win16 interface.
 * Rectangles use half-open edges [l,r) x [t,b). All storage belongs to caller.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WM_MAX_WINDOWS 64u
#define WM_QUEUE_CAPACITY 128u
#define WM_MAX_DIM 32767
typedef uint32_t wm_handle;
#define WM_DESKTOP ((wm_handle)0)
typedef struct { int32_t l,t,r,b; } wm_rect;
typedef struct {
    uint32_t *pixels;
    size_t words, stride;        /* capacity & row pitch, in uint32_t pixels */
    int32_t w,h;
} wm_surface;
typedef struct {
    wm_surface s;
    wm_rect clip;               /* absolute surface coordinates */
    int32_t ox,oy;              /* origin for local drawing coordinates */
} wm_canvas;
typedef struct {
    uint32_t rows[32];          /* bit 0 is the leftmost ink pixel */
    uint8_t w,h,advance;
} wm_glyph;
typedef bool (*wm_glyph_fn)(void *,uint32_t,wm_glyph *);

bool wm_surface_valid(const wm_surface *);
bool wm_canvas_for(wm_canvas *,const wm_surface *);
void wm_clip(wm_canvas *,wm_rect local); /* shrink clip; copy the canvas for save/restore */
void wm_pixel(wm_canvas *,int32_t x,int32_t y,uint32_t color);
void wm_fill(wm_canvas *,wm_rect local,uint32_t color);
void wm_frame(wm_canvas *,wm_rect local,uint32_t color);
void wm_line(wm_canvas *,int32_t x0,int32_t y0,int32_t x1,int32_t y1,uint32_t);
bool wm_blit(wm_canvas *,int32_t x,int32_t y,const wm_surface *src,wm_rect sr);
void wm_text(wm_canvas *,int32_t x,int32_t y,const uint32_t *codepoints,size_t,
             wm_glyph_fn,void *font,uint32_t color);

typedef enum {
    WM_OK=0, WM_INVALID, WM_NO_TARGET, WM_FULL, WM_BUSY, WM_EMPTY
} wm_status;
enum { WM_VISIBLE=1u, WM_FOCUSABLE=2u };
typedef enum {
    WM_EV_USER=1, WM_EV_FOCUS_OUT, WM_EV_FOCUS_IN, WM_EV_KEY_DOWN,
    WM_EV_KEY_UP, WM_EV_TEXT, WM_EV_POINTER_MOVE, WM_EV_BUTTON_DOWN,
    WM_EV_BUTTON_UP, WM_EV_REPAINT
} wm_event;
typedef struct {
    wm_event kind;
    wm_handle target;
    int32_t x,y;                /* pointer only: target-local or desktop coordinates */
    uint32_t a,b;               /* key/button/codepoint/user value; mods/second value */
} wm_message;
typedef struct {
    wm_handle parent;
    wm_rect bounds;             /* relative to parent */
    uint32_t color,flags,tag;    /* application-defined tag, never interpreted */
} wm_info;
/* Private implementation fields are exposed only for static allocation; do not mutate them. */
typedef struct {
    wm_info info;
    uint32_t generation;
    bool live;
} wm_slot;
typedef struct {
    wm_surface surface;
    wm_slot slots[WM_MAX_WINDOWS];
    uint8_t order[WM_MAX_WINDOWS];  /* parent precedes contiguous subtree */
    size_t count;
    wm_message queue[WM_QUEUE_CAPACITY];
    size_t qhead,qcount;
    wm_handle focus,capture;
    wm_rect dirty;
    uint32_t desktop_color,rejections;
    bool painting,announced;
} wm_state;

wm_status wm_init(wm_state *,const wm_surface *,uint32_t desktop_color);
wm_status wm_create(wm_state *,const wm_info *,wm_handle *out);
wm_status wm_destroy(wm_state *,wm_handle);
wm_status wm_set_bounds(wm_state *,wm_handle,wm_rect);
wm_status wm_show(wm_state *,wm_handle,bool);
wm_status wm_set_color(wm_state *,wm_handle,uint32_t); /* desktop accepted */
wm_status wm_raise(wm_state *,wm_handle);
wm_status wm_lower(wm_state *,wm_handle);
wm_status wm_query(const wm_state *,wm_handle,wm_info *);
wm_status wm_screen_bounds(const wm_state *,wm_handle,wm_rect *absolute,wm_rect *visible);
wm_handle wm_at(const wm_state *,int32_t x,int32_t y);
wm_handle wm_order_at(const wm_state *,size_t bottom_to_top_index);
wm_status wm_set_focus(wm_state *,wm_handle); /* desktop = clear */
wm_status wm_set_capture(wm_state *,wm_handle); /* desktop = release */
wm_handle wm_get_focus(const wm_state *);
wm_handle wm_get_capture(const wm_state *);
wm_status wm_post(wm_state *,wm_handle,uint32_t value,uint32_t extra);
wm_status wm_poll(wm_state *,wm_message *);
size_t wm_pending(const wm_state *);        /* FIFO only, excludes deferred repaint */
uint32_t wm_rejected(const wm_state *);     /* saturated count of lost admission attempts */
wm_status wm_input_key(wm_state *,bool down,uint32_t key,uint32_t mods);
wm_status wm_input_text(wm_state *,uint32_t unicode_scalar,uint32_t mods);
wm_status wm_input_pointer(wm_state *,wm_event,int32_t screen_x,int32_t screen_y,
                           uint32_t button,uint32_t mods);
wm_status wm_invalidate(wm_state *,wm_handle,const wm_rect *local); /* NULL = whole client */
bool wm_damage(const wm_state *,wm_rect *out); /* absolute surface rectangle */
typedef void (*wm_painter)(void *,wm_handle,const wm_info *,wm_canvas *);
wm_status wm_render(wm_state *,wm_painter,void *user);
#ifdef INH_LOCAL_ASSETS
typedef void (*wm_background)(void*,wm_canvas*);
wm_status wm_render_with_background(wm_state*,wm_painter,void*,wm_background);
#endif

#endif
