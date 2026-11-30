/* Menu hit regions come from the text actually drawn by the title. */
#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_funcs.h"
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern int xbox_MenuPointer(float *,float *,uint32_t *);
extern void xbox_MenuScrollTarget(float,float,float,float,float,float,float,float);
extern void xbox_MenuArmyActions(int);
extern void xbox_MenuArmyBlocked(int);
extern void xbox_MenuMouse(uint32_t *,int *,int *);
extern int wrath_netlab_pointer(float *,float *,uint32_t *);
unsigned wrath_online_color_variant(unsigned slot,unsigned fallback){
    const char *value=getenv("WRATH_ONLINE_COLORS");unsigned colors[4];
    if(slot<4&&getenv("WRATH_NET_LAB_ROLE")&&value&&sscanf(value,"%u,%u,%u,%u",colors,colors+1,colors+2,colors+3)==4&&colors[slot]<4){
        if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[ARMY VARIANT] player=%u variant=%u\n",slot+1,colors[slot]);
        return colors[slot];
    }
    return fallback;
}
static uint32_t render_menu,render_control;
static DWORD combat_pause_time;
int wrath_combat_pause_visible(void){return combat_pause_time&&(DWORD)(GetTickCount()-combat_pause_time)<100;}
typedef struct {uint32_t menu,control;float x,y,w,h;DWORD time;} Region;
static Region regions[512];static unsigned count;
static uint32_t popup_drawing;static unsigned popup_choices,popup_count;static DWORD popup_time;
typedef struct{float x,y,w,h;char text[96];} PopupRegion;
static PopupRegion popup_regions[16];
static uint32_t mouse_keyboard;static DWORD keyboard_time;
static void naming_text(uint32_t menu);
static int online_pause_host_choice(uint32_t menu,uint32_t control){
    uint32_t callback=MEM32(menu+0x60);
    if(!getenv("WRATH_NET_LAB_ROLE")||(callback!=0x001EC130u&&callback!=0x001E9360u&&callback!=0x001D4A10u))return 0;
    const char *name=(char *)XBOX_PTR(MEM32(control+0x34));
    return !strcmp(name,"Quit")||!strcmp(name,"Options");
}
/* Empty Teamfighter controls can retain focus after deletion or on the
 * fighter-selection page. Exclude them from drawing as well as hit testing. */
