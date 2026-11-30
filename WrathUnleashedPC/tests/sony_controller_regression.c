#include <stdio.h>
#include <string.h>
#include "sony_gamepad.h"
int main(void)
{
    unsigned char report[80];XBOX_INPUT_STATE state;
    const unsigned products[]={0x05C4,0x09CC,0x0CE6,0x0DF2};
    for(unsigned type=0;type<4;type++)for(unsigned bt=0;bt<2;bt++) {
        memset(report,0,sizeof report);
        unsigned off=bt?(type<2?3:2):1,buttons=type<2?4:7,triggers=type<2?7:4;
        report[0]=bt?(type<2?0x11:0x31):1;
        for(unsigned i=0;i<4;i++)report[off+i]=128;
        report[off+buttons]=0x28; /* neutral hat, Cross */
        report[off+buttons+1]=0xF3; /* shoulders, Share, Options, stick clicks */
        report[off+triggers]=51;report[off+triggers+1]=202;
        if(!xbox_SonyDecodeReport(products[type],report,sizeof report,&state))return 1;
        if(state.Gamepad.bAnalogButtons[XBOX_BUTTON_A]!=255 || state.Gamepad.bAnalogButtons[XBOX_BUTTON_B] ||
           state.Gamepad.wButtons!=(XBOX_GAMEPAD_START|XBOX_GAMEPAD_BACK|XBOX_GAMEPAD_LEFT_THUMB|XBOX_GAMEPAD_RIGHT_THUMB) ||
           state.Gamepad.bAnalogButtons[XBOX_BUTTON_LTRIGGER]!=51 || state.Gamepad.bAnalogButtons[XBOX_BUTTON_RTRIGGER]!=202 ||
           state.Gamepad.sThumbLX || state.Gamepad.sThumbLY)return 2;
        report[off]=0;report[off+1]=255;report[off+2]=255;report[off+3]=0;
        report[off+buttons]=0xD1; /* Square, Circle, Triangle and NE hat */
        if(!xbox_SonyDecodeReport(products[type],report,sizeof report,&state))return 3;
        if(state.Gamepad.sThumbLX!=-32768 || state.Gamepad.sThumbLY!=-32767 || state.Gamepad.sThumbRX!=32767 || state.Gamepad.sThumbRY!=32767 ||
           !state.Gamepad.bAnalogButtons[XBOX_BUTTON_B] || !state.Gamepad.bAnalogButtons[XBOX_BUTTON_X] || !state.Gamepad.bAnalogButtons[XBOX_BUTTON_Y] ||
           (state.Gamepad.wButtons&15)!=(XBOX_GAMEPAD_DPAD_UP|XBOX_GAMEPAD_DPAD_RIGHT))return 4;
        for(unsigned length=0;length<(off+buttons+3>off+triggers+2?off+buttons+3:off+triggers+2);length++)
            if(!(type>=2&&!bt&&length==10) && xbox_SonyDecodeReport(products[type],report,length,&state))return 5;
    }
    memset(report,0,sizeof report);report[0]=1;memset(report+1,128,4);report[5]=0x28;
    if(!xbox_SonyDecodeReport(0x0CE6,report,10,&state) || !state.Gamepad.bAnalogButtons[XBOX_BUTTON_A])return 6;
    xbox_InputSetPromptStyle(-1);xbox_InputControllerUsed(2);if(xbox_InputPromptStyle()!=2)return 7;
    xbox_InputKeyboardUsed();if(xbox_InputPromptStyle()!=0)return 8;
    xbox_InputSetPromptStyle(2);xbox_InputControllerUsed(1);if(xbox_InputPromptStyle()!=2)return 9;
    xbox_InputSetPromptStyle(-1);if(xbox_InputPromptStyle()!=1)return 10;
    puts("Sony input passed: DS4/DualSense USB/Bluetooth layouts, face buttons, hat, triggers, axes, malformed reports and prompt selection.");
    return 0;
}
