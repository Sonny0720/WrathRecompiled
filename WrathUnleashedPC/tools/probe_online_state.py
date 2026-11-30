"""Read online state from one verified disposable diagnostic framebuffer."""
import sys,re,struct,ctypes as C,json
from ctypes import wintypes as W
folder=sys.argv[1];sys.argv=[sys.argv[0],folder,'0','0','--inspect'];import probe_window_input as probe
pid=W.DWORD();probe.u.GetWindowThreadProcessId(probe.h,C.byref(pid));k=probe.k;process=k.OpenProcess(0x410,False,pid.value);k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
log=(probe.folder/'run.log').read_text(errors='replace');offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',log)[-1],16)
def read(address,n=4):
 if address<0x10000 or address+n>0x4000000:return 0
 data=C.create_string_buffer(n);got=C.c_size_t()
 if not k.ReadProcessMemory(process,offset+address,data,n,C.byref(got)):raise C.WinError()
 return int.from_bytes(data.raw,'little')
def string(address):
 value=read(address,64)
 return value.to_bytes(64,'little').split(b'\0',1)[0].decode(errors='replace')
config=read(read(0x5A5FF0)+0x50);base=read(config+0x280);turn=read(read(config+0x274)+4);manager=read(0x5B3AC8);rows=[]
for slot in range(min(read(config+0x27c),4)):
 p=base+slot*0x68;c=read(p+0x28);state=read(c+0x80);rows.append(dict(slot=slot,mana=read(p+0x40),name=string(read(p+0x3C)),hud_name=string(read(config+0x58+0xBC+slot*4)),player=hex(p),realm=read(p+8),controller=hex(c),vtable=hex(read(c)),ai=read(c+4,1),state=hex(state),state_vtable=hex(read(state)),move_type=read(c+0x88),ai84=read(c+0x84),stream=read(config+0x58+0x84+slot*4),flags=[read(p+0x2c+i,1) for i in range(3)]))
hud=read(config+0x26c);windows=[]
for i in range(min(read(hud+0x4c8),64)):
 w=read(read(hud+0x4cc)+i*4);windows.append(dict(address=hex(w),vtable=hex(read(w)),data=[hex(read(w+j*4)) for j in range(32)],selection=read(w+0xe4),entries=read(w+0xe8),enabled=[read(w+0xf0+j*0x28,1) for j in range(min(read(w+0xe8),8))]))
units=[]
for i in range(min(read(manager+0x2f8),128)):
 unit=read(read(manager+0x2fc)+i*4);tile=read(unit+0x228)
 units.append(dict(address=hex(unit),vtable=hex(read(unit)),owner=read(unit+0x518),kind=read(unit+0x51c),tile=read(tile+0x18,1),position=[struct.unpack('<f',read(unit+0x190+j*4).to_bytes(4,'little'))[0] for j in range(3)]))
print(json.dumps(dict(turn=turn,players=rows,units=units,hud=hex(hud),windows=windows,board=hex(manager),fsm=hex(read(manager+0x1338)),fsm_vtable=hex(read(read(manager+0x1338)))),indent=2));k.CloseHandle(process)
