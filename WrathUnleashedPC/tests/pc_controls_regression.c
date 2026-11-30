#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "xinput_xbox.h"
#include "sony_gamepad.h"
typedef void (*GuestFunction)(void);
GuestFunction recomp_lookup(uint32_t address){(void)address;return NULL;}
GuestFunction recomp_lookup_manual(uint32_t address){(void)address;return NULL;}
extern void xbox_FramebufferWindowStart(void);
extern int xbox_FramebufferKeyDown(int);
static HWND window;
static BOOL CALLBACK find_window(HWND candidate,LPARAM unused)
{
    DWORD pid;char name[80];(void)unused;GetWindowThreadProcessId(candidate,&pid);
    if(pid==GetCurrentProcessId() && GetClassNameA(candidate,name,sizeof name) &&
       !strcmp(name,"XboxRecompFramebuffer")){window=candidate;return FALSE;}return TRUE;
}
int main(void)
{
    XBOX_INPUT_STATE state;unsigned i;char settings[MAX_PATH];
    _putenv_s("RECOMP_FB_WINDOW","1");_putenv_s("RECOMP_KEYBOARD","1");_putenv_s("RECOMP_PC_CONTROLS","1");
    _putenv_s("RECOMP_LAST_INPUT_STYLE","2");
    xbox_FramebufferWindowStart();
    for(i=0;i<100&&!window;i++){EnumWindows(find_window,0);Sleep(10);}
    if(!window)return 1;
    for(i=0;i<100&&xbox_InputPromptStyle()!=2;i++)Sleep(10);
    xbox_InputSetPromptStyle(-1);
    if(xbox_InputPromptStyle()!=2)return 14;
    SendMessageA(window,WM_KEYDOWN,'W',0);SendMessageA(window,WM_KEYDOWN,'D',0);
    SendMessageA(window,WM_LBUTTONDOWN,0,MAKELPARAM(20,20));
    if(xbox_InputGetState(0,&state) || state.Gamepad.sThumbLX!=32767 ||
       state.Gamepad.sThumbLY!=32767 || state.Gamepad.bAnalogButtons[XBOX_BUTTON_A]!=255)return 2;
    if(xbox_InputPromptStyle()!=3)return 9;
    SendMessageA(window,WM_MBUTTONDOWN,0,MAKELPARAM(100,100));
    SendMessageA(window,WM_MOUSEMOVE,MK_MBUTTON,MAKELPARAM(115,110));
    xbox_InputGetState(0,&state);
    if(state.Gamepad.sThumbRX<=0 || state.Gamepad.sThumbRY>=0)return 3;
    SendMessageA(window,WM_KILLFOCUS,0,0);xbox_InputGetState(0,&state);
    if(state.Gamepad.sThumbLX || state.Gamepad.sThumbLY || state.Gamepad.sThumbRX || state.Gamepad.sThumbRY ||
       state.Gamepad.bAnalogButtons[XBOX_BUTTON_A])return 4;
    SendMessageA(window,WM_RBUTTONDOWN,0,0);xbox_InputGetState(0,&state);
    if(state.Gamepad.bAnalogButtons[XBOX_BUTTON_B]!=255)return 5;
    SendMessageA(window,WM_RBUTTONUP,0,0);
    SendMessageA(window,WM_COMMAND,1011,0);SendMessageA(window,WM_COMMAND,1032,0);
    GetFullPathNameA("settings.ini",sizeof settings,settings,NULL);
    if(GetPrivateProfileIntA("Video","WindowHeight",0,settings)!=720 ||
       GetPrivateProfileIntA("Audio","Volume",0,settings)!=50)return 6;
    SendMessageA(window,WM_COMMAND,1020,0);
    if(!(GetWindowLongPtrA(window,GWL_STYLE)&WS_POPUP))return 7;
    SendMessageA(window,WM_COMMAND,1020,0);
    if(GetWindowLongPtrA(window,GWL_STYLE)&WS_POPUP)return 8;
    SendMessageA(window,WM_COMMAND,1053,0);
    if(xbox_InputPromptStyle()!=2 || GetPrivateProfileIntA("Input","Prompts",-1,settings)!=2)return 10;
    SendMessageA(window,WM_KEYDOWN,VK_SPACE,0);
    if(xbox_InputPromptStyle()!=2)return 11;
    SendMessageA(window,WM_COMMAND,1050,0);
    if(xbox_InputPromptStyle()!=0)return 12;
    SendMessageA(window,WM_COMMAND,1054,0);if(xbox_InputPromptStyle()!=4)return 13;
    SendMessageA(window,WM_COMMAND,1050,0);
    SendMessageA(window,WM_CLOSE,0,0);
    puts("PC controls passed: WASD, mouse buttons, camera drag, focus release, persistent settings, fullscreen and automatic/forced controller prompts.");
    return 0;
}
