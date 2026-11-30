"""Exercise actual portraits/arena clicks in an owned diagnostic window."""
import sys,time,json,re,ctypes as C
from ctypes import wintypes as W
launch_battle='--no-battle' not in sys.argv;name=sys.argv[1];sys.argv=[sys.argv[0],name,'0','0'];import probe_window_input as p
pid=W.DWORD();p.u.GetWindowThreadProcessId(p.h,C.byref(pid));process=p.k.OpenProcess(0x410,False,pid.value)
p.k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
log=lambda:(p.folder/'run.log').read_text(errors='replace')
offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',log())[-1],16)
def read(a,n=4):
 d=C.create_string_buffer(n);got=C.c_size_t()
 if not p.k.ReadProcessMemory(process,offset+a,d,n,C.byref(got)):raise C.WinError()
 return d.raw
def word(a):return int.from_bytes(read(a),'little')
def wait(callback):
 end=time.monotonic()+45
 while time.monotonic()<end:
  if callback():return
  time.sleep(.3)
 raise RuntimeError('Expected menu state did not appear')
def mouse(x,y,click=False):
 l=(int(y*p.scale+(p.rect.bottom-480*p.scale)/2)<<16)|int(x*p.scale+(p.rect.right-640*p.scale)/2)
 p.u.PostMessageW(p.h,0x200,0,l);time.sleep(.25)
 if click:p.u.PostMessageW(p.h,0x201,1,l);time.sleep(.25);p.u.PostMessageW(p.h,0x202,0,l)
 time.sleep(.3)
try:
 wait(lambda:'callback=001FABC0' in log());time.sleep(1.5);p.u.GetAncestor.argtypes=[W.HWND,W.UINT];p.u.GetAncestor.restype=W.HWND;p.u.SetForegroundWindow(p.u.GetAncestor(p.h,2));mouse(355,210,True)
 wait(lambda:'callback=0021D010' in log());time.sleep(1.5);mouse(320,383,True)
 wait(lambda:'callback=0021B310' in log());time.sleep(1.5);shell=word(0x5AABF0);checks=[]
 table=[word(0x50CA60+i*4) for i in range(10)]
 for player in range(2):
  for row in range(5):
   for col in range(2):
    mouse((432 if player else 63)+col*62+31,93+row*64+32)
    expected=table[9-row*2-(1-col if player else col)];actual=word(shell+0xC80+player*8)
    checks.append(dict(player=player+1,row=row,column=col,expected=expected,actual=actual,passed=expected==actual))
 mouse(452,375,True);mouse(150,375,True);mouse(320,383,True)
 wait(lambda:'callback=0021B730' in log());time.sleep(1.5)
 menu=int(re.findall(r'\[MENU CONTROL\] menu=([0-9A-F]+) callback=0021B730',log())[-1],16)
 thumbnails=[word(word(menu+0x2C)+i*4) for i in range(word(menu+0x28)) if word(word(word(menu+0x2C)+i*4)+0x48)==0x0021D490]
 alpha=lambda c:__import__('struct').unpack('<f',read(c+0x2C))[0]
 initial_alphas=[alpha(c) for c in thumbnails]
 mouse(140,100,True);time.sleep(.8)
 confirmed_alphas=[alpha(c) for c in thumbnails]
 selected=lambda:read(word(shell+0xCD0),64).split(b'\0')[0].decode()
 sea=selected();mouse(250,100);hover=selected()
 menu=int(re.findall(r'\[MENU CONTROL\] menu=([0-9A-F]+) callback=0021B730',log())[-1],16)
 focused=read(word(word(menu+0x50)+0x34),64).split(b'\0')[0].decode()
 mouse(250,100,True);lava=selected()
 result=dict(initial_alphas=initial_alphas,confirmed_alphas=confirmed_alphas,portraits=checks,confirmed_sea=sea,after_hover=hover,focus_after_hover=focused,clicked_lava=lava)
 result['passed']=bool(initial_alphas) and all(a==1 for a in initial_alphas) and sum(a==1 for a in confirmed_alphas)==1 and all(c['passed'] for c in checks) and (sea,hover,focused,lava)==('Sea','Sea','OK','Lava')
 (p.folder/'versus-mouse-result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2),flush=True)
 if not result['passed']:raise RuntimeError('Versus mouse assertion failed')
 if launch_battle:mouse(320,383,True)
finally:p.k.CloseHandle(process)
