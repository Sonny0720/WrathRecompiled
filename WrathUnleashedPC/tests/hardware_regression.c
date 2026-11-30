#include "nv2a_hw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <windows.h>
#include "../../xboxrecomp/src/d3d/d3d8_swizzle.h"
static int sample(void *opaque,uint32_t x,uint32_t y,uint32_t *argb)
{ *argb=((uint32_t *)opaque)[y*2+x];return 1; }
static int no_sample(void *opaque,uint32_t x,uint32_t y,uint32_t *argb)
{ (void)opaque;(void)x;(void)y;(void)argb;return 0; }
static int near_color(uint32_t a,uint32_t b)
{ int k;for(k=0;k<32;k+=8)if(abs((int)(a>>k&255)-(int)(b>>k&255))>1)return 0;return 1; }
static int window_pixel(const char *path,unsigned width,unsigned height,unsigned x,unsigned y,uint32_t expected)
{
    FILE *file=fopen(path,"rb");uint8_t header[54];uint32_t pixel=0,w=0;int32_t h=0;
    if(!file)return 0;
    fread(header,1,54,file);memcpy(&w,header+18,4);memcpy(&h,header+22,4);
    fseek(file,54+(long)((y*width+x)*4),SEEK_SET);fread(&pixel,4,1,file);fclose(file);
    return w==width && h==-(int32_t)height && near_color(pixel|0xFF000000,expected|0xFF000000);
}
static void instruction(uint32_t w[4],unsigned mac,unsigned ilu,unsigned input,
                        unsigned temp,unsigned output,unsigned final)
{
    w[0]=0;w[1]=(ilu<<25)|(mac<<21)|(96<<13)|(input<<9)|0x1B;
    w[2]=(2<<26)|(0x1B<<17)|(2<<11)|(0x1B<<2);
    w[3]=(2<<28)|(15<<24)|(temp<<20)|(15<<16)|(15<<12)|(1<<11)|(output<<3)|final;
}
int main(void)
{
    NvHwState s={0};Nv2aVshOutput a={0},b={0},c={0};
    uint32_t pixels[16*16]={0},texture[4]={0xFF804020,0xFF804020,0xFF804020,0xFF804020};
    float *depth=malloc(1024*1024*sizeof(float));unsigned k;uint32_t actual;
    if(!depth)return 1;
    _putenv_s("RECOMP_HW_GPU","1");
    _putenv_s("RECOMP_GPU_PRESENT","1");
    for(k=0;k<1024*1024;k++)depth[k]=65535;
    s.base=0x100000;s.pitch=64;s.width=s.height=s.clip_w=s.clip_h=16;
    s.pixels=(uint8_t *)pixels;s.depth=depth;s.zeta=0x200000;s.zscale=65535;
    s.depth_test=s.depth_write=1;s.depth_func=0x203;s.color_mask=0x01010101;s.equation=0x8006;
    s.program=0x1004F;
    a.pos[3]=b.pos[3]=c.pos[3]=1;a.pos[2]=b.pos[2]=c.pos[2]=1234;b.pos[0]=16;c.pos[1]=16;
    for(k=0;k<4;k++)a.d0[k]=b.d0[k]=c.d0[k]=k==0?.25f:k==1?.5f:k==2?.75f:.5f;
    if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 2;
    nvhw_present(s.base);actual=pixels[17];
    {uint32_t w=0,h=0;const uint32_t *image=nvhw_present_pixels(s.base,&w,&h);
     const char *height=getenv("RECOMP_RENDER_HEIGHT");unsigned expected=height?(unsigned)(16*atoi(height)/480):16;
     if(!image||w!=expected||h!=expected){fprintf(stderr,"render target size %ux%u expected %u\n",w,h,expected);return 20;}}
    if(!near_color(actual,0x804080BF)){fprintf(stderr,"diffuse pixel %08X\n",actual);return 3;}
    nvhw_cpu_begin();
    if(fabsf(depth[1025]-1234)>0.1f || pixels[15*16+15])return 4;
    /* Screen-space clockwise triangles survive back-face culling only
     * when the configured front winding is clockwise. */
    {
        unsigned mode;
        s.depth_test=s.depth_write=0;s.cull_enable=1;
        for(mode=0;mode<4;mode++) {
            s.cull_face=mode==2?0x404:mode==3?0x408:0x405;
            s.front_face=mode==1?0x901:0x900;
            nvhw_clear(s.base,s.pitch,0,0,16,16,0xF0,0,s.zeta,1);
            if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 25;
            nvhw_present(s.base);
            if(mode==0?!near_color(pixels[17],0x804080BF):pixels[17]!=0) {
                fprintf(stderr,"culling mode %u pixel %08X\n",mode,pixels[17]);return 26;
            }
        }
        s.cull_enable=0;s.depth_test=s.depth_write=1;
        nvhw_cpu_begin();
    }
    {
        uint32_t visible,hidden;
        s.depth_test=s.depth_write=0;
        nvhw_zpass_read(1);nvhw_zpass_enable(1);
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 27;
        nvhw_zpass_enable(0);visible=nvhw_zpass_read(1);
        s.cull_enable=1;s.cull_face=0x404;s.front_face=0x900;
        nvhw_zpass_enable(1);
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 28;
        nvhw_zpass_enable(0);hidden=nvhw_zpass_read(1);
        if(visible<100 || visible>140 || hidden){fprintf(stderr,"visibility visible=%u hidden=%u\n",visible,hidden);return 29;}
        s.cull_enable=0;s.depth_test=s.depth_write=1;nvhw_cpu_begin();
    }
    /* A write mask alone cannot enable depth testing or modify depth. */
    {
        float before=depth[1025];
        s.depth_test=0;s.depth_write=1;
        float oldz=a.pos[2];a.pos[2]=b.pos[2]=c.pos[2]=3456;
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 38;
        nvhw_cpu_begin();
        if(depth[1025]!=before){fprintf(stderr,"disabled depth test changed depth\n");return 39;}
        a.pos[2]=b.pos[2]=c.pos[2]=oldz;s.depth_test=1;
    }
    /* Stencil writes, masked comparisons, fail operations and independent clear. */
    {
        NvHwState saved=s;
        s.depth_test=s.depth_write=0;s.stencil_enable=1;s.stencil_func=0x207;
        s.stencil_read_mask=s.stencil_write_mask=255;s.stencil_ref=7;
        s.stencil_fail=s.stencil_zfail=0x1E00;s.stencil_zpass=0x1E01;s.color_mask=0;
        nvhw_stencil_clear(s.zeta,0);
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 40;
        nvhw_flush();
        s.color_mask=0x01010101;s.stencil_func=0x202;s.stencil_zpass=0x1E00;
        nvhw_clear(s.base,s.pitch,0,0,16,16,0xF0,0,s.zeta,1);
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 41;
        nvhw_present(s.base);
        if(!near_color(pixels[17],0x804080BF))return 42;
        s.stencil_ref=8;s.stencil_fail=0;
        nvhw_clear(s.base,s.pitch,0,0,16,16,0xF0,0,s.zeta,1);
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 43;
        nvhw_present(s.base);if(pixels[17])return 44;
        s.stencil_ref=0;s.stencil_fail=0x1E00;
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 45;
        nvhw_present(s.base);if(!near_color(pixels[17],0x804080BF))return 46;
        nvhw_stencil_clear(s.zeta,9);
        nvhw_clear(s.base,s.pitch,0,0,16,16,0xF0,0,s.zeta,1);
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 47;
        nvhw_present(s.base);if(pixels[17])return 48;
        s=saved;nvhw_cpu_begin();
    }
    /* A CPU write after a hardware pass must be uploaded by the next draw. */
    for(k=0;k<256;k++)pixels[k]=0xFF204060;
    s.depth_write=0;s.blend=1;s.src=0x302;s.dst=0x303;
    if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 5;
    nvhw_present(s.base);
    if(!near_color(pixels[17],0xBF306090)){fprintf(stderr,"blend pixel %08X\n",pixels[17]);return 6;}
    nvhw_cpu_begin();memset(pixels,0,sizeof pixels);
    s.blend=0;s.program=0x1008F;s.texture_base=0x300000;s.texture_w=s.texture_h=2;s.texture_pitch=8;s.texture_size=16;s.texture_bytes=(uint8_t *)texture;s.normalized=1;s.wrap_u=s.wrap_v=3;
    a.tex[0][3]=b.tex[0][3]=c.tex[0][3]=1;
    if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 7;
    nvhw_present(s.base);if(!near_color(pixels[17],texture[0]))return 8;
    /* Rewriting the same texture address must invalidate its cached upload. */
    for(k=0;k<4;k++)texture[k]=0xFF112233;
    a.pos[2]=b.pos[2]=c.pos[2]=1200;
    if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 9;
    nvhw_present(s.base);if(!near_color(pixels[17],texture[0]))return 10;
    {
        uint32_t palette[256];uint8_t indices[4]={0,1,2,3};
        for(k=0;k<256;k++)palette[k]=0xFF224466;
        s.texture_base=0x430000;s.texture_palette=0x440000;s.palette_bytes=(uint8_t *)palette;
        s.texture_format=0x0B;s.texture_bytes=indices;s.texture_size=4;
        if(!nvhw_triangle(&s,&a,&b,&c,sample,palette))return 21;
        nvhw_present(s.base);if(!near_color(pixels[17],palette[0]))return 22;
        palette[0]=0xFF884422;
        if(!nvhw_triangle(&s,&a,&b,&c,sample,palette))return 23;
        nvhw_present(s.base);if(!near_color(pixels[17],palette[0]))return 24;
        s.texture_base=0x300000;s.texture_palette=0;s.palette_bytes=NULL;
        s.texture_format=0;s.texture_bytes=(uint8_t *)texture;s.texture_size=16;
    }
    nvhw_clear(s.base,s.pitch,0,0,16,16,0xF1,0,s.zeta,1);
    memset(pixels,0,sizeof pixels);for(k=0;k<1024*1024;k++)depth[k]=65535;
    s.alpha_test=1;s.alpha_func=0x204;s.alpha_ref=255;
    if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 11;
    nvhw_present(s.base);if(pixels[17])return 12;
    {
        unsigned state,seed=21;static const unsigned regs[]={0,1,2,3,4,5,8,9,10,11,12,13};
        s.program=0x20000;s.texture_valid=1;s.alpha_test=0;s.depth_test=s.depth_write=0;
        s.fog_enable=1;s.fog_mode=0x804;s.fog_params[0]=1.1f;s.fog_params[1]=.1f;s.fog_color=0xFF4080C0;
        for(k=0;k<4;k++)a.d1[k]=b.d1[k]=c.d1[k]=(float)(k+1)/5;
        a.fog[0]=b.fog[0]=c.fog[0]=.75f;
        for(state=0;state<500;state++) {
            float t[4][4]={{0}},fog[4],out[4];uint32_t expected=0;unsigned st,byte;
            memset(&s.rc,0,sizeof s.rc);s.rc.stage_program=1;
            s.rc.control=(state%8+1)|((state&1)?0x11100:0);
            for(st=0;st<(s.rc.control&255);st++) {
                uint32_t rgb=0,alpha=0;
                for(byte=0;byte<4;byte++) {
                    unsigned reg;
                    seed=seed*1664525u+1013904223u;reg=regs[(seed>>16)%12];
                    rgb|=(reg|((seed>>27)&7)<<5|((seed>>26)&1)<<4)<<(24-byte*8);
                    seed=seed*1664525u+1013904223u;reg=regs[(seed>>16)%12];
                    alpha|=(reg|((seed>>27)&7)<<5|((seed>>26)&1)<<4)<<(24-byte*8);
                }
                s.rc.color_icw[st]=rgb;s.rc.alpha_icw[st]=alpha;
                seed=seed*1664525u+1013904223u;s.rc.factor0[st]=seed;
                seed=seed*1664525u+1013904223u;s.rc.factor1[st]=seed;
                s.rc.color_ocw[st]=0xDCD|((seed>>24)&0xFF)<<12;
                s.rc.alpha_ocw[st]=0xCDD|((seed>>17)&0x3C)<<12;
            }
            s.rc.final0=state%2?0x040C0500:0x130C0300;s.rc.final1=0x01021C80;
            s.rc.final_c0=0x80C020A0;s.rc.final_c1=0x204080C0;
            nv2a_rc_unpack(texture[0],t[0]);t[1][3]=t[2][3]=t[3][3]=1;
            nv2a_rc_unpack(s.fog_color,fog);{float r=fog[0];fog[0]=fog[2];fog[2]=r;fog[3]=.175f;}
            nv2a_rc_eval(&s.rc,a.d0,a.d1,fog,t,out);
            for(k=0;k<4;k++)expected|=(uint32_t)(out[k]*255+.5f)<<(k==0?16:k==1?8:k==2?0:24);
            nvhw_clear(s.base,s.pitch,0,0,16,16,0xF0,0,s.zeta,1);memset(pixels,0,sizeof pixels);
            if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 13;
            nvhw_present(s.base);
            if(!near_color(pixels[17],expected)){fprintf(stderr,"general state %u GPU=%08X CPU=%08X\n",state,pixels[17],expected);return 14;}
            if(state==0 || state==1 || state==7) {
                unsigned repeat;
                for(repeat=0;repeat<70;repeat++) {
                    if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 15;
                    nvhw_present(s.base);
                    if(!near_color(pixels[17],expected)){fprintf(stderr,"specialized state %u GPU=%08X CPU=%08X\n",state,pixels[17],expected);return 16;}
                }
            }
        }
    }
    {
        float raw[3][16][4]={0},constants[192][4]={{0}};
        uint32_t words[3][4],expected;uint16_t indices[3]={0,1,2};unsigned mode,j;
        Nv2aVshOutput reference[3];
        s.program=0x1004F;s.depth_test=s.depth_write=s.alpha_test=s.blend=s.fog_enable=0;
        for(j=0;j<3;j++) {
            raw[j][0][0]=j==1?16:0;raw[j][0][1]=j==2?16:0;raw[j][0][2]=1234;raw[j][0][3]=1;
            for(k=0;k<4;k++)raw[j][3][k]=.15f+.1f*k;
        }
        for(mode=0;mode<56;mode++) {
            instruction(words[0],mode%14,mode%8,3,0,3,0);
            /* Read both paired results after simultaneous writes. */
            instruction(words[1],1,0,3,2,3,0);
            words[1][2]=(words[1][2]&~(3u<<26))|(1u<<26);
            words[1][2]|=(mode&1?1u:0u)<<28;
            instruction(words[2],1,0,0,12,0,1);
            for(j=0;j<3;j++)nv2a_vsh_set_instruction(j,words[j]);
            nv2a_vsh_set_start_slot(0);nv2a_vsh_set_cxt_write(0);
            for(j=0;j<3;j++)if(!nv2a_vsh_run(raw[j],&reference[j]))return 17;
            expected=0;
            for(k=0;k<4;k++) {
                float f=reference[0].d0[k];if(f<0)f=0;if(f>1)f=1;
                expected|=(uint32_t)(f*255+.5f)<<(k==0?16:k==1?8:k==2?0:24);
            }
            nvhw_clear(s.base,s.pitch,0,0,16,16,0xF0,0,s.zeta,1);memset(pixels,0,sizeof pixels);
            if(!nvhw_program_batch(&s,raw,3,indices,3,words,3,constants,sample,texture))return 18;
            nvhw_present(s.base);
            if(!near_color(pixels[17],expected)){fprintf(stderr,"vertex program %u GPU=%08X CPU=%08X\n",mode,pixels[17],expected);return 19;}
        }
    }
    /* Native BC1/2/3 upload must agree with the reference decoder, including
     * alpha selection and rewriting a compressed block in place. */
    {
        NvHwState saved=s;Nv2aVshOutput sa=a,sb=b,sc=c;
        uint8_t block[16];uint32_t formats[3]={0x0C,0x0E,0x0F};
        s.program=0x1008F;s.texture_valid=1;s.texture_w=s.texture_h=4;
        s.normalized=1;s.texture_palette=0;s.palette_bytes=NULL;s.texture_cube=0;
        s.depth_test=s.depth_write=s.blend=s.alpha_test=s.fog_enable=0;
        for(unsigned f=0;f<3;f++)for(unsigned rewrite=0;rewrite<2;rewrite++) {
            unsigned bytes=f?16:8,offset=f?8:0;
            for(unsigned j=0;j<16;j++)block[j]=(uint8_t)(j*37+rewrite*53);
            block[offset]=0;block[offset+1]=rewrite?0:0xF8;
            block[offset+2]=0xE0;block[offset+3]=7;
            s.texture_base=0xD00000+f*4096;s.texture_format=formats[f];s.texture_pitch=bytes;
            s.texture_size=bytes;s.texture_bytes=block;
            for(unsigned y=0;y<4;y++)for(unsigned x=0;x<4;x++) {
                uint32_t expected;d3d8_dxt_decode_texel(block,formats[f],x,y,4,&expected);
                a.tex[0][0]=b.tex[0][0]=c.tex[0][0]=(x+.5f)/4;
                a.tex[0][1]=b.tex[0][1]=c.tex[0][1]=(y+.5f)/4;
                a.tex[0][3]=b.tex[0][3]=c.tex[0][3]=1;
                if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 52;
                nvhw_present(s.base);
                if(!near_color(pixels[17],expected)){fprintf(stderr,"BC%u rewrite%u texel%u,%u GPU=%08X ref=%08X\n",f,rewrite,x,y,pixels[17],expected);return 53;}
            }
        }
        s=saved;a=sa;b=sb;c=sc;
    }
    /* Bulk rectangular swizzle and padded linear uploads preserve all channels. */
    {
        NvHwState saved=s;Nv2aVshOutput sa=a,sb=b,sc=c;
        uint32_t linear[32],encoded[48];const uint32_t formats[4]={6,7,0x12,0x1E};
        s.program=0x1008F;s.texture_valid=1;s.texture_w=8;s.texture_h=4;s.normalized=1;
        s.texture_cube=0;s.texture_palette=0;s.palette_bytes=NULL;
        s.depth_test=s.depth_write=s.blend=s.alpha_test=s.fog_enable=0;
        for(unsigned f=0;f<4;f++)for(unsigned rewrite=0;rewrite<2;rewrite++) {
            for(unsigned j=0;j<32;j++)linear[j]=0x60402010+j*0x00010203+rewrite*0x10050301;
            memset(encoded,0xDC,sizeof encoded);
            if(f<2)xbox_swizzle_rect(encoded,linear,8,4,4);
            else for(unsigned y=0;y<4;y++)memcpy(encoded+y*12,linear+y*8,32);
            s.texture_base=0xE00000+f*4096;s.texture_format=formats[f];
            s.texture_pitch=f<2?32:48;s.texture_size=f<2?128:192;s.texture_bytes=(uint8_t *)encoded;
            for(unsigned y=0;y<4;y++)for(unsigned x=0;x<8;x++) {
                a.tex[0][0]=b.tex[0][0]=c.tex[0][0]=(x+.5f)/8;
                a.tex[0][1]=b.tex[0][1]=c.tex[0][1]=(y+.5f)/4;
                a.tex[0][3]=b.tex[0][3]=c.tex[0][3]=1;
                if(!nvhw_triangle(&s,&a,&b,&c,no_sample,NULL))return 54;
                nvhw_present(s.base);uint32_t expected=linear[y*8+x]|(f==1||f==3?0xFF000000u:0);
                if(!near_color(pixels[17],expected)){fprintf(stderr,"bulk format %X texel%u,%u GPU=%08X expected=%08X\n",formats[f],x,y,pixels[17],expected);return 55;}
            }
        }
        s=saved;a=sa;b=sb;c=sc;
    }
    /* All cube faces and dependent dot-product coordinates must use their
     * own texture stage and vertex coordinates, including cache rewrites. */
    {
        NvHwState saved=s;Nv2aVshOutput sa=a,sb=b,sc=c;
        uint32_t faces[24],lookup[4]={0xFF102030,0xFF405060,0xFF708090,0xFFA0B0C0};
        const float axes[6][3]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        NvHwTexture *t=&s.extra_textures[0];
        for(unsigned face=0;face<6;face++)for(k=0;k<4;k++)faces[face*4+k]=0xFF000000u|(0x152535u*(face+1));
        s.program=0x20000;s.depth_test=s.depth_write=s.blend=s.alpha_test=s.fog_enable=0;
        memset(&s.rc,0,sizeof s.rc);s.rc.stage_program=3<<5;s.rc.final0=9;s.rc.final1=0x1980;
        memset(s.extra_textures,0,sizeof s.extra_textures);
        t->base=0x900000;t->w=t->h=2;t->pitch=8;t->normalized=t->valid=t->cube=1;
        t->wrap_u=t->wrap_v=3;t->size=sizeof faces;t->bytes=(uint8_t *)faces;t->opaque=faces;
        for(unsigned face=0;face<6;face++) {
            for(k=0;k<3;k++)a.tex[1][k]=b.tex[1][k]=c.tex[1][k]=axes[face][k];
            nvhw_clear(s.base,s.pitch,0,0,16,16,0xF0,0,s.zeta,1);
            if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 32;
            nvhw_present(s.base);
            if(!near_color(pixels[17],faces[face*4])){fprintf(stderr,"cube face %u GPU=%08X expected=%08X\n",face,pixels[17],faces[face*4]);return 33;}
        }
        t->valid=0;
        t=&s.extra_textures[1];t->base=0x910000;t->w=t->h=2;t->pitch=8;t->normalized=t->valid=1;
        t->wrap_u=t->wrap_v=3;t->size=sizeof lookup;t->bytes=(uint8_t *)lookup;t->opaque=lookup;
        s.texture_base=0x920000;s.texture_format=0;s.texture_palette=0;s.texture_bytes=(uint8_t *)texture;
        s.texture_size=16;s.texture_valid=1;s.texture_cube=0;s.texture_w=s.texture_h=2;s.texture_pitch=8;s.normalized=1;
        for(k=0;k<4;k++)texture[k]=0xFF804020;
        s.rc.stage_program=1|(17<<5)|(9<<10);s.rc.final0=10;s.rc.final1=0x1A80;
        memset(a.tex,0,sizeof a.tex);memset(b.tex,0,sizeof b.tex);memset(c.tex,0,sizeof c.tex);
        a.tex[0][3]=b.tex[0][3]=c.tex[0][3]=1;
        a.tex[1][0]=b.tex[1][0]=c.tex[1][0]=.75f*255/128;
        a.tex[2][0]=b.tex[2][0]=c.tex[2][0]=.25f*255/128;
        nvhw_clear(s.base,s.pitch,0,0,16,16,0xF0,0,s.zeta,1);
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 34;
        nvhw_present(s.base);
        if(!near_color(pixels[17],lookup[1])){fprintf(stderr,"dependent texture GPU=%08X expected=%08X\n",pixels[17],lookup[1]);return 35;}
        s=saved;a=sa;b=sb;c=sc;
    }
    /* Growing a scissor on the same target must not consume cache slots. */
    {
        NvHwState grow=s;uint32_t image[16*64]={0};
        grow.base=0xA00000;grow.pixels=(uint8_t *)image;grow.depth=NULL;
        grow.program=0x1004F;grow.depth_test=grow.depth_write=grow.alpha_test=grow.blend=grow.fog_enable=0;
        for(unsigned height=1;height<=40;height++) {
            grow.height=grow.clip_h=height;
            if(!nvhw_triangle(&grow,&a,&b,&c,sample,texture))return 36;
            nvhw_present(grow.base);
            if(!near_color(image[0],0x804080BF)){fprintf(stderr,"growing target %u pixel=%08X\n",height,image[0]);return 37;}
        }
    }
    /* More unique textures than the cache can hold must keep rendering. */
    s.program=0x1008F;s.texture_valid=1;s.texture_format=0;s.texture_palette=0;
    s.texture_w=s.texture_h=2;s.texture_pitch=8;s.texture_size=16;
    s.texture_bytes=(uint8_t *)texture;s.normalized=1;
    s.depth_test=s.depth_write=s.alpha_test=s.blend=s.fog_enable=0;
    for(unsigned tex=0;tex<600;tex++) {
        s.texture_base=0x500000+tex*0x1000;
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 30;
        nvhw_present(s.base);
        if(!near_color(pixels[17],texture[0]))return 31;
    }
    /* Sample a live linear render target directly, keeping its scaled detail.
     * The fallback callback deliberately returns another color. */
    {
        NvHwState dst=s;uint32_t destination[256]={0},wrong[4]={0xFFFF0000,0xFFFF0000,0xFFFF0000,0xFFFF0000};
        s.program=0x1004F;
        for(unsigned j=0;j<4;j++)a.d0[j]=b.d0[j]=c.d0[j]=(float)((0x40804020u>>(j==0?16:j==1?8:j==2?0:24))&255)/255;
        if(!nvhw_triangle(&s,&a,&b,&c,sample,texture))return 56;
        nvhw_flush();
        dst.base=0xB00000;dst.pixels=(uint8_t *)destination;dst.depth=NULL;
        dst.texture_base=s.base;dst.texture_format=0x12;dst.texture_w=dst.texture_h=16;
        dst.texture_pitch=64;dst.texture_size=sizeof pixels;dst.texture_bytes=(uint8_t *)pixels;
        dst.texture_cube=0;dst.normalized=0;
        a.tex[0][0]=b.tex[0][0]=c.tex[0][0]=1.5f;
        a.tex[0][1]=b.tex[0][1]=c.tex[0][1]=1.5f;
        a.tex[0][3]=b.tex[0][3]=c.tex[0][3]=1;
        for(unsigned format=0;format<4;format++)for(unsigned general=0;general<2;general++) {
            const unsigned formats[]={0x12,0x1E,0x06,0x07};
            dst.texture_format=formats[format];dst.program=general?0x20000:0x1008F;
            dst.normalized=format>=2;dst.texture_pitch=format>=2?0:64;
            a.tex[0][0]=b.tex[0][0]=c.tex[0][0]=format>=2?1.5f/16:1.5f;
            a.tex[0][1]=b.tex[0][1]=c.tex[0][1]=format>=2?1.5f/16:1.5f;
            memset(&dst.rc,0,sizeof dst.rc);dst.rc.stage_program=1;dst.rc.final0=8;dst.rc.final1=0x1880;
            if(!nvhw_triangle(&dst,&a,&b,&c,sample,wrong))return 50;
            nvhw_present(dst.base);uint32_t expected=(format&1)?0xFF804020:0x40804020;
            if(!near_color(destination[17],expected)){fprintf(stderr,"render-target sample format%u general%u %08X expected %08X\n",format,general,destination[17],expected);return 51;}
        }
        /* A hidden, owned window tests the actual swapchain output and resize,
         * rather than only the source texture used by presentation. */
        {
            const char *path="diagnostics/present-regression.bmp";
            HWND window=CreateWindowExA(0,"STATIC","Wrath renderer regression",WS_POPUP,0,0,128,96,NULL,NULL,GetModuleHandleA(NULL),NULL);
            if(!window)return 57;
            _putenv_s("RECOMP_GPU_WINDOW_DUMP",path);nvhw_window_set((uintptr_t)window);nvhw_present(dst.base);
            if(!nvhw_window_active() || !window_pixel(path,128,96,40,24,0xFF804020) || !window_pixel(path,128,96,0,0,0))return 58;
            nvhw_zpass_read(1);nvhw_zpass_enable(1);nvhw_present(dst.base);nvhw_zpass_enable(0);
            if(nvhw_zpass_read(1)!=0){fprintf(stderr,"window presentation leaked into guest occlusion query\n");return 60;}
            SetWindowPos(window,NULL,0,0,192,96,SWP_NOACTIVATE|SWP_NOZORDER);Sleep(1100);nvhw_present(dst.base);
            if(!window_pixel(path,192,96,72,24,0xFF804020) || !window_pixel(path,192,96,0,0,0))return 59;
            nvhw_window_set(0);DestroyWindow(window);
        }
    }
    nvhw_report();
    /* A projected render-target mask must reconstruct between texels, while
     * the same point-filtered texture in an opaque material stays sharp. */
    {
        uint32_t mask[4]={0xFF000000,0xFFFFFFFF,0xFF000000,0xFFFFFFFF},destination[256]={0};
        NvHwState source=s,dst=s;
        source.base=0xD00000;source.pitch=8;source.width=source.height=source.clip_w=source.clip_h=2;
        source.pixels=(uint8_t *)mask;source.color_mask=0;source.depth_test=source.depth_write=0;
        source.texture_valid=0;source.program=0x1004F;
        if(!nvhw_triangle(&source,&a,&b,&c,no_sample,NULL))return 61;nvhw_flush();
        dst.base=0xE00000;dst.pitch=64;dst.width=dst.height=dst.clip_w=dst.clip_h=16;dst.pixels=(uint8_t *)destination;
        dst.color_mask=0x01010101;dst.program=0x1008F;dst.texture_valid=1;dst.texture_base=source.base;
        dst.texture_format=6;dst.texture_w=dst.texture_h=2;dst.texture_pitch=0;dst.texture_size=16;
        dst.texture_bytes=(uint8_t *)mask;dst.texture_filter=0x01010000;dst.normalized=1;dst.texture_cube=0;
        dst.blend=1;dst.src=0x302;dst.dst=0x303;dst.depth_test=1;dst.depth_write=0;dst.depth_func=0x207;
        a.pos[0]=a.pos[1]=b.pos[1]=c.pos[0]=0;b.pos[0]=c.pos[1]=16;
        a.tex[0][0]=b.tex[0][0]=c.tex[0][0]=.5f;
        a.tex[0][1]=b.tex[0][1]=c.tex[0][1]=.25f;
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 62;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFF808080)){fprintf(stderr,"shadow interpolation %08X\n",destination[17]);return 63;}
        dst.blend=0;memset(destination,0,sizeof destination);
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 64;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFFFFFFFF)){fprintf(stderr,"opaque point sample %08X\n",destination[17]);return 65;}
        /* Static environment masks are not render-target aliases. */
        dst.texture_base=0xE10000;dst.blend=1;
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 68;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFF808080)){fprintf(stderr,"static shadow interpolation %08X\n",destination[17]);return 69;}
        /* Combat scenery atlases exceed the old 256-pixel cutoff and may
         * retain depth writes. Both still need mask reconstruction. */
        uint32_t *large=malloc(512*512*4);if(!large)return 74;
        for(unsigned i=0;i<512*512;i++)large[i]=(i&1)?0xFFFFFFFF:0xFF000000;
        dst.texture_base=0x1100000;dst.texture_w=dst.texture_h=512;dst.texture_size=512*512*4;dst.texture_bytes=(uint8_t *)large;dst.depth_write=1;
        a.tex[0][0]=b.tex[0][0]=c.tex[0][0]=1.0f/512;
        a.tex[0][1]=b.tex[0][1]=c.tex[0][1]=.5f/512;
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 75;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFF808080)){fprintf(stderr,"large scenery shadow %08X\n",destination[17]);return 76;}
        free(large);dst.texture_base=0xE10000;dst.texture_w=dst.texture_h=2;dst.texture_size=16;dst.texture_bytes=(uint8_t *)mask;dst.depth_write=0;
        a.tex[0][0]=b.tex[0][0]=c.tex[0][0]=.5f;
        a.tex[0][1]=b.tex[0][1]=c.tex[0][1]=.25f;
        dst.blend=0;
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 70;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFFFFFFFF)){fprintf(stderr,"static opaque point sample %08X\n",destination[17]);return 71;}
        dst.blend=1;dst.src=0;dst.dst=0x300;
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 72;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFF808080)){fprintf(stderr,"multiplicative shadow interpolation %08X\n",destination[17]);return 73;}
        dst.src=0x306;dst.dst=0;dst.depth_test=0;nvhw_clear(dst.base,dst.pitch,0,0,16,16,0xF0,0xFFFFFFFF,dst.zeta,1);
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 77;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFF808080)){fprintf(stderr,"reverse scenery shadow interpolation %08X\n",destination[17]);return 78;}

    }
    {
        uint32_t destination[256]={0},material[4]={0xFF804020,0xFF804020,0xFF804020,0xFF804020};
        NvHwState lit=s;lit.base=0xF00000;lit.pixels=(uint8_t *)destination;lit.depth_test=lit.depth_write=lit.blend=0;
        lit.program=0x10084;lit.texture_valid=1;lit.texture_base=0xF10000;lit.texture_format=6;
        lit.texture_w=lit.texture_h=2;lit.texture_pitch=0;lit.texture_size=16;lit.texture_bytes=(uint8_t *)material;
        lit.normalized=1;lit.color_mask=0x01010101;
        for(k=0;k<4;k++)a.d0[k]=b.d0[k]=c.d0[k]=2;
        if(!nvhw_triangle(&lit,&a,&b,&c,sample,material))return 66;nvhw_present(lit.base);
        if(!near_color(destination[17],0xFF804020)){fprintf(stderr,"overbright lighting %08X\n",destination[17]);return 67;}
    }
    /* Cubic reconstruction applies to a generated 64x64 projected mask,
     * including specialized/simple shaders, without softening its opaque use. */
    {
        uint32_t mask[64*64],destination[256]={0};
        for(unsigned i=0;i<64*64;i++)mask[i]=0x00FFFFFF;
        mask[32*64+32]=0xFFFFFFFF;
        NvHwState source=s,dst=s;
        source.base=0x1200000;source.pitch=256;source.width=source.height=source.clip_w=source.clip_h=64;
        source.pixels=(uint8_t *)mask;source.color_mask=0;source.depth_test=source.depth_write=0;
        source.texture_valid=0;source.program=0x1004F;source.blend=0;
        if(!nvhw_triangle(&source,&a,&b,&c,no_sample,NULL))return 79;nvhw_flush();
        dst.base=0x1300000;dst.pitch=64;dst.width=dst.height=dst.clip_w=dst.clip_h=16;
        dst.pixels=(uint8_t *)destination;dst.depth=NULL;dst.color_mask=0x01010101;
        dst.texture_base=source.base;dst.texture_format=6;dst.texture_w=dst.texture_h=64;
        dst.texture_size=sizeof mask;dst.texture_bytes=(uint8_t *)mask;dst.texture_pitch=0;
        dst.texture_valid=dst.normalized=1;dst.texture_cube=0;dst.texture_filter=0x01010000;
        dst.depth_test=1;dst.depth_write=dst.alpha_test=0;dst.blend=1;dst.src=0x302;dst.dst=0x303;
        a.pos[0]=a.pos[1]=b.pos[1]=c.pos[0]=0;b.pos[0]=c.pos[1]=16;
        a.tex[0][0]=b.tex[0][0]=c.tex[0][0]=32.5f/64;
        a.tex[0][1]=b.tex[0][1]=c.tex[0][1]=32.5f/64;
        a.tex[0][3]=b.tex[0][3]=c.tex[0][3]=1;
        for(unsigned general=0;general<2;general++) {
            dst.program=general?0x20000:0x1008F;
            memset(&dst.rc,0,sizeof dst.rc);dst.rc.stage_program=1;dst.rc.final0=8;dst.rc.final1=0x1880;
            nvhw_clear(dst.base,dst.pitch,0,0,16,16,0xF0,0,dst.zeta,1);
            if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 80;nvhw_present(dst.base);
            unsigned red=(destination[17]>>16)&255;
            if(red<111||red>115){fprintf(stderr,"cubic shadow mode%u pixel=%08X expected RGB ~113\n",general,destination[17]);return 81;}
        }
        /* A CPU synchronization invalidates the live GPU copies, but must
         * not reinterpret their linear render-target rows as Morton texels. */
        nvhw_cpu_begin();
        dst.blend=0;
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 82;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFFFFFFFF)){fprintf(stderr,"opaque generated texture changed %08X\n",destination[17]);return 83;}
        /* A combat arena can retain more than 32 off-screen shadow targets.
         * Churn must not discard this live mask's layout metadata. */
        uint32_t *scratch=calloc(40*64*64,sizeof(uint32_t));if(!scratch)return 90;
        NvHwState filler=source;filler.depth=NULL;
        for(unsigned target=0;target<40;target++) {
            filler.base=0x1500000+target*0x10000;filler.pixels=(uint8_t *)(scratch+target*64*64);
            if(!nvhw_triangle(&filler,&a,&b,&c,no_sample,NULL))return 91;
            nvhw_flush();
        }
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 92;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFFFFFFFF)){fprintf(stderr,"cached shadow lost after target churn %08X\n",destination[17]);return 93;}
        nvhw_cpu_begin();free(scratch);
        /* Identical texels in a static scenery texture must keep the original
         * filter, rather than taking the generated-shadow reconstruction. */
        uint32_t encoded[64*64];xbox_swizzle_rect(encoded,mask,64,64,4);
        /* Reused RAM containing a new swizzled texture must not inherit an
         * evicted render target's old linear layout. */
        dst.texture_base=source.base;dst.texture_bytes=(uint8_t *)encoded;
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 94;nvhw_present(dst.base);
        if(!near_color(destination[17],0xFFFFFFFF)){fprintf(stderr,"reused shadow RAM misclassified %08X\n",destination[17]);return 95;}
        dst.texture_base=0x1400000;dst.texture_bytes=(uint8_t *)encoded;dst.blend=1;
        nvhw_clear(dst.base,dst.pitch,0,0,16,16,0xF0,0,dst.zeta,1);
        if(!nvhw_triangle(&dst,&a,&b,&c,no_sample,NULL))return 84;nvhw_present(dst.base);
        if(((destination[17]>>16)&255)!=255){fprintf(stderr,"static scenery texture softened %08X\n",destination[17]);return 85;}
    }
    nvhw_cpu_begin();free(depth);
    puts("Hardware regression passed: coverage, depth, blending, synchronization, texture rewrite, clear, alpha test, general and specialized programs, projected shadow filtering, color-output clamping.");
    return 0;
}
