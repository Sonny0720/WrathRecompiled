/* Draw device-specific labels through the game's own UI font and GPU path. */
#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_funcs.h"
#include "../../xboxrecomp/src/input/sony_gamepad.h"
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
extern void original_gui_draw(void);
static uint32_t prompt_font;
static float prompt_sx=1,prompt_sy=1;
void wrath_register_prompt_font(uint32_t font){if(!prompt_font)prompt_font=font;}
static int image_button(const char *name)
{
    char lower[65];unsigned i;
    for(i=0;i<64&&name[i];i++)lower[i]=(char)tolower((unsigned char)name[i]);lower[i]=0;
    const char *buttons[]={"a","b","x","y","black","white","lt","rt","start","back"};
    for(i=0;i<10;i++) {
        char a[64],b[64],c[64];
        snprintf(a,sizeof a,"xbox_%s_button",buttons[i]);snprintf(b,sizeof b,"button_%s",buttons[i]);snprintf(c,sizeof c,"xbox_%s",buttons[i]);
        if(!strcmp(lower,a)||!strcmp(lower,b)||!strcmp(lower,c))return (int)i;
    }
    if(!strcmp(lower,"ps2_x_button"))return 0;
    if(!strcmp(lower,"ps2_circle_button"))return 1;
    if(!strcmp(lower,"ps2_square_button"))return 2;
    if(!strcmp(lower,"ps2_triangle_button"))return 3;
    if(!strncmp(lower,"xboxtipbutton-",14)) {
        int glyph=atoi(lower+14)-97;
        if(glyph>=0&&glyph<6)return glyph;
        if(glyph==18)return 6;if(glyph==19)return 7;
    }
    if(!strcmp(lower,"xboxblackbutton"))return 4;
    if(!strcmp(lower,"xboxwhitebutton"))return 5;
    return -1;
}
static struct { uint32_t object;int button; } button_images[256];
static unsigned button_image_count;
void wrath_register_button_image(uint32_t object,uint32_t name)
{
    int button=image_button((const char *)&MEM8(name));
    unsigned i;for(i=0;i<button_image_count;i++)if(button_images[i].object==object)break;
    if(button<0){if(i<button_image_count)button_images[i]=button_images[--button_image_count];return;}
    if(i==button_image_count&&button_image_count<256)button_image_count++;
    if(i<256){button_images[i].object=object;button_images[i].button=button;}
}
static const char *button_label(int button,int style)
{
    static const char *keyboard[]={"SPACE","ESC","C","V","E","Q","1","3","ENT","BS"};
    static const char *playstation[]={"X","O","[]","/\\","L1","R1","L2","R2","OPT","SHR"};
    static const char *mouse[]={"LMB","RMB","C","V","E","Q","UP","DN","ENT","BS"};
    static const char *xbox[]={"A","B","X","Y","LB","RB","LT","RT","MENU","VIEW"};
    static const char *steam[]={"A","B","X","Y","L1","R1","L2","R2","MENU","VIEW"};
    return style==2?playstation[button]:style==3?mouse[button]:style==4?steam[button]:style==1?xbox[button]:keyboard[button];
}
void sub_001B30D0(void)
{
    extern void wrath_menu_text_region(void);wrath_menu_text_region();
    uint32_t entry=g_esp,arg=MEM32(entry+4),string=MEM32(arg);
    const char *text=(const char *)&MEM8(string);const char *replacement=NULL;
    if(!strcmp(text,"SELECT")||!strcmp(text,"BACK")||!strcmp(text,"EXIT")){
        prompt_font=g_ecx;prompt_sx=MEMF(entry+16);prompt_sy=MEMF(entry+20);
    }
    int style=xbox_InputPromptStyle();
    if(!strcmp(text,"PRESS START"))replacement=(style==0||style==3)?"PRESS ENTER":style==2?"PRESS OPTIONS":style==4?"PRESS MENU":NULL;
    extern const char *wrath_teamfighter_prompt(void);
    if(!replacement)replacement=wrath_teamfighter_prompt();
    if(!replacement){original_gui_draw();return;}
    /* A private argument frame keeps the localized source string untouched. */
    uint32_t frame=entry-256;
    memcpy((void *)&MEM8(frame),(const void *)&MEM8(entry),40);strcpy((char *)&MEM8(frame+96),replacement);
    if(replacement==wrath_teamfighter_prompt()){MEMF(frame+16)*=.65f;MEMF(frame+20)*=.65f;}
    MEM32(frame+80)=frame+96;MEM32(frame+4)=frame+80;g_esp=frame;
    original_gui_draw();g_esp=entry+40;
}
void wrath_device_hud_render(void)
{
    uint32_t object=g_ecx;const char *name=(const char *)&MEM8(object+0x28);
    static char seen[100][65];static unsigned count;
    if(getenv("RECOMP_PROMPT_TRACE")){
        unsigned i;for(i=0;i<count;i++)if(!strncmp(seen[i],name,64))break;
        if(i==count&&count<100){snprintf(seen[count++],65,"%.64s",name);fprintf(stderr,"[HUD IMAGE] %.64s @ %.1f,%.1f (%u x %u)\n",name,MEMF(object+0x10),MEMF(object+0x14),MEM32(object+8),MEM32(object+12));}
    }
    int button=-1,style=xbox_InputPromptStyle();
    for(unsigned i=0;i<button_image_count;i++)if(button_images[i].object==object){button=button_images[i].button;break;}
    if(button<0)button=image_button(name);
    if(button<0)for(unsigned i=0;i<6;i++)if(object==MEM32(0x5B78B8+i*4)){button=(int)i;break;}
    if(button<0&&object==MEM32(0x5B78B8+18*4))button=6;
    if(button<0&&object==MEM32(0x5B78B8+19*4))button=7;
    if(button<0||(style==1&&button<4)||!prompt_font){sub_001171E0();return;}
    uint32_t registers[]={g_eax,g_ecx,g_edx,g_esp,g_ebx,g_esi,g_edi,g_ebp,g_seh_ebp};
    double fp[8];memcpy(fp,g_fp_stack,sizeof fp);int top=g_fp_top,cmp=g_fp_cmp;uint16_t cc=g_fp_cc,control=g_fp_control_word;
    uint32_t entry=g_esp,frame=entry-256;const char *label=button_label(button,style);
    float width=MEM32(object+8)*MEMF(object+0x74),sx=prompt_sx;
    /* Measure with the actual native font: estimated widths let SPACE/ESC
     * overflow their original button slots into adjacent action labels. */
    g_esp=frame;PUSH32(g_esp,0x3f800000);PUSH32(g_esp,frame+160);strcpy((char *)&MEM8(frame+160),label);PUSH32(g_esp,MEM32(prompt_font+0x34));PUSH32(g_esp,0);sub_000BCA80();
    float measured=(float)g_fp_stack[g_fp_top];memcpy(g_fp_stack,fp,sizeof fp);g_fp_top=top;g_fp_cmp=cmp;g_fp_cc=cc;g_fp_control_word=control;
    float available=width>4?width-4:width;if(measured*sx>available&&measured>0)sx=available/measured;
    strcpy((char *)&MEM8(frame+96),label);MEM32(frame+80)=frame+96;
    MEM32(frame)=MEM32(entry);MEM32(frame+4)=frame+80;
    MEMF(frame+8)=MEMF(object+0x10)+(width-measured*sx)*.5f-9;MEMF(frame+12)=MEMF(object+0x14)+1;
    MEMF(frame+16)=sx;MEMF(frame+20)=prompt_sy;MEM32(frame+24)=0;
    MEMF(frame+28)=MEMF(entry+8);MEM32(frame+32)=0;MEM32(frame+36)=0;
    g_ecx=prompt_font;g_esp=frame;original_gui_draw();
    g_eax=registers[0];g_ecx=registers[1];g_edx=registers[2];g_esp=entry+20;
    g_ebx=registers[4];g_esi=registers[5];g_edi=registers[6];g_ebp=registers[7];g_seh_ebp=registers[8];
    memcpy(g_fp_stack,fp,sizeof fp);g_fp_top=top;g_fp_cmp=cmp;g_fp_cc=cc;g_fp_control_word=control;
}

