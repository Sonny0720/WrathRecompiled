"""Load a real persisted diagnostic army with the mouse; cancel an owned host."""
import sys,time,subprocess,ctypes as C,re,json,socket
from pathlib import Path
from ctypes import wintypes as W
folder=sys.argv[1];root=Path(__file__).resolve().parents[1];out=root/'diagnostics'/folder
end=time.monotonic()+120
while time.monotonic()<end:
 log=(out/'run.log').read_text(errors='replace')
 if 'callback=001FABC0' in log:break
 with (out/'pad.txt').open('a') as f:f.write('start\n')
 time.sleep(2)
def action(script,*args):
 r=subprocess.run([sys.executable,str(root/'tools'/script),folder,*map(str,args)],capture_output=True,text=True,check=True);return r.stdout
def click(x,y,flag='--click'):
 action('probe_window_input.py',x,y,flag);time.sleep(1)
click(320,190);click(320,367);click(80,390);click(160,248)
sys.argv=[sys.argv[0],folder,'0','0'];import probe_window_input as p
pid=W.DWORD();p.u.GetWindowThreadProcessId(p.h,C.byref(pid));k=p.k;h=k.OpenProcess(0x410,False,pid.value);k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',(out/'run.log').read_text(errors='replace'))[-1],16)
def read(a,n):
 b=C.create_string_buffer(n);got=C.c_size_t();assert k.ReadProcessMemory(h,offset+a,b,n,C.byref(got));return b.raw
def word(a):return int.from_bytes(read(a,4),'little')
shell=word(0x5AABF0);manager=word(0x5A9BC8);entry=manager+0x2C328+0x1E0+0x38
saved=[word(entry+0xC+i*4) for i in range(10)];loaded=[word(shell+0xE50+i*4) for i in range(10)]
r={'saved_slot':2,'saved_name':read(word(entry+4),48).split(b'\0')[0].decode(),'saved_counts':saved,'loaded_counts':loaded}
assert r['saved_name']=='CUSTOM2' and saved==loaded and loaded==[4,0,5,0,0,3,0,0,1,0],r
k.CloseHandle(h);r['persisted_mouse_load']=True
(out/'army-load-mouse-result.json').write_text(json.dumps(r,indent=2))
for _ in range(3):click(600,450,'--right-click')
for attempt in range(10):
 click(220,390)
 try:action('probe_online_panel.py');break
 except subprocess.CalledProcessError:time.sleep(1)
else:raise AssertionError('Host menu did not open after returning to title')
with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
action('probe_online_panel.py',f'port={port}','button=connect');time.sleep(1)
with socket.socket() as check:
 check.setsockopt(socket.SOL_SOCKET,socket.SO_EXCLUSIVEADDRUSE,1)
 try:check.bind(('127.0.0.1',port));raise AssertionError('Host did not bind its port')
 except OSError:pass
r['host_port_bound']=True
action('probe_online_panel.py','button=back');time.sleep(1)
with socket.socket() as check:
 check.setsockopt(socket.SOL_SOCKET,socket.SO_EXCLUSIVEADDRUSE,1);check.bind(('127.0.0.1',port))
r['destroy_host_released_port']=True;r['passed']=True
(out/'army-load-host-result.json').write_text(json.dumps(r,indent=2));print(json.dumps(r,indent=2))
