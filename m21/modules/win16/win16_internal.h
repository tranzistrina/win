#ifndef INHDESK_WIN16_INTERNAL_H
#define INHDESK_WIN16_INTERNAL_H
#include "win16.h"
#define W16I_EXTERNAL 1
#define W16I_GLOBAL 2
int w16i_overlap(const void *,size_t,const void *,size_t);
void w16i_zero(void *,size_t);
void w16i_copy(void *,const void *,size_t);
w16_err w16i_set(w16_vm *,w16_err);
w16_region *w16i_seg(w16_vm *,uint16_t);
w16_module *w16i_mod(w16_vm *,uint16_t);
w16_instance *w16i_ins(w16_vm *,uint16_t);
w16_task *w16i_task(w16_vm *,uint16_t);
int w16i_nameok(const char *);
int w16i_eq(const char *,const char *);
void w16i_namecpy(char *,const char *);
w16_err w16i_span(w16_vm *,w16_far,uint32_t,uint8_t,uint8_t **);
#endif
