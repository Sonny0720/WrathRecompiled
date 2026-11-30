#ifndef NV2A_PIXEL_MATH_H
#define NV2A_PIXEL_MATH_H
#include <stdint.h>
/* Preserve signed wrapping while avoiding integer divides for the common
 * power-of-two texture dimensions. */
static inline uint32_t nv2a_wrap_coord(uint32_t c, uint32_t size, uint32_t mode)
{
    int32_t sc=(int32_t)c, n=(int32_t)size;
    if (!size) return 0;
    if (mode==1) {
        int32_t r;
        if (!(size & (size-1))) return c & (size-1);
        r=sc%n;
        return (uint32_t)(r<0 ? r+n : r);
    }
    return sc<0 ? 0 : (sc>=n ? size-1 : c);
}
/* Common ADD blends on eight-bit surfaces, rounded like the float path. */
static inline int nv2a_blend_simple(uint32_t src,uint32_t dst,uint32_t sf,
                                  uint32_t df,uint32_t eq,uint32_t *out)
{
    unsigned a=src>>24, s,d,k;
    uint32_t result=0;
    if(eq!=0x8006 || (sf!=1 && sf!=0x302) || (df!=1 && df!=0x303)) return 0;
    s=sf==1 ? 255 : a; d=df==1 ? 255 : 255-a;
    for(k=0;k<32;k+=8) {
        unsigned v=(((src>>k)&255)*s+((dst>>k)&255)*d+127)/255;
        result|=(v>255 ? 255:v)<<k;
    }
    *out=result; return 1;
}
#endif
