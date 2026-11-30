/* Player preferences are independent of host rooms and match-save rosters.
 * Persist labels, not combo indices or guest addresses. */
static int join_preferences_path(char path[MAX_PATH]){
    const char *base=getenv("WRATH_SAVE_DIR");if(!base||!*base)base="SaveData";
    char relative[MAX_PATH];int n=snprintf(relative,sizeof relative,"%s/online-join.ini",base);
    if(n<0||n>=sizeof relative)return 0;
    DWORD size=GetFullPathNameA(relative,MAX_PATH,path,NULL);return size&&size<MAX_PATH;
}
static void join_preference_choice(Lobby *s,unsigned id){
    if(!s->join||s->resume||s->loading_preferences)return;
    char path[MAX_PATH];if(!join_preferences_path(path))return;
    HWND item=GetDlgItem(s->window,id);LRESULT row=SendMessageA(item,CB_GETCURSEL,0,0);
    if(row==CB_ERR)return;
    LRESULT length=SendMessageA(item,CB_GETLBTEXTLEN,row,0);if(length<0||length>=256)return;
    char key[16],value[256];snprintf(key,sizeof key,"Choice%u",id);SendMessageA(item,CB_GETLBTEXT,row,(LPARAM)value);
    WritePrivateProfileStringA("Join",key,value,path);
}
static void join_preferences_save(Lobby *s){
    if(s->thread&&WaitForSingleObject(s->thread,0)!=WAIT_OBJECT_0)return;
    static const unsigned ids[]={109,112,111,115};
    for(unsigned i=0;i<4;i++)join_preference_choice(s,ids[i]);
}
static void join_preferences_load(Lobby *s){
    char path[MAX_PATH];if(!s->join||!join_preferences_path(path))return;
    static const unsigned ids[]={109,112,111,115};int profile_found=1;
    s->loading_preferences=1;
    for(unsigned i=0;i<4;i++){
        unsigned id=ids[i];char key[16],value[256];snprintf(key,sizeof key,"Choice%u",id);
        if(id==111&&!profile_found)continue;
        if(!GetPrivateProfileStringA("Join",key,"",value,sizeof value,path))continue;
        HWND item=GetDlgItem(s->window,id);LRESULT row=SendMessageA(item,CB_FINDSTRINGEXACT,(WPARAM)-1,(LPARAM)value);
        if(row==CB_ERR){if(id==112)profile_found=0;continue;}
        SendMessageA(item,CB_SETCURSEL,row,0);
        SendMessageA(s->window,WM_COMMAND,MAKEWPARAM(id,CBN_SELCHANGE),(LPARAM)item);
    }
    s->loading_preferences=0;
}
