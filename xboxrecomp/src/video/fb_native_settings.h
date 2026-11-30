/* Shared desktop panel; commands use the existing settings handlers. */
static HWND s_native_settings;
static HWND fb_native_control(HWND parent,const char *kind,const char *text,DWORD style,int x,int y,int width,int height,int id){
    HWND item=CreateWindowExA(0,kind,text,WS_CHILD|WS_VISIBLE|style,x,y,width,height,parent,(HMENU)(INT_PTR)id,GetModuleHandleA(NULL),NULL);
    SendMessageA(item,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);return item;
}
static LRESULT CALLBACK fb_native_proc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_CREATE){
        HWND owner=((CREATESTRUCTA *)l)->lpCreateParams;SetWindowLongPtrA(h,GWLP_USERDATA,(LONG_PTR)owner);
        char path[MAX_PATH];const char *override=getenv("WRATH_SETTINGS_FILE");GetFullPathNameA(override&&*override?override:"settings.ini",sizeof path,path,NULL);
        const char *labels[]={"Rendering resolution","Display mode","Window size","Button prompts","Widescreen","Volume"};
        const char *rows[][5]={{"640 x 480","960 x 720","1440 x 1080","1920 x 1440",NULL},{"Windowed","Fullscreen",NULL},{"Small","Medium","Large",NULL},{"Automatic","Mouse and keyboard","Xbox controller","PlayStation controller","Steam Controller"},{"Off (4:3)","On (16:9)",NULL},{"Mute","25%","50%","75%","100%"}};
        int render=GetPrivateProfileIntA("Video","RenderHeight",1080,path),size=GetPrivateProfileIntA("Video","WindowHeight",720,path),prompt=GetPrivateProfileIntA("Input","Prompts",-1,path);
        int selected[]={render==480?0:render==720?1:render==1440?3:2,(GetWindowLongPtrA(owner,GWL_STYLE)&WS_POPUP)!=0,size==480?0:size==1080?2:1,prompt==4?4:prompt>=-1&&prompt<=2?prompt+1:0,GetPrivateProfileIntA("Video","Widescreen",0,path)!=0,GetPrivateProfileIntA("Audio","Volume",100,path)/25};
        for(unsigned i=0;i<6;i++){
            fb_native_control(h,"STATIC",labels[i],0,20,25+49*i,155,22,0);
            HWND box=fb_native_control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,185,21+49*i,255,190,i<4?2000+i:2002+i);
            for(unsigned j=0;j<5&&rows[i][j];j++)SendMessageA(box,CB_ADDSTRING,0,(LPARAM)rows[i][j]);SendMessageA(box,CB_SETCURSEL,selected[i],0);
        }
        fb_native_control(h,"STATIC","Resolution and widescreen apply the next time the game starts.\r\nChanges are saved automatically.",0,20,325,420,40,0);
        fb_native_control(h,"BUTTON","Controls",WS_TABSTOP,20,382,150,32,2004);
        fb_native_control(h,"BUTTON","Close Menu",WS_TABSTOP,290,382,150,32,2005);menu_layout_init(h,465,435);SetTimer(h,92,200,NULL);return 0;
    }
    HWND owner=(HWND)GetWindowLongPtrA(h,GWLP_USERDATA);
    if(menu_layout_message(h,m,w))return 0;
    if(m==WM_TIMER&&w==92){RECT bounds,work;GetClientRect(owner,&bounds);MapWindowPoints(owner,NULL,(POINT *)&bounds,2);MONITORINFO monitor={sizeof monitor};GetMonitorInfoA(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor);work=monitor.rcWork;if(IsIconic(owner)||!IntersectRect(&bounds,&bounds,&work))return 0;RECT size={0,0,465,435};AdjustWindowRectEx(&size,WS_CAPTION|WS_SYSMENU,FALSE,WS_EX_CONTROLPARENT);int width=size.right-size.left,height=size.bottom-size.top;if(width>bounds.right-bounds.left)width=bounds.right-bounds.left;if(height>bounds.bottom-bounds.top)height=bounds.bottom-bounds.top;SetWindowPos(h,NULL,bounds.left+(bounds.right-bounds.left-width)/2,bounds.top+(bounds.bottom-bounds.top-height)/2,width,height,SWP_NOZORDER|SWP_NOACTIVATE);menu_layout_place(h);return 0;}
    if(m==WM_COMMAND){unsigned id=LOWORD(w);int selected=(int)SendMessageA(GetDlgItem(h,id),CB_GETCURSEL,0,0);
        if(HIWORD(w)==CBN_SELCHANGE&&selected>=0){
            if(id==2000&&selected<4){static const int heights[]={480,720,1080,1440};fb_setting("Video","RenderHeight",heights[selected]);}
            else if(id==2001&&selected<2){int full=(GetWindowLongPtrA(owner,GWL_STYLE)&WS_POPUP)!=0;if(full!=selected)SendMessageA(owner,WM_COMMAND,1020,0);}
            else if(id==2002&&selected<3){SendMessageA(owner,WM_COMMAND,1010+selected,0);SendMessageA(GetDlgItem(h,2001),CB_SETCURSEL,0,0);}
            else if(id==2003&&selected<5)SendMessageA(owner,WM_COMMAND,1050+selected,0);
            else if(id==2006&&selected<2)fb_setting("Video","Widescreen",selected);
            else if(id==2007&&selected<5)SendMessageA(owner,WM_COMMAND,1030+selected,0);
            return 0;
        }
        if(id==2004){SendMessageA(owner,WM_COMMAND,1040,0);return 0;}
        if(id==2005||id==IDCANCEL){DestroyWindow(h);return 0;}
    }
    if(m==WM_CLOSE){DestroyWindow(h);return 0;}
    if(m==WM_DESTROY){KillTimer(h,92);menu_layout_destroy(h);s_native_settings=NULL;SetFocus(owner);return 0;}
    return DefWindowProcA(h,m,w,l);
}
static void fb_native_settings(HWND owner){
    if(IsWindow(s_native_settings)){SetForegroundWindow(s_native_settings);return;}
    WNDCLASSA wc={0};wc.hInstance=GetModuleHandleA(NULL);wc.lpfnWndProc=fb_native_proc;wc.lpszClassName="WrathNativeSettings";wc.hCursor=LoadCursorA(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassA(&wc);
    RECT frame;GetWindowRect(owner,&frame);RECT size={0,0,465,435};AdjustWindowRectEx(&size,WS_CAPTION|WS_SYSMENU,FALSE,WS_EX_CONTROLPARENT);
    s_native_settings=CreateWindowExA(WS_EX_CONTROLPARENT,wc.lpszClassName,"Native Port Settings",WS_CAPTION|WS_SYSMENU|WS_VISIBLE,frame.left+((frame.right-frame.left)-(size.right-size.left))/2,frame.top+((frame.bottom-frame.top)-(size.bottom-size.top))/2,size.right-size.left,size.bottom-size.top,owner,NULL,wc.hInstance,owner);
    if(s_native_settings){SendMessageA(s_native_settings,WM_TIMER,92,0);SetFocus(GetDlgItem(s_native_settings,2000));}
}

static int fb_native_message(MSG *message){return IsWindow(s_native_settings)&&IsDialogMessageA(s_native_settings,message);}
