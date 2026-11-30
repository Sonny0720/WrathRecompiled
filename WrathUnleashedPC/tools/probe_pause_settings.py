"""Read native pause/settings state from an owned disposable test instance."""
import contextlib,ctypes as C,io,json,re,struct,sys
from ctypes import wintypes as W
folder=sys.argv[1];sys.argv=[sys.argv[0],folder,'0','0']
with contextlib.redirect_stdout(io.StringIO()):import probe_window_input as probe
pid=W.DWORD();probe.u.GetWindowThreadProcessId(probe.h,C.byref(pid))
process=probe.k.OpenProcess(0x410,False,pid.value)
probe.k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
log=(probe.folder/'run.log').read_text(errors='replace')
offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',log)[-1],16)
def read(address,n=4):
    data=C.create_string_buffer(n);got=C.c_size_t()
    if not probe.k.ReadProcessMemory(process,address+offset,data,n,C.byref(got)):raise C.WinError()
    return data.raw
def word(address):return struct.unpack('<I',read(address))[0]
def valid(address):return 0x10000<=address<0x3fff000
def menu(ui):
    m=word(ui+0x9C)
    if not valid(m):return None
    selected=word(m+0x50)
    name=word(selected+0x34) if valid(selected) else 0
    return dict(callback=f'{word(m+0x60):08X}',state=word(m+0x64),hidden=read(m+0x41,1)[0],selected=read(name,96).split(b'\0')[0].decode(errors='replace') if valid(name) else '',pending=word(ui+0xA4))
try:
    shell=word(0x5AABF0);hud=word(0x5AAAF8)
    print(json.dumps(dict(pause=menu(hud+0x10C) if valid(hud) else None,settings=menu(shell+0x61C) if valid(shell) else None,stage=word(hud+0x1DC) if valid(hud) else 0,gate=read(hud+0x1D0,1)[0] if valid(hud) else 0)))
finally:probe.k.CloseHandle(process)
