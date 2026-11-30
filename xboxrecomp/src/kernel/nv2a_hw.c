/* Optional full-resolution D3D11 rasterizer. The existing CPU vertex program
 * interpreter supplies screen positions; hardware performs coverage, depth,
 * perspective texture interpolation, filtering, alpha test and blending.
 * Unsupported combiners stay on the software path with explicit synchronization. */
#if defined(_WIN32)
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nv2a_hw.h"
#include "../d3d/d3d8_swizzle.h"
#define RELEASE(p) do { if(p) { IUnknown_Release((IUnknown *)(p)); (p)=NULL; } } while(0)
#define MAX_SURFACES 32
#define MAX_TEXTURES 512
#define MAX_VERTICES 32766
#include "nv2a_shader_cache.h"
typedef struct {
    uint32_t base,pitch,w,h,rw,rh;uint64_t used; uint8_t *ram;uint32_t *display; int valid,dirty;
    ID3D11Texture2D *image,*staging;
    ID3D11RenderTargetView *view;
    ID3D11ShaderResourceView *sample_view;
} Surface;
typedef struct {
    uint32_t offset; float *ram,scale;uint8_t *stencil; int valid,dirty;
    ID3D11Texture2D *image,*staging;
    ID3D11DepthStencilView *view;
} Depth;
typedef struct {
    uint32_t base,fmt,w,h,pitch,palette,bytes;
    uint32_t block_bytes;
    uint64_t used;
    uint8_t *copy;
    uint8_t palette_copy[1024];
    ID3D11Texture2D *image;
    ID3D11ShaderResourceView *view;
} Tex;
typedef struct { float pos[4],color[4],uv[4],secondary[4],fog,uv1[4],uv2[4],uv3[4]; } Vertex;
typedef struct {
    float size[4]; uint32_t shader[4]; float texture[4],constant0[4],constant1[4];
    float factors0[8][4],factors1[8][4];uint32_t words[8][4],rc[4];
    float final0[4],final1[4],fogcolor[4],fogparams[4];uint32_t fogflags[4];
    float vertex_constants[192][4];
    float stage_size[4][4];uint32_t stage_flags[4][4],texture_control[4];
} Constants;
static ID3D11Device *device;
static ID3D11DeviceContext *context;
static ID3D11DeviceContext1 *context1;
static unsigned constant_cursor;
static int constant_stream;
static int profile_enabled;
static int64_t profile_ticks[13];
static int64_t hw_time(void){LARGE_INTEGER t;if(!profile_enabled)return 0;QueryPerformanceCounter(&t);return t.QuadPart;}
static void hw_elapsed(unsigned slot,int64_t start){if(profile_enabled)profile_ticks[slot]+=hw_time()-start;}
static ID3D11VertexShader *vs;
static ID3D11PixelShader *ps;
static ID3D11PixelShader *ps_simple;
static ID3D11InputLayout *layout;
static ID3D11Buffer *vb,*cb;
static ID3D11RasterizerState *raster;
static Surface surfaces[MAX_SURFACES];
static uint64_t surface_creations,surface_evictions;
static Depth depths[4];
static Tex textures[MAX_TEXTURES];
/* Exact-key lookup hints; collisions and replaced slots retain the full search. */
static unsigned texture_hints[1024];
static int texture_matches(const Tex *t,const NvHwState *s)
{
    return t->base==s->texture_base && t->fmt==(s->texture_format|(s->texture_cube?0x80000000u:0)) &&
        t->w==s->texture_w && t->h==s->texture_h && t->pitch==s->texture_pitch &&
        t->palette==s->texture_palette && t->bytes==s->texture_size;
}
static uint64_t texture_uploads,texture_hits,texture_evictions,texture_uploaded_bytes;
static uint64_t texture_format_bytes[256],texture_validated_bytes;
static Tex surface_textures[MAX_SURFACES]; /* Views borrowed from live surfaces. */
static Vertex vertices[MAX_VERTICES];
static NvHwState batch;
static Surface *target;
static Depth *depth_target;
static Tex *texture_target;
static Tex *extra_targets[3];
static unsigned nvertices,nsurfaces,ndepths,ntextures;
static unsigned long long triangles,draws,readbacks,fallbacks;
static struct {
    uint32_t key[36];unsigned hits;int attempted;
    ID3D11PixelShader *shader;
} programs[64];
static unsigned nprograms,specializations;
static int initialized,enabled;
static float render_scale=1;
static Surface *present_surface;
static const D3D_SHADER_MACRO interpreter_macros[]={{"HW_RC","raw_rc"},{"HW_WORDS","raw_words"},{NULL,NULL}};
#include "nv2a_hw_shader.h"
#include "nv2a_hw_vertex.h"
#include "nv2a_hw_present.h"
static DWORD WINAPI shader_warmup_thread(void *unused){
    (void)unused;DWORD began=GetTickCount();const char *entries[]={"V","P","P_simple"},*targets[]={"vs_5_0","ps_5_0","ps_5_0"};
    for(unsigned i=0;i<3;i++){ID3DBlob *code=NULL,*errors=NULL;cached_compile(shader_source,sizeof shader_source-1,interpreter_macros,entries[i],targets[i],D3DCOMPILE_OPTIMIZATION_LEVEL3,&code,&errors);RELEASE(code);RELEASE(errors);}
    fprintf(stderr,"[BOOT] common shaders prepared during movies in %lu ms\n",GetTickCount()-began);return 0;
}
void nvhw_prewarm(void){static LONG begun;if(InterlockedCompareExchange(&begun,1,0))return;HANDLE thread=CreateThread(NULL,0,shader_warmup_thread,NULL,0,NULL);if(thread)CloseHandle(thread);}

/* Compile recurring general programs with fixed instruction words. This lets
 * the compiler eliminate dynamic register indexing and unused stages without
 * baking colors/lighting constants into the shader. Infrequent programs keep
 * using the tested interpreter, avoiding startup compilation of every state. */
