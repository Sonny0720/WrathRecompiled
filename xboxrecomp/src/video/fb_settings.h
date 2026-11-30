/* Native PC settings, persisted beside the executable's game data. */
#include "fb_menu_layout.h"
#define FB_MENU_CURSOR_MESSAGE (WM_APP+89)
static HMENU s_settings_menu;
static int s_fullscreen;
static WINDOWPLACEMENT s_windowed_placement={sizeof(WINDOWPLACEMENT)};
static void fb_setting(const char *section,const char *key,int value)
{
    char path[MAX_PATH],text[24];const char *override=getenv("WRATH_SETTINGS_FILE");GetFullPathNameA(override&&*override?override:"settings.ini",sizeof path,path,NULL);
    snprintf(text,sizeof text,"%d",value);WritePrivateProfileStringA(section,key,text,path);
}
static void fb_resize(HWND window,int height)
{
    int wide=getenv("RECOMP_WIDESCREEN")&&atoi(getenv("RECOMP_WIDESCREEN"));
    RECT rect={0,0,height*(wide?16:4)/(wide?9:3),height},work;SystemParametersInfoA(SPI_GETWORKAREA,0,&work,0);
    if(rect.bottom>work.bottom-work.top-100){rect.bottom=work.bottom-work.top-100;rect.right=rect.bottom*(wide?16:4)/(wide?9:3);}
    AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,TRUE);
    SetWindowPos(window,NULL,0,0,rect.right-rect.left,rect.bottom-rect.top,SWP_NOMOVE|SWP_NOZORDER);
}
static void fb_fullscreen(HWND window)
{
    if(!s_fullscreen) {
        MONITORINFO monitor={sizeof monitor};GetWindowPlacement(window,&s_windowed_placement);
        GetMonitorInfoA(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor);
        SetMenu(window,NULL);SetWindowLongPtrA(window,GWL_STYLE,WS_POPUP|WS_VISIBLE);
        SetWindowPos(window,HWND_TOP,monitor.rcMonitor.left,monitor.rcMonitor.top,
                     monitor.rcMonitor.right-monitor.rcMonitor.left,monitor.rcMonitor.bottom-monitor.rcMonitor.top,SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrA(window,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);SetMenu(window,s_settings_menu);
        SetWindowPlacement(window,&s_windowed_placement);SetWindowPos(window,NULL,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
    }
    s_fullscreen=!s_fullscreen;fb_setting("Video","Fullscreen",s_fullscreen);
}
static HMENU fb_menu(void)
{
    HMENU bar=CreateMenu(),settings=CreatePopupMenu(),audio=CreatePopupMenu();
    AppendMenuA(settings,MF_STRING,1020,"Fullscreen / windowed    Alt+Enter");
    AppendMenuA(audio,MF_STRING,1030,"Mute");AppendMenuA(audio,MF_STRING,1031,"25%");
    AppendMenuA(audio,MF_STRING,1032,"50%");AppendMenuA(audio,MF_STRING,1033,"75%");AppendMenuA(audio,MF_STRING,1034,"100%");
    AppendMenuA(settings,MF_POPUP,(UINT_PTR)audio,"Volume");
    AppendMenuA(settings,MF_SEPARATOR,0,NULL);AppendMenuA(settings,MF_STRING,1040,"Controls");
    AppendMenuA(bar,MF_POPUP,(UINT_PTR)settings,"Settings");return bar;
}
static void fb_command(HWND window,unsigned command)
{
    static const int heights[]={480,720,1080,1440};
    extern void mcpx_apu_set_volume(int);
    if(command>=1000 && command<=1003) {
        fb_setting("Video","RenderHeight",heights[command-1000]);
        MessageBoxA(window,"Resolution saved. Restart the game to apply it.","Rendering resolution",MB_OK|MB_ICONINFORMATION);
    } else if(command>=1010 && command<=1012) {
        int height=command==1010?480:command==1011?720:1080;
        if(s_fullscreen)fb_fullscreen(window);fb_resize(window,height);fb_setting("Video","WindowHeight",height);
    } else if(command==1020)fb_fullscreen(window);
    else if(command>=1030 && command<=1034){int volume=(command-1030)*25;mcpx_apu_set_volume(volume);fb_setting("Audio","Volume",volume);}
    else if(command>=1050 && command<=1054){extern void xbox_InputSetPromptStyle(int);int style=command==1054?4:(int)command-1051;xbox_InputSetPromptStyle(style);fb_setting("Input","Prompts",style);}
    else if(command==1040)MessageBoxA(window,
        "WASD: move / select tiles\nArrow keys: menus and directions\nLeft click / Space / Z: confirm or A\nRight click / Escape / X: back or B\nC / V: X / Y buttons\nMiddle mouse drag: camera\nMouse wheel / 1 / 3: triggers\nIJKL: camera\nQ / E: white / black buttons\nEnter / Tab: Start or pause\nAlt+Enter: fullscreen\nF10: Settings menu\n\nThe game window must have focus.","Mouse and keyboard controls",MB_OK|MB_ICONINFORMATION);
}

#include "fb_native_settings.h"
