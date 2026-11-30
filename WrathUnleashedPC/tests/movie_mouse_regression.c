#include <windows.h>
#include <stdint.h>
#include <stdio.h>
static HWND parent;static LONG clicked;
uintptr_t xbox_FramebufferWindowHandle(void){return (uintptr_t)parent;}
void xbox_FramebufferWindowStart(void){if(!parent)parent=CreateWindowExW(0,L"STATIC",L"Wrath mouse movie check",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,640,480,NULL,NULL,GetModuleHandleW(NULL),NULL);}
int xbox_FramebufferKeyDown(int key){(void)key;return 0;}
int mcpx_apu_get_volume(void){return 0;}
extern int xbox_VideoPlayEmbedded(const char *,int);
static DWORD WINAPI click_movie(void *unused){
    (void)unused;DWORD start=GetTickCount();HWND child=NULL;
    while(GetTickCount()-start<10000){if(parent)child=FindWindowExW(parent,NULL,L"WrathEmbeddedMovie",NULL);if(child)break;Sleep(20);}
    if(child){Sleep(1200);PostMessageW(child,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(100,100));InterlockedExchange(&clicked,1);}
    return 0;
}
int main(int argc,char **argv){if(argc!=2)return 2;HANDLE thread=CreateThread(NULL,0,click_movie,NULL,0,NULL);DWORD start=GetTickCount();int result=xbox_VideoPlayEmbedded(argv[1],1);DWORD elapsed=GetTickCount()-start;WaitForSingleObject(thread,12000);CloseHandle(thread);if(parent)DestroyWindow(parent);printf("Mouse click=%ld elapsed=%lu playback=%d\n",clicked,elapsed,result);return !clicked||result||elapsed>=5000;}
