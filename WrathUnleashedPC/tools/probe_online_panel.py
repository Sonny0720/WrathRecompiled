"""Inspect/operate only this project's owned diagnostic lobby child window."""
from pathlib import Path
import ctypes as C,json,sys
from ctypes import wintypes as W
# Reuse the process-image ownership checks from the menu diagnostic.
folder_arg=sys.argv[1];actions=sys.argv[2:];sys.argv=[sys.argv[0],folder_arg,'0','0']
import probe_window_input as probe
u=probe.u;panels=[]
def child(h,l):
    name=C.create_unicode_buffer(256);u.GetClassNameW(h,name,256)
    if name.value=='WrathOnlineLobby':panels.append(h)
    return True
u.EnumChildWindows(probe.h,probe.callback(child),0)
if len(panels)!=1:raise RuntimeError(f'Expected one owned lobby, got {panels}')
h=panels[0];u.GetDlgItem.argtypes=[W.HWND,C.c_int];u.GetDlgItem.restype=W.HWND
u.SetWindowTextW.argtypes=[W.HWND,W.LPCWSTR]
u.SendMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM];u.SendMessageW.restype=W.LPARAM
u.GetWindowTextW.argtypes=[W.HWND,W.LPWSTR,C.c_int]
for action in actions:
    key,value=action.split('=',1)
    if key in ['address','port','code']:
        # SetWindowText cannot edit another process's control buffer. WM_SETTEXT
        # is marshalled by user32 and updates the actual EDIT text used by GetText.
        value_buffer=C.create_unicode_buffer(value)
        u.SendMessageW(u.GetDlgItem(h,{'address':101,'port':102,'code':103}[key]),0xC,0,C.addressof(value_buffer))
    elif key=='showall':
        box=u.GetDlgItem(h,182);u.SendMessageW(box,0xF1,int(value),0);u.SendMessageW(h,0x111,182,box)
    elif key in ('mapid','layout'):

        wanted,capacity=map(int,value.split(',')) if key=='layout' else (int(value),u.SendMessageW(u.GetDlgItem(h,108),0x147,0,0)+2)
        box=u.GetDlgItem(h,107);rows=[i for i in range(u.SendMessageW(box,0x146,0,0)) if u.SendMessageW(box,0x150,i,0)==(wanted|(capacity<<8))]
        if len(rows)!=1:raise RuntimeError(f'Map ID {value} unavailable at selected player count')
        u.SendMessageW(box,0x14E,rows[0],0);u.SendMessageW(h,0x111,107|(1<<16),box)
    elif key in ('filtermap','filterplayers'):
        identifier=178 if key=='filtermap' else 179;u.SendMessageW(u.GetDlgItem(h,identifier),0x14E,int(value),0);u.SendMessageW(h,0x111,identifier|(1<<16),u.GetDlgItem(h,identifier))
    elif key=='room':u.SendMessageW(u.GetDlgItem(h,172),0x186,int(value),0)
    elif key=='steam':u.SendMessageW(u.GetDlgItem(h,177),0xF1,int(value),0);u.SendMessageW(h,0x111,177,u.GetDlgItem(h,177))
    elif key=='public':u.SendMessageW(u.GetDlgItem(h,176),0xF1,int(value),0);u.SendMessageW(h,0x111,176,u.GetDlgItem(h,176))
    elif key=='bots':u.SendMessageW(u.GetDlgItem(h,120),0xF1,int(value),0);u.SendMessageW(h,0x111,120,u.GetDlgItem(h,120))
    elif key=='difficulty':u.SendMessageW(u.GetDlgItem(h,121),0x14E,int(value)-1,0);u.SendMessageW(h,0x111,121|(1<<16),u.GetDlgItem(h,121))
    elif key.startswith('team') and key[4:] in ('1','2','3','4'):
        identifier=121+int(key[4:]);u.SendMessageW(u.GetDlgItem(h,identifier),0x14E,int(value)-1,0);u.SendMessageW(h,0x111,identifier|(1<<16),u.GetDlgItem(h,identifier))
    elif key.startswith('botfaction') and key[10:] in ('2','3','4'):
        identifier=125+int(key[10:]);u.SendMessageW(u.GetDlgItem(h,identifier),0x14E,int(value),0);u.SendMessageW(h,0x111,identifier|(1<<16),u.GetDlgItem(h,identifier))
    elif key.startswith('botcolor') and key[8:] in ('2','3','4'):
        identifier=129+int(key[8:]);u.SendMessageW(u.GetDlgItem(h,identifier),0x14E,int(value)+1,0);u.SendMessageW(h,0x111,identifier|(1<<16),u.GetDlgItem(h,identifier))
    elif key.startswith('botprofile') and key[10:] in ('2','3','4'):
        identifier=133+int(key[10:]);u.SendMessageW(u.GetDlgItem(h,identifier),0x14E,int(value),0);u.SendMessageW(h,0x111,identifier|(1<<16),u.GetDlgItem(h,identifier))
    elif key.startswith('botarmy') and key[7:] in ('2','3','4'):
        identifier=137+int(key[7:]);u.SendMessageW(u.GetDlgItem(h,identifier),0x14E,int(value),0);u.SendMessageW(h,0x111,identifier|(1<<16),u.GetDlgItem(h,identifier))
    elif key.startswith('botlevel') and key[8:] in ('2','3','4'):
        identifier=149+int(key[8:]);u.SendMessageW(u.GetDlgItem(h,identifier),0x14E,int(value)-1,0);u.SendMessageW(h,0x111,identifier|(1<<16),u.GetDlgItem(h,identifier))
    elif key.startswith('rule') and key[4:] in ('0','1','2','3','4','5'):
        identifier=160+int(key[4:]);u.SendMessageW(u.GetDlgItem(h,identifier),0x14E,int(value),0);u.SendMessageW(h,0x111,identifier|(1<<16),u.GetDlgItem(h,identifier))
    elif key=='button':u.PostMessageW(h,0x111,{'connect':104,'start':105,'back':106,'resume':113,'delete':116,'destroy':118,'direct':170,'public':171,'refresh':173,'join-selected':174}[value],0)
    elif key in ['map','players','faction','army','profile','slot','color']:u.SendMessageW(u.GetDlgItem(h,{'map':107,'players':108,'faction':109,'army':111,'profile':112,'slot':114,'color':115}[key]),0x14E,int(value)-(2 if key=='players' else 0),0);u.SendMessageW(h,0x111,{'map':107,'players':108,'faction':109,'army':111,'profile':112,'slot':114,'color':115}[key]|(1<<16),u.GetDlgItem(h,{'map':107,'players':108,'faction':109,'army':111,'profile':112,'slot':114,'color':115}[key]))
    else:raise ValueError(key)
