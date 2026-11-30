#pragma once
#include "xinput_xbox.h"
#if defined(_WIN32)
void xbox_InputWindowAttach(HWND window);
void xbox_InputRawMessage(HRAWINPUT input);
void xbox_InputRawRemoved(HANDLE device);
void xbox_InputKeyboardUsed(void);
void xbox_InputMouseUsed(void);
void xbox_InputControllerUsed(int style);
int xbox_InputPromptStyle(void); /* 0 keyboard, 1 Xbox, 2 PlayStation, 3 mouse, 4 Steam */
void xbox_InputSetPromptStyle(int style); /* -1 automatic */
int xbox_SonyDecodeReport(unsigned product,const unsigned char *bytes,unsigned size,XBOX_INPUT_STATE *state);
int xbox_SonyGetState(unsigned port,XBOX_INPUT_STATE *state);
#endif
