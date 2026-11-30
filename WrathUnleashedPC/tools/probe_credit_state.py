"""Inspect or seek the credits in an isolated diagnostic copy only."""
import sys,re,json,ctypes as C,struct
seek='--end' in sys.argv
import probe_online_state as s
s.process=s.k.OpenProcess(0x438 if seek else 0x410,False,s.pid.value);r=s.read
obj=int(re.findall(r'\[CREDITS\] control=([0-9A-F]+)',s.log)[-1],16)
rows=r(obj+0xa0);lines=r(obj+0x94);menu=r(obj+12)
print(json.dumps(dict(control=hex(obj),menu_state=r(menu+0x64),rows=rows,visible_lines=lines)))
if seek:
 duration=(r(obj+0x20)//lines)*struct.unpack('<f',struct.pack('<I',r(0x4c8b10)))[0]
 value=C.c_float((rows+4)*duration);n=C.c_size_t()
 s.k.WriteProcessMemory.argtypes=[s.W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
 import time,shutil
 deadline=time.monotonic()+3
 while time.monotonic()<deadline:
  if not s.k.WriteProcessMemory(s.process,s.offset+r(0x5aabf0)+0xf70,C.byref(value),4,C.byref(n)):raise C.WinError()
  time.sleep(.03)
 shutil.copyfile(s.probe.folder/'screen.bmp',s.probe.folder/'credits-footer.bmp')
 print('Seeked owned credits timer to',value.value)
s.k.CloseHandle(s.process)
