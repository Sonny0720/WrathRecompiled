"""Exercise the empty Teamfighter confirmation regression in an owned test game."""
import sys,time,ctypes as C,re,json,shutil
from ctypes import wintypes as W
folder=sys.argv[1]
sys.argv=[sys.argv[0],folder,'0','0','--inspect'];import probe_window_input as p
pid=W.DWORD();p.u.GetWindowThreadProcessId(p.h,C.byref(pid));h=p.k.OpenProcess(0x410,False,pid.value)
p.k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
offset=int(re.findall(r'Xbox memory mapped. Offset: 0x([0-9a-fA-F]+)',(p.folder/'run.log').read_text(errors='replace'))[-1],16)
def read(a,n):
 b=C.create_string_buffer(n);got=C.c_size_t();assert p.k.ReadProcessMemory(h,offset+a,b,n,C.byref(got)) and got.value==n;return b.raw
def word(a):return int.from_bytes(read(a,4),'little')
def state():
 shell=word(0x5aabf0);return dict(counts=[word(shell+0xdb8+i*4) for i in range(2)],ready=list(read(shell+0xdcc,2)))
def key(v):
 p.u.PostMessageW(p.h,0x100,v,0);time.sleep(.15);p.u.PostMessageW(p.h,0x101,v,0);time.sleep(.6)
def click(x,y):
 r=W.RECT();p.u.GetClientRect(p.h,C.byref(r));scale=min(r.right/640,r.bottom/480);l=int(x*scale+(r.right-640*scale)/2)|(int(y*scale+(r.bottom-480*scale)/2)<<16)
 p.u.PostMessageW(p.h,0x200,0,l);time.sleep(.12);p.u.PostMessageW(p.h,0x201,1,l);time.sleep(.15);p.u.PostMessageW(p.h,0x202,0,l);time.sleep(.85)
try:
 click(320,250);click(320,390);assert state()==dict(counts=[0,0],ready=[0,0]),state()
 click(368,110);assert state()['ready']==[0,0],state()
 click(268,400);assert state()['ready']==[0,0],state()
 r=W.RECT();p.u.GetClientRect(p.h,C.byref(r));scale=min(r.right/640,r.bottom/480);l=int(368*scale+(r.right-640*scale)/2)|(int(110*scale+(r.bottom-480*scale)/2)<<16)
 p.u.PostMessageW(p.h,0x200,0,l);time.sleep(.3);key(32);assert state()['ready']==[0,0],state()
 time.sleep(1);shutil.copy2(p.folder/'screen.bmp',p.folder/'empty-teams-blocked.bmp')
 # Add one native random creature to each team. Empty confirmations must
 # not leave either side locked or damage the following valid selection.
 key(37);key(ord('V'));assert state()['counts'][0]>0,state();click(368,110)
 assert state()['ready']==[1,0],state();click(268,400);assert state()['ready']==[1,0],state()
 key(39);key(ord('V'));assert state()['counts'][1]>0,state();click(268,400)
 assert state()['ready']==[1,1],state()
 trace=(p.folder/'run.log').read_text(errors='replace');assert '[TEAMFIGHTER] blocked empty OK1 confirmation' in trace and '[TEAMFIGHTER] blocked empty OK2 confirmation' in trace
 (p.folder/'empty-team-result.json').write_text(json.dumps(dict(passed=True,final_state=state(),checks=['both empty mouse and Space blocked','one ready plus one empty blocked','valid teams reach fighter selection']),indent=2))
 print('PASS: empty mouse/keyboard confirmations blocked; one empty side blocked; valid teams reach selection')
finally:p.k.CloseHandle(h)