static int teamfighter_empty_slot(uint32_t control){
    if(!control||MEM32(control+0x48)!=0x002153A0u)return 0;
    const char *id=(char *)XBOX_PTR(MEM32(control+0x34));
    if(strncmp(id,"Creature",8)||(id[8]!='1'&&id[8]!='2'))return 0;
    unsigned player=id[8]-'1',slot=(unsigned)atoi(id+9);uint32_t shell=MEM32(0x5AABF0);
    return !slot||slot>12||slot>MEM32(shell+0xdb8+player*4)||MEM32(shell+0xcf8+(player*12+slot-1)*4)==0xffffffffu;
}
int wrath_menu_hide_control(uint32_t menu,uint32_t control){
    if(teamfighter_empty_slot(control))return 1;
    const char *slot=getenv("WRATH_NET_SLOT");
    if(online_pause_host_choice(menu,control)){
        extern int wrath_netlab_pause_host_menu(void);int host_pause=wrath_netlab_pause_host_menu();
        int hidden=slot&&atoi(slot)>0&&!host_pause;
        if(getenv("WRATH_TEST_PAUSE_CHOICES")){
            static struct {uint32_t object;int state;} seen[64];static unsigned used;
            unsigned i;for(i=0;i<used;i++)if(seen[i].object==control)break;
            int state=1+hidden+host_pause*2;
            if(i==used||seen[i].state!=state){
                if(i<64){seen[i].object=control;seen[i].state=state;if(i==used)used++;}
                fprintf(stderr,"[PAUSE VISIBILITY] name=%s origin=%d hidden=%d\n",(char *)XBOX_PTR(MEM32(control+0x34)),host_pause,hidden);
            }
        }
        return hidden;
    }
    uint32_t callback=MEM32(menu+0x60);const char *name=(char *)XBOX_PTR(MEM32(control+0x34));
    if(callback==0x0020FF60u||callback==0x00211350u||callback==0x002120D0u||callback==0x00212750u||callback==0x0020C8C0u)
        return !strncmp(name,"MU",2)||!strcmp(name,"MemU")||!strcmp(name,"Blocks2")||!strncmp(name,"B2Tag",5);
    if(callback==0x001F6370u)return !strcmp(name,"101")||!strcmp(name,"102")||!strcmp(name,"104")||!strcmp(name,"105");
    return 0;
}
void wrath_keyboard_render(void){
    mouse_keyboard=g_ecx;keyboard_time=GetTickCount();
    if(getenv("RECOMP_MENU_TRACE")){static uint32_t traced;if(traced!=g_ecx){traced=g_ecx;fprintf(stderr,"[KEYBOARD MOUSE] object=%08X origin=%d,%d rows=%u\n",g_ecx,(int)MEM32(g_ecx+0x3C),(int)MEM32(g_ecx+0x40),MEM32(g_ecx+0x2C));}}
    sub_001F8FE0();
}
static void region(uint32_t menu,uint32_t control,float x,float y,float w,float h){
    if(!isfinite(w)||!isfinite(h)||w<=0||h<=0)return;
    unsigned i;for(i=0;i<count;i++)if(regions[i].menu==menu && regions[i].control==control)break;
    if(i==count){if(count<512)count++;else{ i=0;for(unsigned j=1;j<count;j++)if(regions[j].time<regions[i].time)i=j;}}
    regions[i]=(Region){menu,control,x,y,w,h,GetTickCount()};
}
typedef struct {uint32_t r[9];double fp[8];int top,cmp;uint16_t cc,cw;} Guest;
static Guest save(void){Guest s={{g_eax,g_ecx,g_edx,g_esp,g_ebx,g_esi,g_edi,g_ebp,g_seh_ebp}};memcpy(s.fp,g_fp_stack,sizeof s.fp);s.top=g_fp_top;s.cmp=g_fp_cmp;s.cc=g_fp_cc;s.cw=g_fp_control_word;return s;}
static void restore(const Guest *s){g_eax=s->r[0];g_ecx=s->r[1];g_edx=s->r[2];g_esp=s->r[3];g_ebx=s->r[4];g_esi=s->r[5];g_edi=s->r[6];g_ebp=s->r[7];g_seh_ebp=s->r[8];memcpy(g_fp_stack,s->fp,sizeof s->fp);g_fp_top=s->top;g_fp_cmp=s->cmp;g_fp_cc=s->cc;g_fp_control_word=s->cw;}
static int naming_owner(uint32_t menu){
    if(!mouse_keyboard||GetTickCount()-keyboard_time>=150)return 0;
    for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++)if(MEM32(MEM32(menu+0x2C)+i*4)==MEM32(mouse_keyboard+0xC))return 1;
    return 0;
}
static void online_pause_navigation(uint32_t menu){
    uint32_t callback=MEM32(menu+0x60);
    if(!getenv("WRATH_NET_LAB_ROLE")||(callback!=0x001EC130u&&callback!=0x001E9360u&&callback!=0x001D4A10u))return;
    extern int wrath_netlab_pause_host_controls(void);
    uint32_t selected=MEM32(menu+0x50),fallback=0;int restricted=0;
    for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++){
        uint32_t c=MEM32(MEM32(menu+0x2C)+i*4);
        if(online_pause_host_choice(menu,c)){
            MEM32(c+0x4C)=wrath_netlab_pause_host_controls()?1:0;
            if(c==selected&&!MEM32(c+0x4C))restricted=1;
        }else if(!fallback&&!MEM8(c+0x10)&&MEM32(c+0x4C))fallback=c;
    }
    if(restricted&&fallback){Guest state=save();g_esp=state.r[3]-128;PUSH32(g_esp,0);PUSH32(g_esp,fallback);PUSH32(g_esp,0);g_ecx=menu;sub_001B2500();restore(&state);}
}
static void naming_text(uint32_t menu){
    extern void xbox_MenuTextActive(void);extern int xbox_MenuTextRead(void);
    if(MEM8(menu+0x41)||!naming_owner(menu))return;
    xbox_MenuTextActive();int ch;
    while((ch=xbox_MenuTextRead())>=0){
        uint32_t control=MEM32(mouse_keyboard+0xC);unsigned row=0,col=0;int found=0;
        if(ch==13){for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++){uint32_t c=MEM32(MEM32(menu+0x2C)+i*4);if(!strcmp((char *)XBOX_PTR(MEM32(c+0x34)),"Done")){control=c;found=1;break;}}}
        else {if(ch>='a'&&ch<='z')ch-=32;if(ch==8)ch='-';for(row=0;row<4&&!found;row++){uint32_t text=MEM32(0x5740F0+row*4);for(col=0;col<16&&MEM8(text+col);col++)if(MEM8(text+col)==ch){MEM32(mouse_keyboard+0x34)=row;MEM32(mouse_keyboard+0x38)=col;found=1;break;}}}
        if(!found)continue;
        Guest state=save();uint32_t frame=state.r[3]-512;
        g_esp=frame;PUSH32(g_esp,0);PUSH32(g_esp,control);PUSH32(g_esp,0);g_ecx=menu;sub_001B2500();restore(&state);
        if(ch==13){extern void xbox_MenuTextConfirm(void);xbox_MenuTextConfirm();break;}
        extern recomp_func_t recomp_lookup_manual(uint32_t);
        uint32_t address=MEM32(control+0x48);recomp_func_t callback=recomp_lookup_manual(address);if(!callback)callback=recomp_lookup(address);int handled=0;
        if(callback){memset((void *)XBOX_PTR(frame+128),0,64);MEM32(frame+128)=26;g_esp=frame;PUSH32(g_esp,frame+128);PUSH32(g_esp,control);PUSH32(g_esp,2);PUSH32(g_esp,0);callback();handled=g_eax&255;restore(&state);}
        if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[NAME TEXT] character=%u control=%s callback=%08X handled=%d\n",ch,(char *)XBOX_PTR(MEM32(control+0x34)),address,handled);
        if(ch==13)break;
    }
}
static int main_extra_focus=-1;
int wrath_main_menu_focus(void){return main_extra_focus;}
static void main_native_focus(uint32_t menu,const char *name){
    Guest saved=save();uint32_t target=0;
    for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++){
        uint32_t c=MEM32(MEM32(menu+0x2C)+i*4);
        if(name&&!strcmp((char *)XBOX_PTR(MEM32(c+0x34)),name)){target=c;break;}
    }
    g_esp=saved.r[3]-128;PUSH32(g_esp,0);PUSH32(g_esp,target);PUSH32(g_esp,0);g_ecx=menu;sub_001B2500();restore(&saved);
}
/* Load must validate the record as well as the menu's enabled state. */
int wrath_army_saved_slot_available(unsigned player,unsigned slot){
    uint32_t manager=MEM32(0x5A9BC8);
    int valid=manager>=0x10000&&manager<=0x4000000-0x2E100&&player<4&&slot<8;
    if(valid)valid=!MEM8(manager+0x2C328+player*0x748+0x1E0+slot*0x38);
    if(!valid&&getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[ARMY LOAD] ignored empty slot player=%u slot=%u\n",player,slot);
    return valid;
}
/* The console menu assumes a selectable OK was reached by navigation.
 * Mouse focus can reach it while the roster is empty; validate the command
 * itself so keyboard/controller confirmations cannot bypass the same rule. */
static int teamfighter_empty_control(uint32_t control){
    if(control<0x10000||control>0x4000000-0x90||MEM32(control+0x48)!=0x00214CD0u)return 0;
    uint32_t id=MEM32(control+0x34),shell=MEM32(0x5AABF0);
    if(id<0x10000||id>0x4000000-4||shell<0x10000||shell>0x4000000-0xe00)return 0;
    if(MEM8(id)!='O'||MEM8(id+1)!='K'||MEM8(id+3)||MEM8(id+2)<'1'||MEM8(id+2)>'2')return 0;
    unsigned player=MEM8(id+2)-'1';
    return MEM32(shell+0xdb8+player*4)==0;
}
const char *wrath_teamfighter_prompt(void){
    return render_menu&&MEM32(render_menu+0x60)==0x00213D10u&&teamfighter_empty_control(render_control)?"ADD UNIT":NULL;
}
/* Back belongs to the team-building page, not whichever OK/empty tile
 * happens to be under the mouse. Use the native primary picker exit path. */
void wrath_teamfighter_build_command(void){
    uint32_t entry=g_esp,event=MEM32(entry+4),menu=MEM32(entry+8),data=MEM32(entry+12);
    if(event==9&&data&&MEM32(data)==29&&!MEM8(menu+0x41)){
        for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++){
            uint32_t c=MEM32(MEM32(menu+0x2c)+i*4);
            if(strcmp((char *)XBOX_PTR(MEM32(c+0x34)),"PLAYER1"))continue;
            MEM32(entry+4)=2;MEM32(entry+8)=c;sub_00216ED0();
            MEM32(entry+4)=event;MEM32(entry+8)=menu;
            if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[TEAMFIGHTER BACK] native primary picker exit\n");
            return;
        }
    }
    sub_00213D10();
}
void wrath_teamfighter_ok_command(void){
    uint32_t event=MEM32(g_esp+4),control=MEM32(g_esp+8),data=MEM32(g_esp+12);
    if(event==2&&data>=0x10000&&data<=0x4000000-0x18&&MEM32(data)==0x1a&&teamfighter_empty_control(control)){
        MEM8(data+0x14)=1;
        if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[TEAMFIGHTER] blocked empty %s confirmation\n",(char *)XBOX_PTR(MEM32(control+0x34)));
        /* Native Back from an unconfirmed OK focuses that player's creature
         * picker. Reuse it so the rejected click leaves an actionable menu. */
        MEM32(data)=0x1d;sub_00214CD0();MEM32(data)=0x1a;return;
    }
    sub_00214CD0();
}
/* Route Back at page level so the native dispatcher retains the resulting
 * transition and confirmation dialog, regardless of the selected control. */
