#include <stdint.h>
#include <windows.h>
#include <stdio.h>
static HWND parent;
uintptr_t xbox_FramebufferWindowHandle(void){return (uintptr_t)parent;}
void xbox_FramebufferWindowStart(void){if(!parent)parent=CreateWindowExW(0,L"STATIC",L"Wrath movie decoder check",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,640,480,NULL,NULL,GetModuleHandleW(NULL),NULL);}
int xbox_FramebufferKeyDown(int key){(void)key;return 0;}
int mcpx_apu_get_volume(void){return 0;}
extern int xbox_VideoPlayEmbedded(const char *,int);
int main(int argc,char **argv){char path[MAX_PATH];if(argc!=2)return 2;GetFullPathNameA(argv[1],MAX_PATH,path,NULL);int result=xbox_VideoPlayEmbedded(path,0);if(parent)DestroyWindow(parent);return result?1:0;}
