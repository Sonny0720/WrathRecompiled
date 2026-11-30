#ifndef NV2A_HW_H
#define NV2A_HW_H
#include "nv2a_vsh_interp.h"
#include "nv2a_combiner.h"
#include <stdint.h>
typedef struct {
    uint32_t base,format,w,h,pitch,palette,filter,wrap_u,wrap_v,normalized,valid,cube,size;
    const uint8_t *bytes,*palette_bytes;
    void *opaque;
} NvHwTexture;
typedef struct {
    uint32_t base,pitch,width,height,clip_x,clip_y,clip_w,clip_h;
    uint32_t zeta,depth_test,depth_write,depth_func,color_mask;
    uint32_t cull_enable,cull_face,front_face,depth_clip;
    uint32_t polygon_offset;float offset_scale,offset_bias;
    uint32_t stencil_enable,stencil_func,stencil_ref,stencil_read_mask,stencil_write_mask;
    uint32_t stencil_fail,stencil_zfail,stencil_zpass,stencil_clear;
    uint32_t blend,src,dst,equation,blend_color;
    uint32_t alpha_test,alpha_func,alpha_ref,program;
    uint32_t texture_base,texture_format,texture_w,texture_h,texture_pitch;
    uint32_t texture_palette,texture_filter,wrap_u,wrap_v,normalized;
    const uint8_t *texture_bytes;
    const uint8_t *palette_bytes;
    uint32_t texture_size,texture_cube;
    NvHwTexture extra_textures[3];
    float zscale;
    float constant0[4],constant1[4];
    Nv2aCombiner rc;
    uint32_t fog_enable,fog_mode,fog_color,clip_plane_mode,texture_valid;
    float fog_params[2];
    float *depth;
    uint8_t *pixels;
} NvHwState;
typedef int (*NvHwTexel)(void *,uint32_t,uint32_t,uint32_t *);
int nvhw_triangle(const NvHwState *,const Nv2aVshOutput *,const Nv2aVshOutput *,
                  const Nv2aVshOutput *,NvHwTexel,void *);
void nvhw_flush(void);
int nvhw_zpass_available(void);
void nvhw_zpass_enable(int enabled);
uint32_t nvhw_zpass_read(int reset);
void nvhw_cpu_begin(void);
void nvhw_present(uint32_t base);
void nvhw_window_set(uintptr_t window);
int nvhw_window_active(void);
const uint32_t *nvhw_present_pixels(uint32_t base,uint32_t *w,uint32_t *h);
void nvhw_clear(uint32_t base,uint32_t pitch,uint32_t x,uint32_t y,
                uint32_t w,uint32_t h,uint32_t param,uint32_t color,
                uint32_t zeta,float z);
void nvhw_report(void);
void nvhw_stencil_clear(uint32_t zeta,uint32_t value);
int nvhw_program_batch(const NvHwState *,const float (*)[16][4],uint32_t,
                       const uint16_t *,uint32_t,const uint32_t (*)[4],uint32_t,
                       const float (*)[4],NvHwTexel,void *);
/* Product programs use matching RGB/alpha register selections. */
static inline uint32_t nvhw_product_program(const Nv2aCombiner *rc)
{
    uint32_t result=0;int k;
    if(rc->control!=1 || rc->stage_program>1 || rc->final0!=12 || rc->final1!=0x1C80 ||
       rc->color_ocw[0]!=0xC00 || rc->alpha_ocw[0]!=0xC00 ||
       (rc->color_icw[0]&65535) || (rc->alpha_icw[0]&65535))return 0;
    for(k=0;k<2;k++) {
        unsigned rgb=(rc->color_icw[0]>>(24-8*k))&255;
        unsigned alpha=(rc->alpha_icw[0]>>(24-8*k))&255,reg=rgb;
        if(rgb==0x20 && (alpha==0x20 || alpha==0x30))reg=15;
        else if((rgb==1 || rgb==2 || rgb==4 || rgb==8) && alpha==(rgb|16)) {
            if(rgb==8 && rc->stage_program!=1)return 0;
        } else return 0;
        result|=reg<<(4-4*k);
    }
    return result|0x10000;
}
#endif
