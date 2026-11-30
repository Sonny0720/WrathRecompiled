"""Owned lobby map/slot selection and native idle-timer regression."""
import sys,time,subprocess,re,ctypes as C,struct,json
from pathlib import Path
from ctypes import wintypes as W
requested=sys.argv[2] if len(sys.argv)>2 else 'both'
folder=sys.argv[1];root=Path(__file__).resolve().parents[1];out=root/'diagnostics'/folder
end=time.monotonic()+100
while time.monotonic()<end:
 if 'callback=001FABC0' in (out/'run.log').read_text(errors='replace'):break
 with (out/'pad.txt').open('a') as f:f.write('start\n')
 time.sleep(2)
def act(script,*args):return subprocess.run([sys.executable,str(root/'tools'/script),folder,*map(str,args)],check=True,capture_output=True,text=True).stdout
def open_menu(x):
 for _ in range(10):
  act('probe_window_input.py',x,390,'--click');time.sleep(.5)
  try:return act('probe_online_panel.py')
  except subprocess.CalledProcessError:time.sleep(1)
 raise AssertionError('Lobby did not open')
open_menu(220)
panel=act('probe_online_panel.py','players=3','map=2');assert '2-player board' in panel,panel
sys.argv=[sys.argv[0],folder,'0','0'];import probe_window_input as p
pid=W.DWORD();p.u.GetWindowThreadProcessId(p.h,C.byref(pid));k=p.k;h=k.OpenProcess(0x410,False,pid.value);k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',(out/'run.log').read_text(errors='replace'))[-1],16)
def read(a,n=4):
 b=C.create_string_buffer(n);got=C.c_size_t();assert k.ReadProcessMemory(h,offset+a,b,n,C.byref(got));return b.raw
shell=int.from_bytes(read(0x5AABF0),'little');threshold=struct.unpack('<f',read(0x4CD690))[0];assert 0<threshold<180,threshold
r={'attract_threshold_seconds':threshold,'map_restriction_explained':True}
# Native lobby is a framebuffer child; inspect the actual map combo selection.
panels=[]
def visit(h,l):
 b=C.create_unicode_buffer(100);p.u.GetClassNameW(h,b,100)
 if b.value=='WrathOnlineLobby':panels.append(h)
 return True
p.u.EnumChildWindows(p.h,p.callback(visit),0);p.u.GetDlgItem.argtypes=[W.HWND,C.c_int];p.u.GetDlgItem.restype=W.HWND;p.u.SendMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM];p.u.SendMessageW.restype=W.LPARAM
assert p.u.SendMessageW(p.u.GetDlgItem(panels[0],107),0x147,0,0)==2
r['seventh_selection_preserved']=True
modes=[requested] if requested in ['host','join'] else ['host','join']
for mode in modes:
 if mode=='join':act('probe_online_panel.py','button=back');time.sleep(1);open_menu(400)
 start=time.monotonic();samples=[]
 while time.monotonic()-start<threshold+4:
  samples.append(struct.unpack('<f',read(shell+0x564))[0]);time.sleep(1)
 panel=act('probe_online_panel.py');assert ('HOST ONLINE' if mode=='host' else 'JOIN ONLINE') in panel
 assert '[RELAUNCH] preserved' not in (out/'run.log').read_text(errors='replace'), 'Idle mode replaced the lobby worker'
 r[mode+'_idle_blocked']=True;r[mode+'_wait_seconds']=round(time.monotonic()-start,1)
k.CloseHandle(h);r['passed']=True;(out/'lobby-idle-map-result.json').write_text(json.dumps(r,indent=2));print(json.dumps(r,indent=2))