/* The PC-only command is drawn with the game's font after the main menu.
 * Only that menu's render callback enables its mouse/keyboard hit target. */
extern void original_menu_render(void);
extern void xbox_MainMenuQuitTarget(void);
extern void xbox_MainMenuOnlineTarget(void (*)(void *,int));
extern void xbox_MainMenuDiscordTarget(void (*)(void *));
extern void wrath_online_menu(void *,int);
static void join_discord(void *window){
    const char *url="https://discord.gg/Kny6PNzaQS";
    const char *probe=getenv("WRATH_TEST_DISCORD_LINK");
    if(probe&&*probe){FILE *file=fopen(probe,"w");if(file){fputs(url,file);fclose(file);}return;}
    HINSTANCE result=ShellExecuteA((HWND)window,"open",url,NULL,NULL,SW_SHOWNORMAL);
    if((INT_PTR)result<=32)MessageBoxA((HWND)window,"Could not open your browser. Join us at https://discord.gg/Kny6PNzaQS","Join Discord",MB_OK|MB_ICONINFORMATION);
}
void sub_001B61E0(void)
{
    uint32_t object=g_ecx;
    int creature_menu=MEM32(object+0x60)==0x0021B310u&&!MEM8(object+0x41);
    int main_menu=MEM32(object+0x60)==0x001FABC0u && !MEM8(object+0x41);
    int profiles_menu=MEM32(object+0x60)==0x0020F880u&&!MEM8(object+0x41);
    extern int wrath_saved_data_open(void);
    extern int wrath_saved_data_line(unsigned,const char **,float *,float *,float *);
    int saved_data=profiles_menu&&wrath_saved_data_open();
    extern void xbox_SavedDataTarget(int);xbox_SavedDataTarget(profiles_menu?(saved_data?2:1):0);
    int options_menu=0;if(MEM32(object+0x60)==0x002092F0u&&!MEM8(object+0x41))for(unsigned i=0;i<MEM32(object+0x28)&&i<512;i++){uint32_t c=MEM32(MEM32(object+0x2C)+i*4);if(!strcmp((char *)XBOX_PTR(MEM32(c+0x34)),"Controls")&&!MEM8(c+0x10)&&MEM32(c+0x44)==0)options_menu=1;}
    extern void xbox_NativeSettingsTarget(int);xbox_NativeSettingsTarget(options_menu);
    extern void wrath_menu_render_begin(uint32_t),wrath_menu_render_end(void);
    wrath_menu_render_begin(object);
    uint32_t hidden[512];unsigned hidden_count=0;
    if(saved_data)for(unsigned i=0;i<MEM32(object+0x28)&&i<512;i++){
        uint32_t control=MEM32(MEM32(object+0x2C)+i*4);
        const char *name=(const char *)XBOX_PTR(MEM32(control+0x34));
        if(!MEM8(control+0x10)&&strcmp(name,"LINE")&&strcmp(name,"LINETITLE")){
            hidden[hidden_count++]=control;MEM8(control+0x10)=1;
        }
    }
    original_menu_render();
    for(unsigned i=0;i<hidden_count;i++)MEM8(hidden[i]+0x10)=0;
    wrath_menu_render_end();
    if((MEM32(object+0x60)==0x001EC130u||MEM32(object+0x60)==0x001D4A10u)&&!MEM8(object+0x41)){extern void wrath_online_pause_menu_open(void);wrath_online_pause_menu_open();}
    if(!main_menu)xbox_MainMenuDiscordTarget(NULL);
    if((!main_menu&&!creature_menu&&!options_menu&&!profiles_menu)||!prompt_font)return;
    if(main_menu){extern void wrath_online_shell_return(void);wrath_online_shell_return();xbox_MainMenuQuitTarget();xbox_MainMenuOnlineTarget(wrath_online_menu);xbox_MainMenuDiscordTarget(join_discord);}
    uint32_t regs[]={g_eax,g_ecx,g_edx,g_esp,g_ebx,g_esi,g_edi,g_ebp,g_seh_ebp};
    double fp[8];memcpy(fp,g_fp_stack,sizeof fp);int top=g_fp_top,cmp=g_fp_cmp;uint16_t cc=g_fp_cc,cw=g_fp_control_word;
    uint32_t frame=g_esp-384;
    const char *labels[]={"QUIT TO DESKTOP  [F12]","HOST ONLINE","JOIN ONLINE","BUILD 1.3.3","JOIN DISCORD"};
    const float xs[]={215,155,345,485,35},ys[]={350,381,381,452,452};
    extern int xbox_MenuPointer(float *,float *,uint32_t *);float mouse_x=0,mouse_y=0;uint32_t mouse_serial;
    int pointer=(main_menu||options_menu||profiles_menu)&&xbox_MenuPointer(&mouse_x,&mouse_y,&mouse_serial);
    if(profiles_menu)labels[0]="EDIT SAVE DATA";
    if(options_menu)labels[0]="NATIVE PORT SETTINGS";
    if(creature_menu){labels[0]="CHANGE P1 [F1]";labels[1]="CHANGE P2 [F2]";}
    for(unsigned i=0;i<(saved_data?13u:(options_menu||profiles_menu)?1u:creature_menu?2u:5u);i++){
        const char *saved_label=NULL;
        float saved_x=0,saved_y=0,saved_scale=0;
        if(saved_data&&!wrath_saved_data_line(i,&saved_label,&saved_x,&saved_y,&saved_scale))continue;
        /* GUI_Draw uses its argument area as scratch, including the text pointer. */
        int hovered=pointer&&((i==4&&mouse_x>=25&&mouse_x<=180&&mouse_y>=447&&mouse_y<=472)||(i<3&&(i==0?(mouse_x>=205&&mouse_x<=440&&mouse_y>=345&&mouse_y<=374):(mouse_y>=376&&mouse_y<=402&&(i==1?(mouse_x>=145&&mouse_x<335):(mouse_x>=335&&mouse_x<=500))))));
        extern int wrath_main_menu_focus(void);
        if(profiles_menu)hovered=pointer&&mouse_x>=180&&mouse_x<=455&&mouse_y>=155&&mouse_y<185;
        if(options_menu)hovered=pointer&&mouse_x>=180&&mouse_x<=470&&mouse_y>=150&&mouse_y<177;
        if(saved_data)snprintf((char *)&MEM8(frame+96),160,(pointer&&i>=2&&mouse_y>=saved_y-4&&mouse_y<saved_y+20&&mouse_x>=saved_x-135&&mouse_x<=saved_x+135)?"> %s <":"%s",saved_label);else if(hovered||(main_menu&&i<3&&wrath_main_menu_focus()==(int)i))snprintf((char *)&MEM8(frame+96),64,"> %s <",labels[i]);else strcpy((char *)&MEM8(frame+96),labels[i]);MEM32(frame+80)=frame+96;
        MEM32(frame)=0;MEM32(frame+4)=frame+80;
        MEMF(frame+8)=(options_menu||profiles_menu)?317:creature_menu?(i?350:140):xs[i];MEMF(frame+12)=profiles_menu?161:options_menu?153:creature_menu?448:ys[i];MEMF(frame+16)=profiles_menu?0.88f:options_menu?1.1f:creature_menu?0.65f:(i>=3?0.55f:(i?0.7f:0.75f));if(saved_data){MEMF(frame+8)=saved_x;MEMF(frame+12)=saved_y;MEMF(frame+16)=saved_scale;}MEMF(frame+20)=MEMF(frame+16);
        MEM32(frame+24)=0;MEMF(frame+28)=1;MEM32(frame+32)=(options_menu||profiles_menu)?1:0;MEM32(frame+36)=0;
        g_ecx=prompt_font;g_esp=frame;original_gui_draw();
    }
    g_eax=regs[0];g_ecx=regs[1];g_edx=regs[2];g_esp=regs[3];g_ebx=regs[4];g_esi=regs[5];g_edi=regs[6];g_ebp=regs[7];g_seh_ebp=regs[8];
    memcpy(g_fp_stack,fp,sizeof fp);g_fp_top=top;g_fp_cmp=cmp;g_fp_cc=cc;g_fp_control_word=cw;
}
