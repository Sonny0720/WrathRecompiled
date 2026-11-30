"""Read native thread stacks from an owned diagnostic game process only."""
from pathlib import Path
import ctypes as C,json,sys
from ctypes import wintypes as W
ROOT=Path(__file__).resolve().parents[1]
k=C.WinDLL('kernel32',use_last_error=True);d=C.WinDLL('dbghelp',use_last_error=True)
def setup(lib,name,args,ret):
 f=getattr(lib,name);f.argtypes=args;f.restype=ret;return f
setup(k,'OpenProcess',[W.DWORD,W.BOOL,W.DWORD],W.HANDLE)
setup(k,'QueryFullProcessImageNameW',[W.HANDLE,W.DWORD,W.LPWSTR,C.POINTER(W.DWORD)],W.BOOL)
setup(k,'CreateToolhelp32Snapshot',[W.DWORD,W.DWORD],W.HANDLE)
setup(k,'OpenThread',[W.DWORD,W.BOOL,W.DWORD],W.HANDLE)
setup(k,'SuspendThread',[W.HANDLE],W.DWORD);setup(k,'ResumeThread',[W.HANDLE],W.DWORD)
setup(k,'GetThreadContext',[W.HANDLE,C.c_void_p],W.BOOL);setup(k,'CloseHandle',[W.HANDLE],W.BOOL)
setup(d,'SymInitializeW',[W.HANDLE,W.LPCWSTR,W.BOOL],W.BOOL)
setup(d,'SymCleanup',[W.HANDLE],W.BOOL)
setup(d,'SymFromAddr',[W.HANDLE,C.c_ulonglong,C.POINTER(C.c_ulonglong),C.c_void_p],W.BOOL)
setup(d,'StackWalk64',[W.DWORD,W.HANDLE,W.HANDLE,C.c_void_p,C.c_void_p,C.c_void_p,C.c_void_p,C.c_void_p,C.c_void_p],W.BOOL)
class ThreadEntry(C.Structure):
 _fields_=[('size',W.DWORD),('usage',W.DWORD),('tid',W.DWORD),('pid',W.DWORD),('priority',W.LONG),('delta',W.LONG),('flags',W.DWORD)]
setup(k,'Thread32First',[W.HANDLE,C.POINTER(ThreadEntry)],W.BOOL);setup(k,'Thread32Next',[W.HANDLE,C.POINTER(ThreadEntry)],W.BOOL)
def capture(pid):
 process=k.OpenProcess(0x410,False,pid)
 if not process:raise C.WinError(C.get_last_error())
 snapshot=None;initialized=False
 try:
  name=C.create_unicode_buffer(32768);size=W.DWORD(len(name))
  if not k.QueryFullProcessImageNameW(process,0,name,C.byref(size)):raise C.WinError(C.get_last_error())
  exe=Path(name.value).resolve()
  if not exe.is_relative_to(ROOT/'diagnostics') or exe.name not in ['matrix-engine.exe','sync-probe.exe','save-test.exe','menu-probe.exe']:raise ValueError('Not an owned diagnostic executable')
  initialized=bool(d.SymInitializeW(process,str(ROOT/'build/RelWithDebInfo'),True))
  snapshot=k.CreateToolhelp32Snapshot(4,0);entry=ThreadEntry();entry.size=C.sizeof(entry);ok=k.Thread32First(snapshot,C.byref(entry));rows=[]
  while ok:
   if entry.pid==pid:
    thread=k.OpenThread(0x5a,False,entry.tid)
    if thread:
     suspended=False
     try:
      suspended=k.SuspendThread(thread)!=0xffffffff
      if suspended:
       raw=C.create_string_buffer(1248);at=(C.addressof(raw)+15)&~15;C.c_uint32.from_address(at+48).value=0x10000b
       if k.GetThreadContext(thread,at):
        rip=C.c_ulonglong.from_address(at+248).value;rsp=C.c_ulonglong.from_address(at+152).value;rbp=C.c_ulonglong.from_address(at+160).value
        frames=[];frame=C.create_string_buffer(512)
        for base,value in [(0,rip),(32,rbp),(48,rsp)]:C.c_ulonglong.from_buffer(frame,base).value=value;C.c_uint32.from_buffer(frame,base+12).value=3
        for step in range(24):
         address=C.c_ulonglong.from_buffer(frame,0).value
         if not address:break
         symbol=C.create_string_buffer(1112);C.c_uint32.from_buffer(symbol,0).value=88;C.c_uint32.from_buffer(symbol,80).value=1024;delta=C.c_ulonglong()
         label=''
         if initialized and d.SymFromAddr(process,address,C.byref(delta),symbol):label=C.string_at(C.addressof(symbol)+84).decode(errors='replace')+'+'+hex(delta.value)
         frames.append(dict(address=hex(address),symbol=label))
         if not d.StackWalk64(0x8664,process,thread,frame,at,None,C.cast(d.SymFunctionTableAccess64,C.c_void_p),C.cast(d.SymGetModuleBase64,C.c_void_p),None):break
        rows.append(dict(tid=entry.tid,rip=hex(rip),rsp=hex(rsp),frames=frames))
     finally:
      if suspended:k.ResumeThread(thread)
      k.CloseHandle(thread)
   ok=k.Thread32Next(snapshot,C.byref(entry))
  return dict(pid=pid,executable=str(exe),threads=rows)
 finally:
  if snapshot:k.CloseHandle(snapshot)
  if initialized:d.SymCleanup(process)
  k.CloseHandle(process)
if __name__=='__main__':
 result=capture(int(sys.argv[1]));Path(sys.argv[2]).write_text(json.dumps(result,indent=2));print('Captured',len(result['threads']),'threads')
