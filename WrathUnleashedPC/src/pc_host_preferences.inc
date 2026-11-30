/* Remember host choices independently of online match saves. Restore dependent
 * selectors in order through their normal handlers, using labels so missing
 * profiles/armies fall back safely instead of selecting a different row. */
static const unsigned host_preference_combos[]={109,112,111,115,121,
    127,128,129,135,136,137,139,140,141,131,132,133,
    151,152,153,160,161,162,163,164,165};
static const unsigned host_preference_checks[]={120,177};
static int host_preferences_path(char path[MAX_PATH]){
    const char *base=getenv("WRATH_SAVE_DIR");if(!base||!*base)base="SaveData";
    char relative[MAX_PATH];int n=snprintf(relative,sizeof relative,"%s/online-host.ini",base);
    if(n<0||n>=sizeof relative)return 0;
    DWORD length=GetFullPathNameA(relative,MAX_PATH,path,NULL);return length&&length<MAX_PATH;
}
static void host_preferences_save(Lobby *s){
    if(s->join){join_preferences_save(s);return;}
    if(s->resume||(s->thread&&WaitForSingleObject(s->thread,0)!=WAIT_OBJECT_0))return;
    char path[MAX_PATH];if(!host_preferences_path(path))return;
    for(unsigned i=0;i<sizeof host_preference_combos/sizeof *host_preference_combos;i++){
        unsigned id=host_preference_combos[i];HWND item=GetDlgItem(s->window,id);
        LRESULT row=SendMessageA(item,CB_GETCURSEL,0,0),length=SendMessageA(item,CB_GETLBTEXTLEN,row,0);
        if(row<0||length<0||length>=256)continue;
        char key[16],value[256];snprintf(key,sizeof key,"Choice%u",id);SendMessageA(item,CB_GETLBTEXT,row,(LPARAM)value);
        WritePrivateProfileStringA("Host",key,value,path);
    }
    for(unsigned i=0;i<sizeof host_preference_checks/sizeof *host_preference_checks;i++){
        unsigned id=host_preference_checks[i];char key[16];snprintf(key,sizeof key,"Check%u",id);
        WritePrivateProfileStringA("Host",key,SendMessageA(GetDlgItem(s->window,id),BM_GETCHECK,0,0)==BST_CHECKED?"1":"0",path);
    }
}
static void host_preferences_load(Lobby *s){
    if(s->join){join_preferences_load(s);return;}char path[MAX_PATH];if(!host_preferences_path(path))return;
    for(unsigned i=0;i<sizeof host_preference_combos/sizeof *host_preference_combos;i++){
        unsigned id=host_preference_combos[i];char key[16],value[256];snprintf(key,sizeof key,"Choice%u",id);
        if(!GetPrivateProfileStringA("Host",key,"",value,sizeof value,path))continue;
        HWND item=GetDlgItem(s->window,id);LRESULT row=SendMessageA(item,CB_FINDSTRINGEXACT,(WPARAM)-1,(LPARAM)value);
        if(row==CB_ERR)continue;
        SendMessageA(item,CB_SETCURSEL,row,0);SendMessageA(s->window,WM_COMMAND,MAKEWPARAM(id,CBN_SELCHANGE),(LPARAM)item);
    }
    for(unsigned i=0;i<sizeof host_preference_checks/sizeof *host_preference_checks;i++){
        unsigned id=host_preference_checks[i];char key[16];snprintf(key,sizeof key,"Check%u",id);
        unsigned value=GetPrivateProfileIntA("Host",key,2,path);if(value>1)continue;
        HWND item=GetDlgItem(s->window,id);SendMessageA(item,BM_SETCHECK,value?BST_CHECKED:BST_UNCHECKED,0);
        SendMessageA(s->window,WM_COMMAND,id,(LPARAM)item);
    }
    local_teams(s,1);SetWindowTextA(s->status,"Choose your settings, then connect.");
}
