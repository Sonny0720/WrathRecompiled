/* Steam lobby discovery replaces the optional web directory. */
#include "pc_steam_ipc.h"
#define ONLINE_DIRECTORY (WM_APP+76)
static unsigned lobby_members(Lobby *s){unsigned n=0;for(unsigned i=0;i<s->count;i++)n+=(s->members>>i)&1u;return n;}
static void directory_publish(Lobby *s,int remove){
    if(!s->steam_mode)return;char command[512],reply[512];
    if(remove)snprintf(command,sizeof command,"LEAVE");
    else snprintf(command,sizeof command,"UPDATE\t%u\t%u",lobby_members(s),(unsigned)InterlockedCompareExchange(&s->public_lobby,0,0));
    if(!wrath_steam_request(command,reply,sizeof reply)&&!remove&&!s->directory_warned){status(s,reply);s->directory_warned=1;}
}
static DWORD WINAPI directory_refresh(void *argument){
    Lobby *s=argument;char build[65];char *reply=calloc(1,65536);
    if(reply){if(!identity(build)){snprintf(reply,65536,"ERR Could not identify this game build.");}else{char command[130],map[16]="any",players[16]="any";if(s->filter_map>0&&wrath_online_is_board(s->filter_map-1))snprintf(map,sizeof map,"%u",s->filter_map-1);if(s->filter_players>0&&s->filter_players<=3)snprintf(players,sizeof players,"%u",s->filter_players+1);snprintf(command,sizeof command,"LIST\t%s\t%s\t%s",build,map,players);wrath_steam_request(command,reply,65536);}}
    if(!PostMessageA(s->window,ONLINE_DIRECTORY,0,(LPARAM)reply))free(reply);return 0;
}
static void directory_tab(Lobby *s,int show){
    for(HWND child=GetWindow(s->window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        int id=GetDlgCtrlID(child);if(id==106){menu_layout_position(s->window,child,355,show?430:365,170,show?28:34);ShowWindow(child,SW_SHOW);continue;}if(id==170||id==171)continue;
        if((id>=172&&id<=175)||(id>=178&&id<=181))ShowWindow(child,show?SW_SHOW:SW_HIDE);
        else if(show){if(IsWindowVisible(child))SetPropA(child,"WrathDirectVisible",(HANDLE)1);ShowWindow(child,SW_HIDE);}
        else if(GetPropA(child,"WrathDirectVisible")){ShowWindow(child,SW_SHOW);RemovePropA(child,"WrathDirectVisible");}
    }
    if(show)PostMessageA(s->window,WM_COMMAND,173,0);
}
