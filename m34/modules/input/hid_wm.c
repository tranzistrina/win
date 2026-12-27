#include "hid_wm.h"
wm_status hid_wm_one(hid_state*s,wm_state*w){
    if(!s||!w)return WM_INVALID;
    const hid_event*e=hid_peek(s);if(!e)return WM_EMPTY;
    wm_status r;
    switch(e->kind){
        case HID_KEY_UP: case HID_KEY_DOWN:
            /* Native WM's key field is raw USB usage; translate at Win16 USER boundary. */
            r=wm_input_key(w,e->kind==HID_KEY_DOWN,e->usage,e->mods);break;
        case HID_CHAR:r=wm_input_text(w,e->ch,e->mods);break;
        case HID_MOVE: case HID_BUTTON_UP: case HID_BUTTON_DOWN:
            r=wm_input_pointer(w,e->kind==HID_MOVE?WM_EV_POINTER_MOVE:e->kind==HID_BUTTON_UP?
                WM_EV_BUTTON_UP:WM_EV_BUTTON_DOWN,e->x,e->y,e->button,e->mods);break;
        default:return WM_INVALID;
    }
    if(r==WM_OK||r==WM_NO_TARGET)hid_pop(s);
    return r;
}