static ID3D11PixelShader *general_shader(const NvHwState *state)
{
    uint32_t key[36];unsigned i,s;char prefix[4096],expression[160];
    int used=0;char *source;ID3DBlob *code=NULL,*errors=NULL;HRESULT hr;
    D3D_SHADER_MACRO macros[]={{"HW_RC",expression},{"HW_WORDS","fixed_words"},{NULL,NULL}};
    key[0]=state->rc.control;key[1]=state->rc.stage_program;key[2]=state->rc.final0;key[3]=state->rc.final1;
    for(s=0;s<8;s++) {
        key[4+s*4]=state->rc.color_icw[s];key[5+s*4]=state->rc.alpha_icw[s];
        key[6+s*4]=state->rc.color_ocw[s];key[7+s*4]=state->rc.alpha_ocw[s];
    }
    for(i=0;i<nprograms;i++)if(!memcmp(key,programs[i].key,sizeof key))break;
    if(i==nprograms) {
        if(nprograms==64)return ps;
        memcpy(programs[i].key,key,sizeof key);nprograms++;
    }
    if(programs[i].shader)return programs[i].shader;
    if(programs[i].attempted || ++programs[i].hits<64)return ps;
    programs[i].attempted=1;
    snprintf(expression,sizeof expression,"uint4(0x%08Xu,0x%08Xu,0x%08Xu,0x%08Xu)",key[0],key[1],key[2],key[3]);
    used+=snprintf(prefix+used,sizeof prefix-used,"static const uint4 fixed_words[8]={");
    for(s=0;s<8;s++)used+=snprintf(prefix+used,sizeof prefix-used,"uint4(0x%08Xu,0x%08Xu,0x%08Xu,0x%08Xu)%s",key[4+s*4],key[5+s*4],key[6+s*4],key[7+s*4],s==7?"};\n":",");
    source=malloc((size_t)used+sizeof shader_source);if(!source)return ps;
    memcpy(source,prefix,used);memcpy(source+used,shader_source,sizeof shader_source);
    hr=cached_compile(source,(size_t)used+sizeof shader_source-1,macros,"P","ps_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,&code,&errors);
    free(source);
    if(SUCCEEDED(hr))hr=ID3D11Device_CreatePixelShader(device,ID3D10Blob_GetBufferPointer(code),ID3D10Blob_GetBufferSize(code),NULL,&programs[i].shader);
    if(FAILED(hr))fprintf(stderr,"[HWGPU] program specialization failed %08lX; interpreter retained%s%s\n",hr,errors?": ":"",errors?(char *)ID3D10Blob_GetBufferPointer(errors):"");
    else {specializations++;fprintf(stderr,"[HWGPU] specialized general program %u (%u stages)\n",i,state->rc.control&255);}
    RELEASE(code);RELEASE(errors);
    return programs[i].shader?programs[i].shader:ps;
}
static int init(void)
{
    HRESULT hr; ID3DBlob *vcode=NULL,*pcode=NULL,*scode=NULL,*errors=NULL;
    IDXGIDevice *dxdev=NULL; IDXGIAdapter *adapter=NULL; DXGI_ADAPTER_DESC desc;
    D3D_FEATURE_LEVEL level; D3D11_BUFFER_DESC bd={0};
    D3D11_RASTERIZER_DESC rd={0};
    D3D11_INPUT_ELEMENT_DESC elements[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,16,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,32,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",1,DXGI_FORMAT_R32G32B32A32_FLOAT,0,48,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"FOG",0,DXGI_FORMAT_R32_FLOAT,0,64,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",1,DXGI_FORMAT_R32G32B32A32_FLOAT,0,68,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",2,DXGI_FORMAT_R32G32B32A32_FLOAT,0,84,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",3,DXGI_FORMAT_R32G32B32A32_FLOAT,0,100,D3D11_INPUT_PER_VERTEX_DATA,0}};
    if(initialized) return enabled;
    initialized=1;
    profile_enabled=getenv("RECOMP_RENDER_PROFILE")!=NULL;
    {const char *height=getenv("RECOMP_RENDER_HEIGHT");int h=height?atoi(height):480;
     if(h==480||h==720||h==1080||h==1440)render_scale=h/480.0f;}
    if(!getenv("RECOMP_HW_GPU") || !atoi(getenv("RECOMP_HW_GPU"))) return 0;
    /* All native device/context calls run on the FIFO consumer thread. */
    hr=D3D11CreateDevice(NULL,D3D_DRIVER_TYPE_HARDWARE,NULL,D3D11_CREATE_DEVICE_SINGLETHREADED,NULL,0,D3D11_SDK_VERSION,&device,&level,&context);
    if(FAILED(hr)) goto fail;
    {
        D3D11_FEATURE_DATA_D3D11_OPTIONS options={0};
        if(!getenv("RECOMP_HW_NO_CONSTANT_STREAM") &&
           SUCCEEDED(ID3D11Device_CheckFeatureSupport(device,D3D11_FEATURE_D3D11_OPTIONS,&options,sizeof options)) &&
           options.MapNoOverwriteOnDynamicConstantBuffer && options.ConstantBufferOffsetting &&
           SUCCEEDED(ID3D11DeviceContext_QueryInterface(context,&IID_ID3D11DeviceContext1,(void **)&context1)))constant_stream=1;
    }
    if(SUCCEEDED(ID3D11Device_QueryInterface(device,&IID_IDXGIDevice,(void **)&dxdev)) &&
       SUCCEEDED(IDXGIDevice_GetAdapter(dxdev,&adapter)) &&
       SUCCEEDED(IDXGIAdapter_GetDesc(adapter,&desc)))
        fprintf(stderr,"[HWGPU] hardware adapter: %ls (feature level %X)\n",desc.Description,level);
    RELEASE(adapter); RELEASE(dxdev);
    hr=cached_compile(shader_source,sizeof(shader_source)-1,interpreter_macros,"V","vs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,&vcode,&errors);
    if(FAILED(hr)) goto fail; RELEASE(errors);
    hr=cached_compile(shader_source,sizeof(shader_source)-1,interpreter_macros,"P","ps_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,&pcode,&errors);
    if(FAILED(hr)) goto fail; RELEASE(errors);
    hr=cached_compile(shader_source,sizeof(shader_source)-1,interpreter_macros,"P_simple","ps_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,&scode,&errors);
    if(FAILED(hr))goto fail;RELEASE(errors);
    hr=ID3D11Device_CreateVertexShader(device,ID3D10Blob_GetBufferPointer(vcode),ID3D10Blob_GetBufferSize(vcode),NULL,&vs);
    if(FAILED(hr)) goto fail;
    hr=ID3D11Device_CreatePixelShader(device,ID3D10Blob_GetBufferPointer(scode),ID3D10Blob_GetBufferSize(scode),NULL,&ps_simple);
    if(FAILED(hr))goto fail;
    hr=ID3D11Device_CreatePixelShader(device,ID3D10Blob_GetBufferPointer(pcode),ID3D10Blob_GetBufferSize(pcode),NULL,&ps);
    if(FAILED(hr)) goto fail;
    hr=ID3D11Device_CreateInputLayout(device,elements,8,ID3D10Blob_GetBufferPointer(vcode),ID3D10Blob_GetBufferSize(vcode),&layout);
    if(FAILED(hr)) goto fail;
    bd.ByteWidth=sizeof(vertices); bd.Usage=D3D11_USAGE_DYNAMIC;bd.BindFlags=D3D11_BIND_VERTEX_BUFFER;bd.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    hr=ID3D11Device_CreateBuffer(device,&bd,NULL,&vb); if(FAILED(hr)) goto fail;
    bd.ByteWidth=constant_stream?65536:sizeof(Constants);bd.Usage=D3D11_USAGE_DYNAMIC;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;bd.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    hr=ID3D11Device_CreateBuffer(device,&bd,NULL,&cb);if(FAILED(hr))goto fail;
    rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.ScissorEnable=TRUE;rd.DepthClipEnable=FALSE;
    hr=ID3D11Device_CreateRasterizerState(device,&rd,&raster);if(FAILED(hr))goto fail;
    RELEASE(vcode); RELEASE(pcode); RELEASE(scode); enabled=1;
    fprintf(stderr,"[HWGPU] full-resolution rasterizer enabled; unsupported programs use synchronized CPU fallback\n");
    return 1;
fail:
    fprintf(stderr,"[HWGPU] initialization failed %08lX%s%s; CPU rendering retained\n",hr,errors?": ":"",errors?(char *)ID3D10Blob_GetBufferPointer(errors):"");
    RELEASE(vcode);RELEASE(pcode);RELEASE(scode);RELEASE(errors);RELEASE(adapter);RELEASE(dxdev);
    RELEASE(layout);RELEASE(vs);RELEASE(ps);RELEASE(ps_simple);RELEASE(vb);RELEASE(cb);RELEASE(raster);RELEASE(context1);RELEASE(context);RELEASE(device);
    return 0;
}
/* Evicted small render targets still contain linear CPU rows. Remember a
 * content signature so a later swizzled texture alias can recover the layout
 * without retaining extra GPU images or misclassifying reused texture RAM. */
typedef struct {uint32_t base,w,h,pitch;uint64_t hash,used;} ColorLayout;
static ColorLayout color_layouts[1024];static unsigned color_layout_count;
static uint64_t color_layout_serial;
static uint64_t color_bytes_hash(const uint8_t *bytes,size_t length)
{
    uint64_t hash=14695981039346656037ull;
    for(size_t i=0;i<length;i++)hash=(hash^bytes[i])*1099511628211ull;
    return hash;
}
static void remember_color_layout(const Surface *s)
{
    if(s->w>256 || s->h>256 || s->pitch!=s->w*4)return;
    unsigned i;
    for(i=0;i<color_layout_count;i++)if(color_layouts[i].base==s->base)break;
    if(i==color_layout_count) {
        if(color_layout_count<1024)color_layout_count++;
        else {i=0;for(unsigned j=1;j<1024;j++)if(color_layouts[j].used<color_layouts[i].used)i=j;}
    }
    color_layouts[i]=(ColorLayout){s->base,s->w,s->h,s->pitch,
        color_bytes_hash(s->ram,(size_t)s->pitch*s->h),++color_layout_serial};
}
static void read_color(Surface *s)
{
    D3D11_MAPPED_SUBRESOURCE m; unsigned y;
    if(!s->dirty) return;
    ID3D11DeviceContext_CopyResource(context,(ID3D11Resource *)s->staging,(ID3D11Resource *)s->image);
    if(SUCCEEDED(ID3D11DeviceContext_Map(context,(ID3D11Resource *)s->staging,0,D3D11_MAP_READ,0,&m))) {
        for(y=0;y<s->rh;y++)memcpy(s->display+(size_t)y*s->rw,(uint8_t *)m.pData+(size_t)y*m.RowPitch,s->rw*4);
        for(y=0;y<s->h;y++) {
            uint32_t *dst=(uint32_t *)(s->ram+(size_t)y*s->pitch);
            const uint32_t *src=s->display+(size_t)(unsigned)(y*render_scale)*s->rw;
            for(unsigned x=0;x<s->w;x++)dst[x]=src[(unsigned)(x*render_scale)];
        }
        ID3D11DeviceContext_Unmap(context,(ID3D11Resource *)s->staging,0);s->dirty=0;remember_color_layout(s);readbacks++;
    }
}
static void read_depth(Depth *d)
{
    D3D11_MAPPED_SUBRESOURCE m; unsigned x,y;
    if(!d->dirty || !d->ram)return;
    ID3D11DeviceContext_CopyResource(context,(ID3D11Resource *)d->staging,(ID3D11Resource *)d->image);
    if(SUCCEEDED(ID3D11DeviceContext_Map(context,(ID3D11Resource *)d->staging,0,D3D11_MAP_READ,0,&m))) {
        for(y=0;y<1024;y++)for(x=0;x<1024;x++)d->ram[y*1024+x]=((float *)((uint8_t *)m.pData+(size_t)(unsigned)(y*render_scale)*m.RowPitch))[(unsigned)(x*render_scale)*2]*d->scale;
        for(y=0;y<1024;y++)for(x=0;x<1024;x++)d->stencil[y*1024+x]=((uint8_t *)m.pData)[(size_t)(unsigned)(y*render_scale)*m.RowPitch+(unsigned)(x*render_scale)*8+4];
        ID3D11DeviceContext_Unmap(context,(ID3D11Resource *)d->staging,0);d->dirty=0;
    }
}
/* CPU synchronization stores render-target pixels in linear rows. Rebuild
 * that GPU image before borrowing its texture view; Morton-decoding those
 * rows as a swizzled texture scrambles cached shadows into blocks. */
static void upload_color(Surface *s)
{
    for(unsigned y=0;y<s->rh;y++)for(unsigned x=0;x<s->rw;x++)
        s->display[(size_t)y*s->rw+x]=((uint32_t *)(s->ram+(size_t)(unsigned)(y/render_scale)*s->pitch))[(unsigned)(x/render_scale)];
    ID3D11DeviceContext_UpdateSubresource(context,(ID3D11Resource *)s->image,0,NULL,s->display,s->rw*4,0);
    s->valid=1;
}
static Surface *get_surface(const NvHwState *s)
{
    static uint64_t serial;
    unsigned i;int replaced=0; D3D11_TEXTURE2D_DESC td={0};Surface *t;
    for(i=0;i<nsurfaces;i++)if(surfaces[i].base==s->base && surfaces[i].pitch==s->pitch)break;
    if(i==nsurfaces && nsurfaces==MAX_SURFACES) {
        surface_evictions++;
        i=0;for(unsigned j=1;j<nsurfaces;j++)if(surfaces[j].used<surfaces[i].used)i=j;
        replaced=1;
        if(present_surface==&surfaces[i])present_surface=NULL;
    }
    if(i==nsurfaces || replaced || surfaces[i].h<s->height) {
        surface_creations++;
        int fresh=i==nsurfaces;
        if(fresh && nsurfaces==MAX_SURFACES){static int warned;if(!warned++)fprintf(stderr,"[HWGPU] surface cache full\n");return NULL;}
        t=&surfaces[i];
        if(!fresh) {
            /* Scissors can grow during HUD draws. Grow the existing target
             * instead of caching another copy of the same guest surface. */
            read_color(t);free(t->display);RELEASE(t->sample_view);RELEASE(t->view);RELEASE(t->image);RELEASE(t->staging);
            memset(t,0,sizeof *t);
        }
        t->base=s->base;t->pitch=s->pitch;t->w=s->width;t->h=s->height;t->ram=s->pixels;
        t->rw=(unsigned)(t->w*render_scale);t->rh=(unsigned)(t->h*render_scale);
        t->display=calloc((size_t)t->rw*t->rh,4);if(!t->display)return NULL;
        td.Width=t->rw;td.Height=t->rh;td.MipLevels=td.ArraySize=1;td.Format=DXGI_FORMAT_B8G8R8A8_UNORM;td.SampleDesc.Count=1;td.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        if(FAILED(ID3D11Device_CreateTexture2D(device,&td,NULL,&t->image)))return NULL;
        if(FAILED(ID3D11Device_CreateRenderTargetView(device,(ID3D11Resource *)t->image,NULL,&t->view))){RELEASE(t->image);return NULL;}
        {D3D11_SHADER_RESOURCE_VIEW_DESC sv={0};sv.Format=td.Format;sv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;sv.Texture2DArray.MipLevels=sv.Texture2DArray.ArraySize=1;
         if(FAILED(ID3D11Device_CreateShaderResourceView(device,(ID3D11Resource *)t->image,&sv,&t->sample_view)))return NULL;}
        td.BindFlags=0;td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(ID3D11Device_CreateTexture2D(device,&td,NULL,&t->staging))){RELEASE(t->image);RELEASE(t->view);return NULL;}
        if(fresh)nsurfaces++;
    }
    t=&surfaces[i];
    if(!t->valid)upload_color(t);
    t->used=++serial;return t;
}
static Depth *get_depth(const NvHwState *s)
{
    unsigned i,x;Depth *d;D3D11_TEXTURE2D_DESC td={0};
    struct {float z;uint32_t stencil;} *initial;
    if(!s->depth)return NULL;
    for(i=0;i<ndepths;i++)if(depths[i].offset==s->zeta)break;
    if(i==ndepths) {
        if(ndepths==4){static int warned;if(!warned++)fprintf(stderr,"[HWGPU] depth cache full: zeta=%08X\n",s->zeta);return NULL;}
        d=&depths[i];d->offset=s->zeta;d->ram=s->depth;d->scale=s->zscale;d->stencil=malloc(1024*1024);if(!d->stencil)return NULL;memset(d->stencil,s->stencil_clear&255,1024*1024);
        td.Width=td.Height=(unsigned)(1024*render_scale);td.MipLevels=td.ArraySize=1;td.SampleDesc.Count=1;td.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;td.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        if(FAILED(ID3D11Device_CreateTexture2D(device,&td,NULL,&d->image)))return NULL;
        if(FAILED(ID3D11Device_CreateDepthStencilView(device,(ID3D11Resource *)d->image,NULL,&d->view))){RELEASE(d->image);return NULL;}
        td.BindFlags=0;td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(ID3D11Device_CreateTexture2D(device,&td,NULL,&d->staging))){RELEASE(d->image);RELEASE(d->view);return NULL;}
        ndepths++;
    }
    d=&depths[i];
    if(!d->valid) {
        unsigned extent=(unsigned)(1024*render_scale);
        initial=malloc((size_t)extent*extent*sizeof *initial);if(!initial)return NULL;
        for(unsigned y=0;y<extent;y++)for(x=0;x<extent;x++){
            unsigned at=(unsigned)(y/render_scale)*1024+(unsigned)(x/render_scale);
            initial[(size_t)y*extent+x].z=s->depth[at]/s->zscale;
            initial[(size_t)y*extent+x].stencil=d->stencil[at];
        }
        ID3D11DeviceContext_UpdateSubresource(context,(ID3D11Resource *)d->image,0,NULL,initial,extent*8,0);free(initial);d->valid=1;
    }
    return d;
}
static Tex *get_texture(const NvHwState *s,NvHwTexel sample,void *opaque)
{
    static uint64_t serial;
    unsigned i,x,y;Tex *t;uint32_t *pixels;D3D11_TEXTURE2D_DESC td={0};
    if(s->program==0x20000) {
        uint32_t mode=s->rc.stage_program&31;
        if(!s->texture_valid || mode==0 || mode==4 || mode==5 || mode==17)return NULL;
    } else if((s->program&15)!=8 && ((s->program>>4)&15)!=8)return NULL;
    for(i=0;i<nsurfaces;i++)if(surfaces[i].base==s->texture_base) {
        Surface *source=&surfaces[i];
        if(getenv("RECOMP_SHADOW_TRACE")){static unsigned n;if(n++<160)fprintf(stderr,"[RT SAMPLE] base=%08X source=%ux%u pitch=%u valid=%d texture=%ux%u pitch=%u format=%X wrap=%u,%u target=%08X\n",source->base,source->w,source->h,source->pitch,source->valid,s->texture_w,s->texture_h,s->texture_pitch,s->texture_format,s->wrap_u,s->wrap_v,s->base);}
        /* A rendered image is already in GPU texel order. Reading it back as
         * linear RAM and then Morton-decoding it corrupts swizzled shadow maps.
         * Exact 32-bit aliases can reuse the image for either guest layout. */
        int linear=s->texture_format==0x12 || s->texture_format==0x1E;
        int swizzled=s->texture_format==0x06 || s->texture_format==0x07;
        if(source->base!=s->base && (linear || swizzled) &&
           !s->texture_cube && source->w==s->texture_w && source->h==s->texture_h &&
           (swizzled || source->pitch==s->texture_pitch)) {
            if(!source->valid)upload_color(source);
            surface_textures[i].view=source->sample_view;
            return &surface_textures[i];
        }
        read_color(source);
    }
    NvHwState linear_alias;
    if((s->texture_format==0x06 || s->texture_format==0x07) && !s->texture_cube)
        for(unsigned j=0;j<color_layout_count;j++) {
            ColorLayout *layout=&color_layouts[j];
            if(layout->base==s->texture_base && layout->w==s->texture_w && layout->h==s->texture_h &&
               s->texture_bytes && s->texture_size==(size_t)layout->pitch*layout->h &&
               layout->hash==color_bytes_hash(s->texture_bytes,s->texture_size)) {
                linear_alias=*s;linear_alias.texture_format=s->texture_format==0x07?0x1E:0x12;
                linear_alias.texture_pitch=layout->pitch;s=&linear_alias;
                layout->used=++color_layout_serial;break;
            }
        }
    int64_t lookup_start=hw_time();
    unsigned hint=((s->texture_base>>8)^(s->texture_base>>18))&1023u;
    i=texture_hints[hint]-1u;
    if(i>=ntextures || !texture_matches(&textures[i],s))
        for(i=0;i<ntextures;i++)if(texture_matches(&textures[i],s))break;
    hw_elapsed(10,lookup_start);int64_t validate_start=hw_time();
    if(i==ntextures) {
        if(ntextures==MAX_TEXTURES) {
            texture_evictions++;
            i=0;for(unsigned j=1;j<ntextures;j++)if(textures[j].used<textures[i].used)i=j;
            t=&textures[i];free(t->copy);RELEASE(t->view);RELEASE(t->image);memset(t,0,sizeof *t);
        }
        t=&textures[i];t->base=s->texture_base;t->fmt=s->texture_format|(s->texture_cube?0x80000000u:0);t->w=s->texture_w;t->h=s->texture_h;t->pitch=s->texture_pitch;t->palette=s->texture_palette;t->bytes=s->texture_size;
        if(t->w>=4 && t->h>=4 && !(t->w&3) && !(t->h&3))
            t->block_bytes=s->texture_format==0x0C?8:(s->texture_format==0x0E || s->texture_format==0x0F)?16:0;
        t->copy=malloc(t->bytes);if(!t->copy)return NULL;
        td.Width=t->w;td.Height=t->h;td.MipLevels=1;td.ArraySize=s->texture_cube?6:1;td.Format=DXGI_FORMAT_B8G8R8A8_UNORM;td.SampleDesc.Count=1;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if(t->block_bytes)td.Format=s->texture_format==0x0C?DXGI_FORMAT_BC1_UNORM:s->texture_format==0x0E?DXGI_FORMAT_BC2_UNORM:DXGI_FORMAT_BC3_UNORM;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv={0};sv.Format=td.Format;sv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;sv.Texture2DArray.MipLevels=1;sv.Texture2DArray.ArraySize=td.ArraySize;
        if(FAILED(ID3D11Device_CreateTexture2D(device,&td,NULL,&t->image)) || FAILED(ID3D11Device_CreateShaderResourceView(device,(ID3D11Resource *)t->image,&sv,&t->view))) {free(t->copy);RELEASE(t->image);RELEASE(t->view);memset(t,0,sizeof *t);return NULL;}
        if(ntextures<MAX_TEXTURES)ntextures++;
    } else {
        texture_hints[hint]=i+1;
        texture_validated_bytes+=s->texture_size;
        if(!memcmp(textures[i].copy,s->texture_bytes,s->texture_size) &&
            (!s->texture_palette || (s->palette_bytes && !memcmp(textures[i].palette_copy,s->palette_bytes,1024)))) {
            hw_elapsed(11,validate_start);texture_hits++;textures[i].used=++serial;return &textures[i];
        }
    }
    hw_elapsed(11,validate_start);int64_t decode_start=hw_time();
    texture_hints[hint]=i+1;
    t=&textures[i];t->used=++serial;
    texture_format_bytes[s->texture_format&255]+=(uint64_t)t->w*t->h*4*(s->texture_cube?6:1);
    if(t->block_bytes) {
        unsigned faces=s->texture_cube?6:1;
        for(unsigned face=0;face<faces;face++)
            ID3D11DeviceContext_UpdateSubresource(context,(ID3D11Resource *)t->image,face,NULL,
                s->texture_bytes+(size_t)face*(s->texture_size/faces),((t->w+3)/4)*t->block_bytes,0);
        texture_uploads++;texture_uploaded_bytes+=s->texture_size;
        memcpy(t->copy,s->texture_bytes,s->texture_size);
        return t;
    }
    pixels=malloc((size_t)t->w*t->h*4);if(!pixels)return NULL;
    for(unsigned face=0;face<(s->texture_cube?6u:1u);face++) {
        const uint8_t *source=s->texture_bytes+(size_t)face*(s->texture_size/(s->texture_cube?6:1));
        if((s->texture_format==6 || s->texture_format==7) && !(t->w&(t->w-1)) && !(t->h&(t->h-1))) {
            xbox_unswizzle_rect(pixels,source,t->w,t->h,4);
            if(s->texture_format==7)for(size_t at=0;at<(size_t)t->w*t->h;at++)pixels[at]|=0xFF000000;
        } else if(s->texture_format==0x12 || s->texture_format==0x1E) {
            ID3D11DeviceContext_UpdateSubresource(context,(ID3D11Resource *)t->image,face,NULL,source,s->texture_pitch,0);
            continue;
        } else {
            for(y=0;y<t->h;y++)for(x=0;x<t->w;x++)if(!sample(opaque,x,y+face*t->h,&pixels[y*t->w+x])){free(pixels);return NULL;}
        }
        ID3D11DeviceContext_UpdateSubresource(context,(ID3D11Resource *)t->image,face,NULL,pixels,t->w*4,0);
    }
    free(pixels);
    hw_elapsed(12,decode_start);
    texture_uploads++;texture_uploaded_bytes+=(uint64_t)t->w*t->h*4*(s->texture_cube?6:1);
    memcpy(t->copy,s->texture_bytes,s->texture_size);
    if(s->texture_palette && s->palette_bytes)memcpy(t->palette_copy,s->palette_bytes,1024);
    return t;
}
static D3D11_BLEND blend_factor(unsigned v)
{
    switch(v){case 0:return D3D11_BLEND_ZERO;case 1:return D3D11_BLEND_ONE;case 0x300:return D3D11_BLEND_SRC_COLOR;case 0x301:return D3D11_BLEND_INV_SRC_COLOR;case 0x302:return D3D11_BLEND_SRC_ALPHA;case 0x303:return D3D11_BLEND_INV_SRC_ALPHA;case 0x304:return D3D11_BLEND_DEST_ALPHA;case 0x305:return D3D11_BLEND_INV_DEST_ALPHA;case 0x306:return D3D11_BLEND_DEST_COLOR;case 0x307:return D3D11_BLEND_INV_DEST_COLOR;case 0x308:return D3D11_BLEND_SRC_ALPHA_SAT;case 0x8001:case 0x8003:return D3D11_BLEND_BLEND_FACTOR;case 0x8002:case 0x8004:return D3D11_BLEND_INV_BLEND_FACTOR;default:return D3D11_BLEND_ONE;}
}
static D3D11_BLEND alpha_factor(D3D11_BLEND v)
{
    switch(v){case D3D11_BLEND_SRC_COLOR:return D3D11_BLEND_SRC_ALPHA;case D3D11_BLEND_INV_SRC_COLOR:return D3D11_BLEND_INV_SRC_ALPHA;case D3D11_BLEND_DEST_COLOR:return D3D11_BLEND_DEST_ALPHA;case D3D11_BLEND_INV_DEST_COLOR:return D3D11_BLEND_INV_DEST_ALPHA;default:return v;}
}
#define STATE_CACHE(name,Type,Desc,Create) \
static HRESULT name(const Desc *desc,Type **state) { \
    static struct {Desc desc;Type *state;} cache[128];static unsigned count;unsigned i;HRESULT hr; \
    for(i=0;i<count;i++)if(!memcmp(&cache[i].desc,desc,sizeof *desc)){ \
        *state=cache[i].state;IUnknown_AddRef((IUnknown *)*state);return S_OK;} \
    hr=Create(device,desc,state); \
    if(SUCCEEDED(hr) && count<128){cache[count].desc=*desc;cache[count++].state=*state;IUnknown_AddRef((IUnknown *)*state);} \
    return hr; }
STATE_CACHE(cached_blend,ID3D11BlendState,D3D11_BLEND_DESC,ID3D11Device_CreateBlendState)
STATE_CACHE(cached_depth,ID3D11DepthStencilState,D3D11_DEPTH_STENCIL_DESC,ID3D11Device_CreateDepthStencilState)
STATE_CACHE(cached_sampler,ID3D11SamplerState,D3D11_SAMPLER_DESC,ID3D11Device_CreateSamplerState)
STATE_CACHE(cached_raster,ID3D11RasterizerState,D3D11_RASTERIZER_DESC,ID3D11Device_CreateRasterizerState)
#undef STATE_CACHE
static D3D11_STENCIL_OP stencil_op(uint32_t op)
{
    switch(op) {
    case 0:return D3D11_STENCIL_OP_ZERO;case 0x1E01:return D3D11_STENCIL_OP_REPLACE;
    case 0x1E02:return D3D11_STENCIL_OP_INCR_SAT;case 0x1E03:return D3D11_STENCIL_OP_DECR_SAT;
    case 0x150A:return D3D11_STENCIL_OP_INVERT;case 0x8507:return D3D11_STENCIL_OP_INCR;
    case 0x8508:return D3D11_STENCIL_OP_DECR;default:return D3D11_STENCIL_OP_KEEP;
    }
}
/* Both generated shadows and static scenery masks need reconstruction.
 * Opaque/depth-writing material maps keep the title's requested filter. */
static int soft_world_mask_texture(const Tex *texture)
{
    if(!texture||!batch.blend)return 0;
    int alpha=batch.src==0x302&&batch.dst==0x303;
    int multiply=(batch.src==0&&(batch.dst==0x300||batch.dst==0x306))||(batch.dst==0&&(batch.src==0x306||batch.src==0x300));
    /* Environment atlases can exceed 256 texels and some scenery passes
     * write depth. Neither makes their magnified masks opaque material. */
    if(!alpha&&!multiply)return 0;
    for(unsigned i=0;i<nsurfaces;i++)if(texture==&surface_textures[i])return surfaces[i].w&&surfaces[i].h;
    return texture->w&&texture->h;
}
void nvhw_flush(void)
{
    D3D11_MAPPED_SUBRESOURCE map; D3D11_VIEWPORT vp={0};D3D11_RECT rect;
    D3D11_BLEND_DESC bd={0}; D3D11_DEPTH_STENCIL_DESC dd={0};D3D11_SAMPLER_DESC sd={0};
    ID3D11BlendState *blend=NULL;ID3D11DepthStencilState *depth=NULL;ID3D11SamplerState *sampler=NULL;
    ID3D11RasterizerState *draw_raster=NULL;D3D11_RASTERIZER_DESC rd={0};
    UINT stride=sizeof(Vertex),offset=0;Constants c={0};float factor[4];unsigned k;D3D11_BLEND_OP op;
    if(!nvertices)return;
    int64_t profile_start=hw_time();
    if(!batch_vertex_program) {
        if(FAILED(ID3D11DeviceContext_Map(context,(ID3D11Resource *)vb,0,D3D11_MAP_WRITE_DISCARD,0,&map)))goto done;
        memcpy(map.pData,vertices,nvertices*sizeof(Vertex));ID3D11DeviceContext_Unmap(context,(ID3D11Resource *)vb,0);
    }
    vp.Width=(float)target->rw;vp.Height=(float)target->rh;vp.MaxDepth=1;
    rect.left=batch.clip_x;rect.top=batch.clip_y;rect.right=rect.left+batch.clip_w;rect.bottom=rect.top+batch.clip_h;
    rect.left=(LONG)(rect.left*render_scale);rect.right=(LONG)(rect.right*render_scale);
    rect.top=(LONG)(rect.top*render_scale);rect.bottom=(LONG)(rect.bottom*render_scale);
    bd.RenderTarget[0].BlendEnable=batch.blend;
    bd.RenderTarget[0].SrcBlend=blend_factor(batch.src);bd.RenderTarget[0].DestBlend=blend_factor(batch.dst);
    op=batch.equation==0x8007?D3D11_BLEND_OP_MIN:batch.equation==0x8008?D3D11_BLEND_OP_MAX:batch.equation==0x800A?D3D11_BLEND_OP_SUBTRACT:batch.equation==0x800B?D3D11_BLEND_OP_REV_SUBTRACT:D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].BlendOp=bd.RenderTarget[0].BlendOpAlpha=op;
    bd.RenderTarget[0].SrcBlendAlpha=alpha_factor(bd.RenderTarget[0].SrcBlend);bd.RenderTarget[0].DestBlendAlpha=alpha_factor(bd.RenderTarget[0].DestBlend);
    bd.RenderTarget[0].RenderTargetWriteMask=((batch.color_mask&0x10000)?1:0)|((batch.color_mask&0x100)?2:0)|((batch.color_mask&1)?4:0)|((batch.color_mask&0x1000000)?8:0);
    if(FAILED(cached_blend(&bd,&blend)))goto done;
    dd.DepthEnable=batch.depth_test && depth_target;
    dd.DepthWriteMask=batch.depth_test && batch.depth_write?D3D11_DEPTH_WRITE_MASK_ALL:D3D11_DEPTH_WRITE_MASK_ZERO;
    dd.DepthFunc=batch.depth_test && batch.depth_func>=0x200 && batch.depth_func<=0x207 ? (D3D11_COMPARISON_FUNC)(batch.depth_func-0x200+1):D3D11_COMPARISON_ALWAYS;
    dd.StencilEnable=batch.stencil_enable && depth_target;
    dd.StencilReadMask=(UINT8)batch.stencil_read_mask;dd.StencilWriteMask=(UINT8)batch.stencil_write_mask;
    dd.FrontFace.StencilFunc=batch.stencil_func>=0x200 && batch.stencil_func<=0x207?(D3D11_COMPARISON_FUNC)(batch.stencil_func-0x200+1):D3D11_COMPARISON_ALWAYS;
    dd.FrontFace.StencilFailOp=stencil_op(batch.stencil_fail);dd.FrontFace.StencilDepthFailOp=stencil_op(batch.stencil_zfail);dd.FrontFace.StencilPassOp=stencil_op(batch.stencil_zpass);
    dd.BackFace=dd.FrontFace;
    if(FAILED(cached_depth(&dd,&depth)))goto done;
    sd.Filter=(batch.texture_filter>>24&15)==2 || (batch.texture_filter>>16&255)==2 || (batch.texture_filter>>16&255)==4 || (batch.texture_filter>>16&255)==6 ? D3D11_FILTER_MIN_MAG_MIP_LINEAR:D3D11_FILTER_MIN_MAG_MIP_POINT;
    /* Retail pause/HUD sprites use point sampling at 480p. At a higher
     * internal resolution, interpolate those screen-space images rather than
     * enlarging each atlas texel into a hard square. Preserve 3D filtering. */
    if(render_scale>1&&!batch_vertex_program&&!batch.depth_test)sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    /* Smooth small translucent/multiplicative world masks, including static
     * scenery shadows, without changing opaque material filtering. */
    if(soft_world_mask_texture(texture_target))sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU=batch.wrap_u==1?D3D11_TEXTURE_ADDRESS_WRAP:D3D11_TEXTURE_ADDRESS_CLAMP;sd.AddressV=batch.wrap_v==1?D3D11_TEXTURE_ADDRESS_WRAP:D3D11_TEXTURE_ADDRESS_CLAMP;sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
    if(FAILED(cached_sampler(&sd,&sampler)))goto done;
    rd.FillMode=D3D11_FILL_SOLID;rd.ScissorEnable=TRUE;rd.DepthClipEnable=batch.depth_clip;
    if(batch.polygon_offset){rd.DepthBias=(INT)batch.offset_bias;rd.SlopeScaledDepthBias=batch.offset_scale;}
    rd.CullMode=!batch.cull_enable?D3D11_CULL_NONE:batch.cull_face==0x404?D3D11_CULL_FRONT:D3D11_CULL_BACK;
    rd.FrontCounterClockwise=batch.front_face==0x901;
    if(FAILED(cached_raster(&rd,&draw_raster)))goto done;
    c.size[0]=(float)target->w;c.size[1]=(float)target->h;c.size[2]=batch.zscale;
    c.shader[0]=batch.program;c.shader[1]=batch.alpha_test;c.shader[2]=batch.alpha_func;c.shader[3]=batch.alpha_ref&255;
    memcpy(c.constant0,batch.constant0,16);
    memcpy(c.constant1,batch.constant1,16);
    if(batch.program==0x20000)for(k=0;k<8;k++) {
        nv2a_rc_unpack(batch.rc.factor0[k],c.factors0[k]);nv2a_rc_unpack(batch.rc.factor1[k],c.factors1[k]);
        c.words[k][0]=batch.rc.color_icw[k];c.words[k][1]=batch.rc.alpha_icw[k];
        c.words[k][2]=batch.rc.color_ocw[k];c.words[k][3]=batch.rc.alpha_ocw[k];
    }
    c.rc[0]=batch.rc.control;c.rc[1]=batch.rc.stage_program;c.rc[2]=batch.rc.final0;c.rc[3]=batch.rc.final1;
    nv2a_rc_unpack(batch.rc.final_c0,c.final0);nv2a_rc_unpack(batch.rc.final_c1,c.final1);
    nv2a_rc_unpack(batch.fog_color,c.fogcolor);{float r=c.fogcolor[0];c.fogcolor[0]=c.fogcolor[2];c.fogcolor[2]=r;}
    memcpy(c.fogparams,batch.fog_params,8);
    c.fogflags[0]=batch.fog_enable;c.fogflags[1]=batch.fog_mode;c.fogflags[2]=batch.clip_plane_mode;
    c.fogflags[3]=batch.program==0x20000?batch.texture_valid:1;
    c.texture[0]=batch.normalized?1.0f:1.0f/(float)(batch.texture_w?batch.texture_w:1);c.texture[1]=batch.normalized?1.0f:1.0f/(float)(batch.texture_h?batch.texture_h:1);
    c.texture_control[0]=batch.rc.dot_mapping;c.texture_control[1]=batch.rc.other_stage_input;
    if(batch_vertex_program)memcpy(c.vertex_constants,batch_vertex_constants,sizeof batch_vertex_constants);
    for(k=0;k<4;k++) {
        const NvHwTexture *t=k?&batch.extra_textures[k-1]:NULL;
        c.stage_size[k][0]=k?(t->normalized?1.0f:1.0f/(float)(t->w?t->w:1)):c.texture[0];
        c.stage_size[k][1]=k?(t->normalized?1.0f:1.0f/(float)(t->h?t->h:1)):c.texture[1];
        c.stage_flags[k][0]=k?t->valid:batch.texture_valid;
        c.stage_flags[k][1]=k?t->cube:batch.texture_cube;
        unsigned format=k?t->format:batch.texture_format;
        c.stage_flags[k][2]=format==0x1E || format==0x07;
        /* Reconstruct only projected, generated shadow masks. Scenery atlases,
         * HUD sprites and the title's intermediate blur passes retain their
         * original sampling. Four bilinear taps remove the 64-texel grid. */
        Tex *sampled=k?extra_targets[k-1]:texture_target;
        if(soft_world_mask_texture(sampled) && batch.depth_test && !batch.depth_write)
            for(unsigned j=0;j<nsurfaces;j++)
                if(sampled==&surface_textures[j] && surfaces[j].w==64 && surfaces[j].h==64) {
                    c.stage_flags[k][3]=1;
                    c.stage_size[k][2]=1.0f/surfaces[j].rw;
                    c.stage_size[k][3]=1.0f/surfaces[j].rh;
                    break;
                }
    }

    /* Append aligned constant ranges while earlier draws remain in flight. */
    unsigned constant_bytes=(sizeof c+255)&~255u,constant_offset=0;
    if(constant_stream) {
        if(constant_cursor+constant_bytes>65536)constant_cursor=0;
        constant_offset=constant_cursor;
    }
    hw_elapsed(3,profile_start);profile_start=hw_time();
    if(FAILED(ID3D11DeviceContext_Map(context,(ID3D11Resource *)cb,0,
        constant_offset?D3D11_MAP_WRITE_NO_OVERWRITE:D3D11_MAP_WRITE_DISCARD,0,&map)))goto done;
    memcpy((uint8_t *)map.pData+constant_offset,&c,sizeof c);
    ID3D11DeviceContext_Unmap(context,(ID3D11Resource *)cb,0);
    if(constant_stream)constant_cursor+=constant_bytes;
    hw_elapsed(4,profile_start);profile_start=hw_time();
    for(k=0;k<4;k++)factor[k]=(float)((batch.blend_color >> (k==0?16:k==1?8:k==2?0:24))&255)/255.0f;
    ID3D11DeviceContext_OMSetRenderTargets(context,1,&target->view,depth_target?depth_target->view:NULL);
    ID3D11DeviceContext_OMSetBlendState(context,blend,factor,~0u);ID3D11DeviceContext_OMSetDepthStencilState(context,depth,batch.stencil_ref&255);
    ID3D11DeviceContext_RSSetState(context,draw_raster);ID3D11DeviceContext_RSSetViewports(context,1,&vp);ID3D11DeviceContext_RSSetScissorRects(context,1,&rect);
    { ID3D11Buffer *buffer=batch_vertex_program?raw_vb:vb;
      stride=batch_vertex_program?batch_vertex_program->stride:sizeof(Vertex);
      offset=batch_vertex_program?raw_vertex_offset:0;
      ID3D11DeviceContext_IASetInputLayout(context,batch_vertex_program?batch_vertex_program->layout:layout);
      ID3D11DeviceContext_IASetVertexBuffers(context,0,1,&buffer,&stride,&offset);
    }
    ID3D11DeviceContext_IASetPrimitiveTopology(context,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(context,batch_vertex_program?batch_vertex_program->shader:vs,NULL,0);ID3D11DeviceContext_PSSetShader(context,batch.program==0x20000?general_shader(&batch):ps_simple,NULL,0);
    if(constant_stream) {
        UINT first=constant_offset/16,count=constant_bytes/16;
        ID3D11DeviceContext1_VSSetConstantBuffers1(context1,0,1,&cb,&first,&count);
        ID3D11DeviceContext1_PSSetConstantBuffers1(context1,0,1,&cb,&first,&count);
    } else {ID3D11DeviceContext_VSSetConstantBuffers(context,0,1,&cb);ID3D11DeviceContext_PSSetConstantBuffers(context,0,1,&cb);}
    { ID3D11ShaderResourceView *views[4]={texture_target?texture_target->view:NULL};
      for(k=1;k<4;k++)views[k]=extra_targets[k-1]?extra_targets[k-1]->view:NULL;
      ID3D11DeviceContext_PSSetShaderResources(context,0,4,views); }
    for(k=1;k<4;k++) {
        if(batch.program!=0x20000 || !((batch.rc.stage_program>>(k*5))&31))continue;
        const NvHwTexture *t=&batch.extra_textures[k-1];ID3D11SamplerState *ss=NULL;
        sd.Filter=(t->filter>>24&15)==2 || (t->filter>>16&255)==2 || (t->filter>>16&255)==4 || (t->filter>>16&255)==6 ? D3D11_FILTER_MIN_MAG_MIP_LINEAR:D3D11_FILTER_MIN_MAG_MIP_POINT;
        if(soft_world_mask_texture(extra_targets[k-1]))sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU=t->wrap_u==1?D3D11_TEXTURE_ADDRESS_WRAP:D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.AddressV=t->wrap_v==1?D3D11_TEXTURE_ADDRESS_WRAP:D3D11_TEXTURE_ADDRESS_CLAMP;
        if(SUCCEEDED(cached_sampler(&sd,&ss))){ID3D11DeviceContext_PSSetSamplers(context,k,1,&ss);RELEASE(ss);}
    }
    ID3D11DeviceContext_PSSetSamplers(context,0,1,&sampler);
    if(batch_vertex_program) {
        ID3D11DeviceContext_IASetIndexBuffer(context,raw_ib,DXGI_FORMAT_R16_UINT,raw_index_offset);
        ID3D11DeviceContext_DrawIndexed(context,raw_index_count,0,0);
    } else ID3D11DeviceContext_Draw(context,nvertices,0);
    hw_elapsed(5,profile_start);
    target->dirty=1;if(depth_target && ((batch.depth_test && batch.depth_write) || batch.stencil_enable))depth_target->dirty=1;draws++;
done:
    RELEASE(blend);RELEASE(depth);RELEASE(sampler);RELEASE(draw_raster);nvertices=0;batch_vertex_program=NULL;
}
int nvhw_program_batch(const NvHwState *s,const float (*input)[16][4],uint32_t count,
                      const uint16_t *indices,uint32_t index_count,const uint32_t (*words)[4],uint32_t length,
                      const float (*constants)[4],NvHwTexel sample,void *opaque)
{
    D3D11_BUFFER_DESC bd={0};D3D11_MAPPED_SUBRESOURCE map;HwVertexProgram *program;
    Nv2aVshOutput dummy={0};
    if(s->cull_enable && s->cull_face==0x408)return 1;
    static int no_stream=-1;
    if(no_stream<0)no_stream=getenv("RECOMP_HW_NO_STREAM")!=NULL;
    if(!init() || count>4096 || index_count>12288 || !index_count)return 0;
    nvhw_flush();int64_t profile_start=hw_time();program=vertex_program(words,length);hw_elapsed(0,profile_start);if(!program)return 0;
    profile_start=hw_time();
    if(!raw_vb) {
        bd.ByteWidth=16384*256;bd.Usage=D3D11_USAGE_DYNAMIC;bd.BindFlags=D3D11_BIND_VERTEX_BUFFER|D3D11_BIND_INDEX_BUFFER;bd.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if(FAILED(ID3D11Device_CreateBuffer(device,&bd,NULL,&raw_vb)))return 0;
        raw_ib=raw_vb;IUnknown_AddRef((IUnknown *)raw_ib);
    }
    if(!raw_ib)return 0;
    if(no_stream)raw_vertex_cursor=raw_index_cursor=0;
    unsigned bytes=(count*program->stride+index_count*2+15)&~15u;
    if(raw_vertex_cursor+bytes>16384*256)raw_vertex_cursor=0;
    if(FAILED(ID3D11DeviceContext_Map(context,(ID3D11Resource *)raw_vb,0,raw_vertex_cursor?D3D11_MAP_WRITE_NO_OVERWRITE:D3D11_MAP_WRITE_DISCARD,0,&map)))return 0;
    raw_vertex_offset=raw_vertex_cursor;raw_index_offset=raw_vertex_offset+count*program->stride;
    for(unsigned vertex=0;vertex<count;vertex++)for(unsigned attr=0;attr<program->input_count;attr++)
        memcpy((uint8_t *)map.pData+raw_vertex_offset+vertex*program->stride+attr*16,input[vertex][program->inputs[attr]],16);
    memcpy((uint8_t *)map.pData+raw_index_offset,indices,index_count*2);raw_vertex_cursor+=bytes;
    ID3D11DeviceContext_Unmap(context,(ID3D11Resource *)raw_vb,0);
    hw_elapsed(1,profile_start);
    if(!nvhw_triangle(s,&dummy,&dummy,&dummy,sample,opaque))return 0;
    nvertices=count;triangles+=index_count/3-1;raw_index_count=index_count;batch_vertex_program=program;
    memcpy(batch_vertex_constants,constants,sizeof batch_vertex_constants);
    nvhw_flush();return 1;
}
int nvhw_triangle(const NvHwState *s,const Nv2aVshOutput *a,const Nv2aVshOutput *b,const Nv2aVshOutput *c,NvHwTexel sample,void *opaque)
{
    const Nv2aVshOutput *v[3]={a,b,c};unsigned i;
    if(s->cull_enable && s->cull_face==0x408)return 1;
    if(!init())return 0;
    if(nvertices && (memcmp(&batch,s,sizeof batch) || nvertices+3>MAX_VERTICES))nvhw_flush();
    if(!nvertices) {
        int64_t profile_start=hw_time();
        batch=*s;int64_t part=hw_time();target=get_surface(s);hw_elapsed(6,part);if(!target)return 0;
        part=hw_time();depth_target=get_depth(s);hw_elapsed(7,part);if(s->depth && !depth_target)return 0;
        part=hw_time();texture_target=get_texture(s,sample,opaque);hw_elapsed(8,part);part=hw_time();
        for(i=1;i<4;i++) {
            const NvHwTexture *t=&s->extra_textures[i-1];NvHwState stage=*s;
            extra_targets[i-1]=NULL;
            if(s->program!=0x20000 || !t->valid)continue;
            stage.rc.stage_program=(s->rc.stage_program>>(i*5))&31;
            stage.texture_base=t->base;stage.texture_format=t->format;stage.texture_w=t->w;stage.texture_h=t->h;stage.texture_pitch=t->pitch;
            stage.texture_palette=t->palette;stage.palette_bytes=t->palette_bytes;stage.texture_filter=t->filter;
            stage.texture_bytes=t->bytes;stage.texture_size=t->size;stage.texture_valid=t->valid;stage.texture_cube=t->cube;
            extra_targets[i-1]=get_texture(&stage,sample,t->opaque);
            if(t->valid && stage.rc.stage_program>=1 && stage.rc.stage_program<=9 && stage.rc.stage_program!=4 && stage.rc.stage_program!=5 && !extra_targets[i-1])return 0;
        }
        hw_elapsed(9,part);

        if(s->program==0x20000) {
            uint32_t mode=s->rc.stage_program&31;
            if(s->texture_valid && mode>=1 && mode<=3 && !texture_target){static unsigned reports;if(reports++<8)fprintf(stderr,"[HWGPU] texture upload unavailable: base=%X format=%X size=%ux%u bytes=%u cache=%u\n",s->texture_base,s->texture_format,s->texture_w,s->texture_h,s->texture_size,ntextures);return 0;}
        } else if(((s->program&15)==8 || ((s->program>>4)&15)==8) && !texture_target)return 0;
        hw_elapsed(2,profile_start);
    }
    for(i=0;i<3;i++){memcpy(vertices[nvertices].pos,v[i]->pos,16);memcpy(vertices[nvertices].color,v[i]->d0,16);memcpy(vertices[nvertices].uv,v[i]->tex[0],16);memcpy(vertices[nvertices].secondary,v[i]->d1,16);vertices[nvertices].fog=v[i]->fog[0];memcpy(vertices[nvertices].uv1,v[i]->tex[1],16);memcpy(vertices[nvertices].uv2,v[i]->tex[2],16);memcpy(vertices[nvertices].uv3,v[i]->tex[3],16);nvertices++;}
    triangles++;return 1;
}
static ID3D11Query *zpass_query;
static int zpass_active;
static uint64_t zpass_result;
int nvhw_zpass_available(void) {
    D3D11_QUERY_DESC q={D3D11_QUERY_OCCLUSION,0};
    if(!init())return 0;
    if(!zpass_query && FAILED(ID3D11Device_CreateQuery(device,&q,&zpass_query)))return 0;
    return 1;
}
static void zpass_finish(void) {
    if(zpass_active) {
        UINT64 samples=0;HRESULT hr;
        nvhw_flush();ID3D11DeviceContext_End(context,(ID3D11Asynchronous *)zpass_query);
        ID3D11DeviceContext_Flush(context);
        while((hr=ID3D11DeviceContext_GetData(context,(ID3D11Asynchronous *)zpass_query,&samples,sizeof samples,0))==S_FALSE)Sleep(0);
        if(SUCCEEDED(hr))zpass_result+=(uint64_t)(samples/(render_scale*render_scale));
        zpass_active=0;
    }
}
void nvhw_zpass_enable(int on) {
    if(!nvhw_zpass_available())return;
    if(on && !zpass_active){nvhw_flush();ID3D11DeviceContext_Begin(context,(ID3D11Asynchronous *)zpass_query);zpass_active=1;}
    else if(!on)zpass_finish();
}
uint32_t nvhw_zpass_read(int reset) {
    int restart=zpass_active;uint32_t result;
    zpass_finish();result=(uint32_t)zpass_result;
    if(reset)zpass_result=0;
    if(restart)nvhw_zpass_enable(1);
    return result;
}
void nvhw_cpu_begin(void)
{
    unsigned i;if(!enabled)return;nvhw_flush();fallbacks++;
    for(i=0;i<nsurfaces;i++){read_color(&surfaces[i]);surfaces[i].valid=0;}
    for(i=0;i<ndepths;i++){read_depth(&depths[i]);depths[i].valid=0;}
}
void nvhw_stencil_clear(uint32_t zeta,uint32_t value)
{
    if(!enabled)return;nvhw_flush();
    for(unsigned i=0;i<ndepths;i++)if(depths[i].offset==zeta) {
        ID3D11DeviceContext_ClearDepthStencilView(context,depths[i].view,D3D11_CLEAR_STENCIL,1,(UINT8)value);
        memset(depths[i].stencil,value&255,1024*1024);
    }
}
void nvhw_present(uint32_t base)
{
    unsigned i;if(!enabled)return;nvhw_flush();
    present_surface=NULL;
    int presented=0;
    for(i=0;i<nsurfaces;i++)if(surfaces[i].base==base){
        Surface *surface=&surfaces[i];static ULONGLONG capture_time;
        int restart_query=zpass_active;if(restart_query)zpass_finish();
        int direct=surface->valid && window_present(surface);presented|=direct;
        if(restart_query)nvhw_zpass_enable(1);
        ULONGLONG now=GetTickCount64();
        if(!direct || (getenv("RECOMP_FB_DUMP") && now-capture_time>=1000)) {read_color(surface);capture_time=now;}
        present_surface=surface;
    }
    if(!presented)InterlockedExchange(&direct_present_active,0);

}
const uint32_t *nvhw_present_pixels(uint32_t base,uint32_t *w,uint32_t *h)
{
    Surface *s=present_surface;
    if(!s||!s->valid||s->dirty||s->base!=base)return NULL;
    *w=s->rw;*h=s->rh;return s->display;
}
void nvhw_clear(uint32_t base,uint32_t pitch,uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t param,uint32_t color,uint32_t zeta,float z)
{
    unsigned i;float rgba[4];if(!enabled)return;nvhw_flush();
    if(param&0xF0)for(i=0;i<nsurfaces;i++)if(surfaces[i].base==base && surfaces[i].pitch==pitch) {
        Surface *s=&surfaces[i];
        if(x || y || w!=s->w || h!=s->h){read_color(s);s->valid=0;continue;}
        rgba[0]=(float)(color>>16&255)/255;rgba[1]=(float)(color>>8&255)/255;rgba[2]=(float)(color&255)/255;rgba[3]=(float)(color>>24)/255;
        ID3D11DeviceContext_ClearRenderTargetView(context,s->view,rgba);s->dirty=1;s->valid=1;
    }
    if(param&1)for(i=0;i<ndepths;i++)if(depths[i].offset==zeta){ID3D11DeviceContext_ClearDepthStencilView(context,depths[i].view,D3D11_CLEAR_DEPTH,z,0);depths[i].dirty=0;depths[i].valid=1;}
}
void nvhw_report(void)
{
    if(enabled && profile_enabled){static int64_t previous[13];LARGE_INTEGER f;QueryPerformanceFrequency(&f);fprintf(stderr,"[HWGPU PERF] shader/input/targets/state/constants/submit/color/depth/tex0/extra/lookup/validation/decode:");for(unsigned i=0;i<13;i++){fprintf(stderr," %.3f",(double)(profile_ticks[i]-previous[i])/f.QuadPart);previous[i]=profile_ticks[i];}fprintf(stderr," seconds since report; constant streaming=%d; surfaces=%u created=%llu evicted=%llu\n",constant_stream,nsurfaces,surface_creations,surface_evictions);fprintf(stderr,"[HWGPU FORMATS] checked=%llu bytes; decoded:",texture_validated_bytes);for(unsigned i=0;i<256;i++)if(texture_format_bytes[i])fprintf(stderr," %X=%llu",i,texture_format_bytes[i]);fprintf(stderr,"\n");}
    if(enabled && profile_enabled)fprintf(stderr,"[HWGPU TEXTURES] %u resident, %llu uploads, %llu hits, %llu evictions, %llu uploaded bytes\n",ntextures,texture_uploads,texture_hits,texture_evictions,texture_uploaded_bytes);
    if(enabled)fprintf(stderr,"[HWGPU] %llu triangles, %llu draws, %llu color readbacks, %llu CPU fallback transitions, %u specialized programs\n",triangles,draws,readbacks,fallbacks,specializations);
}
#else
void nvhw_prewarm(void) {}
#include "nv2a_hw.h"
int nvhw_triangle(const NvHwState *s,const Nv2aVshOutput *a,const Nv2aVshOutput *b,const Nv2aVshOutput *c,NvHwTexel sample,void *opaque)
{ (void)s;(void)a;(void)b;(void)c;(void)sample;(void)opaque;return 0; }
void nvhw_flush(void) {}
void nvhw_window_set(uintptr_t window){(void)window;}
int nvhw_window_active(void){return 0;}
int nvhw_zpass_available(void){return 0;}
void nvhw_zpass_enable(int on){(void)on;}
uint32_t nvhw_zpass_read(int reset){(void)reset;return 0;}
void nvhw_cpu_begin(void) {}
void nvhw_stencil_clear(uint32_t zeta,uint32_t value){(void)zeta;(void)value;}
void nvhw_present(uint32_t base) { (void)base; }
void nvhw_clear(uint32_t base,uint32_t pitch,uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t param,uint32_t color,uint32_t zeta,float z)
{ (void)base;(void)pitch;(void)x;(void)y;(void)w;(void)h;(void)param;(void)color;(void)zeta;(void)z; }
void nvhw_report(void) {}
const uint32_t *nvhw_present_pixels(uint32_t base,uint32_t *w,uint32_t *h)
{(void)base;(void)w;(void)h;return NULL;}
int nvhw_program_batch(const NvHwState *s,const float (*input)[16][4],uint32_t count,
                      const uint16_t *indices,uint32_t index_count,const uint32_t (*words)[4],uint32_t length,
                      const float (*constants)[4],NvHwTexel sample,void *opaque)
{(void)s;(void)input;(void)count;(void)indices;(void)index_count;(void)words;(void)length;(void)constants;(void)sample;(void)opaque;return 0;}
#endif
