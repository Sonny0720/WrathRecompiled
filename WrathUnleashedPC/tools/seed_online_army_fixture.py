"""Seed one army only in a path-verified, disposable diagnostic process."""
import sys,re,struct,ctypes as C,os
from ctypes import wintypes as W
bots='--bots' in sys.argv;folder=sys.argv[1];variant=int(sys.argv[2]);sys.argv=[sys.argv[0],folder,'0','0'];import probe_window_input as probe
pid=W.DWORD();probe.u.GetWindowThreadProcessId(probe.h,C.byref(pid));k=probe.k;process=k.OpenProcess(0x438,False,pid.value)
if not process:raise C.WinError()
k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)];k.WriteProcessMemory.argtypes=k.ReadProcessMemory.argtypes
log=(probe.folder/'run.log').read_text(errors='replace');offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',log)[-1],16)
def read(address):
 data=C.c_uint32();got=C.c_size_t()
 if not k.ReadProcessMemory(process,offset+address,C.byref(data),4,C.byref(got)):raise C.WinError()
 return data.value
manager=read(0x5A9BC8);assert 0x10000<=manager<0x3f00000
if os.environ.get('WRATH_TEST_PROFILE_NAMES'):
 address=read(manager+0x2C328+4);length=read(address-4)
 assert 5<=length<64, ('profile name too short for fixture',length)
 for target,data in [(address,('Seat'+str(variant+1)).encode()+b'\0'),(address-4,struct.pack('<I',5))]:
  buffer=C.create_string_buffer(data);got=C.c_size_t()
  if not k.WriteProcessMemory(process,offset+target,buffer,len(data),C.byref(got)):raise C.WinError()
entry=manager+0x2C328+0x1e0;counts=[1+variant]+[1]*9;assert 0<=variant<4
for address,data in [(entry,b'\x00'),(entry+12,struct.pack('<10I',*counts)),(entry+0x34,struct.pack('<I',2))]:
 buffer=C.create_string_buffer(data);got=C.c_size_t()
 if not k.WriteProcessMemory(process,offset+address,buffer,len(data),C.byref(got)) or got.value!=len(data):raise C.WinError()
if bots:
 profiles=[]
 for i in range(40):
  profile=manager+0x2C328+i*0x748 if i<4 else manager+0xC+((i-4)//4)*0x1D04+8+((i-4)%4)*0x738
  if read(profile+0x720)&255 and read(profile+4)>=0x10000:profiles.append(profile)
  if len(profiles)==2:break
 assert len(profiles)==2
 for index,profile in enumerate(profiles):
  entry=profile+0x1e0
  for address,data in [(entry,b'\x00'),(entry+8,struct.pack('<I',1)),(entry+12,struct.pack('<10I',index+1,*([1]*9)))]:
   buffer=C.create_string_buffer(data);got=C.c_size_t()
   if not k.WriteProcessMemory(process,offset+address,buffer,len(data),C.byref(got)):raise C.WinError()
k.CloseHandle(process);print('Seeded isolated army counts',counts)
