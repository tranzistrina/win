#ifndef M4_MOUSE_PROBE_H
#define M4_MOUSE_PROBE_H
#include "hid.h"
#include "hid_report.h"
typedef struct{
 bool found,active,report;
 unsigned port,slot,ep_id,iface,ep,interval,max_packet;
 uint16_t vid,pid;
 unsigned descriptor_length,parser_result,received,result,raw_length;
 uint8_t descriptor[128],raw[64];
 unsigned config_length,config_flags,stage;uint8_t config[256];
 unsigned candidates,selected;hr_pipe candidate[HR_PIPES];unsigned candidate_result[HR_PIPES];uint8_t candidate_desc[HR_PIPES][128];
 uint32_t reports[HR_PIPES],down[HR_PIPES],up[HR_PIPES],packet_result[HR_PIPES];uint8_t buttons_by[HR_PIPES],packet_len[HR_PIPES],packet[HR_PIPES][64];
 hr_mouse layout;
 int32_t x,y;uint8_t buttons;
} m4_mouse_snapshot;
void m4_get_mouse_snapshot(m4_mouse_snapshot*);
int m4_mouse_probe(void);
#endif
