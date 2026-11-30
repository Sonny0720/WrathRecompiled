/* Native child menus share the persistent game window. A complete 2..4-player
 * roster, player colors and compatible map are agreed before title loading. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <iphlpapi.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "pc_online_session.h"
#include "pc_online_ports.h"
#include "pc_online_save.h"
#include "../../xboxrecomp/src/video/fb_menu_layout.h"
#define ONLINE_STATUS (WM_APP+71)
#define ONLINE_READY (WM_APP+72)
#define ONLINE_LAUNCH (WM_APP+73)
#define ONLINE_FINISHED (WM_APP+74)
#define ONLINE_WAITING (WM_APP+75)
typedef struct {
    HWND rule[6],bot_level[4],bot_profile[4],bot_army[4],bot_color[4],bot_faction[4],team[4],window,address,port,code,status,connect,start,map,show_all,players,faction,roster,army,profile,save_slot,color,fill,difficulty;
    HANDLE cancel,begin,thread;
    volatile LONG color_request,connected,fill_bots,waiting;
    unsigned members;
    int steam_mode;unsigned filter_map,filter_players;HWND map_filter,player_filter,steam_toggle,public_toggle,browser,browser_status;HANDLE browser_thread;volatile LONG public_lobby;
    char directory_owner[33];int directory_warned;
    struct {char ip[64],code[33],build[65];unsigned port;} rooms[64];unsigned room_count;
    unsigned bots,bot_difficulty,resume_slot,bot_factions[4],bot_colors[4],bot_armies[4],bot_levels[4],rules[6];
    char bot_names[4][64];
    WrathOnlineSave *resume;
    char names[4][64];
    int join,loading_preferences;char ip[64],token[33],build[65];unsigned number,selection,count,slot,teams[4],factions[4],armies[4],colors[4],army_codes[25],profile_addresses[41];
} Lobby;
/* Combo positions change with player count; store stable IDs on each row. */
static unsigned local_map_selected(Lobby *s){
    LRESULT row=SendMessageA(s->map,CB_GETCURSEL,0,0);
    return row==CB_ERR?WRATH_ONLINE_CHOICES:((unsigned)SendMessageA(s->map,CB_GETITEMDATA,row,0)&255);
}
static unsigned local_map_players(Lobby *s){
    LRESULT row=SendMessageA(s->map,CB_GETCURSEL,0,0);
    return row==CB_ERR?0:(unsigned)SendMessageA(s->map,CB_GETITEMDATA,row,0)>>8;
}
static void local_maps(Lobby *s,unsigned players,unsigned preferred){
    int all=s->show_all&&SendMessageA(s->show_all,BM_GETCHECK,0,0)==BST_CHECKED;
    SendMessageA(s->map,CB_RESETCONTENT,0,0);LRESULT selected=-1,fallback=-1;
    for(unsigned capacity=2;capacity<=4;capacity++){
        if(!all&&capacity!=players)continue;
        for(unsigned row=0;row<WRATH_ONLINE_BOARD_COUNT;row++){
            unsigned id=wrath_online_board_id(row);if(!wrath_online_map_supported(id,capacity))continue;
            char label[128];snprintf(label,sizeof label,all?"%s - %u players":"%s",wrath_online_map_name(id,capacity),capacity);
            LRESULT index=SendMessageA(s->map,CB_ADDSTRING,0,(LPARAM)label);
            SendMessageA(s->map,CB_SETITEMDATA,index,id|(capacity<<8));
            if(capacity==players){if(fallback<0)fallback=index;if(id==preferred)selected=index;}
        }
    }
    SendMessageA(s->map,CB_SETCURSEL,selected>=0?selected:fallback>=0?fallback:0,0);
}
void wrath_online_notice(const char *message){const char *parent=getenv("RECOMP_WINDOW_PARENT");if(parent){COPYDATASTRUCT data={0x57554E4F,(DWORD)strlen(message)+1,(void *)message};DWORD_PTR result;SendMessageTimeoutA((HWND)(uintptr_t)_strtoui64(parent,NULL,10),WM_COPYDATA,0,(LPARAM)&data,SMTO_ABORTIFHUNG,1000,&result);}}
static void local_addresses(char *out,size_t size){
    ULONG bytes=16384;IP_ADAPTER_ADDRESSES *list=malloc(bytes);if(!list)return;
    ULONG result=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,NULL,list,&bytes);
    if(result==ERROR_BUFFER_OVERFLOW){free(list);list=malloc(bytes);if(!list)return;result=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,NULL,list,&bytes);}
    size_t used=0;out[0]=0;
    if(result==NO_ERROR)for(IP_ADAPTER_ADDRESSES *a=list;a;a=a->Next)if(a->OperStatus==IfOperStatusUp&&a->IfType!=IF_TYPE_SOFTWARE_LOOPBACK)
        for(IP_ADAPTER_UNICAST_ADDRESS *u=a->FirstUnicastAddress;u;u=u->Next)if(u->Address.lpSockaddr->sa_family==AF_INET){char text[INET_ADDRSTRLEN];
            if(InetNtopA(AF_INET,&((struct sockaddr_in *)u->Address.lpSockaddr)->sin_addr,text,sizeof text)&&strncmp(text,"169.254.",8)&&used+strlen(text)+3<size){used+=snprintf(out+used,size-used,"%s%s",used?", ":"",text);}}
    free(list);if(!used)snprintf(out,size,"127.0.0.1");
}
static void local_bot_colors(Lobby *s,unsigned i){
    HWND box=s->bot_color[i];if(!box)return;
    int assigned=s->resume||(s->connected&&(s->bots&(1u<<i)));
    unsigned faction=assigned?s->factions[i]:s->bot_factions[i];
    SendMessageA(box,CB_RESETCONTENT,0,0);SendMessageA(box,CB_ADDSTRING,0,(LPARAM)"Color: Automatic");
    for(unsigned c=0;c<4;c++){char text[64];snprintf(text,sizeof text,"Color: %s",wrath_online_color_name(faction,c));SendMessageA(box,CB_ADDSTRING,0,(LPARAM)text);}
    SendMessageA(box,CB_SETCURSEL,assigned?s->colors[i]+1:s->bot_colors[i],0);
}
static void local_bot_armies(Lobby *s,unsigned i);
static void local_teams(Lobby *s,int editable){
    unsigned players=(unsigned)SendMessageA(s->players,CB_GETCURSEL,0,0)+2;
    for(unsigned i=0;i<4;i++){SendMessageA(s->team[i],CB_SETCURSEL,s->teams[i],0);EnableWindow(s->team[i],editable&&!s->join&&!s->resume&&i<players);
        if(s->bot_level[i]){SendMessageA(s->bot_level[i],CB_SETCURSEL,s->bot_levels[i]-1,0);EnableWindow(s->bot_level[i],editable&&!s->resume&&i<players&&SendMessageA(s->difficulty,CB_GETCURSEL,0,0)==3);}
        if(s->bot_faction[i]){SendMessageA(s->bot_faction[i],CB_SETCURSEL,s->resume?s->factions[i]:s->bot_factions[i],0);EnableWindow(s->bot_faction[i],editable&&!s->resume&&i<players);local_bot_colors(s,i);EnableWindow(s->bot_color[i],editable&&!s->resume&&i<players);EnableWindow(s->bot_profile[i],editable&&!s->resume&&i<players);EnableWindow(s->bot_army[i],editable&&!s->resume&&i<players);
            if(s->resume){SendMessageA(s->bot_profile[i],CB_RESETCONTENT,0,0);SendMessageA(s->bot_profile[i],CB_ADDSTRING,0,(LPARAM)s->names[i]);SendMessageA(s->bot_profile[i],CB_SETCURSEL,0,0);SendMessageA(s->bot_army[i],CB_RESETCONTENT,0,0);SendMessageA(s->bot_army[i],CB_ADDSTRING,0,(LPARAM)(s->armies[i]?"Saved custom army":"Default army"));SendMessageA(s->bot_army[i],CB_SETCURSEL,0,0);}}}
    for(unsigned r=0;r<6;r++)if(s->rule[r]){SendMessageA(s->rule[r],CB_SETCURSEL,s->rules[r],0);EnableWindow(s->rule[r],editable&&!s->join&&!s->resume);}

}
static int opposing_teams(Lobby *s){unsigned mask=0;for(unsigned i=0;i<s->count;i++){if(s->teams[i]>3)return 0;mask|=1u<<s->teams[i];}return (mask&(mask-1))!=0;}
static HWND active;
static volatile LONG menu_open;
int wrath_online_active(void){return InterlockedCompareExchange(&menu_open,0,0)!=0;}
int wrath_online_block_attract(void){return wrath_online_active()||getenv("WRATH_NET_LAB_ROLE")!=NULL;}
extern int wrath_start_online_test(const char *,const char *,unsigned,const char *,const char *,unsigned,unsigned,unsigned,const unsigned *,const unsigned *,const unsigned *,const char (*)[64]);
static HWND control(HWND parent,const char *kind,const char *label,DWORD flags,int x,int y,int w,int h,int id){
    HWND item=CreateWindowExA(!strcmp(kind,"EDIT")?WS_EX_CLIENTEDGE:0,kind,label,WS_CHILD|WS_VISIBLE|flags,x,y,w,h,parent,(HMENU)(INT_PTR)id,GetModuleHandleA(NULL),NULL);
    SendMessageA(item,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);return item;
}
static void status(Lobby *s,const char *message){fprintf(stderr,"[ONLINE %s] %s\n",s->join?"join":"host",message);fflush(stderr);char *copy=_strdup(message);if(copy&&!PostMessageA(s->window,ONLINE_STATUS,0,(LPARAM)copy))free(copy);}
static int identity(char out[65]);
#include "pc_lobby_directory.inc"
static int cancelled(Lobby *s){return WaitForSingleObject(s->cancel,0)==WAIT_OBJECT_0;}
static int ready(Lobby *s,SOCKET socket,int writing,DWORD deadline){
    while(!cancelled(s)&&(LONG)(deadline-GetTickCount())>0){fd_set set;FD_ZERO(&set);FD_SET(socket,&set);struct timeval time={0,100000};int n=select(0,writing?NULL:&set,writing?&set:NULL,NULL,&time);if(n>0)return 1;if(n<0)return 0;}return 0;
}
static int transfer(Lobby *s,SOCKET socket,void *buffer,int count,int writing){
    char *p=buffer;DWORD end=GetTickCount()+(s->steam_mode?60000:15000);
    while(count){if(!ready(s,socket,writing,end))return 0;int n=writing?send(socket,p,count>4096?4096:count,0):recv(socket,p,count,0);if(n==SOCKET_ERROR&&WSAGetLastError()==WSAEWOULDBLOCK)continue;if(n<=0)return 0;p+=n;count-=n;}return 1;
}
static int identity(char out[65]){
    BCRYPT_ALG_HANDLE algorithm=NULL;BCRYPT_HASH_HANDLE hash=NULL;unsigned char digest[32],buffer[65536];int ok=0;
    if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,NULL,0)<0)return 0;
    if(BCryptCreateHash(algorithm,&hash,NULL,0,NULL,0,0)<0)goto done;
    char exe[MAX_PATH];GetModuleFileNameA(NULL,exe,sizeof exe);
    char helper[MAX_PATH],runtime[MAX_PATH];snprintf(helper,sizeof helper,"%s",exe);char *slash=strrchr(helper,'\\');if(!slash)goto done;strcpy(slash+1,"WrathSteam.exe");
    snprintf(runtime,sizeof runtime,"%s",helper);strcpy(strrchr(runtime,'\\')+1,"steam_api64.dll");
    const char *paths[]={exe,"assets/online-duel.bin","assets/online-board.bin",helper,runtime};
    unsigned files=wrath_steam_available()?5:3;
    for(unsigned i=0;i<files;i++){FILE *f=fopen(paths[i],"rb");if(!f)goto done;size_t n;int failed=0;while((n=fread(buffer,1,sizeof buffer,f)))if(BCryptHashData(hash,buffer,(ULONG)n,0)<0){failed=1;break;}failed|=ferror(f);fclose(f);if(failed)goto done;}
    if(BCryptFinishHash(hash,digest,32,0)<0)goto done;
    for(int i=0;i<32;i++)sprintf(out+i*2,"%02x",digest[i]);ok=1;