void wrath_army_menu_command(void){
    uint32_t entry=g_esp,event=MEM32(entry+4),data=MEM32(entry+12);
    if(event==9&&data&&MEM32(data)==29){
        MEM32(entry+4)=2;
        sub_00204870();
        MEM32(entry+4)=event;
        if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[ARMY BACK] native page exit\n");
        return;
    }
    sub_00204870();
}
void wrath_main_menu_command(void){
    uint32_t event=MEM32(g_esp+4),menu=MEM32(g_esp+8),data=MEM32(g_esp+12);
    if(event==9&&data&&getenv("RECOMP_MENU_TRACE")){
        uint32_t control=MEM32(menu+0x50);fprintf(stderr,"[MAIN COMMAND] id=%u value=%u selected=%s\n",MEM32(data),MEM32(data+4),control?(char *)XBOX_PTR(MEM32(control+0x34)):"none");
    }
    if(event==16)main_extra_focus=-1;
    if(event==9&&data&&!MEM8(menu+0x41)){
        unsigned command=MEM32(data);uint32_t control=MEM32(menu+0x50);
        const char *selected=control?(char *)XBOX_PTR(MEM32(control+0x34)):"";
        int consumed=0;
        if(main_extra_focus<0){
            if(command==25&&!strcmp(selected,"Options")){main_extra_focus=0;consumed=1;main_native_focus(menu,NULL);}
            else if(command==24&&!strcmp(selected,"Wargames")){main_extra_focus=2;consumed=1;main_native_focus(menu,NULL);}
        }else {
            consumed=1;
            if(command==26){extern void xbox_MainMenuActivate(unsigned);xbox_MainMenuActivate((unsigned)main_extra_focus);}
            else if(command==27){main_extra_focus=-1;main_native_focus(menu,"Options");}
            else if(command==24){if(main_extra_focus==0){main_extra_focus=-1;main_native_focus(menu,"Options");}else main_extra_focus=0;}
            else if(command==25){if(main_extra_focus==2){main_extra_focus=-1;main_native_focus(menu,"Wargames");}else main_extra_focus++;}
            else if(command==22||command==23){if(main_extra_focus>0)main_extra_focus=main_extra_focus==1?2:1;}
        }
        if(consumed){if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[MAIN CONTROLLER] command=%u extra-focus=%d\n",command,main_extra_focus);MEM8(data+0x14)=1;g_eax=1;g_esp+=4;return;}
    }
    sub_001FABC0();
}
/* Match BattleMaplistControl's keyboard selection notification. SetSelection
 * alone updates the row but never requests the selected board's preview. */
static void map_preview(uint32_t menu,uint32_t list){
    if(MEM32(menu+0x60)!=0x0022ABA0u)return;
    Guest saved=save();uint32_t frame=saved.r[3]-256;
    g_esp=frame;PUSH32(g_esp,0);g_ecx=list;sub_001B4BC0();uint32_t name=g_eax;
    g_esp=frame;PUSH32(g_esp,0);sub_001C75C0();uint32_t board=g_eax;
    if(name&&board){MEM8(board+0x3E8)=MEM8(name)!=0;if(MEM8(name)){g_esp=frame;PUSH32(g_esp,name);PUSH32(g_esp,0);g_ecx=board;sub_001F5870();}}
    restore(&saved);
}
static void make_unlocked_save(void){
    static int attempted;const char *request=getenv("WRATH_CREATE_UNLOCKED_SAVE");
    if(attempted||!request||strcmp(request,"1"))return;
    const char *directory=getenv("WRATH_SAVE_DIR");char actual[MAX_PATH],expected[MAX_PATH];
    if(!directory||!GetFullPathNameA(directory,MAX_PATH,actual,NULL)||!GetFullPathNameA("SaveDataUnlocked",MAX_PATH,expected,NULL)||_stricmp(actual,expected)){attempted=1;fprintf(stderr,"[UNLOCK SAVE] rejected: conversion requires the separate SaveDataUnlocked directory\n");return;}
    Guest saved=save();uint32_t frame=saved.r[3]-8192;
    g_esp=frame;PUSH32(g_esp,0);sub_001F3C70();uint32_t profile=g_eax;restore(&saved);
    uint32_t manager=MEM32(0x5A9BC8);
    if(!profile||!manager||!MEM8(profile+0x720)||!MEM8(manager+0x2C318))return;
    attempted=1;
    /* The title's own serializers identify these as progress flags and win/use
     * counters. Leave names, armies, options, loss counts and saved boards alone. */
    for(unsigned i=0;i<16;i++)MEM8(profile+0x44+i)=1;
    for(unsigned i=0;i<4;i++)if(MEM32(profile+8+i*4)<100)MEM32(profile+8+i*4)=100;
    for(unsigned i=0;i<40;i++)if(MEM32(profile+0x5C+i*4)<100)MEM32(profile+0x5C+i*4)=100;
    if(MEM32(profile+0x1A4)<100)MEM32(profile+0x1A4)=100;
    g_esp=frame;PUSH32(g_esp,1);PUSH32(g_esp,0);PUSH32(g_esp,0);PUSH32(g_esp,0);PUSH32(g_esp,0);g_ecx=manager;sub_001DFE00();int success=(g_eax&255)!=0;restore(&saved);
    fprintf(stderr,"[UNLOCK SAVE] profile=%.64s native save=%s\n",(char *)XBOX_PTR(MEM32(profile+4)),success?"success":"FAILED");
    FILE *result=fopen("SaveDataUnlocked/conversion-result.txt","w");if(result){fprintf(result,"%s\n",success?"success":"FAILED");fclose(result);}
}
void wrath_popup_render_begin(uint32_t popup){
    Guest saved=save();g_esp=saved.r[3]-128;g_ecx=popup;PUSH32(g_esp,0);recomp_func_t choices=recomp_lookup(MEM32(MEM32(popup)+0x30));if(choices)choices();uint32_t array=g_eax;
    popup_choices=choices&&array>=0x10000&&array<0x3ffff00?MEM32(array+4):0;restore(&saved);
    if(getenv("WRATH_TEST_PAUSE_CHOICES")){
        static uint32_t last_popup;
        if(last_popup!=popup){last_popup=popup;fprintf(stderr,"[PAUSE POPUP] vtable=%08X choices=%u\n",MEM32(popup),popup_choices);}
    }
    popup_drawing=popup;popup_count=0;popup_time=GetTickCount();
}
void wrath_popup_choice_region(uint32_t popup,uint32_t index){
    if(popup!=popup_drawing||index>=16)return;uint32_t entry=g_esp,font=MEM32(entry),text=MEM32(entry+12);float x=MEMF(entry+4),y=MEMF(entry+8);
    Guest saved=save();g_esp=entry-256;PUSH32(g_esp,0x3f800000);PUSH32(g_esp,text);PUSH32(g_esp,font);PUSH32(g_esp,0);sub_000BCA80();float width=(float)g_fp_stack[g_fp_top];
    g_esp=entry-256;PUSH32(g_esp,0x3f800000);PUSH32(g_esp,font);PUSH32(g_esp,0);sub_000BCAD0();float height=(float)g_fp_stack[g_fp_top];restore(&saved);
    PopupRegion *r=popup_regions+index;r->x=x-10;r->y=y-5;r->w=width+20;r->h=height+10;if(index>=popup_count)popup_count=index+1;
    if(getenv("RECOMP_MENU_TRACE")){static uint32_t traced;static unsigned mask;if(traced!=popup){traced=popup;mask=0;}if(!(mask&(1u<<index))){mask|=1u<<index;fprintf(stderr,"[POPUP MOUSE] choice=%u rectangle=%.1f,%.1f,%.1f,%.1f count=%u\n",index,r->x,r->y,r->w,r->h,popup_choices);}}

}
void wrath_popup_mouse(uint32_t popup){
    float x,y;uint32_t serial;if(popup!=popup_drawing||popup_choices<1||popup_choices>2||popup_count<popup_choices||GetTickCount()-popup_time>1000)return;
    int online=wrath_netlab_pointer(&x,&y,&serial);if(online<0||(!online&&!xbox_MenuPointer(&x,&y,&serial)))return;
    for(unsigned i=0;i<popup_choices;i++){PopupRegion *r=popup_regions+popup_count-popup_choices+i;if(x>=r->x&&x<=r->x+r->w&&y>=r->y&&y<=r->y+r->h)MEM32(popup+0xC)=i;}
}
static void versus_unselect(uint32_t menu,unsigned player){
    uint32_t shell=MEM32(0x5AABF0);if(!shell||player>1)return;
    MEM8(shell+0xC84+player*8)=0;Guest saved=save();g_esp=saved.r[3]-512;
    PUSH32(g_esp,0);PUSH32(g_esp,player);PUSH32(g_esp,menu);PUSH32(g_esp,0);sub_0021A7E0();restore(&saved);
    if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[VERSUS UNSELECT] player=%u\n",player+1);
}
void wrath_arena_choice_alpha(uint32_t control){
    uint32_t shell=MEM32(0x5AABF0),selected=MEM32(shell+0xCD0),name=MEM32(control+0x34);
    int confirmed=selected>=0x10000&&selected<0x3fff000&&MEM8(selected);
    MEMF(control+0x2C)=!confirmed||!strcmp((char *)XBOX_PTR(selected),(char *)XBOX_PTR(name))?1.0f:0.25f;
}
void wrath_menu_render_begin(uint32_t menu) {
    naming_text(menu);
    if(MEM32(menu+0x60)==0x001F5E80u||MEM32(menu+0x60)==0x001FABC0u){
        extern void wrath_online_shell_return(void);wrath_online_shell_return();
    }
    render_menu=menu;render_control=0;
    if(!MEM8(menu+0x41)){extern void xbox_MenuCursorVisible(void);xbox_MenuCursorVisible();}
    if(MEM32(menu+0x60)==0x001D4A10u&&!MEM8(menu+0x41))combat_pause_time=GetTickCount();
    if(MEM32(menu+0x60)==0x0021B310u&&!MEM8(menu+0x41)){
        extern int xbox_FramebufferKeyDown(int);static unsigned previous;unsigned keys=(xbox_FramebufferKeyDown(VK_F1)?1:0)|(xbox_FramebufferKeyDown(VK_F2)?2:0);
        for(unsigned player=0;player<2;player++)if((keys&~previous)&(1u<<player))versus_unselect(menu,player);previous=keys;
        xbox_MenuScrollTarget(130,444,380,26,130,444,380,26);
    }
    xbox_MenuArmyActions(MEM32(menu+0x60)==0x00205020u&&!MEM8(menu+0x41));
    if(MEM32(menu+0x60)!=0x00205020u||MEM8(menu+0x41))xbox_MenuArmyBlocked(0);
    if(MEM32(menu+0x60)==0x001FABC0u)make_unlocked_save();
    static uint32_t traced[128];static unsigned n;
    unsigned i;for(i=0;i<n;i++)if(traced[i]==menu)break;
    int trace=getenv("RECOMP_MENU_TRACE") && i==n && n<128;
    if(trace)traced[n++]=menu;
    for(i=0;i<MEM32(menu+0x28) && i<512;i++){
        uint32_t c=MEM32(MEM32(menu+0x2C)+i*4),id=MEM32(c+0x34);
        if(wrath_menu_hide_control(menu,c))continue;
        /* PC profiles always use the hard disk. Hide MU labels and their
         * capacity graphics, and remove them from controller navigation too. */
        if(MEM32(menu+0x60)==0x0020FF60u||MEM32(menu+0x60)==0x00211350u||MEM32(menu+0x60)==0x002120D0u||MEM32(menu+0x60)==0x00212750u||MEM32(menu+0x60)==0x0020C8C0u){
            const char *name=(char *)XBOX_PTR(id);
            if(!strncmp(name,"MU",2)||!strcmp(name,"MemU")||!strcmp(name,"Blocks2")||!strncmp(name,"B2Tag",5)){MEM8(c+0x10)=1;MEM32(c+0x4C)=0;MEMF(c+0x2C)=0;}
        }
        if((MEM32(menu+0x60)==0x001EC130u||MEM32(menu+0x60)==0x001E9360u)&&!strcmp((char *)XBOX_PTR(id),"Save")&&getenv("WRATH_NET_LAB_ROLE")){MEM8(c+0x10)=1;MEM32(c+0x4C)=0;}
        if(trace)fprintf(stderr,"[MENU CONTROL] menu=%08X callback=%08X control=%08X id=%.80s selectable=%u hidden=%u xy=%d,%d\n",menu,MEM32(menu+0x60),c,(char *)XBOX_PTR(id),MEM32(c+0x4C),MEM8(c+0x10),(int)MEM32(c+0x14),(int)MEM32(c+0x18));
        /* The bundled console demos are separate Xbox executables. */
        if(MEM32(menu+0x60)==0x001F6370u &&
           (!strcmp((char *)XBOX_PTR(id),"101")||!strcmp((char *)XBOX_PTR(id),"102")||
            !strcmp((char *)XBOX_PTR(id),"104")||!strcmp((char *)XBOX_PTR(id),"105")))MEM8(c+0x10)=1;
        if(MEM32(menu+0x60)==0x0021B730u&&MEM32(c+0x48)==0x0021D490u&&!MEM8(c+0x10)){MEM32(c+0x4C)=1;wrath_arena_choice_alpha(c);}
        if(!MEM8(c+0x10) && MEM32(c+0x4C) && !(MEM32(menu+0x60)==0x002092F0u&&MEM32(c+0x44)!=0)){
            const char *name=(char *)XBOX_PTR(id);
            if(MEM32(menu+0x60)==0x0021B730u){const char *tiles[]={"Sea","Lava","Plains","Dead","Swamp","Desert","Mountain","Glacier","Ethereal","","","Random"};int cell=-1;for(int t=0;t<12;t++)if(tiles[t][0]&&!strcmp(name,tiles[t]))cell=t;if(cell>=0){region(menu,c,80+(cell%4)*116,66+(cell/4)*87,116,87);continue;}}

            if((MEM32(menu+0x60)==0x00226B00u && !strncmp(name,"Name",4))||((MEM32(menu+0x60)==0x00207870u||MEM32(menu+0x60)==0x00206FA0u)&&!strncmp(name,"ArmyName",8)))continue;
            if((MEM32(menu+0x60)==0x00226B00u||(MEM32(menu+0x60)==0x00207870u||MEM32(menu+0x60)==0x00206FA0u)) && !strncmp(name,"Box",3) && name[3]>='1'&&name[3]<='8'){
                int slot=name[3]-'1';region(menu,c,slot<4?0:322,158+(slot%4)*60,310,56);
            }else region(menu,c,(float)(int)MEM32(c+0x14),(float)(int)MEM32(c+0x18),(float)(int)MEM32(c+0x1C),(float)(int)MEM32(c+0x20));
        }
    }
    if(MEM32(menu+0x60)==0x0020CB30u&&!MEM8(menu+0x41)){
        for(unsigned j=0;j<MEM32(menu+0x28)&&j<512;j++){
            uint32_t c=MEM32(MEM32(menu+0x2c)+j*4);
            if(MEM32(MEM32(c)+0x48)==0x001B5310u&&!MEM8(c+0x10))
                xbox_MenuScrollTarget((float)(int)MEM32(c+0x14)-8,(float)(int)MEM32(c+0x18)-8,(float)(int)MEM32(c+0x1c)+16,(float)(int)MEM32(c+0x20)+16,40,60,560,350);
        }
    }
    if(MEM32(menu+0x60)==0x0022ABA0u && !MEM8(menu+0x41))xbox_MenuScrollTarget(565,56,20,207,302,57,262,200);
}
void wrath_menu_control(uint32_t control){render_control=control;}
void wrath_menu_render_end(void){render_menu=render_control=0;}
void wrath_menu_text_region(void) {
    uint32_t c=render_control,menu=render_menu,entry=g_esp,font=g_ecx;
    if(!c||!menu||MEM8(c+0x10)||!MEM32(c+0x4C))return;
    if(MEM32(menu+0x60)==0x0021B730u||MEM32(menu+0x60)==0x00226B00u||(MEM32(menu+0x60)==0x00207870u||MEM32(menu+0x60)==0x00206FA0u))return; /* Save tiles use their full box, not the name label. */
    /* A list owns its full viewport, not just the last string it rendered. */
    if(MEM32(MEM32(c)+0x48)==0x001B91A0u)return;
    uint32_t text=MEM32(MEM32(entry+4));if(!MEM8(text))return;
    Guest saved=save();uint32_t frame=entry-128;
    g_esp=frame;PUSH32(g_esp,MEM32(entry+16));PUSH32(g_esp,text);PUSH32(g_esp,MEM32(font+0x34));PUSH32(g_esp,0);sub_000BCA80();
    float width=(float)g_fp_stack[g_fp_top];
    g_esp=frame;PUSH32(g_esp,MEM32(entry+20));PUSH32(g_esp,MEM32(font+0x34));PUSH32(g_esp,0);sub_000BCAD0();
    float height=(float)g_fp_stack[g_fp_top];restore(&saved);
    float x=MEMF(entry+8),y=MEMF(entry+12);unsigned alignment=MEM32(entry+32);
    if(alignment==1)x-=width*.5f;else if(alignment==2)x-=width;
    region(menu,c,x-5,y-3,width+10,height+6);
}
#include "pc_delete_saved_data.inc"
void wrath_menu_hover(uint32_t menu) {
    if(saved_data_input(menu))return;
    online_pause_navigation(menu);
    extern int wrath_online_active(void);if(wrath_online_active())return;
    float x,y;uint32_t serial;static uint32_t applied;
    /* The guest menu dispatches Back through its selected control. Mouse
       users can reach a menu before a control has received focus. */
    extern int xbox_FramebufferKeyDown(int);
    if(!MEM8(menu+0x41)&&!MEM32(menu+0x50)&&xbox_FramebufferKeyDown(VK_RBUTTON)){
        for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++){
            uint32_t control=MEM32(MEM32(menu+0x2C)+i*4);
            if(!control||MEM8(control+0x10)||!MEM32(control+0x4C))continue;
            Guest state=save();
            g_esp=state.r[3]-128;g_ecx=menu;
            PUSH32(g_esp,0);PUSH32(g_esp,control);PUSH32(g_esp,0);
            sub_001B2500();restore(&state);
            break;
        }
    }
    int online_pointer=wrath_netlab_pointer(&x,&y,&serial);
    if(online_pointer<0||MEM8(menu+0x41))return;
    int has_pointer=online_pointer||xbox_MenuPointer(&x,&y,&serial);
    if(!has_pointer)return;
    if(teamfighter_empty_slot(MEM32(menu+0x50)))main_native_focus(menu,"PLAYER1");
    /* Arena records use an integer slider: notify the native page after each
     * bounded wheel step so names, portraits and statistics stay in sync. */
    {static uint32_t owner;static int seen,remainder;uint32_t press;int down,wheel;
        xbox_MenuMouse(&press,&down,&wheel);
        if(MEM32(menu+0x60)==0x0020CB30u){
            if(owner!=menu){owner=menu;seen=wheel;remainder=0;}
            int delta=wheel-seen;seen=wheel;remainder+=delta;
            int steps=remainder/120;remainder-=steps*120;
            if(steps)for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++){
                uint32_t c=MEM32(MEM32(menu+0x2c)+i*4);
                if(MEM32(MEM32(c)+0x48)!=0x001B5310u||MEM32(c+0x114)!=0)continue;
                int maximum=(int)MEM32(MEM32(c+0x118)+4),next=(int)MEM32(c+0x11c)-steps;
                if(next<0)next=0;if(next>maximum)next=maximum;
                Guest state=save();g_esp=state.r[3]-256;PUSH32(g_esp,next);PUSH32(g_esp,0);g_ecx=c;sub_001B5CC0();restore(&state);
                g_esp=state.r[3]-256;PUSH32(g_esp,0);PUSH32(g_esp,menu);PUSH32(g_esp,11);PUSH32(g_esp,0);sub_0020CB30();restore(&state);
                applied=serial;return;
            }
        }else {owner=0;seen=wheel;remainder=0;}
    }
    /* Like Versus, each portrait is its own mouse target. The native Select
     * handler still enforces points, rank limits and the completed-team lock. */
    if(MEM32(menu+0x60)==0x00213D10u){
        for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++){
            uint32_t c=MEM32(MEM32(menu+0x2c)+i*4);
            if(MEM32(c+0x48)!=0x00216ED0u||MEM8(c+0x10))continue;
            const char *id=(char *)XBOX_PTR(MEM32(c+0x34));
            unsigned player=!strcmp(id,"PLAYER2");if(!player&&strcmp(id,"PLAYER1"))continue;
            float left=(float)(int)MEM32(c+0x14),top=(float)(int)MEM32(c+0x18);
            if(x<left||x>=left+124||y<top||y>=top+320)continue;
            if(serial==applied)return;
            uint32_t shell=MEM32(0x5AABF0);
            if(MEM8(shell+0xdcc+player)){applied=serial;return;}
            unsigned row=(unsigned)((y-top)/64),column=(unsigned)((x-left)/62);
            unsigned unit=MEM32(0x50ca60+(9-row*2-(player?1-column:column))*4);
            if(unit<10){Guest state=save();g_esp=state.r[3]-128;PUSH32(g_esp,0);PUSH32(g_esp,c);PUSH32(g_esp,0);g_ecx=menu;sub_001B2500();restore(&state);MEM32(shell+0xdc0+player*4)=unit;}
            applied=serial;return;
        }
    }

    /* Drive the original scrollbar SlideTo path, including native value bindings. */
    {static uint32_t drag_control,drag_owner,seen_press;uint32_t press;int down,wheel;xbox_MenuMouse(&press,&down,&wheel);int fresh=press!=seen_press;seen_press=press;if(!down){drag_control=drag_owner=0;}
        uint32_t target=drag_owner==menu?drag_control:0;
        if(down&&fresh)for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++){uint32_t c=MEM32(MEM32(menu+0x2C)+i*4);if(MEM8(c+0x10)||!MEM32(c+0x4C)||MEM32(MEM32(c)+0x48)!=0x001B5310u)continue;
            int left=(int)MEM32(c+0x14),top=(int)MEM32(c+0x18),w=(int)MEM32(c+0x1C),h=(int)MEM32(c+0x20);if(x>=left-8&&x<=left+w+8&&y>=top-12&&y<=top+h+12){target=drag_control=c;drag_owner=menu;break;}}
        if(down&&target){Guest state=save();uint32_t frame=state.r[3]-512;
            if(MEM32(menu+0x50)!=target){g_esp=frame;PUSH32(g_esp,0);PUSH32(g_esp,target);PUSH32(g_esp,0);g_ecx=menu;sub_001B2500();restore(&state);}
            uint32_t before=MEM32(target+0x11C);g_esp=frame;PUSH32(g_esp,(int)y);PUSH32(g_esp,(int)x);PUSH32(g_esp,0);g_ecx=target;sub_001B5B00();restore(&state);
            if(before!=MEM32(target+0x11C)){
                if(MEM32(menu+0x60)==0x0020CB30u){g_esp=frame;PUSH32(g_esp,0);PUSH32(g_esp,menu);PUSH32(g_esp,11);PUSH32(g_esp,0);sub_0020CB30();restore(&state);}
                recomp_func_t callback=recomp_lookup(MEM32(target+0x48));if(callback){memset((void *)XBOX_PTR(frame+128),0,64);g_esp=frame;PUSH32(g_esp,frame+128);PUSH32(g_esp,target);PUSH32(g_esp,1);PUSH32(g_esp,0);callback();restore(&state);}if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[SLIDER MOUSE] %s value=%.3f\n",(char *)XBOX_PTR(MEM32(target+0x34)),MEMF(target+0x11C));}
            applied=serial;return;
        }
    }
    /* The native on-screen keyboard draws its keys itself, outside the menu
     * controls. Keep its own row/column selection and let Select type normally. */
    float key_x=mouse_keyboard?(float)(int)MEM32(mouse_keyboard+0x3C):0,key_y=mouse_keyboard?(float)(int)MEM32(mouse_keyboard+0x40)+28:0;
    if(naming_owner(menu)&&x>=key_x&&x<key_x+300&&y>=key_y&&y<key_y+112){
        if(serial==applied)return;
        unsigned row=(unsigned)((y-key_y)/28),column=(unsigned)((x-key_x)/30);
        if(row<4){if(row==3){if(x>=key_x+180&&x<key_x+240)column=6;else if(x>=key_x+240)column=7;}
            uint32_t text=MEM32(0x5740F0+row*4);unsigned len=0;while(len<16&&MEM8(text+len))len++;
            if(column<len){uint32_t control=0;for(unsigned j=0;j<MEM32(menu+0x28)&&j<512;j++){uint32_t c=MEM32(MEM32(menu+0x2C)+j*4);if(!strcmp((char *)XBOX_PTR(MEM32(c+0x34)),"Name")){control=c;break;}}
                if(control){Guest state=save();g_esp=state.r[3]-128;PUSH32(g_esp,0);PUSH32(g_esp,control);PUSH32(g_esp,0);g_ecx=menu;sub_001B2500();restore(&state);MEM32(mouse_keyboard+0x34)=row;MEM32(mouse_keyboard+0x38)=column;applied=serial;}
            }
        }return;
    }
    if(MEM32(menu+0x60)==0x0022ABA0u){
        static uint32_t press_seen,drag_menu;static int wheel_seen;uint32_t press;int down,wheel;
        xbox_MenuMouse(&press,&down,&wheel);int delta=wheel-wheel_seen;wheel_seen=wheel;
        int fresh=press!=press_seen;press_seen=press;
        if(!down)drag_menu=0;
        uint32_t list=0;
        for(unsigned j=0;j<MEM32(menu+0x28)&&j<512;j++){uint32_t c=MEM32(MEM32(menu+0x2C)+j*4);if(!strcmp((char *)XBOX_PTR(MEM32(c+0x34)),"MapList")){list=c;break;}}
        if(list && MEM32(MEM32(0x5AABF0)+0xc5c)==0 && (delta || (fresh&&x>=565&&x<=585&&y>=56&&y<=263) || drag_menu==menu)){
            int first=(int)MEM32(list+0x98),rows=(int)MEM32(list+0x94),total=(int)MEM32(list+0xA0),next=first,max=total-rows;if(max<0)max=0;
            if(delta)next-=delta/120;
            else if(fresh&&y<72)next--;
            else if(fresh&&y>247)next++;
            else {if(down)drag_menu=menu;next=(int)floorf((y-72)/175*max+.5f);}
            if(next<0)next=0;if(next>max)next=max;
            if(next!=first){int selected=(int)MEM32(list+0xC4)+next-first;if(selected>=total)selected=total-1;if(selected<0)selected=0;
                Guest saved=save();g_esp=saved.r[3]-128;PUSH32(g_esp,selected);PUSH32(g_esp,0);g_ecx=list;sub_001B1F60();restore(&saved);MEM32(list+0x98)=next;
                map_preview(menu,list);
                if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[MENU SCROLL] first=%d selected=%d\n",next,selected);
            }
            applied=serial;return;
        }
    }
    if(MEM32(menu+0x60)==0x0021B310u&&y>=444&&y<=470&&x>=130&&x<=510){
        static uint32_t change_press;uint32_t press;int down,wheel;xbox_MenuMouse(&press,&down,&wheel);
        if(down&&press!=change_press){change_press=press;versus_unselect(menu,x>=320);}applied=serial;return;
    }
    if(MEM32(menu+0x60)==0x0021B310u&&y>=93&&y<413&&((x>=63&&x<187)||(x>=432&&x<556))){
        if(serial==applied)return;unsigned player=x>=432,origin=player?432:63,row=(unsigned)((y-93)/64),column=(unsigned)((x-origin)/62),unit=MEM32(0x50CA60+(9-row*2-(player?1-column:column))*4),shell=MEM32(0x5AABF0);uint32_t bar=0;
        for(unsigned i=0;i<MEM32(menu+0x28)&&i<512;i++){uint32_t c=MEM32(MEM32(menu+0x2C)+i*4);const char *id=(char *)XBOX_PTR(MEM32(c+0x34));if(!strcmp(id,player?"PLAYER2":"PLAYER1")){bar=c;break;}}
        if(bar&&shell&&unit<10){Guest state=save();g_esp=state.r[3]-128;PUSH32(g_esp,0);PUSH32(g_esp,bar);PUSH32(g_esp,0);g_ecx=menu;sub_001B2500();restore(&state);if(MEM8(shell+0xC84+player*8)){applied=serial;return;}if(MEM32(shell+0xC80+player*8)!=unit){MEM32(shell+0xC80+player*8)=unit;MEM8(shell+0xC84+player*8)=0;g_esp=state.r[3]-512;PUSH32(g_esp,bar);PUSH32(g_esp,0);sub_0021AF30();restore(&state);}if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[VERSUS MOUSE] player=%u creature=%u\n",player+1,unit);}
        applied=serial;return;
    }
    if(MEM32(menu+0x60)==0x00205020u){
        uint32_t bar=0;for(unsigned j=0;j<MEM32(menu+0x28)&&j<512;j++){uint32_t c=MEM32(MEM32(menu+0x2C)+j*4);if(!strcmp((char *)XBOX_PTR(MEM32(c+0x34)),"PLAYER")){bar=c;break;}}
        int portrait=x>=58&&x<182&&y>=97&&y<417,action=y>=411&&y<=442&&(x<180||x>445);
        if(bar&&(portrait||action)){
            if(portrait){unsigned row=(unsigned)((y-97)/64),column=(unsigned)((x-58)/62),unit=MEM32(0x50CA60+(9-row*2-column)*4);int allowed=unit!=4;
                if(unit==9){static uint32_t checked_serial;static int unlocked;if(serial!=checked_serial){checked_serial=serial;uint32_t shell=MEM32(0x5AABF0),mode=MEM32(shell+0xE3C);Guest state=save();g_esp=state.r[3]-128;PUSH32(g_esp,mode==1?MEM32(shell+0xEB8):0);PUSH32(g_esp,mode?2:0);PUSH32(g_esp,MEM32(shell+0xE4C));PUSH32(g_esp,0);sub_00220DE0();unlocked=(g_eax&255)!=0;restore(&state);}allowed=unlocked;}
                xbox_MenuArmyBlocked(!allowed);if(!allowed){applied=serial;return;}
            }else xbox_MenuArmyBlocked(0);
            if(serial==applied)return;
            Guest saved=save();if(MEM32(menu+0x50)!=bar){g_esp=saved.r[3]-128;PUSH32(g_esp,0);PUSH32(g_esp,bar);PUSH32(g_esp,0);g_ecx=menu;sub_001B2500();restore(&saved);}
            if(portrait){unsigned row=(unsigned)((y-97)/64),column=(unsigned)((x-58)/62),linear=9-row*2-column,unit=MEM32(0x50CA60+linear*4),shell=MEM32(0x5AABF0);
                if(unit<10&&unit!=4&&shell){MEM32(shell+0xEC0)=unit;if(getenv("RECOMP_MENU_TRACE")&&serial!=applied)fprintf(stderr,"[ARMY MOUSE] creature=%u\n",unit);}}
            applied=serial;return;
        }
    }
    xbox_MenuArmyBlocked(0);
    if(serial==applied)return;
    /* Text labels can overlap the list viewport in the original layout. Give
     * the interactive list priority over those labels, including its last row. */
    for(unsigned pass=0;pass<2;pass++)for(unsigned i=count;i>0;i--){Region *r=&regions[i-1];
        if(r->menu!=menu||GetTickCount()-r->time>1000||x<r->x||y<r->y||x>r->x+r->w||y>r->y+r->h)continue;
        uint32_t c=r->control;
        /* Native creature actions reject empty roster slots, but focusing one
         * still draws its selection quad. Only populated slots are hit targets. */
        if(teamfighter_empty_slot(c))continue;
        /* Native confirmation state owns the lock, not mouse focus: hovering
         * Start/Briefing while the list is open must not disable selection. */
        if(MEM32(menu+0x60)==0x0022ABA0u){
            const char *id=(char *)XBOX_PTR(MEM32(c+0x34));
            /* The preview title is display-only; focusing it swallows Back. */
            if(!strcmp(id,"Mapname"))continue;
            if(!strcmp(id,"MapList")&&MEM32(MEM32(0x5AABF0)+0xc5c)!=0)continue;
        }
        if(MEM8(c+0x10)||!MEM32(c+0x4C)||(MEM32(menu+0x60)==0x002092F0u&&MEM32(c+0x44)!=0))continue;
        int list=MEM32(MEM32(c)+0x48)==0x001B91A0u;
        if(list!=(pass==0))continue;
        unsigned member;for(member=0;member<MEM32(menu+0x28) && member<512;member++)if(MEM32(MEM32(menu+0x2C)+member*4)==c)break;
        if(member>=MEM32(menu+0x28)||member>=512)continue;
        applied=serial;
        /* Arena thumbnails are choices: only a click confirms/focuses one.
         * Hovering another map must not make the confirmed choice look changed. */
        if(MEM32(menu+0x60)==0x0021B730u&&MEM32(c+0x48)==0x0021D490u){
            static uint32_t arena_press;uint32_t press;int down,wheel;xbox_MenuMouse(&press,&down,&wheel);
            if(!down||press==arena_press)return;arena_press=press;
        }
        /* Online Quit leaves this PC's session, rather than carrying live
         * transport state through the console's offline shell transition. */
        if((MEM32(menu+0x60)==0x001EC130u||MEM32(menu+0x60)==0x001D4A10u)&&!strcmp((char *)XBOX_PTR(MEM32(c+0x34)),"Quit")){
            uint32_t press;int down,wheel;xbox_MenuMouse(&press,&down,&wheel);
            if(down){extern void wrath_online_leave_match(void);wrath_online_leave_match();}
        }
        Guest saved=save();
        if(MEM32(menu+0x60)==0x001FABC0u)main_extra_focus=-1;
        if(MEM32(menu+0x50)!=c){g_esp=saved.r[3]-128;PUSH32(g_esp,0);PUSH32(g_esp,c);PUSH32(g_esp,0);g_ecx=menu;sub_001B2500();restore(&saved);}
        if(MEM32(menu+0x60)==0x00226B00u){const char *id=(char *)XBOX_PTR(MEM32(c+0x34));if(!strncmp(id,"Box",3)&&id[3]>='1'&&id[3]<='8'){uint32_t shell=MEM32(0x5AABF0);if(shell)MEM32(shell+0xA40)=id[3]-'1';}}
        if(MEM32(menu+0x60)==0x002120D0u){const char *id=(char *)XBOX_PTR(MEM32(c+0x34));if(!strncmp(id,"Box",3)&&id[3]>='1'&&id[3]<='4'){uint32_t shell=MEM32(0x5AABF0);if(shell)MEM32(shell+0xE28)=id[3]-'1';}}
        if(MEM32(MEM32(c)+0x48)==0x001B91A0u&&MEM32(menu+0x60)!=0x00205020u&&MEM32(menu+0x60)!=0x00204870u&&MEM32(menu+0x60)!=0x0021B310u){
            int rows=(int)MEM32(c+0x94),height=(int)MEM32(c+0x20),top=(int)MEM32(c+0x18),first=(int)MEM32(c+0x98),total=(int)MEM32(c+0xA0);
            if(rows>0 && height>0 && y>=top){int row=(int)((y-top)*rows/height)+first;
                if(row>=first && row<first+rows && row<total && row!=(int)MEM32(c+0xC4)){
                    g_esp=saved.r[3]-128;PUSH32(g_esp,(uint32_t)row);PUSH32(g_esp,0);g_ecx=c;sub_001B1F60();restore(&saved);
                    map_preview(menu,c);
                    if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[MENU LIST HOVER] %.80s row=%d\n",(char *)XBOX_PTR(MEM32(c+0x34)),row);
                }
            }
        }
        if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[MENU HOVER] %.80s %.1f,%.1f\n",(char *)XBOX_PTR(MEM32(c+0x34)),x,y);
        return;
    }
}

