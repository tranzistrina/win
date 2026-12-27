#ifndef INH_HID_REPORT_H
#define INH_HID_REPORT_H
#include "hid.h"
#define HR_IDS 8u
#define HR_MAX_REPORT 64u
typedef struct{
 uint16_t bit;uint8_t width;bool relative;
 int64_t minimum,maximum;
} hr_field;
typedef struct{
 uint8_t id;uint16_t bits;
 hr_field x,y,button[3];
} hr_id;
typedef struct{
 bool numbered;unsigned count;hr_id ids[HR_IDS];
} hr_mouse;
enum hr_result { HR_OK, HR_BAD, HR_UNSUPPORTED, HR_LIMIT, HR_NO_POINTER };
/* Parse only Generic Desktop Mouse applications. Offset/size accounting includes
   all Input items; report ID byte excluded from offsets. Long items unsupported.
   Failure never publishes a partially interpreted descriptor. */
enum hr_result hr_parse(hr_mouse *,const uint8_t*,size_t len,unsigned max_packet);
/* Decode to logical desktop coordinates, independent of raw HID scale/sign.
   A malformed report must leave queue/state unchanged; retry HID_FULL exactly. */
typedef struct {int32_t x,y;uint8_t mask,buttons;bool motion,absolute;} hr_update;
/* Decode a report without modifying state; absolute coordinates scale to
   the supplied full-surface maxima, relative ones to logical cursor bounds. */
enum hid_status hr_read(const hr_mouse*,const hid_state*,const uint8_t*,size_t,int32_t absmax_x,int32_t absmax_y,hr_update*);
enum hid_status hr_feed(const hr_mouse*,hid_state*,const uint8_t*,size_t len);
typedef struct {uint8_t config,iface,address,interval,subclass,proto;uint16_t max_packet,report_length;} hr_pipe;
/* Up to two distinct HID report interfaces/interrupt IN endpoints. */
#define HR_PIPES 2u
unsigned hr_find_pipes(const uint8_t*,size_t,hr_pipe out[HR_PIPES]);
bool hr_find_pipe(const uint8_t*,size_t n,hr_pipe*);
#endif