done:if(hash)BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(algorithm,0);return ok;
}
extern ptrdiff_t xbox_GetMemoryOffset(void);
static uint32_t online_word(uint32_t address){if(address<0x10000||address>=0x3fffffc)return 0;uint32_t value;memcpy(&value,(void *)(xbox_GetMemoryOffset()+address),4);return value;}
static unsigned online_byte(uint32_t address){return address>=0x10000&&address<0x4000000?*(unsigned char *)(xbox_GetMemoryOffset()+address):0;}
static void local_profiles(Lobby *s){
    SendMessageA(s->profile,CB_RESETCONTENT,0,0);unsigned found=0;uint32_t manager=online_word(0x5A9BC8);
    for(unsigned i=0;i<40&&manager>=0x10000;i++){
        uint32_t profile=i<4?manager+0x2C328+i*0x748:manager+0xC+((i-4)/4)*0x1D04+8+((i-4)%4)*0x738;
        if(profile<0x10000||profile+0x738>=0x4000000||!online_byte(profile+0x720))continue;uint32_t text=online_word(profile+4);char name[100]={0};
        for(unsigned j=0;j<63&&online_byte(text+j);j++)name[j]=(char)online_byte(text+j);
        if(!name[0])continue;int duplicate=0;for(unsigned j=0;j<found;j++){uint32_t other=s->profile_addresses[j];if(!memcmp((void *)(xbox_GetMemoryOffset()+other+0x1E0),(void *)(xbox_GetMemoryOffset()+profile+0x1E0),8*0x38)&&online_word(other+4)==text)duplicate=1;}
        if(duplicate)continue;s->profile_addresses[found++]=profile;SendMessageA(s->profile,CB_ADDSTRING,0,(LPARAM)name);
    }
    if(!found){SendMessageA(s->profile,CB_ADDSTRING,0,(LPARAM)"No saved profile loaded");s->profile_addresses[0]=manager+0x2C328;}
    SendMessageA(s->profile,CB_SETCURSEL,0,0);
}
static void profile_armies(HWND box,uint32_t profile,int faction,unsigned *codes){
    SendMessageA(box,CB_RESETCONTENT,0,0);SendMessageA(box,CB_ADDSTRING,0,(LPARAM)"Default army");if(codes)codes[0]=0;SendMessageA(box,CB_SETITEMDATA,0,0);unsigned found=1;SendMessageA(box,CB_SETDROPPEDWIDTH,340,0);
    uint32_t manager=online_word(0x5A9BC8);
    if(manager>=0x10000&&profile>=0x10000&&profile<0x3fff000)for(unsigned i=0;i<8;i++){
        uint32_t entry=profile+0x1E0+i*0x38;if(online_byte(entry)||(faction>=0&&online_word(entry+8)!=(unsigned)faction))continue;unsigned packed=0,bits=0,total=0;int valid=1;
        for(unsigned j=0;j<10;j++){unsigned count=online_word(entry+0xC+j*4),width=j<5?3:(j<8?2:1);if(count>=(1u<<width)){valid=0;break;}packed|=count<<bits;bits+=width;total+=count;}
        if(!valid||!packed||total>30)continue;
        char name[80]={0};uint32_t text=online_word(entry+4);if(text>=0x10000&&text<0x3fff000){unsigned j;for(j=0;j<63&&online_byte(text+j);j++)name[j]=(char)online_byte(text+j);}
        if(!name[0])snprintf(name,sizeof name,"Saved army %u",i+1);
        char label[160];unsigned realm=online_word(entry+8);snprintf(label,sizeof label,"%s - %s",name,realm<4?wrath_online_factions[realm]:"Unknown faction");
        if(codes)codes[found]=packed;LRESULT row=SendMessageA(box,CB_ADDSTRING,0,(LPARAM)label);SendMessageA(box,CB_SETITEMDATA,row,packed);found++;
    }
    SendMessageA(box,CB_SETCURSEL,0,0);
}
static void local_armies(Lobby *s){
    unsigned selected=(unsigned)SendMessageA(s->profile,CB_GETCURSEL,0,0);
    profile_armies(s->army,s->profile_addresses[selected<41?selected:0],-1,s->army_codes);
}
static void local_bot_armies(Lobby *s,unsigned i){
    LRESULT row=SendMessageA(s->bot_profile[i],CB_GETCURSEL,0,0);
    profile_armies(s->bot_army[i],row>0&&row<=41?s->profile_addresses[row-1]:0,(int)s->bot_factions[i],NULL);
    s->bot_armies[i]=0;
}
static void local_bot_profiles(Lobby *s,unsigned i){
    SendMessageA(s->bot_profile[i],CB_RESETCONTENT,0,0);SendMessageA(s->bot_profile[i],CB_ADDSTRING,0,(LPARAM)"Default (no profile)");
    LRESULT count=SendMessageA(s->profile,CB_GETCOUNT,0,0);for(LRESULT r=0;r<count;r++){char name[256];SendMessageA(s->profile,CB_GETLBTEXT,r,(LPARAM)name);SendMessageA(s->bot_profile[i],CB_ADDSTRING,0,(LPARAM)name);}
    SendMessageA(s->bot_profile[i],CB_SETCURSEL,0,0);local_bot_armies(s,i);
}
static int color_available(Lobby *s,unsigned slot,unsigned color){
    if(color>3||slot>=s->count)return 0;
    for(unsigned i=0;i<s->count;i++)if(i!=slot&&((s->members|s->bots)&(1u<<i))&&s->factions[i]==s->factions[slot]&&s->colors[i]==color)return 0;
    return 1;
}
static void local_colors(Lobby *s){
    int connected=InterlockedCompareExchange(&s->connected,0,0)!=0;
    LRESULT row=SendMessageA(s->color,CB_GETCURSEL,0,0),old=row==CB_ERR?CB_ERR:SendMessageA(s->color,CB_GETITEMDATA,row,0);
    unsigned chosen=connected?s->colors[s->slot]:(old>=0&&old<4?(unsigned)old:(s->join?1:0));
    SendMessageA(s->color,CB_RESETCONTENT,0,0);int selected=0;
    for(unsigned color=0;color<4;color++)if(!connected||color==chosen||color_available(s,s->slot,color)){
        unsigned faction=connected?s->factions[s->slot]:(unsigned)SendMessageA(s->faction,CB_GETCURSEL,0,0);if(faction>3)faction=0;
        int index=(int)SendMessageA(s->color,CB_ADDSTRING,0,(LPARAM)wrath_online_color_name(faction,color));SendMessageA(s->color,CB_SETITEMDATA,index,color);if(color==chosen)selected=index;
    }
    SendMessageA(s->color,CB_SETCURSEL,selected,0);
}
static void room_config(Lobby *s,unsigned char config[344],unsigned slot){
    memset(config,0,344);memcpy(config,"WCFG",4);config[4]=(unsigned char)s->selection;config[5]=(unsigned char)s->count;config[6]=(unsigned char)slot;config[7]=(unsigned char)(s->resume!=NULL);
    for(unsigned i=0;i<4;i++){config[8+i]=(unsigned char)s->factions[i];memcpy(config+12+i*4,&s->armies[i],4);config[284+i]=(unsigned char)s->colors[i];config[296+i]=(unsigned char)s->teams[i];}memcpy(config+28,s->names,sizeof s->names);memcpy(config+288,&s->bots,4);memcpy(config+292,&s->bot_difficulty,4);memcpy(config+300,s->bot_levels,16);memcpy(config+316,s->rules,24);memcpy(config+340,&s->members,4);
}
static int update_room_colors(Lobby *s,const unsigned char config[344]){
    unsigned members,bots;memcpy(&members,config+340,4);memcpy(&bots,config+288,4);
    if(!(members&1u)||members>>s->count||bots>>s->count||(members&bots))return 0;
    for(unsigned i=0;i<4;i++){
        if(config[284+i]>3||config[296+i]>3||config[8+i]>3||!memchr(config+28+i*64,0,64))return 0;
        s->colors[i]=config[284+i];s->teams[i]=config[296+i];s->factions[i]=config[8+i];
        memcpy(&s->armies[i],config+12+i*4,4);memcpy(s->names[i],config+28+i*64,64);
    }
    s->members=members;s->bots=bots;PostMessageA(s->window,ONLINE_READY,0,0);return 1;
}
static DWORD WINAPI connection(void *argument){
    Lobby *s=argument;WSADATA data;SOCKET listener=INVALID_SOCKET,game_reservation=INVALID_SOCKET,peers[4]={INVALID_SOCKET,INVALID_SOCKET,INVALID_SOCKET,INVALID_SOCKET};int success=0;
    if(WSAStartup(MAKEWORD(2,2),&data)){status(s,"Network initialization failed.");PostMessageA(s->window,ONLINE_FINISHED,0,0);return 0;}
    if(s->join&&!strncmp(s->ip,"steam:",6)){
        char command[180],reply[512],code[33];unsigned port=0;
        snprintf(command,sizeof command,"JOIN\t%s\t%s",s->ip+6,s->build);status(s,"Joining Steam lobby...");
        if(!wrath_steam_request(command,reply,sizeof reply)||sscanf(reply,"OK\t%u\t%32s",&port,code)!=2||port<1024||port>65534||strlen(code)!=32){status(s,reply);goto done;}
        s->steam_mode=1;s->number=port;snprintf(s->token,sizeof s->token,"%s",code);snprintf(s->ip,sizeof s->ip,"127.0.0.1");
    }
    struct sockaddr_in address={0};address.sin_family=AF_INET;address.sin_port=htons((u_short)s->number);
    char hello[175]={0};memcpy(hello,"WULOBBY2",8);memcpy(hello+8,s->token,32);memcpy(hello+40,s->build,64);hello[104]=(char)s->join;hello[105]=(char)s->factions[0];memcpy(hello+106,&s->armies[0],4);memcpy(hello+110,s->names[0],64);hello[174]=(char)s->colors[0];
    if(!s->join){
        address.sin_addr.s_addr=htonl(s->steam_mode?INADDR_LOOPBACK:INADDR_ANY);if(s->steam_mode)address.sin_port=0;
        listener=wrath_online_host_ports(&address,&game_reservation,GetTickCount()+GetCurrentProcessId());
        if(listener==INVALID_SOCKET){status(s,"Cannot reserve lobby and match ports. Choose another port and retry.");goto done;}
        if(s->steam_mode)s->number=ntohs(address.sin_port);
        fprintf(stderr,"[ONLINE PORTS] reserved lobby=%u game=%u steam=%u\n",s->number,s->number+1,s->steam_mode);
        s->members=1;s->slot=0;
        if(s->steam_mode){
            char command[512],reply[512];
            snprintf(command,sizeof command,"HOST\t%u\t%u\t%u\t%s\t%s\t%s\t%u",s->number,s->count,s->selection,s->build,s->token,s->names[0],(unsigned)InterlockedCompareExchange(&s->public_lobby,0,0));
            status(s,"Creating Steam lobby...");if(!wrath_steam_request(command,reply,sizeof reply)){status(s,reply);goto done;}
            char invite[100];snprintf(invite,sizeof invite,"steam:%s",reply+3);SetWindowTextA(s->address,invite);
            status(s,"Steam room open. Share its steam: code; private rooms require Steam friends.");
        }
        DWORD directory_next=0;int listed=-1;
        InterlockedExchange(&s->waiting,1);PostMessageA(s->window,ONLINE_READY,0,0);
        if(!s->steam_mode)status(s,"Room open. Waiting for players...");
        while(!cancelled(s)){
            int public_room=InterlockedCompareExchange(&s->public_lobby,0,0)!=0;
            if(s->steam_mode&&(listed!=public_room||!directory_next||(LONG)(GetTickCount()-directory_next)>=0)){directory_publish(s,0);listed=public_room;directory_next=GetTickCount()+15000;}
            int changed=0;
            /* A departure frees only that seat. Other guests and the listener
             * remain alive, including when the room had previously been full. */
            for(unsigned i=1;i<s->count;i++)if(peers[i]!=INVALID_SOCKET){
                fd_set set;FD_ZERO(&set);FD_SET(peers[i],&set);struct timeval now={0,0};
                if(select(0,&set,NULL,NULL,&now)>0){
                    unsigned char request[8];char byte;int n=recv(peers[i],&byte,1,MSG_PEEK);
                    if(n<=0||!transfer(s,peers[i],request,8,0)||memcmp(request,"COL3",4)){
                        closesocket(peers[i]);peers[i]=INVALID_SOCKET;s->members&=~(1u<<i);changed=1;ResetEvent(s->begin);
                        char text[160];snprintf(text,sizeof text,"%s left player %u. Room remains open.",s->names[i],i+1);status(s,text);
                    }else{unsigned color;memcpy(&color,request+4,4);if(color_available(s,i,color))s->colors[i]=color;changed=1;}
                }
            }
            LONG requested=InterlockedExchange(&s->color_request,0);if(requested&&color_available(s,0,(unsigned)requested-1)){s->colors[0]=(unsigned)requested-1;changed=1;}
            fd_set set;FD_ZERO(&set);FD_SET(listener,&set);struct timeval delay={0,100000};
            if(select(0,&set,NULL,NULL,&delay)>0){
                SOCKET guest=wrath_online_accept(listener);unsigned seat=1;
                while(seat<s->count&&((s->members|s->bots)&(1u<<seat)))seat++;
                if(guest!=INVALID_SOCKET){
                    u_long nb=1;ioctlsocket(guest,FIONBIO,&nb);char other[175];
                    if(transfer(s,guest,hello,175,1)&&transfer(s,guest,other,175,0)&&
                       !memcmp(hello,other,104)&&other[104]==1&&(unsigned char)other[105]<4&&(unsigned char)other[174]<4&&memchr(other+110,0,64)){
                        unsigned army;memcpy(&army,other+106,4);
                        /* Resume by saved profile name where possible. Older saves
                         * may have recorded a disconnected human as an AI seat. */
                        if(s->resume){
                            unsigned match=s->count;
                            for(unsigned i=1;i<s->count;i++)if(!(s->members&(1u<<i))&&!_stricmp(s->names[i],other+110)){
                                if(match!=s->count){match=s->count;break;}
                                match=i;
                            }
                            if(match<s->count)seat=match;
                        }
                        if(seat<s->count&&army<=0x7fffff){
                            unsigned previous_bots=s->bots;
                            s->bots&=~(1u<<seat);
                            peers[seat]=guest;s->members|=1u<<seat;
                            if(!s->resume){s->factions[seat]=(unsigned char)other[105];s->colors[seat]=(unsigned char)other[174];s->armies[seat]=army;memcpy(s->names[seat],other+110,64);}
                            unsigned used=0;for(unsigned i=0;i<s->count;i++)if(i!=seat&&((s->members|s->bots)&(1u<<i))&&s->factions[i]==s->factions[seat])used|=1u<<s->colors[i];
                            if(used&(1u<<s->colors[seat]))for(unsigned c=0;c<4;c++)if(!(used&(1u<<c))){s->colors[seat]=c;break;}
                            unsigned char config[344];room_config(s,config,seat);
                            if(!transfer(s,guest,config,sizeof config,1)||(s->resume&&!transfer(s,guest,s->resume,sizeof *s->resume,1))){closesocket(guest);peers[seat]=INVALID_SOCKET;s->members&=~(1u<<seat);s->bots=previous_bots;}
                            else{char text[180];unsigned connected=0;for(unsigned j=0;j<s->count;j++)connected+=(s->members>>j)&1u;snprintf(text,sizeof text,"%s joined as player %u. %u/%u players connected.",other+110,seat+1,connected,s->count);status(s,text);}
                            changed=1;
                        }else closesocket(guest);
                    }else closesocket(guest);
                }
            }
            if(changed){
                directory_next=0;PostMessageA(s->window,ONLINE_READY,0,0);
                for(unsigned i=1;i<s->count;i++)if(peers[i]!=INVALID_SOCKET){char tag[8]="COLOR03";unsigned char config[344];room_config(s,config,i);
                    if(!transfer(s,peers[i],tag,8,1)||!transfer(s,peers[i],config,sizeof config,1)){closesocket(peers[i]);peers[i]=INVALID_SOCKET;s->members&=~(1u<<i);PostMessageA(s->window,ONLINE_READY,0,0);}}
            }
            if(WaitForSingleObject(s->begin,0)==WAIT_OBJECT_0){
                unsigned empty=((1u<<s->count)-1)&~(s->members|s->bots);
                if(empty&&!InterlockedCompareExchange(&s->fill_bots,0,0)){ResetEvent(s->begin);continue;}
                for(unsigned i=1;i<s->count;i++)if(empty&(1u<<i)){s->bots|=1u<<i;if(!s->resume){s->factions[i]=s->bot_factions[i];s->colors[i]=s->bot_colors[i]?s->bot_colors[i]-1:i;s->armies[i]=s->bot_armies[i];snprintf(s->names[i],64,"%s",s->bot_names[i][0]?s->bot_names[i]:wrath_online_gods[s->factions[i]]);}}
                /* Reserve unique faction colors for newly filled bot seats. */
                unsigned used[4]={0};for(unsigned i=0;i<s->count;i++){unsigned *taken=&used[s->factions[i]];if(*taken&(1u<<s->colors[i]))for(unsigned c=0;c<4;c++)if(!(*taken&(1u<<c))){s->colors[i]=c;break;}*taken|=1u<<s->colors[i];}
                for(unsigned i=1;i<s->count;i++)if(peers[i]!=INVALID_SOCKET){char tag[8]="COLOR03";unsigned char config[344];room_config(s,config,i);if(!transfer(s,peers[i],tag,8,1)||!transfer(s,peers[i],config,sizeof config,1))goto disconnected;}
                break;
            }
        }
        if(cancelled(s))goto disconnected;
        InterlockedExchange(&s->waiting,0);
        for(unsigned i=1;i<s->count;i++)if(peers[i]!=INVALID_SOCKET){char start[8]="START01",ack[8];if(!transfer(s,peers[i],start,8,1))goto disconnected;do{if(!transfer(s,peers[i],ack,8,0))goto disconnected;}while(!memcmp(ack,"COL3",4));if(memcmp(ack,"READY01",8))goto disconnected;}
    }else{
        if(InetPtonA(AF_INET,s->ip,&address.sin_addr)!=1){status(s,"Enter the host's IPv4 address (127.0.0.1 for this PC).");goto done;}
        status(s,"Waiting for host to create the room (up to 60 seconds)...");DWORD connect_end=GetTickCount()+60000;int connected=0;
        while(!cancelled(s)&&(LONG)(connect_end-GetTickCount())>0){
            peers[0]=wrath_online_outbound_socket(s->number,s->number+1);if(peers[0]==INVALID_SOCKET)goto disconnected;u_long nonblocking=1;ioctlsocket(peers[0],FIONBIO,&nonblocking);
            int result=connect(peers[0],(struct sockaddr *)&address,sizeof address),error=0,length=sizeof error;
            if(!result||(WSAGetLastError()==WSAEWOULDBLOCK&&ready(s,peers[0],1,GetTickCount()+1500))){if(getsockopt(peers[0],SOL_SOCKET,SO_ERROR,(char *)&error,&length)==0&&!error){connected=1;break;}}
            closesocket(peers[0]);peers[0]=INVALID_SOCKET;if(WaitForSingleObject(s->cancel,500)==WAIT_OBJECT_0)break;
        }
        if(!connected){if(!cancelled(s))status(s,"Host is not available. Create Host on the other PC, then try Connect again.");goto done;}
        status(s,"Host found. Connected; waiting for the other players...");
        char other[175];if(!transfer(s,peers[0],hello,175,1)||!transfer(s,peers[0],other,175,0))goto disconnected;
        if(memcmp(hello,other,104)||other[104]){status(s,"Connection rejected: session code or game build differs.");goto done;}
        unsigned char config[344];if(!transfer(s,peers[0],config,344,0))goto disconnected;
        if(memcmp(config,"WCFG",4)||config[4]>=WRATH_ONLINE_CHOICES||config[5]<2||config[5]>4||!config[6]||config[6]>=config[5]||config[7]>1||!wrath_online_map_supported(config[4],config[5])){status(s,"Invalid host game settings.");goto done;}
        memcpy(s->bot_levels,config+300,16);memcpy(s->rules,config+316,24);if(!wrath_options_valid(s->bot_levels,s->rules))goto disconnected;memcpy(&s->bots,config+288,4);memcpy(&s->bot_difficulty,config+292,4);
        if(s->bots&1||s->bots>>config[5]||(s->bots&(1u<<config[6]))||s->bot_difficulty<1||s->bot_difficulty>3)goto disconnected;
        for(unsigned j=0;j<4;j++){s->colors[j]=config[284+j];s->teams[j]=config[296+j];if(s->colors[j]>3||s->teams[j]>3)goto disconnected;}
        s->selection=config[4];s->count=config[5];s->slot=config[6];for(unsigned i=0;i<4;i++){if(config[8+i]>3)goto disconnected;s->factions[i]=config[8+i];memcpy(&s->armies[i],config+12+i*4,4);if(s->armies[i]>0x7fffff)goto disconnected;}
        if(!opposing_teams(s))goto disconnected;
        memcpy(s->names,config+28,sizeof s->names);for(unsigned i=0;i<4;i++)if(!memchr(s->names[i],0,64))goto disconnected;memcpy(&s->members,config+340,4);if(!(s->members&1)||!(s->members&(1u<<s->slot))||s->members>>s->count)goto disconnected;
        if(!config[7]&&(s->factions[s->slot]!=(unsigned char)hello[105]||memcmp(hello+106,&s->armies[s->slot],4))){status(s,"Host faction assignment does not match your choice.");goto done;}
        if(config[7]){s->resume=calloc(1,sizeof *s->resume);if(!s->resume||!transfer(s,peers[0],s->resume,sizeof *s->resume,0)||!online_save_valid(s->resume)||memcmp(s->teams,s->resume->teams,sizeof s->teams)){status(s,"Invalid or incompatible online save.");goto done;}}
        PostMessageA(s->window,ONLINE_READY,0,0);status(s,"Connected. Waiting for the host to start the game.");char start[8],ack[8]="READY01";
        DWORD room_deadline=GetTickCount()+600000;
        for(;;){
            if(cancelled(s))goto disconnected;
            LONG requested=InterlockedExchange(&s->color_request,0);if(requested){unsigned char request[8]={'C','O','L','3'};unsigned color=(unsigned)requested-1;memcpy(request+4,&color,4);if(!transfer(s,peers[0],request,8,1))goto disconnected;}
            fd_set set;FD_ZERO(&set);FD_SET(peers[0],&set);struct timeval delay={0,100000};int available=select(0,&set,NULL,NULL,&delay);if(available<0)goto disconnected;if(!available)continue;
            if(!transfer(s,peers[0],start,8,0))goto disconnected;
            if(!memcmp(start,"COLOR03",8)){if(!transfer(s,peers[0],config,344,0)||!update_room_colors(s,config))goto disconnected;continue;}
            if(memcmp(start,"START01",8)||!transfer(s,peers[0],ack,8,1))goto disconnected;break;
        }
    }
    success=1;goto done;
disconnected:if(!cancelled(s))status(s,"Connection ended or timed out. Check the address/code and retry.");
done:if(s->steam_mode){char reply[256];wrath_steam_request(success?"LOCK":"LEAVE",reply,sizeof reply);}for(unsigned i=0;i<4;i++)if(peers[i]!=INVALID_SOCKET)closesocket(peers[i]);if(listener!=INVALID_SOCKET)closesocket(listener);if(game_reservation!=INVALID_SOCKET)closesocket(game_reservation);WSACleanup();
    if(!cancelled(s))PostMessageA(s->window,success?ONLINE_LAUNCH:ONLINE_FINISHED,0,0);return 0;
}
#include "pc_join_preferences.inc"
#include "pc_host_preferences.inc"
static LRESULT CALLBACK lobby_proc(HWND h,UINT message,WPARAM w,LPARAM l){
    Lobby *s=(Lobby *)GetWindowLongPtrA(h,GWLP_USERDATA);
    if(message==WM_CREATE){s=((CREATESTRUCTA *)l)->lpCreateParams;SetWindowLongPtrA(h,GWLP_USERDATA,(LONG_PTR)s);s->window=h;
        control(h,"STATIC",s->join?"JOIN ONLINE":"HOST ONLINE",0,25,22,540,30,0);
        control(h,"STATIC",s->join?"Choose your player settings and connect to the host.":"2-4 players. The host assigns teams and bot settings.",0,25,63,535,18,0);
        if(!s->join){control(h,"BUTTON","Resume / Create Host",WS_TABSTOP,25,84,180,24,113);s->save_slot=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,215,84,170,180,114);
            const char *base=getenv("WRATH_SAVE_DIR");if(!base||!*base)base="SaveData";WrathOnlineSave *saved=malloc(sizeof *saved);
            for(unsigned i=1;i<=3;i++){char path[MAX_PATH],label[180];snprintf(path,sizeof path,"%s/OnlineMatches/slot%u.wuon",base,i);int valid=saved&&online_save_read(path,saved);if(!valid&&i==1){snprintf(path,sizeof path,"%s/OnlineMatches/latest.wuon",base);valid=saved&&online_save_read(path,saved);}snprintf(label,sizeof label,valid?"Slot %u - %s (%u players)":"Slot %u - Empty",i,valid?wrath_online_map_name(saved->selection,saved->players):"",valid?saved->players:0);SendMessageA(s->save_slot,CB_ADDSTRING,0,(LPARAM)label);}free(saved);SendMessageA(s->save_slot,CB_SETCURSEL,0,0);control(h,"BUTTON","Delete saved match",WS_TABSTOP,395,84,140,24,116);}
        control(h,"STATIC",s->join?"Host IP or steam: lobby code":"Host address / Steam lobby code",0,25,110,340,20,0);
        char addresses[256]="127.0.0.1";if(!s->join)local_addresses(addresses,sizeof addresses);
        s->address=control(h,"EDIT",addresses,ES_AUTOHSCROLL|WS_TABSTOP|(s->join?0:ES_READONLY),25,134,340,26,101);
        control(h,"BUTTON","IP help",WS_TABSTOP,490,134,65,26,119);
        control(h,"STATIC","Room / game +1",0,385,110,100,20,0);s->port=control(h,"EDIT","27880",ES_NUMBER|WS_TABSTOP,385,134,100,26,102);
        control(h,"STATIC","Session code (both players must use the same code)",0,25,177,520,20,0);
        s->code=control(h,"EDIT","",ES_AUTOHSCROLL|WS_TABSTOP,25,201,460,27,103);SendMessageA(s->code,EM_SETLIMITTEXT,32,0);
        if(!s->join){unsigned char bytes[16];char code[33];if(BCryptGenRandom(NULL,bytes,16,BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0){for(int i=0;i<16;i++)sprintf(code+i*2,"%02x",bytes[i]);SetWindowTextA(s->code,code);}}
        if(!s->join){control(h,"STATIC","Board map",0,25,240,140,20,0);
            s->show_all=control(h,"BUTTON","Show all maps",BS_AUTOCHECKBOX|WS_TABSTOP,185,238,180,22,182);
        }
        s->map=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,25,263,340,240,107);
        local_maps(s,2,0);EnableWindow(s->map,!s->join);EnableWindow(s->show_all,!s->join);
        control(h,"STATIC","Available army colors",0,385,240,160,20,117);
        s->color=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,385,263,140,150,115);
        local_colors(s);
        if(!s->join)control(h,"STATIC","Players",0,25,301,120,20,0);
        s->players=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,25,324,130,100,108);
        for(int i=2;i<=4;i++){char value[16];snprintf(value,sizeof value,"%d players",i);SendMessageA(s->players,CB_ADDSTRING,0,(LPARAM)value);}SendMessageA(s->players,CB_SETCURSEL,0,0);EnableWindow(s->players,!s->join);
        control(h,"STATIC","Your faction",0,s->join?25:190,s->join?240:301,295,20,0);
        s->faction=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,190,324,295,140,109);
        for(unsigned i=0;i<4;i++)SendMessageA(s->faction,CB_ADDSTRING,0,(LPARAM)wrath_online_factions[i]);SendMessageA(s->faction,CB_SETCURSEL,s->join?1:0,0);local_colors(s);
        control(h,"STATIC","Local profile",0,25,s->join?301:355,210,18,0);
        s->profile=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,25,376,220,180,112);local_profiles(s);
        control(h,"STATIC","Saved army",0,260,s->join?301:355,260,18,0);
        s->army=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,260,376,265,180,111);local_armies(s);
        for(unsigned i=0;i<4;i++){
            char label[8];snprintf(label,sizeof label,"P%u",i+1);if(!s->join)control(h,"STATIC",label,0,25+130*i,409,20,18,0);
            s->team[i]=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,45+130*i,405,90,110,122+i);
            for(unsigned t=0;t<4;t++){char text[16];snprintf(text,sizeof text,"Team %u",t+1);SendMessageA(s->team[i],CB_ADDSTRING,0,(LPARAM)text);}
        }
        local_teams(s,1);
        if(!s->join){
            s->fill=control(h,"BUTTON","Fill empty seats with bots",BS_AUTOCHECKBOX|WS_TABSTOP,25,433,220,20,120);
            s->difficulty=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,290,432,130,100,121);
            const char *levels[]={"All Easy","All Normal","All Hard","Per bot"};for(unsigned i=0;i<4;i++)SendMessageA(s->difficulty,CB_ADDSTRING,0,(LPARAM)levels[i]);SendMessageA(s->difficulty,CB_SETCURSEL,1,0);
        }
        if(!s->join)for(unsigned i=1;i<4;i++){
            int y=84+135*(i-1);char label[64];snprintf(label,sizeof label,"Player %u bot (if seat is empty)",i+1);
            control(h,"STATIC",label,0,585,y,320,18,0);
            s->bot_faction[i]=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,585,y+23,155,120,126+i);
            const char *choices[]={"Aenna - Water","Epothos - Fire","Durlock - Earth","Helamis - Air"};
            for(unsigned f=0;f<4;f++)SendMessageA(s->bot_faction[i],CB_ADDSTRING,0,(LPARAM)choices[f]);
            s->bot_color[i]=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,750,y+23,155,120,130+i);
            control(h,"STATIC","Bot profile",0,585,y+56,155,18,0);control(h,"STATIC","Saved army",0,750,y+56,155,18,0);
            s->bot_profile[i]=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,585,y+77,155,180,134+i);
            s->bot_army[i]=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,750,y+77,155,180,138+i);local_bot_profiles(s,i);
            control(h,"STATIC","Difficulty",0,585,y+108,155,18,0);s->bot_level[i]=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,750,y+104,155,100,150+i);
            const char *levels[]={"Easy","Normal","Hard"};for(unsigned d=0;d<3;d++)SendMessageA(s->bot_level[i],CB_ADDSTRING,0,(LPARAM)levels[d]);
        }
        local_teams(s,1);
        if(!s->join)for(unsigned r=0;r<6;r++){control(h,"STATIC",wrath_rule_labels[r],0,585,494+r*28,155,20,0);s->rule[r]=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,750,490+r*28,155,160,160+r);for(unsigned v=0;v<wrath_rule_counts[r];v++)SendMessageA(s->rule[r],CB_ADDSTRING,0,(LPARAM)wrath_rule_choices[r][v]);}
        local_teams(s,1);
        s->connect=control(h,"BUTTON",s->join?"Connect":"Create Host",WS_TABSTOP,25,s->join?365:461,150,34,104);
        s->start=control(h,"BUTTON","Start Game",WS_TABSTOP,190,s->join?365:461,150,34,105);EnableWindow(s->start,FALSE);
        if(!s->join)control(h,"BUTTON","Destroy Host",WS_TABSTOP,355,s->join?365:461,105,34,118);
        control(h,"BUTTON","Close Menu",WS_TABSTOP,s->join?355:470,s->join?365:461,s->join?170:100,34,106);
        s->roster=control(h,"STATIC","Same team = allies. At least two opposing teams are required.\r\n3-4 players: War Field, The Race or Siphon.\r\nJoining players receive their slot in connection order.",0,25,s->join?411:503,525,75,110);
        s->status=control(h,"STATIC","Choose your settings, then connect.",0,25,s->join?492:584,525,44,0);
        if(s->join){ShowWindow(s->map,SW_HIDE);ShowWindow(s->players,SW_HIDE);ShowWindow(s->start,SW_HIDE);
            for(unsigned i=0;i<4;i++)ShowWindow(s->team[i],SW_HIDE);
            /* Combo heights include the dropped list, not just the closed row. */
            MoveWindow(s->faction,25,263,340,140,TRUE);MoveWindow(s->profile,25,324,220,180,TRUE);MoveWindow(s->army,260,324,265,180,TRUE);
            SetWindowTextA(s->roster,"The host chooses the map, teams and bots. Connected player assignments will appear here.");}
        if(s->join){
            control(h,"BUTTON","Direct Join",WS_TABSTOP,25,20,140,28,170);control(h,"BUTTON","Steam Matches",WS_TABSTOP,175,20,160,28,171);
            control(h,"STATIC","Map",0,25,104,330,18,180);control(h,"STATIC","Match size",0,385,104,160,18,181);
            s->map_filter=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,25,125,335,240,178);
            SendMessageA(s->map_filter,CB_ADDSTRING,0,(LPARAM)"All maps");SendMessageA(s->map_filter,CB_SETITEMDATA,0,0);
            for(unsigned players=2;players<=4;players++)for(unsigned i=0;i<WRATH_ONLINE_BOARD_COUNT;i++){
                unsigned id=wrath_online_board_id(i);if(!wrath_online_map_supported(id,players))continue;
                char label[96];snprintf(label,sizeof label,"%s (%u players)",wrath_online_map_name(id,players),players);
                LRESULT row=SendMessageA(s->map_filter,CB_ADDSTRING,0,(LPARAM)label);SendMessageA(s->map_filter,CB_SETITEMDATA,row,(players<<8)|(id+1));
            }
            SendMessageA(s->map_filter,CB_SETCURSEL,0,0);
            s->player_filter=control(h,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP,385,125,160,120,179);
            const char *sizes[]={"Any player count","2 players","3 players","4 players"};for(unsigned i=0;i<4;i++)SendMessageA(s->player_filter,CB_ADDSTRING,0,(LPARAM)sizes[i]);SendMessageA(s->player_filter,CB_SETCURSEL,0,0);
            s->browser=CreateWindowExW(0,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_VSCROLL|WS_HSCROLL|LBS_NOTIFY|WS_TABSTOP,25,162,520,238,h,(HMENU)(INT_PTR)172,GetModuleHandleA(NULL),NULL);SendMessageW(s->browser,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
            control(h,"BUTTON","Refresh",WS_TABSTOP,25,430,110,28,173);control(h,"BUTTON","Join selected",WS_TABSTOP,145,430,150,28,174);
            s->browser_status=control(h,"STATIC","",0,25,60,520,36,175);
            for(unsigned id=172;id<=181;id++)if(id!=176&&id!=177)ShowWindow(GetDlgItem(h,id),SW_HIDE);
        }else{s->public_toggle=control(h,"BUTTON","Public Steam lobby (off: friends only)",BS_AUTOCHECKBOX|WS_TABSTOP,585,22,310,24,176);
            s->steam_toggle=control(h,"BUTTON","Use Steam",BS_AUTOCHECKBOX|WS_TABSTOP,585,48,310,24,177);
            s->steam_mode=wrath_steam_available();SendMessageA(s->steam_toggle,BM_SETCHECK,s->steam_mode?BST_CHECKED:BST_UNCHECKED,0);EnableWindow(s->public_toggle,s->steam_mode);
        }
        host_preferences_load(s);
        menu_layout_init(h,s->join?580:930,s->join?550:690);SetTimer(h,91,200,NULL);
        return 0;
    }
    if(!s)return DefWindowProcA(h,message,w,l);
    if(menu_layout_message(h,message,w))return 0;
    if(message==WM_TIMER&&w==91){RECT parent;GetClientRect(GetParent(h),&parent);int width=s->join?580:930,height=s->join?550:690;int w=parent.right-16,hg=parent.bottom-16;if(w>width)w=width;if(hg>height)hg=height;if(w<100)w=100;if(hg<100)hg=100;RECT old;GetWindowRect(h,&old);MapWindowPoints(NULL,GetParent(h),(POINT *)&old,2);int x=(parent.right-w)/2,y=(parent.bottom-hg)/2;if(old.left!=x||old.top!=y||old.right-old.left!=w||old.bottom-old.top!=hg)MoveWindow(h,x,y,w,hg,TRUE);MenuLayout *layout=menu_layout(h);int stacked=!s->join&&w<930;if(layout&&layout->stack!=stacked){layout->stack=stacked;layout->x=layout->y=0;}menu_layout_place(h);return 0;}
    switch(message){
    case ONLINE_DIRECTORY:{
        EnableWindow(s->map_filter,TRUE);EnableWindow(s->player_filter,TRUE);EnableWindow(GetDlgItem(h,173),TRUE);
        char *reply=(char *)l;s->room_count=0;SendMessageA(s->browser,LB_RESETCONTENT,0,0);SendMessageA(s->browser,LB_SETHORIZONTALEXTENT,0,0);
        if(!reply||!strncmp(reply,"ERR",3)){SetWindowTextA(s->browser_status,reply?reply:"Steam search failed. Open Steam and sign in, then retry.");free(reply);return 0;}
        char build[65];int have_build=identity(build);char *next=NULL;
        for(char *line=strtok_s(reply,"\n",&next);line&&s->room_count<64;line=strtok_s(NULL,"\n",&next)){
            char id[33],ip[64],name[64],version[65],code[33],account[256]="Steam host";unsigned port,members,capacity,map;
            if(sscanf(line,"%32[^\t]\t%63[^\t]\t%u\t%63[^\t]\t%64[^\t]\t%u\t%u\t%u\t%32[^\t]\t%255[^\n]",id,ip,&port,name,version,&members,&capacity,&map,code,account)<9||port<1024||port>65534||members>capacity||capacity<2||capacity>4||!wrath_online_is_board(map)||!wrath_online_map_supported(map,capacity)||strlen(code)!=32||!have_build||strcmp(build,version))continue;
            if(strncmp(ip,"steam:",6)||strspn(ip+6,"0123456789")!=strlen(ip+6)||strlen(ip+6)<16)continue;
            unsigned row=s->room_count++;snprintf(s->rooms[row].ip,64,"%s",ip);snprintf(s->rooms[row].code,33,"%s",code);snprintf(s->rooms[row].build,65,"%s",version);s->rooms[row].port=port;
            char label[600];snprintf(label,sizeof label,"Steam: %s | Profile: %s | %s | %u/%u players",account,name,wrath_online_map_name(map,capacity),members,capacity);wchar_t wide[600];if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,label,-1,wide,600)){SendMessageW(s->browser,LB_ADDSTRING,0,(LPARAM)wide);HDC dc=GetDC(s->browser);HFONT font=(HFONT)SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));SIZE extent={0};GetTextExtentPoint32W(dc,wide,(int)wcslen(wide),&extent);SelectObject(dc,font);ReleaseDC(s->browser,dc);if(extent.cx+20>SendMessageA(s->browser,LB_GETHORIZONTALEXTENT,0,0))SendMessageA(s->browser,LB_SETHORIZONTALEXTENT,extent.cx+20,0);}else SendMessageA(s->browser,LB_ADDSTRING,0,(LPARAM)label);
        }
        free(reply);SetWindowTextA(s->browser_status,s->room_count?"Select a Steam match, then Join selected. Steam must be running on both PCs.":"No compatible public matches are listed right now.");return 0;
    }
    case WM_COMMAND:
        if((LOWORD(w)==178||LOWORD(w)==179)&&HIWORD(w)==CBN_SELCHANGE){
            unsigned choice=(unsigned)SendMessageA(s->map_filter,CB_GETITEMDATA,SendMessageA(s->map_filter,CB_GETCURSEL,0,0),0);
            if(LOWORD(w)==179&&choice&&((choice>>8)!=(unsigned)SendMessageA(s->player_filter,CB_GETCURSEL,0,0)+1))SendMessageA(s->map_filter,CB_SETCURSEL,0,0);
            PostMessageA(h,WM_COMMAND,173,0);return 0;
        }
        if(LOWORD(w)==170){directory_tab(s,0);return 0;}
        if(LOWORD(w)==171){directory_tab(s,1);return 0;}
        if(LOWORD(w)==173){
            if(s->browser_thread&&WaitForSingleObject(s->browser_thread,0)!=WAIT_OBJECT_0)return 0;
            if(s->browser_thread)CloseHandle(s->browser_thread);
            unsigned choice=(unsigned)SendMessageA(s->map_filter,CB_GETITEMDATA,SendMessageA(s->map_filter,CB_GETCURSEL,0,0),0);
            /* A named layout has a fixed capacity. Keep both filters consistent. */
            if(choice)SendMessageA(s->player_filter,CB_SETCURSEL,(choice>>8)-1,0);
            s->filter_map=choice&255;s->filter_players=(unsigned)SendMessageA(s->player_filter,CB_GETCURSEL,0,0);
            EnableWindow(s->map_filter,FALSE);EnableWindow(s->player_filter,FALSE);EnableWindow(GetDlgItem(h,173),FALSE);SetWindowTextA(s->browser_status,"Looking for Steam matches...");s->browser_thread=CreateThread(NULL,0,directory_refresh,s,0,NULL);if(!s->browser_thread){EnableWindow(s->map_filter,TRUE);EnableWindow(s->player_filter,TRUE);EnableWindow(GetDlgItem(h,173),TRUE);SetWindowTextA(s->browser_status,"Could not start Steam search. Please retry.");}return 0;
        }
        if(LOWORD(w)==174){LRESULT row=SendMessageA(s->browser,LB_GETCURSEL,0,0);if(row<0||(unsigned)row>=s->room_count)return 0;
            if(s->thread&&WaitForSingleObject(s->thread,0)!=WAIT_OBJECT_0){SetWindowTextA(s->browser_status,"Leave the current room before joining another match.");return 0;}
            char port[16];snprintf(port,sizeof port,"%u",s->rooms[row].port);SetWindowTextA(s->address,s->rooms[row].ip);SetWindowTextA(s->port,port);SetWindowTextA(s->code,s->rooms[row].code);directory_tab(s,0);SetWindowTextA(s->status,"Public match selected. Choose your profile/faction and press Connect.");return 0;
        }
        if(LOWORD(w)==177){s->steam_mode=SendMessageA(s->steam_toggle,BM_GETCHECK,0,0)==BST_CHECKED;EnableWindow(s->public_toggle,s->steam_mode);if(!s->steam_mode){char addresses[256];local_addresses(addresses,sizeof addresses);SetWindowTextA(s->address,addresses);}return 0;}
        if(LOWORD(w)==176){InterlockedExchange(&s->public_lobby,SendMessageA(s->public_toggle,BM_GETCHECK,0,0)==BST_CHECKED);return 0;}
        if(LOWORD(w)==121&&HIWORD(w)==CBN_SELCHANGE){unsigned all=(unsigned)SendMessageA(s->difficulty,CB_GETCURSEL,0,0);if(!s->resume&&all<3&&(!s->thread||WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0))for(unsigned i=0;i<4;i++)s->bot_levels[i]=all+1;local_teams(s,!s->thread||WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0);return 0;}
        if(LOWORD(w)>=151&&LOWORD(w)<=153&&HIWORD(w)==CBN_SELCHANGE){unsigned i=LOWORD(w)-150;if(!s->thread||WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0)s->bot_levels[i]=(unsigned)SendMessageA(s->bot_level[i],CB_GETCURSEL,0,0)+1;return 0;}
        if(LOWORD(w)>=160&&LOWORD(w)<=165&&HIWORD(w)==CBN_SELCHANGE){unsigned r=LOWORD(w)-160;if(!s->resume&&(!s->thread||WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0))s->rules[r]=(unsigned)SendMessageA(s->rule[r],CB_GETCURSEL,0,0);return 0;}
        if(LOWORD(w)==120&&!s->join){InterlockedExchange(&s->fill_bots,SendMessageA(s->fill,BM_GETCHECK,0,0)==BST_CHECKED);
            if(s->waiting)EnableWindow(s->start,s->fill_bots);return 0;}
        if(LOWORD(w)==119){char addresses[256],help[1000];local_addresses(addresses,sizeof addresses);
            snprintf(help,sizeof help,"Steam: keep Steam running on both PCs. Use Steam Matches for public rooms, or paste the host's steam: lobby code here. Private Steam rooms are for the host's Steam friends. Steam connections do not need manual port forwarding.\n\nDirect IP: this PC's local addresses: %s\n\nSame network: enter the HOST PC's address on Join Online, with the same room port and session code. 127.0.0.1 only works on one PC.\n\nInternet: forward the TCP room port and next port (default 27880 and 27881) to the host PC, allow the game through the host firewall, and share the host's public IPv4 address. A private IP alone cannot cross routers. A VPN with reachable peer addresses is another option.\n\nCreate Host, connect all guests, then press Start Game.",addresses);
            MessageBoxA(h,help,"Connect another PC",MB_OK|MB_ICONINFORMATION);return 0;
        }
        if(LOWORD(w)>=135&&LOWORD(w)<=137&&HIWORD(w)==CBN_SELCHANGE){unsigned i=LOWORD(w)-134;if(!s->join&&!s->resume&&(!s->thread||WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0))local_bot_armies(s,i);return 0;}
        if(LOWORD(w)>=131&&LOWORD(w)<=133&&HIWORD(w)==CBN_SELCHANGE){unsigned i=LOWORD(w)-130;if(!s->join&&!s->resume&&(!s->thread||WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0)){s->bot_colors[i]=(unsigned)SendMessageA(s->bot_color[i],CB_GETCURSEL,0,0);SetWindowTextA(s->status,"Bot colors follow their faction. If a color is taken, the next free color is used.");}return 0;}
        if(LOWORD(w)>=127&&LOWORD(w)<=129&&HIWORD(w)==CBN_SELCHANGE){unsigned i=LOWORD(w)-126;if(!s->join&&!s->resume&&(!s->thread||WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0)){s->bot_factions[i]=(unsigned)SendMessageA(s->bot_faction[i],CB_GETCURSEL,0,0);local_bot_colors(s,i);local_bot_armies(s,i);}return 0;}
        if(LOWORD(w)>=122&&LOWORD(w)<=125&&HIWORD(w)==CBN_SELCHANGE){unsigned i=LOWORD(w)-122;if(!s->join&&!s->resume&&(!s->thread||WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0))s->teams[i]=(unsigned)SendMessageA(s->team[i],CB_GETCURSEL,0,0);return 0;}
        if(LOWORD(w)==109&&HIWORD(w)==CBN_SELCHANGE){local_colors(s);if(s->join)join_preferences_save(s);return 0;}
        if(LOWORD(w)==115&&HIWORD(w)==CBN_SELCHANGE)join_preference_choice(s,115);
        if(LOWORD(w)==111&&HIWORD(w)==CBN_SELCHANGE){if(s->join)join_preferences_save(s);return 0;}
        if(LOWORD(w)==115&&HIWORD(w)==CBN_SELCHANGE&&s->connected&&!s->resume){LRESULT row=SendMessageA(s->color,CB_GETCURSEL,0,0),color=SendMessageA(s->color,CB_GETITEMDATA,row,0);if(color>=0&&color<4)InterlockedExchange(&s->color_request,(LONG)color+1);return 0;}
        if(LOWORD(w)==116&&!s->join){
            if(s->thread&&WaitForSingleObject(s->thread,0)!=WAIT_OBJECT_0){SetWindowTextA(s->status,"Destroy the room before deleting a saved match.");return 0;}
            unsigned selected=(unsigned)SendMessageA(s->save_slot,CB_GETCURSEL,0,0)+1;if(selected<1||selected>3)return 0;
            char question[100];snprintf(question,sizeof question,"Delete online saved match in slot %u?",selected);
            if(MessageBoxA(h,question,"Delete online save",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return 0;
            const char *base=getenv("WRATH_SAVE_DIR");if(!base||!*base)base="SaveData";char path[MAX_PATH];snprintf(path,sizeof path,"%s/OnlineMatches/slot%u.wuon",base,selected);
            if(!DeleteFileA(path)&&GetLastError()!=ERROR_FILE_NOT_FOUND){SetWindowTextA(s->status,"Could not delete this online saved match.");return 0;}
            if(selected==1){snprintf(path,sizeof path,"%s/OnlineMatches/latest.wuon",base);DeleteFileA(path);}
            snprintf(path,sizeof path,"Slot %u - Empty",selected);SendMessageA(s->save_slot,CB_DELETESTRING,selected-1,0);SendMessageA(s->save_slot,CB_INSERTSTRING,selected-1,(LPARAM)path);SendMessageA(s->save_slot,CB_SETCURSEL,selected-1,0);
            free(s->resume);s->resume=NULL;for(unsigned i=1;i<4;i++)local_bot_profiles(s,i);EnableWindow(s->map,TRUE);EnableWindow(s->show_all,TRUE);EnableWindow(s->players,TRUE);EnableWindow(s->faction,TRUE);EnableWindow(s->color,TRUE);EnableWindow(s->profile,TRUE);EnableWindow(s->army,TRUE);local_teams(s,1);SetWindowTextA(s->status,"Online saved match deleted.");return 0;
        }
        if(LOWORD(w)==113){
            if(s->thread&&WaitForSingleObject(s->thread,0)!=WAIT_OBJECT_0){SetWindowTextA(s->status,"Destroy this host before loading another saved match.");return 0;}
            char path[MAX_PATH];const char *base=getenv("WRATH_SAVE_DIR");if(!base||!*base)base="SaveData";unsigned selected=(unsigned)SendMessageA(s->save_slot,CB_GETCURSEL,0,0)+1;snprintf(path,sizeof path,"%s/OnlineMatches/slot%u.wuon",base,selected);if(selected==1&&GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES)snprintf(path,sizeof path,"%s/OnlineMatches/latest.wuon",base);
            WrathOnlineSave *saved=calloc(1,sizeof *saved);if(!saved||!online_save_read(path,saved)){free(saved);SetWindowTextA(s->status,"No compatible online save was found for this build.");return 0;}
            host_preferences_save(s);
            free(s->resume);s->resume=saved;s->resume_slot=selected;s->selection=saved->selection;s->count=saved->players;s->bots=saved->bots;s->bot_difficulty=saved->bot_difficulty;memcpy(s->bot_levels,saved->bot_levels,16);memcpy(s->rules,saved->rules,24);unsigned same=s->bot_levels[0];for(unsigned i=1;i<4;i++)if(s->bot_levels[i]!=same)same=0;SendMessageA(s->difficulty,CB_SETCURSEL,same?same-1:3,0);memcpy(s->factions,saved->factions,sizeof s->factions);memcpy(s->armies,saved->armies,sizeof s->armies);memcpy(s->names,saved->names,sizeof s->names);memcpy(s->colors,saved->colors,sizeof s->colors);memcpy(s->teams,saved->teams,sizeof s->teams);SendMessageA(s->color,CB_SETCURSEL,s->colors[0],0);
            local_maps(s,s->count,s->selection);SendMessageA(s->players,CB_SETCURSEL,s->count-2,0);SendMessageA(s->faction,CB_SETCURSEL,s->factions[0],0);EnableWindow(s->map,FALSE);EnableWindow(s->show_all,FALSE);EnableWindow(s->players,FALSE);EnableWindow(s->faction,FALSE);EnableWindow(s->army,FALSE);local_teams(s,0);
            SetWindowTextA(s->status,"Creating host for saved match. Guests reconnect in their original slot order; saved factions and armies are assigned automatically.");PostMessageA(h,WM_COMMAND,104,0);return 0;
        }
        if(LOWORD(w)==112&&HIWORD(w)==CBN_SELCHANGE){local_armies(s);if(s->join)join_preferences_save(s);return 0;}
        if(LOWORD(w)==182&&!s->join){
            if(s->resume||s->connected||s->waiting)return 0;
            local_maps(s,(unsigned)SendMessageA(s->players,CB_GETCURSEL,0,0)+2,local_map_selected(s));return 0;
        }
        if(LOWORD(w)==108||LOWORD(w)==107){
            if(LOWORD(w)==107&&s->show_all&&SendMessageA(s->show_all,BM_GETCHECK,0,0)==BST_CHECKED){
                unsigned capacity=local_map_players(s);if(capacity>=2&&capacity<=4)SendMessageA(s->players,CB_SETCURSEL,capacity-2,0);
            }
            if(LOWORD(w)==108)local_maps(s,(unsigned)SendMessageA(s->players,CB_GETCURSEL,0,0)+2,local_map_selected(s));
            local_teams(s,!s->thread||WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0);
            unsigned count=(unsigned)SendMessageA(s->players,CB_GETCURSEL,0,0)+2,selection=local_map_selected(s);
            if(!wrath_online_map_supported(selection,count))SetWindowTextA(s->status,"Choose 3 players for Triple Play, 4 for Death Star, or 2 for other bonus maps. War Field, The Race and Siphon support 2-4.");else SetWindowTextA(s->status,"Map and player count are compatible.");return 0;
        }
        if(LOWORD(w)==118&&!s->join){
            SetEvent(s->cancel);EnableWindow(s->start,FALSE);
            if(s->thread){WaitForSingleObject(s->thread,INFINITE);CloseHandle(s->thread);s->thread=NULL;}
            {MSG pending;while(PeekMessageA(&pending,h,ONLINE_STATUS,ONLINE_FINISHED,PM_REMOVE))if(pending.message==ONLINE_STATUS)free((void *)pending.lParam);}
            InterlockedExchange(&s->color_request,0);SetWindowTextA(s->roster,"Room destroyed. Change settings or create another host.");
            SendMessageA(h,ONLINE_FINISHED,0,0);SetWindowTextA(s->status,"Host destroyed. This menu remains open.");return 0;
        }
        if(LOWORD(w)==106){DestroyWindow(h);return 0;}
        if(LOWORD(w)==105){if(!opposing_teams(s)){SetWindowTextA(s->status,"Choose at least two opposing teams.");return 0;}EnableWindow(s->fill,FALSE);SetEvent(s->begin);EnableWindow(s->start,FALSE);return 0;}
        if(LOWORD(w)==104){
            host_preferences_save(s);
            if(s->thread&&WaitForSingleObject(s->thread,0)!=WAIT_OBJECT_0)return 0;
            if(s->thread){CloseHandle(s->thread);s->thread=NULL;}ResetEvent(s->cancel);ResetEvent(s->begin);EnableWindow(s->start,FALSE);
            GetDlgItemTextA(h,101,s->ip,sizeof s->ip);wchar_t code[65]={0};int read_code=GetDlgItemTextW(h,103,code,65);WideCharToMultiByte(CP_UTF8,0,code,-1,s->token,sizeof s->token,NULL,NULL);char port[16],*end;GetDlgItemTextA(h,102,port,sizeof port);s->number=(unsigned)strtoul(port,&end,10);
            if(*end||s->number<1024||s->number>65534){SetWindowTextA(s->status,"Port must be between 1024 and 65534.");return 0;}
            if(s->join){s->steam_mode=!strncmp(s->ip,"steam:",6);if(s->steam_mode)snprintf(s->token,sizeof s->token,"00000000000000000000000000000000");}
            if(strlen(s->token)!=32||strspn(s->token,"0123456789abcdefABCDEF")!=32){fprintf(stderr,"[ONLINE] Invalid code: length=%u wide=%d\n",(unsigned)strlen(s->token),read_code);SetWindowTextA(s->status,"Enter the 32-character session code from the host.");return 0;}
            CharLowerBuffA(s->token,32);
            unsigned all=(unsigned)SendMessageA(s->difficulty,CB_GETCURSEL,0,0);s->bot_difficulty=s->resume?s->resume->bot_difficulty:(s->join||all>=3?2:all+1);
            if(!s->join&&!s->resume)for(unsigned i=0;i<4;i++)s->bot_levels[i]=all<3?all+1:(i?s->bot_levels[i]:2);
            if(!wrath_options_valid(s->bot_levels,s->rules)){SetWindowTextA(s->status,"Choose valid rules and bot difficulties.");return 0;}
            s->bots=s->resume?s->resume->bots:0;InterlockedExchange(&s->waiting,0);
            if(!s->join&&s->fill_bots&&local_map_selected(s)==WRATH_ONLINE_DUEL){SetWindowTextA(s->status,"Bot fill is available on board maps. Disable it for the combat test.");return 0;}
            s->selection=local_map_selected(s);
            s->count=(unsigned)SendMessageA(s->players,CB_GETCURSEL,0,0)+2;s->slot=0;for(unsigned j=0;j<4;j++)s->colors[j]=s->resume?s->resume->colors[j]:j;if(!s->resume){LRESULT row=SendMessageA(s->color,CB_GETCURSEL,0,0);s->colors[0]=(unsigned)SendMessageA(s->color,CB_GETITEMDATA,row,0);}s->factions[0]=(unsigned)SendMessageA(s->faction,CB_GETCURSEL,0,0);
            if(!s->join&&!s->resume)for(unsigned i=1;i<4;i++){LRESULT row=SendMessageA(s->bot_army[i],CB_GETCURSEL,0,0);s->bot_armies[i]=(unsigned)SendMessageA(s->bot_army[i],CB_GETITEMDATA,row,0);s->bot_names[i][0]=0;if(SendMessageA(s->bot_profile[i],CB_GETCURSEL,0,0)>0)GetWindowTextA(s->bot_profile[i],s->bot_names[i],64);}
            unsigned army_index=(unsigned)SendMessageA(s->army,CB_GETCURSEL,0,0);if(army_index>=25)return 0;if(!s->resume)s->armies[0]=s->army_codes[army_index];
            if(!s->join&&!opposing_teams(s)){SetWindowTextA(s->status,"Choose at least two opposing teams before creating the room.");return 0;}
            if(s->selection>=WRATH_ONLINE_CHOICES||s->factions[0]>3||!wrath_online_map_supported(s->selection,s->count)){SetWindowTextA(s->status,"Player count does not match this map. Triple Play needs 3; Death Star needs 4; other bonus maps need 2.");return 0;}
            if(!s->resume){unsigned selected=(unsigned)SendMessageA(s->profile,CB_GETCURSEL,0,0);uint32_t profile=s->profile_addresses[selected<41?selected:0],text=online_word(profile+4);memset(s->names[0],0,64);for(unsigned j=0;j<63&&online_byte(text+j);j++){unsigned c=online_byte(text+j);s->names[0][j]=(c>32&&c<127&&c!='|'&&c!=':'&&c!='"')?(char)c:'_';}if(!s->names[0][0])snprintf(s->names[0],64,"Player");}
            if(!identity(s->build)){SetWindowTextA(s->status,"Cannot read the game build or online launch assets.");return 0;}
            EnableWindow(s->steam_toggle,FALSE);EnableWindow(s->difficulty,FALSE);EnableWindow(GetDlgItem(h,113),FALSE);EnableWindow(s->save_slot,FALSE);EnableWindow(s->profile,FALSE);EnableWindow(s->army,FALSE);EnableWindow(s->players,FALSE);EnableWindow(s->faction,FALSE);EnableWindow(s->map,FALSE);EnableWindow(s->show_all,FALSE);EnableWindow(s->color,FALSE);EnableWindow(GetDlgItem(h,116),FALSE);local_teams(s,0);EnableWindow(s->connect,FALSE);EnableWindow(s->port,FALSE);EnableWindow(s->code,FALSE);EnableWindow(s->address,!s->join);
            s->thread=CreateThread(NULL,0,connection,s,0,NULL);if(!s->thread){SetWindowTextA(s->status,"Cannot start the connection test.");PostMessageA(h,ONLINE_FINISHED,0,0);}return 0;
        }break;
    case ONLINE_STATUS:SetWindowTextA(s->status,(char *)l);free((void *)l);return 0;
    case ONLINE_WAITING:EnableWindow(s->start,!s->join&&s->waiting&&s->fill_bots);return 0;
    case ONLINE_READY:{InterlockedExchange(&s->connected,1);local_teams(s,0);local_colors(s);EnableWindow(s->color,!s->resume);local_maps(s,s->count,s->selection);SendMessageA(s->players,CB_SETCURSEL,s->count-2,0);SendMessageA(s->faction,CB_SETCURSEL,s->factions[s->slot],0);EnableWindow(s->start,!s->join&&((((1u<<s->count)-1)&~(s->members|s->bots))==0||s->fill_bots));
        char roster[1024];int used=snprintf(roster,sizeof roster,"You are player %u.\r\n",s->slot+1);for(unsigned i=0;i<s->count;i++)if(!((s->members|s->bots)&(1u<<i)))used+=snprintf(roster+used,sizeof roster-used,"P%u: Waiting for player...\r\n",i+1);else used+=snprintf(roster+used,sizeof roster-used,"P%u: %s - %s / %s / Team %u%s%s\r\n",i+1,s->names[i],wrath_online_gods[s->factions[i]],wrath_online_color_name(s->factions[i],s->colors[i]),s->teams[i]+1,s->armies[i]?" [saved army]":"",(s->bots&(1u<<i))?(s->bot_levels[i]==1?" [AI: Easy]":s->bot_levels[i]==2?" [AI: Normal]":" [AI: Hard]"):"");SetWindowTextA(s->roster,roster);return 0;}
    case ONLINE_FINISHED:EnableWindow(s->steam_toggle,TRUE);SetWindowTextA(s->roster,"No players connected. Create or join a room to retry.");EnableWindow(s->fill,!s->join);EnableWindow(s->difficulty,!s->join&&!s->resume);InterlockedExchange(&s->waiting,0);InterlockedExchange(&s->connected,0);local_colors(s);EnableWindow(s->color,!s->resume);EnableWindow(GetDlgItem(h,116),!s->join);if(s->join){free(s->resume);s->resume=NULL;}EnableWindow(GetDlgItem(h,113),!s->join);EnableWindow(s->save_slot,!s->resume);EnableWindow(s->profile,!s->resume);EnableWindow(s->army,!s->resume);EnableWindow(s->players,!s->join&&!s->resume);EnableWindow(s->faction,!s->resume);EnableWindow(s->map,!s->join&&!s->resume);EnableWindow(s->show_all,!s->join&&!s->resume);EnableWindow(s->connect,TRUE);EnableWindow(s->port,TRUE);EnableWindow(s->code,TRUE);EnableWindow(s->address,TRUE);EnableWindow(s->start,FALSE);local_teams(s,1);return 0;
    case ONLINE_LAUNCH:
        if(s->thread)WaitForSingleObject(s->thread,1000);
        for(unsigned i=1;i<=3;i++){char key[64],value[16]="";snprintf(key,sizeof key,"WRATH_ONLINE_SLOT%u_CHECKSUM",i);if(!s->join&&s->resume&&s->resume_slot==i)snprintf(value,sizeof value,"%08X",s->resume->checksum);_putenv_s(key,value);}
        SetWindowTextA(s->status,"Starting synchronized game...");
        if(s->resume){char path[MAX_PATH],bots[16];const char *base=getenv("WRATH_SAVE_DIR");if(!base||!*base)base="SaveData";snprintf(path,sizeof path,"%s/%s",base,WRATH_ONLINE_CHECKPOINT);FILE *f=fopen(path,"wb");int ok=f&&fwrite(s->resume,1,sizeof *s->resume,f)==sizeof *s->resume;if(f)ok&=fclose(f)==0;if(!ok){SetWindowTextA(s->status,"Could not prepare the online save.");return 0;}char absolute[MAX_PATH];GetFullPathNameA(path,MAX_PATH,absolute,NULL);_putenv_s("WRATH_ONLINE_RESUME",absolute);snprintf(bots,sizeof bots,"%u",s->resume->bots);_putenv_s("WRATH_NET_BOTS",bots);}
        else {_putenv_s("WRATH_ONLINE_RESUME","");}
        {char bots[16],difficulty[16];snprintf(bots,sizeof bots,"%u",s->bots);snprintf(difficulty,sizeof difficulty,"%u",s->bot_difficulty);_putenv_s("WRATH_NET_BOTS",bots);_putenv_s("WRATH_NET_CONFIGURED_BOTS",bots);_putenv_s("WRATH_NET_BOT_DIFFICULTY",difficulty);char options[128];snprintf(options,sizeof options,"%u,%u,%u,%u",s->bot_levels[0],s->bot_levels[1],s->bot_levels[2],s->bot_levels[3]);_putenv_s("WRATH_NET_BOT_LEVELS",options);snprintf(options,sizeof options,"%u,%u,%u,%u,%u,%u",s->rules[0],s->rules[1],s->rules[2],s->rules[3],s->rules[4],s->rules[5]);_putenv_s("WRATH_ONLINE_RULES",options);}
        {char teams[32];snprintf(teams,sizeof teams,"%u,%u,%u,%u",s->teams[0],s->teams[1],s->teams[2],s->teams[3]);_putenv_s("WRATH_ONLINE_TEAMS",teams);}
        if(!wrath_start_online_test(s->join?"join":"host",s->ip,s->number+1,s->token,s->build,s->selection,s->count,s->slot,s->factions,s->armies,s->colors,s->names))SetWindowTextA(s->status,"Could not launch the game. Return and retry.");return 0;
    case WM_CLOSE:DestroyWindow(h);return 0;
    case WM_DESTROY:
        KillTimer(h,91);menu_layout_destroy(h);
        host_preferences_save(s);
        SetEvent(s->cancel);if(s->browser_thread){WaitForSingleObject(s->browser_thread,INFINITE);CloseHandle(s->browser_thread);}if(s->thread){WaitForSingleObject(s->thread,INFINITE);CloseHandle(s->thread);}CloseHandle(s->cancel);CloseHandle(s->begin);
        {MSG pending;while(PeekMessageA(&pending,h,ONLINE_STATUS,ONLINE_STATUS,PM_REMOVE))free((void *)pending.lParam);while(PeekMessageA(&pending,h,ONLINE_DIRECTORY,ONLINE_DIRECTORY,PM_REMOVE))free((void *)pending.lParam);}
        active=NULL;InterlockedExchange(&menu_open,0);SetFocus(GetParent(h));free(s->resume);free(s);SetWindowLongPtrA(h,GWLP_USERDATA,0);return 0;
    }
    return DefWindowProcA(h,message,w,l);
}
void wrath_online_menu(void *parent,int join){
    if(active&&IsWindow(active)){SetFocus(active);return;}
    WNDCLASSA wc={0};wc.hInstance=GetModuleHandleA(NULL);wc.lpfnWndProc=lobby_proc;wc.lpszClassName="WrathOnlineLobby";wc.hCursor=LoadCursorA(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassA(&wc);
    Lobby *s=calloc(1,sizeof *s);if(!s)return;s->join=join;s->bot_difficulty=2;for(unsigned i=0;i<4;i++){s->teams[i]=i;s->bot_factions[i]=i;s->bot_levels[i]=2;}s->rules[3]=1;s->cancel=CreateEventA(NULL,TRUE,FALSE,NULL);s->begin=CreateEventA(NULL,TRUE,FALSE,NULL);
    if(!s->cancel||!s->begin){if(s->cancel)CloseHandle(s->cancel);if(s->begin)CloseHandle(s->begin);free(s);return;}
    RECT r;GetClientRect((HWND)parent,&r);
    SetWindowLongPtrA((HWND)parent,GWL_STYLE,GetWindowLongPtrA((HWND)parent,GWL_STYLE)|WS_CLIPCHILDREN);
    InterlockedExchange(&menu_open,1);
    int width=join?580:930,height=join?550:690;
    active=CreateWindowExA(WS_EX_CONTROLPARENT,wc.lpszClassName,"Online Multiplayer",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_CLIPSIBLINGS,0,0,width<r.right-16?width:r.right-16,height<r.bottom-16?height:r.bottom-16,(HWND)parent,NULL,wc.hInstance,s);
    if(!active){InterlockedExchange(&menu_open,0);CloseHandle(s->cancel);CloseHandle(s->begin);free(s);}else{InterlockedExchange(&menu_open,1);SendMessageA(active,WM_TIMER,91,0);SetFocus(s->join?s->address:s->connect);}
}