items=[]
def inspect(item,l):
    text=C.create_unicode_buffer(2048);u.SendMessageW(item,0xD,2048,C.addressof(text));items.append(text.value);return True
u.EnumChildWindows(h,probe.callback(inspect),0)
combos={}
for identifier in [107,108,109,111,112,114,115,122,123,124,125,127,128,129,131,132,133,135,136,137,139,140,141,151,152,153,160,161,162,163,164,165,178,179]:
    item=u.GetDlgItem(h,identifier);count=u.SendMessageW(item,0x146,0,0);values=[]
    for index in range(max(0,min(count,64))):
        value=C.create_unicode_buffer(256);u.SendMessageW(item,0x148,index,C.addressof(value));values.append(value.value)
    combos[identifier]=values
u.IsWindowEnabled.argtypes=[W.HWND];u.IsWindowEnabled.restype=W.BOOL
combos['_buttons']={'start_enabled':bool(u.IsWindowEnabled(u.GetDlgItem(h,105))),'fill_bots':u.SendMessageW(u.GetDlgItem(h,120),0xF0,0,0),'difficulty_enabled':bool(u.IsWindowEnabled(u.GetDlgItem(h,121)))}
combos['_teams']=[{'team':int(u.SendMessageW(u.GetDlgItem(h,122+i),0x147,0,0))+1,'enabled':bool(u.IsWindowEnabled(u.GetDlgItem(h,122+i)))} for i in range(4)]
u.IsWindowVisible.argtypes=[W.HWND];u.IsWindowVisible.restype=W.BOOL
combos['_visible']={str(i):bool(u.IsWindowVisible(u.GetDlgItem(h,i))) for i in [104,105,107,108,109,110,111,112,115,122,123,124,125,135,136,137,139,140,141]}
combos['_bot_armies']=[int(u.SendMessageW(u.GetDlgItem(h,138+i),0x150,u.SendMessageW(u.GetDlgItem(h,138+i),0x147,0,0),0)) for i in range(1,4)]
rooms=[]
for index in range(max(0,min(u.SendMessageW(u.GetDlgItem(h,172),0x18B,0,0),64))):
    value=C.create_unicode_buffer(1024);u.SendMessageW(u.GetDlgItem(h,172),0x189,index,C.addressof(value));rooms.append(value.value)
combos['_public_rooms']=rooms
items.append(combos)
print(json.dumps(items));(probe.folder/'lobby-controls.json').write_text(json.dumps(items,indent=2))
