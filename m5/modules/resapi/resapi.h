#ifndef INHDESK_RESAPI_H
#define INHDESK_RESAPI_H
#include "../win16/win16.h"
#include "../ne/ne.h"
/* Original native resource adapter, independent of OS, libc and interpreter. */
#define RES_MAX_MODULES 24u
#define RES_MAX_RECORDS 96u
#define RES_NAME_MAX 255u
typedef struct { uint16_t module; const ne_image *image; } res_module;
typedef struct {
    uint16_t module,info,data,selector,refs;
    uint32_t offset;
    ne_resource resource;
} res_record;
typedef struct {
    w16_vm *vm;
    uint8_t *pool;
    uint32_t capacity,next_token;
    w16_err error;
    uint8_t installed;
    res_module module[RES_MAX_MODULES];
    res_record record[RES_MAX_RECORDS];
} resapi;
w16_err res_init(resapi *,w16_vm *,uint8_t *pool,uint32_t capacity);
w16_err res_install(resapi *);
w16_err res_uninstall(resapi *);
w16_err res_register(resapi *,w16_handle module,const ne_image *);
w16_err res_unregister(resapi *,w16_handle module);
w16_err res_error(const resapi *);
/* API failure sentinels match Win16; res_error distinguishes failure from zero value. */
w16_handle res_find(resapi *,w16_handle module,w16_far name,w16_far type);
w16_handle res_load(resapi *,w16_handle module,w16_handle info);
w16_far res_lock(resapi *,w16_handle data);
uint16_t res_free(resapi *,w16_handle data); /* 0 success, nonzero failure */
uint32_t res_size(resapi *,w16_handle module,w16_handle info);
#endif
