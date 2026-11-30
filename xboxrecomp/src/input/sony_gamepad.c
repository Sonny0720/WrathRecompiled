/* Native Sony controller input via foreground Windows Raw Input. Report layouts
 * checked against SDL's PS4/PS5 protocol definitions; no SDL code is included. */
#include "sony_gamepad.h"
#if defined(_WIN32)
#include <xinput.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static SRWLOCK pad_lock=SRWLOCK_INIT;
static HWND input_window;
static struct { HANDLE device; XBOX_INPUT_STATE state; DWORD tick; } pads[4];
static volatile LONG prompt_style,forced_style=-1;
void xbox_InputMouseUsed(void){InterlockedExchange(&prompt_style,3);}
void xbox_InputKeyboardUsed(void){InterlockedExchange(&prompt_style,0);}
void xbox_InputControllerUsed(int style){InterlockedExchange(&prompt_style,style);}
void xbox_InputSetPromptStyle(int style){InterlockedExchange(&forced_style,style>=0&&style<=4?style:-1);}
int xbox_InputPromptStyle(void){LONG force=InterlockedCompareExchange(&forced_style,0,0);return force>=0?force:InterlockedCompareExchange(&prompt_style,0,0);}
static SHORT axis(unsigned v,int invert)
{
    int n=(int)v-128;
    if(n>=-12&&n<=12)return 0;
    n=n<0?n*32768/128:n*32767/127;
    if(invert)n=n==-32768?32767:-n;
    return (SHORT)n;
}
int xbox_SonyDecodeReport(unsigned product,const unsigned char *b,unsigned size,XBOX_INPUT_STATE *s)
{
    unsigned off=1,buttons=4,triggers=7;const unsigned char *p;
    int ps5=product==0x0CE6 || product==0x0DF2;
    if(!b||!s||size<10)return 0;
    if(ps5&&b[0]==0x31){off=2;buttons=7;triggers=4;}
    else if(ps5&&b[0]==1&&size>10){buttons=7;triggers=4;}
    else if(!ps5&&b[0]>=0x11&&b[0]<=0x19)off=3;
    else if(b[0]!=1)return 0;
    if(size<off+buttons+3 || size<off+triggers+2)return 0;
    memset(s,0,sizeof *s);p=b+off;
    unsigned face=p[buttons],misc=p[buttons+1],hat=face&15;
    if(hat==0||hat==1||hat==7)s->Gamepad.wButtons|=XBOX_GAMEPAD_DPAD_UP;
    if(hat==1||hat==2||hat==3)s->Gamepad.wButtons|=XBOX_GAMEPAD_DPAD_RIGHT;
    if(hat==3||hat==4||hat==5)s->Gamepad.wButtons|=XBOX_GAMEPAD_DPAD_DOWN;
    if(hat==5||hat==6||hat==7)s->Gamepad.wButtons|=XBOX_GAMEPAD_DPAD_LEFT;
    if(misc&16)s->Gamepad.wButtons|=XBOX_GAMEPAD_BACK;
    if(misc&32)s->Gamepad.wButtons|=XBOX_GAMEPAD_START;
    if(misc&64)s->Gamepad.wButtons|=XBOX_GAMEPAD_LEFT_THUMB;
    if(misc&128)s->Gamepad.wButtons|=XBOX_GAMEPAD_RIGHT_THUMB;
    s->Gamepad.bAnalogButtons[XBOX_BUTTON_A]=(face&32)?255:0;
    s->Gamepad.bAnalogButtons[XBOX_BUTTON_B]=(face&64)?255:0;
    s->Gamepad.bAnalogButtons[XBOX_BUTTON_X]=(face&16)?255:0;
    s->Gamepad.bAnalogButtons[XBOX_BUTTON_Y]=(face&128)?255:0;
    s->Gamepad.bAnalogButtons[XBOX_BUTTON_BLACK]=(misc&1)?255:0;
    s->Gamepad.bAnalogButtons[XBOX_BUTTON_WHITE]=(misc&2)?255:0;
    s->Gamepad.bAnalogButtons[XBOX_BUTTON_LTRIGGER]=p[triggers];
    s->Gamepad.bAnalogButtons[XBOX_BUTTON_RTRIGGER]=p[triggers+1];
    s->Gamepad.sThumbLX=axis(p[0],0);s->Gamepad.sThumbLY=axis(p[1],1);
    s->Gamepad.sThumbRX=axis(p[2],0);s->Gamepad.sThumbRY=axis(p[3],1);
    return 1;
}
void xbox_InputWindowAttach(HWND window)
{
    input_window=window;
    RAWINPUTDEVICE devices[2]={{1,4,RIDEV_INPUTSINK|RIDEV_DEVNOTIFY,window},{1,5,RIDEV_INPUTSINK|RIDEV_DEVNOTIFY,window}};
    if(!RegisterRawInputDevices(devices,2,sizeof devices[0]))
        fprintf(stderr,"[PAD] Sony Raw Input registration failed: %lu\n",GetLastError());
    char path[MAX_PATH];const char *settings_override=getenv("WRATH_SETTINGS_FILE");GetFullPathNameA(settings_override&&*settings_override?settings_override:"settings.ini",sizeof path,path,NULL);
    const char *last=getenv("RECOMP_LAST_INPUT_STYLE");
    if(last&&atoi(last)>=0&&atoi(last)<=4)InterlockedExchange(&prompt_style,atoi(last));
    const char *override=getenv("RECOMP_PROMPT_STYLE");
    xbox_InputSetPromptStyle(override?atoi(override):GetPrivateProfileIntA("Input","Prompts",-1,path));
}
void xbox_InputRawRemoved(HANDLE device)
{
    AcquireSRWLockExclusive(&pad_lock);
    for(unsigned i=0;i<4;i++)if(pads[i].device==device)memset(&pads[i],0,sizeof pads[i]);
    ReleaseSRWLockExclusive(&pad_lock);
}
void xbox_InputRawMessage(HRAWINPUT input)
{
    HWND foreground=GetForegroundWindow(),root=GetAncestor(input_window,GA_ROOT);
    if(root && foreground!=root && !IsChild(root,foreground))return;
    UINT size=0,info_size=sizeof(RID_DEVICE_INFO);RID_DEVICE_INFO info={0};
    if(GetRawInputData(input,RID_INPUT,NULL,&size,sizeof(RAWINPUTHEADER))!=0 || size>65536 || size<sizeof(RAWINPUTHEADER))return;
    RAWINPUT *raw=malloc(size);if(!raw)return;
    if(GetRawInputData(input,RID_INPUT,raw,&size,sizeof(RAWINPUTHEADER))!=size || raw->header.dwType!=RIM_TYPEHID){free(raw);return;}
    info.cbSize=sizeof info;
    if(GetRawInputDeviceInfoA(raw->header.hDevice,RIDI_DEVICEINFO,&info,&info_size)==(UINT)-1 || info.hid.dwVendorId!=0x054C){free(raw);return;}
    unsigned product=info.hid.dwProductId;
    if(product!=0x05C4&&product!=0x09CC&&product!=0x0BA0&&product!=0x0CE6&&product!=0x0DF2){free(raw);return;}
    if(size<(UINT)FIELD_OFFSET(RAWINPUT,data.hid.bRawData) || raw->data.hid.dwSizeHid==0 || raw->data.hid.dwCount>(size-FIELD_OFFSET(RAWINPUT,data.hid.bRawData))/raw->data.hid.dwSizeHid){free(raw);return;}
    /* Steam Input's virtual Xbox pad already represents this physical device. */
    if(getenv("SteamAppId")||getenv("SteamGameId")) {
        XINPUT_STATE xi;int translated=0;
        for(unsigned i=0;i<4;i++)if(XInputGetState(i,&xi)==ERROR_SUCCESS)translated=1;
        if(translated){free(raw);return;}
    }
    AcquireSRWLockExclusive(&pad_lock);
    unsigned slot=4;
    for(unsigned i=0;i<4;i++)if(pads[i].device==raw->header.hDevice){slot=i;break;}
    if(slot==4)for(unsigned i=0;i<4;i++){
        XINPUT_STATE xi;
        if(!pads[i].device&&XInputGetState(i,&xi)!=ERROR_SUCCESS){slot=i;pads[i].device=raw->header.hDevice;fprintf(stderr,"[PAD] native Sony controller %04X on player %u\n",product,i+1);break;}
    }
    if(slot<4)for(unsigned report=0;report<raw->data.hid.dwCount;report++){
        XBOX_INPUT_STATE state;
        if(!xbox_SonyDecodeReport(product,raw->data.hid.bRawData+report*raw->data.hid.dwSizeHid,raw->data.hid.dwSizeHid,&state))continue;
        int changed=memcmp(&state.Gamepad,&pads[slot].state.Gamepad,sizeof state.Gamepad)!=0;
        state.dwPacketNumber=pads[slot].state.dwPacketNumber+1;pads[slot].state=state;pads[slot].tick=GetTickCount();
        if(changed && (state.Gamepad.wButtons || state.Gamepad.bAnalogButtons[0]>30 || state.Gamepad.bAnalogButtons[1]>30 || state.Gamepad.bAnalogButtons[2]>30 || state.Gamepad.bAnalogButtons[3]>30 || state.Gamepad.bAnalogButtons[4]>30 || state.Gamepad.bAnalogButtons[5]>30 || state.Gamepad.bAnalogButtons[6]>30 || state.Gamepad.bAnalogButtons[7]>30 || abs(state.Gamepad.sThumbLX)>8000 || abs(state.Gamepad.sThumbLY)>8000 || abs(state.Gamepad.sThumbRX)>8000 || abs(state.Gamepad.sThumbRY)>8000))xbox_InputControllerUsed(2);
    }
    ReleaseSRWLockExclusive(&pad_lock);free(raw);
}
int xbox_SonyGetState(unsigned port,XBOX_INPUT_STATE *state)
{
    int connected=0;if(port>=4)return 0;
    AcquireSRWLockShared(&pad_lock);
    if(pads[port].device&&GetTickCount()-pads[port].tick<2000){*state=pads[port].state;connected=1;}
    ReleaseSRWLockShared(&pad_lock);return connected;
}
#endif
