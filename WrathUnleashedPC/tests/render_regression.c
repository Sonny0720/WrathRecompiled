#include "nv2a_combiner.h"
#include "nv2a_pixel_math.h"
#include "nv2a_hw.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
static unsigned seed=17;
static float value(void) { seed=seed*1664525u+1013904223u; return (float)(seed&65535)/32768.0f-0.5f; }
int main(void)
{
    Nv2aCombiner rc={0};
    int mode,i,k;
    rc.control=1; rc.stage_program=1; rc.final0=12; rc.final1=0x1C80;
    rc.color_ocw[0]=rc.alpha_ocw[0]=0xC00;
    for(mode=1;mode<=2;mode++) {
        rc.color_icw[0]=mode==1 ? 0x08040000 : 0x04200000;
        rc.alpha_icw[0]=mode==1 ? 0x18140000 : 0x14200000;
        if(nv2a_rc_simple_program(&rc)!=mode) return 1;
        for(i=0;i<100000;i++) {
            float v0[4],v1[4],fog[4],t[4][4],reference[4],fast[4];
            for(k=0;k<4;k++) { int j; v0[k]=value(); v1[k]=value(); fog[k]=value(); for(j=0;j<4;j++) t[j][k]=value(); }
            nv2a_rc_eval(&rc,v0,v1,fog,t,reference);
            nv2a_rc_eval_simple(mode,v0,t[0],fast);
            for(k=0;k<4;k++) if(fabsf(reference[k]-fast[k])>1e-6f) {
                fprintf(stderr,"program %d mismatch %g/%g\n",mode,reference[k],fast[k]); return 2;
            }
        }
        rc.color_ocw[0]^=0x10;
        if(nv2a_rc_simple_program(&rc)) return 3;
        rc.color_ocw[0]^=0x10;
    }
    for(mode=0;mode<4;mode++) for(i=0;i<250000;i++) {
        uint32_t src,dst,fast,reference=0;
        unsigned sf=mode&1 ? 0x302:1,df=mode&2 ? 0x303:1;
        seed=seed*1664525u+1013904223u; src=seed;
        seed=seed*1664525u+1013904223u; dst=seed;
        for(k=0;k<32;k+=8) {
            float s=(float)((src>>k)&255)/255.0f, d=(float)((dst>>k)&255)/255.0f;
            float a=(float)(src>>24)/255.0f;
            float v=s*(sf==1 ? 1.0f:a)+d*(df==1 ? 1.0f:1.0f-a);
            if(v>1) v=1;
            reference|=(uint32_t)(v*255.0f+0.5f)<<k;
        }
        if(!nv2a_blend_simple(src,dst,sf,df,0x8006,&fast) || fast!=reference) return 4;
    }
    for(i=0;i<1000000;i++) {
        uint32_t size,coord,reference;
        int32_t sc,n;
        seed=seed*1664525u+1013904223u; coord=seed;
        size=(i&1) ? 1u<<(i%13) : (unsigned)i%4097;
        sc=(int32_t)coord; n=(int32_t)size;
        reference=size ? (uint32_t)(((sc%n)+n)%n) : 0;
        if(nv2a_wrap_coord(coord,size,1)!=reference) return 5;
        reference=size ? (sc<0 ? 0 : (sc>=n ? size-1 : coord)) : 0;
        if(nv2a_wrap_coord(coord,size,3)!=reference) return 6;
    }
    {
        static const unsigned regs[]={1,2,4,8,0x20};unsigned x,y;
        for(x=0;x<5;x++)for(y=0;y<5;y++) {
            unsigned a=regs[x],b=regs[y];
            rc.color_icw[0]=(a<<24)|(b<<16);
            rc.alpha_icw[0]=((a==0x20?0x20:a|16)<<24)|((b==0x20?0x30:b|16)<<16);
            if(nvhw_product_program(&rc)!=(0x10000|((a==0x20?15:a)<<4)|(b==0x20?15:b)))return 7;
            for(i=0;i<10000;i++) {
                float v0[4],v1[4]={0},fog[4]={0},t[4][4]={{0}},c0[4],c1[4],out[4];
                seed=seed*1664525u+1013904223u;rc.factor0[0]=seed;
                seed=seed*1664525u+1013904223u;rc.factor1[0]=seed;
                nv2a_rc_unpack(rc.factor0[0],c0);nv2a_rc_unpack(rc.factor1[0],c1);
                for(k=0;k<4;k++){v0[k]=value();t[0][k]=value();}
                nv2a_rc_eval(&rc,v0,v1,fog,t,out);
                for(k=0;k<4;k++) {
                    float av=a==1?c0[k]:a==2?c1[k]:a==4?v0[k]:a==8?t[0][k]:1;
                    float bv=b==1?c0[k]:b==2?c1[k]:b==4?v0[k]:b==8?t[0][k]:1;
                    float expected=fminf(fmaxf(av,0)*fmaxf(bv,0),1);
                    if(fabsf(expected-out[k])>1e-6f)return 8;
                }
            }
            rc.color_icw[0]|=1;
            if(nvhw_product_program(&rc))return 9;
        }
    }
    puts("Render regression passed: 200000 simple shaders, 250000 GPU product programs, 1000000 blends, 2000000 wrap comparisons.");
    return 0;
}
