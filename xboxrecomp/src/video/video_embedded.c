/* Synchronous title-requested FMV, presented inside the existing game window. */
#if defined(_WIN32)
#define COBJMACROS
#include <windows.h>
#include <stdint.h>
#include <mfplay.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern uintptr_t xbox_FramebufferWindowHandle(void);
extern void xbox_FramebufferWindowStart(void);
extern int xbox_FramebufferKeyDown(int);
extern int mcpx_apu_get_volume(void);
typedef struct {IMFPMediaPlayerCallback iface;LONG refs,done,started;HRESULT error;} Callback;
static HRESULT STDMETHODCALLTYPE cb_query(IMFPMediaPlayerCallback *p,REFIID id,void **out){
    if(!out)return E_POINTER;*out=NULL;
    if(IsEqualIID(id,&IID_IUnknown)||IsEqualIID(id,&IID_IMFPMediaPlayerCallback)){*out=p;InterlockedIncrement(&((Callback *)p)->refs);return S_OK;}return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE cb_add(IMFPMediaPlayerCallback *p){return InterlockedIncrement(&((Callback *)p)->refs);}
static ULONG STDMETHODCALLTYPE cb_release(IMFPMediaPlayerCallback *p){LONG n=InterlockedDecrement(&((Callback *)p)->refs);if(!n)free(p);return n;}
static void STDMETHODCALLTYPE cb_event(IMFPMediaPlayerCallback *p,MFP_EVENT_HEADER *event){
    Callback *c=(Callback *)p;
    if(FAILED(event->hrEvent)){c->error=event->hrEvent;InterlockedExchange(&c->done,1);}
    if(event->eEventType==MFP_EVENT_TYPE_PLAY)InterlockedExchange(&c->started,1);
    if(event->eEventType==MFP_EVENT_TYPE_PLAYBACK_ENDED)InterlockedExchange(&c->done,1);
}
static IMFPMediaPlayerCallbackVtbl callbacks={cb_query,cb_add,cb_release,cb_event};
static LONG movie_mouse_down;
static LRESULT CALLBACK movie_window(HWND h,UINT message,WPARAM w,LPARAM l){
    if(message==WM_LBUTTONDOWN){InterlockedExchange(&movie_mouse_down,1);SetCapture(h);SetFocus(GetParent(h));return 0;}
    if(message==WM_LBUTTONUP){InterlockedExchange(&movie_mouse_down,0);if(GetCapture()==h)ReleaseCapture();return 0;}
    return DefWindowProcW(h,message,w,l);
}
int xbox_VideoPlayEmbedded(const char *path,int skippable){
    WCHAR wide[MAX_PATH];IMFPMediaPlayer *player=NULL;Callback *cb=NULL;HWND child=NULL,parent=NULL;
    HRESULT initialized=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED),hr=E_FAIL;
    xbox_FramebufferWindowStart();DWORD start=GetTickCount();
    while(!(parent=(HWND)xbox_FramebufferWindowHandle()) && GetTickCount()-start<3000)Sleep(10);
    if(!parent)goto done;
    RECT rect;GetClientRect(parent,&rect);
    WNDCLASSW wc={0};wc.lpfnWndProc=movie_window;wc.hInstance=GetModuleHandleW(NULL);wc.hCursor=LoadCursorW(NULL,MAKEINTRESOURCEW(32512));wc.lpszClassName=L"WrathEmbeddedMovie";RegisterClassW(&wc);
    InterlockedExchange(&movie_mouse_down,0);
    child=CreateWindowExW(0,wc.lpszClassName,L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,0,0,rect.right,rect.bottom,parent,NULL,wc.hInstance,NULL);
    if(!child)goto done;
    cb=calloc(1,sizeof *cb);if(!cb)goto done;cb->iface.lpVtbl=&callbacks;cb->refs=1;
    MultiByteToWideChar(CP_UTF8,0,path,-1,wide,MAX_PATH);
    hr=MFPCreateMediaPlayer(wide,TRUE,MFP_OPTION_FREE_THREADED_CALLBACK,&cb->iface,child,&player);
    if(FAILED(hr))goto done;
    IMFPMediaPlayer_SetVolume(player,(float)mcpx_apu_get_volume()/100);
    fprintf(stderr,"[FMV] embedded start %s volume=%d\n",path,mcpx_apu_get_volume());
    start=GetTickCount();int released=0,last_volume=mcpx_apu_get_volume();
    while(!InterlockedCompareExchange(&cb->done,0,0) && IsWindow(parent)){
#if defined(WRATH_FMV_SMOKE_MS)
        if(cb->started && GetTickCount()-start>=WRATH_FMV_SMOKE_MS)break;
#endif
        MSG msg;while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        int pressed=xbox_FramebufferKeyDown(VK_ESCAPE)||xbox_FramebufferKeyDown(VK_RETURN)||xbox_FramebufferKeyDown(VK_SPACE)||InterlockedCompareExchange(&movie_mouse_down,0,0);
        if(!pressed)released=1;
        if(skippable&&released&&pressed){fprintf(stderr,"[FMV] skipped by %s\n",InterlockedCompareExchange(&movie_mouse_down,0,0)?"mouse":"keyboard");break;}
        if((!cb->started&&GetTickCount()-start>15000)||GetTickCount()-start>900000){hr=HRESULT_FROM_WIN32(ERROR_TIMEOUT);break;}
        GetClientRect(parent,&rect);SetWindowPos(child,HWND_TOP,0,0,rect.right,rect.bottom,SWP_NOACTIVATE);
        IMFPMediaPlayer_UpdateVideo(player);
        int volume=mcpx_apu_get_volume();if(volume!=last_volume){IMFPMediaPlayer_SetVolume(player,(float)volume/100);last_volume=volume;}
        Sleep(10);
    }
    if(FAILED(cb->error))hr=cb->error;
    fprintf(stderr,"[FMV] embedded end %s started=%ld ended=%ld elapsed=%lu result=%08lX\n",path,cb->started,cb->done,GetTickCount()-start,hr);
done:
    if(player){IMFPMediaPlayer_Shutdown(player);IMFPMediaPlayer_Release(player);}
    if(child)DestroyWindow(child);
    if(parent&&IsWindow(parent))RedrawWindow(parent,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    if(cb)cb_release(&cb->iface);
    if(SUCCEEDED(initialized))CoUninitialize();
    if(FAILED(hr))fprintf(stderr,"[FMV] playback failed %08lX: %s\n",hr,path);
    return SUCCEEDED(hr)?0:-1;
}
#endif
