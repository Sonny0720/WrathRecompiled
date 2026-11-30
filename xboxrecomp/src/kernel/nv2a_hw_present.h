/* The FIFO thread owns all D3D calls, including presentation. The window
 * thread publishes only its HWND and keeps processing input/settings. */
static PVOID volatile present_hwnd;
static volatile LONG direct_present_active;
static IDXGISwapChain *window_swap;
static ID3D11RenderTargetView *window_view;
static ID3D11VertexShader *window_vs;
static ID3D11PixelShader *window_ps;
static ID3D11SamplerState *window_sampler;
static ID3D11RasterizerState *window_raster;
static unsigned window_width,window_height;
void nvhw_window_set(uintptr_t window)
{
    InterlockedExchangePointer(&present_hwnd,(PVOID)window);
    if(!window)InterlockedExchange(&direct_present_active,0);
}
int nvhw_window_active(void){return InterlockedCompareExchange(&direct_present_active,0,0)!=0;}
static void window_capture(void)
{
    static const char *path=(const char *)-1;static ULONGLONG last;
    if(path==(const char *)-1)path=getenv("RECOMP_GPU_WINDOW_DUMP");
    if(!path || GetTickCount64()-last<1000)return;
    last=GetTickCount64();
    ID3D11Texture2D *back=NULL,*copy=NULL;D3D11_TEXTURE2D_DESC desc;D3D11_MAPPED_SUBRESOURCE map;
    if(FAILED(IDXGISwapChain_GetBuffer(window_swap,0,&IID_ID3D11Texture2D,(void **)&back)))return;
    ID3D11Texture2D_GetDesc(back,&desc);desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
    if(SUCCEEDED(ID3D11Device_CreateTexture2D(device,&desc,NULL,&copy))) {
        ID3D11DeviceContext_CopyResource(context,(ID3D11Resource *)copy,(ID3D11Resource *)back);
        if(SUCCEEDED(ID3D11DeviceContext_Map(context,(ID3D11Resource *)copy,0,D3D11_MAP_READ,0,&map))) {
            uint8_t header[54]={0};uint32_t bytes=desc.Width*desc.Height*4,total=54+bytes,width=desc.Width;int32_t height=-(int32_t)desc.Height;
            header[0]='B';header[1]='M';header[10]=54;header[14]=40;header[26]=1;header[28]=32;
            memcpy(header+2,&total,4);memcpy(header+18,&width,4);memcpy(header+22,&height,4);memcpy(header+34,&bytes,4);
            FILE *file=fopen(path,"wb");if(file){fwrite(header,1,54,file);for(unsigned y=0;y<desc.Height;y++)fwrite((uint8_t *)map.pData+(size_t)y*map.RowPitch,4,desc.Width,file);fclose(file);}
            ID3D11DeviceContext_Unmap(context,(ID3D11Resource *)copy,0);
        }
    }
    RELEASE(copy);RELEASE(back);
}
static int window_present(Surface *surface)
{
    static int requested=-1;HWND window=(HWND)InterlockedCompareExchangePointer(&present_hwnd,NULL,NULL);
    RECT client;HRESULT hr;ID3D11Texture2D *back=NULL;
    if(requested<0){const char *e=getenv("RECOMP_GPU_PRESENT");requested=e&&atoi(e);}
    if(!requested || !window || getenv("RECOMP_FB_VA") || !GetClientRect(window,&client) || client.right<=0 || client.bottom<=0)return 0;
    if(!window_swap) {
        IDXGIDevice *dx=NULL;IDXGIAdapter *adapter=NULL;IDXGIFactory *factory=NULL;
        DXGI_SWAP_CHAIN_DESC desc={0};
        desc.BufferDesc.Width=client.right;desc.BufferDesc.Height=client.bottom;
        desc.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;
        desc.OutputWindow=window;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        hr=ID3D11Device_QueryInterface(device,&IID_IDXGIDevice,(void **)&dx);
        if(SUCCEEDED(hr))hr=IDXGIDevice_GetAdapter(dx,&adapter);
        if(SUCCEEDED(hr))hr=IDXGIAdapter_GetParent(adapter,&IID_IDXGIFactory,(void **)&factory);
        if(SUCCEEDED(hr))hr=IDXGIFactory_CreateSwapChain(factory,(IUnknown *)device,&desc,&window_swap);
        if(SUCCEEDED(hr))IDXGIFactory_MakeWindowAssociation(factory,window,DXGI_MWA_NO_ALT_ENTER);
        RELEASE(factory);RELEASE(adapter);RELEASE(dx);
        if(FAILED(hr))goto failed;
        window_width=client.right;window_height=client.bottom;
    }
    if(!window_vs) {
        static const char source[]=
            "Texture2DArray image:register(t0);SamplerState sm:register(s0);"
            "struct O{float4 p:SV_POSITION;float2 uv:TEXCOORD0;};"
            "O V(uint id:SV_VertexID){O o;o.uv=float2((id<<1)&2,id&2);o.p=float4(o.uv*float2(2,-2)+float2(-1,1),.5,1);return o;}"
            "float4 P(O i):SV_TARGET{return image.SampleLevel(sm,float3(i.uv,0),0);}";
        ID3DBlob *vsblob=NULL,*psblob=NULL;D3D11_SAMPLER_DESC sd={0};D3D11_RASTERIZER_DESC rd={0};
        hr=D3DCompile(source,sizeof source-1,NULL,NULL,NULL,"V","vs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&vsblob,NULL);
        if(SUCCEEDED(hr))hr=D3DCompile(source,sizeof source-1,NULL,NULL,NULL,"P","ps_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&psblob,NULL);
        if(SUCCEEDED(hr))hr=ID3D11Device_CreateVertexShader(device,ID3D10Blob_GetBufferPointer(vsblob),ID3D10Blob_GetBufferSize(vsblob),NULL,&window_vs);
        if(SUCCEEDED(hr))hr=ID3D11Device_CreatePixelShader(device,ID3D10Blob_GetBufferPointer(psblob),ID3D10Blob_GetBufferSize(psblob),NULL,&window_ps);
        RELEASE(vsblob);RELEASE(psblob);
        sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;
        if(SUCCEEDED(hr))hr=ID3D11Device_CreateSamplerState(device,&sd,&window_sampler);
        rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
        if(SUCCEEDED(hr))hr=ID3D11Device_CreateRasterizerState(device,&rd,&window_raster);
        if(FAILED(hr))goto failed;
        fprintf(stderr,"[HWGPU] direct GPU window presentation enabled\n");
    }
    if(window_width!=(unsigned)client.right || window_height!=(unsigned)client.bottom) {
        ID3D11DeviceContext_OMSetRenderTargets(context,0,NULL,NULL);RELEASE(window_view);
        hr=IDXGISwapChain_ResizeBuffers(window_swap,0,client.right,client.bottom,DXGI_FORMAT_UNKNOWN,0);
        if(FAILED(hr))goto failed;
        window_width=client.right;window_height=client.bottom;
    }
    if(!window_view) {
        hr=IDXGISwapChain_GetBuffer(window_swap,0,&IID_ID3D11Texture2D,(void **)&back);
        if(SUCCEEDED(hr))hr=ID3D11Device_CreateRenderTargetView(device,(ID3D11Resource *)back,NULL,&window_view);
        RELEASE(back);if(FAILED(hr))goto failed;
    }
    D3D11_VIEWPORT vp={0};float black[4]={0,0,0,1};
    float aspect=(getenv("RECOMP_WIDESCREEN")&&atoi(getenv("RECOMP_WIDESCREEN")))?16.0f/9.0f:(float)surface->w/surface->h;
    vp.Width=(float)window_width;vp.Height=vp.Width/aspect;
    if(vp.Height>window_height){vp.Height=(float)window_height;vp.Width=vp.Height*aspect;}
    vp.TopLeftX=(window_width-vp.Width)*.5f;vp.TopLeftY=(window_height-vp.Height)*.5f;vp.MaxDepth=1;
    ID3D11DeviceContext_OMSetRenderTargets(context,1,&window_view,NULL);
    ID3D11DeviceContext_ClearRenderTargetView(context,window_view,black);
    ID3D11DeviceContext_OMSetBlendState(context,NULL,NULL,~0u);
    ID3D11DeviceContext_OMSetDepthStencilState(context,NULL,0);
    ID3D11DeviceContext_RSSetState(context,window_raster);ID3D11DeviceContext_RSSetViewports(context,1,&vp);
    ID3D11DeviceContext_IASetInputLayout(context,NULL);ID3D11DeviceContext_IASetPrimitiveTopology(context,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(context,window_vs,NULL,0);ID3D11DeviceContext_PSSetShader(context,window_ps,NULL,0);
    ID3D11DeviceContext_PSSetShaderResources(context,0,1,&surface->sample_view);ID3D11DeviceContext_PSSetSamplers(context,0,1,&window_sampler);
    ID3D11DeviceContext_Draw(context,3,0);
    window_capture();
    hr=IDXGISwapChain_Present(window_swap,0,0);
    if(FAILED(hr))goto failed;
    InterlockedExchange(&direct_present_active,1);return 1;
failed:
    fprintf(stderr,"[HWGPU] direct presentation unavailable %08lX; CPU presentation retained\n",hr);
    requested=0;InterlockedExchange(&direct_present_active,0);return 0;
}
