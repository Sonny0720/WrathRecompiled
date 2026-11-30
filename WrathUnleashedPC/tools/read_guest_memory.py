"""Read guest RAM from an explicitly selected local Wrath diagnostic process."""
import argparse, ctypes, struct
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument("pid",type=int)
p.add_argument("address",type=lambda v:int(v,0))
p.add_argument("--bytes",type=int,default=64)
p.add_argument("--offset",type=lambda v:int(v,0),default=65536)
a=p.parse_args()
if not 0<a.bytes<=65536: p.error("read size must be 1..65536")
k=ctypes.WinDLL("kernel32",use_last_error=True)
k.OpenProcess.argtypes=[ctypes.c_uint32,ctypes.c_int,ctypes.c_uint32];k.OpenProcess.restype=ctypes.c_void_p
k.CloseHandle.argtypes=[ctypes.c_void_p]
k.QueryFullProcessImageNameW.argtypes=[ctypes.c_void_p,ctypes.c_uint32,ctypes.c_wchar_p,ctypes.POINTER(ctypes.c_uint32)]
k.ReadProcessMemory.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)]
h=k.OpenProcess(0x1010,0,a.pid)
if not h: raise ctypes.WinError(ctypes.get_last_error())
try:
    name=ctypes.create_unicode_buffer(32768);size=ctypes.c_uint32(len(name))
    if not k.QueryFullProcessImageNameW(h,0,name,ctypes.byref(size)): raise ctypes.WinError(ctypes.get_last_error())
    expected=Path(__file__).resolve().parents[1]/"build/RelWithDebInfo/WrathUnleashedPC.exe"
    if Path(name.value).resolve()!=expected: raise RuntimeError("PID does not belong to this project's game executable")
    data=ctypes.create_string_buffer(a.bytes);got=ctypes.c_size_t()
    if not k.ReadProcessMemory(h,ctypes.c_void_p(a.address+a.offset),data,a.bytes,ctypes.byref(got)): raise ctypes.WinError(ctypes.get_last_error())
    for off in range(0,got.value,16):
        row=data.raw[off:min(off+16,got.value)];words=struct.unpack("<"+"I"*(len(row)//4),row[:len(row)//4*4]);floats=struct.unpack("<"+"f"*(len(row)//4),row[:len(row)//4*4])
        print(f"{a.address+off:08X}: "+" ".join(f"{v:08X}" for v in words)+"  "+" ".join(f"{v:.7g}" for v in floats))
finally:k.CloseHandle(h)
