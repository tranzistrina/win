#ifndef INH_HID_WM_H
#define INH_HID_WM_H
#include "hid.h"
#include "wm.h"
/* Deliver exactly one buffered event. If WM is BUSY or FULL, event stays queued.
   NO_TARGET consumes an unfocused key/text event (not replayed on next focus).
   A window must retain focus for the sequence if key and text are to share it. */
wm_status hid_wm_one(hid_state *,wm_state *);
#endif
