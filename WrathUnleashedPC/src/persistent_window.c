#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "../../xboxrecomp/src/video/fb_settings.h"

/* The Xbox reboots its title between maps. Keep the desktop frame alive and
 * embed each replacement renderer inside it; the worker tree belongs to a job
 * so closing this one window also closes every game worker. */
static HWND view(HWND host) { return GetWindow(host,GW_CHILD); }
static int restart_offline;
static HANDLE session_job;
static int client_session;
static int replace_session_job;
static void client_leave_menu(HWND window,int enabled) {
    HMENU settings=GetSubMenu(s_settings_menu,0);
    /* By-command searches descend into submenus. Remove the child first,
     * then every old top-level entry, including duplicates from older runs. */
    while(DeleteMenu(settings,1065,MF_BYCOMMAND)){}
    while(DeleteMenu(s_settings_menu,1065,MF_BYCOMMAND)){}
    client_session=enabled;
    if(enabled){
        AppendMenuA(s_settings_menu,MF_STRING,1065,"Leave Online Game");
        AppendMenuA(settings,MF_STRING,1065,"Leave Online Game");
    }
    DrawMenuBar(window);
}
static int restart_main_menu(HANDLE job,const char *exe){
    STARTUPINFOA startup={sizeof startup};PROCESS_INFORMATION child={0};char command[MAX_PATH*2];
    _putenv_s("WRATH_ONLINE_DUEL","");
    _putenv_s("WRATH_ONLINE_MATCH_COMPLETE","");
    _putenv_s("WRATH_ONLINE_TEAMS","");
    for(unsigned i=1;i<=3;i++){char key[64];snprintf(key,sizeof key,"WRATH_ONLINE_SLOT%u_CHECKSUM",i);_putenv_s(key,"");}
    const char *base=getenv("WRATH_ONLINE_BASE_SAVES");if(base&&*base){char restored[MAX_PATH];snprintf(restored,sizeof restored,"%s",base);_putenv_s("WRATH_SAVE_DIR",restored);}
    const char *clear[]={"WRATH_NET_BOT_DIFFICULTY","WRATH_NET_BOT_LEVELS","WRATH_ONLINE_RULES","WRATH_ONLINE_BASE_SAVES","WRATH_ONLINE_RESUME","WRATH_ONLINE_SETTINGS","WRATH_ONLINE_NAMES","WRATH_ONLINE_COLORS","WRATH_NET_LAB_TOKEN","WRATH_NET_LAB_BUILD","WRATH_NET_LAB_PORT","WRATH_NET_LAB_TRACE","RECOMP_BOARD_STATE_TRACE","WRATH_NET_LAB_STABLE_RNG","WRATH_NET_LAB_INPUT"};
    for(unsigned i=0;i<sizeof clear/sizeof clear[0];i++)_putenv_s(clear[i],"");
    _putenv_s("WRATH_NET_BOTS","");_putenv_s("WRATH_NET_PLAYERS","");_putenv_s("WRATH_NET_SLOT","");
    _putenv_s("WRATH_NET_LAB_ROLE","");_putenv_s("WRATH_NET_LAB_ADDRESS","");
    _putenv_s("WRATH_NET_LAB_RECONCILE","");_putenv_s("WRATH_NET_LAB_VERIFY_STATE","");
    _putenv_s("WRATH_SKIP_INTROS","1");_putenv_s("RECOMP_PAD_SCRIPT","");_putenv_s("RECOMP_PAD_LIVE","");
    snprintf(command,sizeof command,"\"%s\" --wrath-worker",exe);
    startup.dwFlags=STARTF_USESTDHANDLES;startup.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);startup.hStdError=GetStdHandle(STD_ERROR_HANDLE);
    if(!CreateProcessA(exe,command,NULL,NULL,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED,NULL,NULL,&startup,&child))return 0;
    if(!AssignProcessToJobObject(job,child.hProcess)){TerminateProcess(child.hProcess,1);CloseHandle(child.hThread);CloseHandle(child.hProcess);return 0;}
    ResumeThread(child.hThread);CloseHandle(child.hThread);CloseHandle(child.hProcess);
    fprintf(stderr,"[WINDOW] online session ended; returning to the title screen in the same window\n");fflush(stderr);return 1;
}
static void fit_view(HWND host) {
    RECT r,current;HWND child=view(host);GetClientRect(host,&r);
    if(child && GetClientRect(child,&current) && (current.right!=r.right || current.bottom!=r.bottom))
        SetWindowPos(child,NULL,0,0,r.right,r.bottom,SWP_NOZORDER|SWP_NOACTIVATE);
}
static void focus_view(HWND host) {
    HWND child=view(host);if(child)PostMessageA(child,WM_APP+61,0,0);
}
static LRESULT CALLBACK host_proc(HWND h,UINT m,WPARAM w,LPARAM l) {
    switch(m) {
    case WM_ENTERMENULOOP:
    case WM_EXITMENULOOP: {
        /* The renderer is a separate process and can otherwise hide the cursor
         * again while the persistent frame is tracking its native F10 menu. */
        int active=m==WM_ENTERMENULOOP;HWND child=view(h);DWORD_PTR ignored;
        if(child)SendMessageTimeoutA(child,FB_MENU_CURSOR_MESSAGE,active,0,SMTO_ABORTIFHUNG,100,&ignored);
        if(active)SetCursor(LoadCursorA(NULL,IDC_ARROW));
        return 0;
    }
    case WM_SIZE:fit_view(h);return 0;
    case WM_SETFOCUS:focus_view(h);return 0;
    case WM_APP+63:
        if(!restart_offline){
            restart_offline=1;
            /* The Steam helper survives map workers but belongs to this job.
             * Do not wait for that helper before starting the title worker. */
            if(session_job&&TerminateJobObject(session_job,0))replace_session_job=1;
        }
        return 0;
    case WM_APP+65:if(!restart_offline)client_leave_menu(h,w!=0);return 0;
    case WM_COPYDATA:{COPYDATASTRUCT *data=(COPYDATASTRUCT *)l;if(data&&data->dwData==0x57554E4F&&data->cbData&&data->cbData<512&&((char *)data->lpData)[data->cbData-1]==0){
        if(GetMenuState(s_settings_menu,1061,MF_BYCOMMAND)==(UINT)-1)AppendMenuA(s_settings_menu,MF_STRING|MF_GRAYED,1061,(char *)data->lpData);
        else ModifyMenuA(s_settings_menu,1061,MF_BYCOMMAND|MF_STRING|MF_GRAYED,1061,(char *)data->lpData);DrawMenuBar(h);return 1;}return 0;}

    case WM_APP+64:{
        char text[200]="Online: ";size_t used=strlen(text);unsigned mask=(unsigned)w,count=(unsigned)l;
        for(unsigned i=0;i<count&&i<4;i++)used+=snprintf(text+used,sizeof text-used,"%sP%u %s",i?" | ":"",i+1,(mask&(1u<<i))?"connected":"left (AI)");
        if(!count)snprintf(text,sizeof text,"Online session ended");
        if(GetMenuState(s_settings_menu,1060,MF_BYCOMMAND)==(UINT)-1)AppendMenuA(s_settings_menu,MF_STRING|MF_GRAYED,1060,text);
        else ModifyMenuA(s_settings_menu,1060,MF_BYCOMMAND|MF_STRING|MF_GRAYED,1060,text);
        DrawMenuBar(h);return 0;
    }
    case WM_COMMAND:
        if(LOWORD(w)==1065){
            if(client_session && session_job && !restart_offline){
                /* The frame is outside this job. Closing its workers also
                 * interrupts loading/network waits, without closing the frame. */
                if(TerminateJobObject(session_job,0)){
                    replace_session_job=1;restart_offline=1;client_leave_menu(h,0);
                    fprintf(stderr,"[WINDOW] client chose Leave Online Game\n");fflush(stderr);
                }
            }
            return 0;
        }
        if(LOWORD(w)>=1062&&LOWORD(w)<=1064){
            char directory[MAX_PATH],path[MAX_PATH];const char *base=getenv("WRATH_SAVE_DIR");if(!base||!*base)base="SaveData";
            snprintf(directory,sizeof directory,"%s/OnlineMatches",base);CreateDirectoryA(directory,NULL);snprintf(path,sizeof path,"%s/request-%llu",directory,(unsigned long long)(uintptr_t)h);
            char temporary[MAX_PATH];snprintf(temporary,sizeof temporary,"%s.tmp",path);FILE *f=fopen(temporary,"w");if(f){fprintf(f,"%u",(unsigned)LOWORD(w)-1061);int ok=fclose(f)==0;if(ok)MoveFileExA(temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);}return 0;
        }
        if(LOWORD(w)>=1010 && LOWORD(w)<=1020)fb_command(h,LOWORD(w));
        else if(view(h))PostMessageA(view(h),WM_COMMAND,w,l);
        else fb_command(h,LOWORD(w));
        return 0;
    case WM_APP+67:fb_native_settings(h);return 0;
    case WM_APP+62: {
        POINT p={10,10};ClientToScreen(h,&p);
        TrackPopupMenu(GetSubMenu(s_settings_menu,0),TPM_LEFTALIGN|TPM_TOPALIGN,p.x,p.y,0,h,NULL);return 0;
    }
    case WM_KEYDOWN:case WM_SYSKEYDOWN:
        if(w==VK_RETURN && (GetKeyState(VK_MENU)&0x8000)){fb_fullscreen(h);return 0;}
        if(w==VK_F10){PostMessageA(h,WM_APP+62,0,0);return 0;}
        break;
    case WM_CLOSE:DestroyWindow(h);return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProcA(h,m,w,l);
}

int wrath_persistent_window(void) {
    WNDCLASSA wc={0};STARTUPINFOA si={sizeof si};PROCESS_INFORMATION pi={0};
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={0};MSG msg;
    char exe[MAX_PATH],command[MAX_PATH*3],parent[40];HANDLE job;HWND window;
    wc.lpfnWndProc=host_proc;wc.hInstance=GetModuleHandleA(NULL);
    wc.hIcon=LoadIconA(wc.hInstance,MAKEINTRESOURCEA(101));
    wc.hCursor=LoadCursorA(NULL,IDC_ARROW);wc.hbrBackground=GetStockObject(BLACK_BRUSH);
    wc.lpszClassName="WrathPersistentWindow";RegisterClassA(&wc);
    s_settings_menu=fb_menu();{HMENU saves=CreatePopupMenu();for(unsigned i=1;i<=3;i++){char label[40];snprintf(label,sizeof label,"Save to slot %u",i);AppendMenuA(saves,MF_STRING,1061+i,label);}AppendMenuA(GetSubMenu(s_settings_menu,0),MF_POPUP,(UINT_PTR)saves,"Save online match (host)");}
    window=CreateWindowExA(0,wc.lpszClassName,"Wrath Unleashed",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,960,760,NULL,s_settings_menu,wc.hInstance,NULL);
    if(!window)return 1;
    SendMessageA(window,WM_SETICON,ICON_SMALL,(LPARAM)LoadImageA(wc.hInstance,MAKEINTRESOURCEA(101),IMAGE_ICON,16,16,LR_SHARED));
    SendMessageA(window,WM_SETICON,ICON_BIG,(LPARAM)LoadImageA(wc.hInstance,MAKEINTRESOURCEA(101),IMAGE_ICON,48,48,LR_SHARED));
    {const char *height=getenv("RECOMP_WINDOW_HEIGHT");fb_resize(window,height?atoi(height):720);}
    if(getenv("RECOMP_FULLSCREEN") && atoi(getenv("RECOMP_FULLSCREEN")))fb_fullscreen(window);
    job=CreateJobObjectA(NULL,NULL);
    session_job=job;
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if(!job || !SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof limits)) {
        if(job)CloseHandle(job);DestroyWindow(window);return 1;
    }
    snprintf(parent,sizeof parent,"%llu",(unsigned long long)(uintptr_t)window);
    _putenv_s("RECOMP_WINDOW_PARENT",parent);
    GetModuleFileNameA(NULL,exe,sizeof exe);
    {const char *launch=getenv("RECOMP_WINDOW_LAUNCH");
     if(launch && *launch)snprintf(command,sizeof command,"\"%s\" --wrath-relaunch \"%s\"",exe,launch);
     else snprintf(command,sizeof command,"\"%s\" --wrath-worker",exe);}
    si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);si.hStdError=GetStdHandle(STD_ERROR_HANDLE);
    if(!CreateProcessA(exe,command,NULL,NULL,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED,NULL,NULL,&si,&pi)) {
        CloseHandle(job);DestroyWindow(window);return 1;
    }
    if(!AssignProcessToJobObject(job,pi.hProcess)) {
        TerminateProcess(pi.hProcess,1);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
        CloseHandle(job);DestroyWindow(window);return 1;
    }
    extern void wrath_discord_start(void),wrath_discord_stop(void);wrath_discord_start();
    ShowWindow(window,SW_SHOW);SetForegroundWindow(window);ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
    fprintf(stderr,"[WINDOW] persistent frame=%s worker=%lu\n",parent,pi.dwProcessId);
    for(;;) {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION state;
        while(PeekMessageA(&msg,NULL,0,0,PM_REMOVE)) {
            if(fb_native_message(&msg))continue;
            if(msg.message==WM_QUIT)goto done;
            TranslateMessage(&msg);DispatchMessageA(&msg);
        }
        if(QueryInformationJobObject(job,JobObjectBasicAccountingInformation,&state,sizeof state,NULL) && !state.ActiveProcesses){
            if(restart_offline){
                client_leave_menu(window,0);DeleteMenu(s_settings_menu,1060,MF_BYCOMMAND);DeleteMenu(s_settings_menu,1061,MF_BYCOMMAND);DrawMenuBar(window);
                restart_offline=0;
                /* A terminated job cannot accept the new title worker. */
                if(replace_session_job){
                    replace_session_job=0;CloseHandle(job);job=CreateJobObjectA(NULL,NULL);session_job=job;
                    if(!job || !SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof limits))break;
                }
                if(restart_main_menu(job,exe))continue;
            }
            break;
        }
        fit_view(window);
        {wchar_t title[160];HWND child=view(window);if(child && GetWindowTextW(child,title,160))SetWindowTextW(window,title);}
        MsgWaitForMultipleObjects(0,NULL,FALSE,100,QS_ALLINPUT);
    }
    if(IsWindow(window))DestroyWindow(window);
done:
    wrath_discord_stop();
    CloseHandle(job); /* Ends only this window's worker tree. */
    session_job=NULL;
    return 0;
}
