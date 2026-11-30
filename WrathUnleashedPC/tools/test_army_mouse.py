"""Mouse-only Army Builder regression in a path-verified disposable game."""
from pathlib import Path
import ctypes as C,sys,time,re,subprocess,json
from ctypes import wintypes as W
folder_arg=sys.argv[1]
folder=Path(__file__).resolve().parents[1]/'diagnostics'/folder_arg
end=time.monotonic()+120
while time.monotonic()<end:
 log=(folder/'run.log').read_text(errors='replace') if (folder/'run.log').exists() else ''
 if 'callback=001FABC0' in log:break
 if (folder/'pad.txt').exists():
  with (folder/'pad.txt').open('a') as f:f.write('start\n')
 time.sleep(2)
sys.argv=[sys.argv[0],folder_arg,'0','0'];import probe_window_input as p
pid=W.DWORD();p.u.GetWindowThreadProcessId(p.h,C.byref(pid));k=p.k;h=k.OpenProcess(0x410,False,pid.value);k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',(p.folder/'run.log').read_text(errors='replace'))[-1],16)
def word(a):
 b=C.c_uint32();n=C.c_size_t();assert k.ReadProcessMemory(h,offset+a,C.byref(b),4,C.byref(n));return b.value
def wait(predicate,timeout=12):
 end=time.monotonic()+timeout
 while time.monotonic()<end:
  if predicate():return
  time.sleep(.15)
 raise RuntimeError('Mouse regression state timed out')
def click(x,y):
 subprocess.run([sys.executable,str(p.ROOT/'tools/probe_window_input.py'),folder_arg,str(x),str(y),'--click'],check=True,capture_output=True);time.sleep(.5)
def menu(callback):wait(lambda:f'callback={callback}' in (p.folder/'run.log').read_text(errors='replace'))
try:
 click(320,190);menu('002264B0');click(320,367);menu('00204870');click(320,212);menu('00205020')
 shell=word(0x5AABF0);count=lambda i:word(shell+0xE50+i*4)
 click(154,384);wait(lambda:count(0)==1);click(530,428);wait(lambda:count(0)==0)
 click(154,384);wait(lambda:count(0)==1);click(100,428);time.sleep(.8);click(206,256);wait(lambda:count(0)==0)
 click(154,128);wait(lambda:count(8)==1);click(154,384);wait(lambda:count(0)==1)
 result=dict(passed=True,portrait_add=True,delete=True,clear_yes_popup=True,overlord_add=True,centaur=count(0),overlord=count(8))
 (p.folder/'army-mouse-result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
finally:k.CloseHandle(h)
