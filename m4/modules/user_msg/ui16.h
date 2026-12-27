#ifndef INH_UI16_H
#define INH_UI16_H
#include "../ne/ne.h"
#include <stdbool.h>
#define UI_MENUS 8u
#define UI_ITEMS 32u
#define UI_DIALOG_CONTROLS 16u
#define UI_ACCELS 32u
typedef struct {uint16_t id,flags; char group[24], text[64];} ui_item;
typedef struct {uint16_t handle,owner; bool system;unsigned count;ui_item items[UI_ITEMS];} ui_menu;
typedef struct {uint16_t id,kind; int16_t x,y,w,h;uint32_t style; char text[96];} ui_control;
typedef struct {
    bool active,done,box;
    uint16_t hwnd,owner,result,ds;
    uint32_t proc;unsigned depth,n;
    int16_t w,h;char title[96],text[160];ui_control item[UI_DIALOG_CONTROLS];
} ui_dialog;
typedef struct {uint8_t flags;uint16_t key,id;} ui_accel;
bool ui_menu_parse(ui_menu *,ne_view);
bool ui_dialog_parse(ui_dialog *,ne_view);
bool ui_accel_parse(ui_accel *,unsigned *,ne_view);
#endif
