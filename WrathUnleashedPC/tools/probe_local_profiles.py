import sys,re,ctypes as C
from ctypes import wintypes as W
folder=sys.argv[1];sys.argv=[sys.argv[0],folder,'0','0'];import probe_window_input as p
pid=W.DWORD();p.u.GetWindowThreadProcessId(p.h,C.byref(pid));k=p.k;h=k.OpenProcess(0x410,False,pid.value);k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)];offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',(p.folder/'run.log').read_text(errors='replace'))[-1],16)
def data(a,n):
 b=C.create_string_buffer(n);got=C.c_size_t();k.ReadProcessMemory(h,offset+a,b,n,C.byref(got));return b.raw
word=lambda a:int.from_bytes(data(a,4),'little');m=word(0x5A9BC8)
for i in range(40):
 a=m+0x2C328+i*0x748 if i<4 else m+0xC+(i-4)//4*0x1D04+8+(i-4)%4*0x738
 name=data(word(a+4),64).split(b'\0')[0];flag=data(a+0x720,1)[0]
 if name or flag:print(i,hex(a),name,flag,'armies',[(j,data(a+0x1e0+j*0x38,1)[0]) for j in range(8) if data(a+0x1e0+j*0x38,1)[0]])
a=m+0x2C328
for i in range(8):
 e=a+0x1e0+i*0x38;print('ARMY',i,'realm',word(e+8), data(word(e+4),48).split(b'\0')[0], data(e,4).hex(),[word(e+0xc+j*4) for j in range(10)],word(e+0x34))
for base in [0x50c924,0x50c974,0x50ca60,0x50ca88]:print(hex(base),[word(base+j*4) for j in range(10)])
k.CloseHandle(h)
