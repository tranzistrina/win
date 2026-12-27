/* Original synthetic data, not a Windows resource dump. */
#ifndef TEST_ASSET_CONSUMER_H
#define TEST_ASSET_CONSUMER_H
#include <stdint.h>
#define INH_PRIVATE_ASSETS_ENABLED 1
typedef struct { uint16_t w,h,hotx,hoty; const uint32_t *xor_rgb; const uint8_t *and_mask; uint32_t count; } inh_asset_image;
typedef struct { uint8_t w,h,advance; uint32_t rows[32]; } inh_asset_glyph;
static const uint32_t mock_pixels[]={0xff00ff,0,0xffffff,0x1144ee,0x22ff99,0x123456};
static const uint8_t mock_mask[]={0,1,1,0,0,0};
static const uint8_t invalid_mask[]={0,1,2,0,0,0};
static const inh_asset_image mock_image={3,2,1,1,mock_pixels,mock_mask,6};
static const inh_asset_image mock_bad_count={3,2,0,0,mock_pixels,mock_mask,1};
static const inh_asset_image mock_bad_mask={3,2,0,0,mock_pixels,invalid_mask,6};
static const inh_asset_image mock_bad_hot={3,2,3,0,mock_pixels,mock_mask,6};
static const inh_asset_image mock_bad_size={1024,1024,0,0,mock_pixels,mock_mask,6};
static inline int same_slot(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static inline const inh_asset_image *inh_asset_find_image(const char*slot){
    if(same_slot(slot,"TEST")||same_slot(slot,"CURSOR_ARROW")||same_slot(slot,"DESKTOP_BITMAP"))return &mock_image;
    if(same_slot(slot,"COUNT"))return &mock_bad_count;
    if(same_slot(slot,"MASK"))return &mock_bad_mask;
    if(same_slot(slot,"HOT"))return &mock_bad_hot;
    if(same_slot(slot,"SIZE"))return &mock_bad_size;
    return 0;
}
static inline int inh_asset_find_glyph(const char*slot,unsigned code,inh_asset_glyph*out){
    if(!same_slot(slot,"SHELL_FONT"))return 0;
    if(code=='A'){*out=(inh_asset_glyph){4,4,5,{9,6,6,9}};return 1;}
    if(code=='B'){*out=(inh_asset_glyph){2,1,2,{0x100}};return 1;}
    return 0;
}
#endif
