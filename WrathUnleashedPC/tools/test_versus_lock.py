"""Exercise actual portraits/arena clicks in an owned diagnostic window."""
import sys,time,json,re,ctypes as C
from ctypes import wintypes as W
name=sys.argv[1];sys.argv=[sys.argv[0],name,'0','0'];import probe_window_input as p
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
 wait(lambda:'callback=0021B310' in log());time.sleep(1.5);shell=word(0x5AABF0)
 p.u.GetAncestor.argtypes=[W.HWND,W.UINT];p.u.GetAncestor.restype=W.HWND;p.u.SetForegroundWindow.argtypes=[W.HWND];p.u.SetForegroundWindow(p.u.GetAncestor(p.h,2))
 mouse(150,375,True);time.sleep(1);ready=read(shell+0xC84,1)[0];selected=word(shell+0xC80)
 mouse(90,375);after=word(shell+0xC80);still_ready=read(shell+0xC84,1)[0]
 mouse(200,455,True)
 unselected=read(shell+0xC84,1)[0];mouse(91,374);new=word(shell+0xC80)
 result=dict(selected=selected,ready=ready,after_hover=after,ready_after_hover=still_ready,after_cancel=unselected,after_new_hover=new)
 result['passed']=ready==still_ready==1 and selected==after==0 and unselected==0 and new==1
 (p.folder/'creature-lock-result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
 if not result['passed']:raise RuntimeError('Creature lock failed')
 mouse(150,375,True);mouse(452,375,True);mouse(320,383,True)
finally:p.k.CloseHandle(process)