/* Credits use a native time-based roll rather than the normal list offset.
 * Adjust that clock so the original renderer, fade and exit still agree. */
void wrath_credits_scroll(uint32_t control,unsigned event){
    if(event!=0||control<0x10000||control>0x3fff000||MEM8(control+0x10))return;
    uint32_t shell=MEM32(0x5AABF0);if(shell<0x10000||shell>0x3fff000)return;
    static uint32_t owner;static int seen_wheel;static DWORD seen;
    uint32_t press;int down,wheel;xbox_MenuMouse(&press,&down,&wheel);
    int delta=wheel-seen_wheel;
    if(owner!=control||GetTickCount()-seen>250)delta=0;
    owner=control;seen=GetTickCount();seen_wheel=wheel;
    xbox_MenuScrollTarget(0,0,640,480,0,0,640,480);
    unsigned line=MEM32(control+0x94),height=MEM32(control+0x20),rows=MEM32(control+0xA0);
    if(!delta||!line||!height||rows>100000)return;
    float seconds=(height/line)*MEMF(0x4C8B10);
    if(!isfinite(seconds)||seconds<=0)return;
    float next=MEMF(shell+0xF70)-(float)delta/120.0f*3.0f*seconds;
    float limit=(rows+line-1)*seconds;
    if(next<0)next=0;if(next>limit)next=limit;
    MEMF(shell+0xF70)=next;
    if(getenv("RECOMP_MENU_TRACE"))fprintf(stderr,"[CREDITS SCROLL] delta=%d time=%.3f limit=%.3f\n",delta,next,limit);
}
