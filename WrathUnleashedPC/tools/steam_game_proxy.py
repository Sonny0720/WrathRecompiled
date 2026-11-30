"""Owned test adapter: real game TCP streams through encrypted Steam socket pairs."""
from pathlib import Path
import ctypes as C,os,socket,subprocess,time,secrets
from ctypes import wintypes as W
class SteamProxy:
 def __init__(self,root,out,backend):
  self.root=root;self.out=out;self.process=None;self.log=None;self.delay_relay=None
  delay_ms=float(os.environ.get("WRATH_TEST_STEAM_RTT_MS","0"))
  if delay_ms:
   from test_delay_relay import DelayRelay
   self.delay_relay=DelayRelay(backend,delay_ms,float(os.environ.get("WRATH_TEST_STEAM_BATCH_MS","0")),float(os.environ.get("WRATH_TEST_STEAM_STALL_MS","0")));backend=self.delay_relay.port
  # Independent test processes must not all race for the first free port.
  ports=list(range(30000,59000,2));secrets.SystemRandom().shuffle(ports)
  for candidate in ports[:100]:
   self.port=candidate
   if self.port==backend:continue
   try:
    with socket.socket() as a,socket.socket() as b:a.bind(('127.0.0.1',self.port));b.bind(('127.0.0.1',self.port+1))
    break
   except OSError:continue
  else:raise RuntimeError('No proxy ports available')
  env=os.environ.copy();env['WRATH_STEAM_TEST']='1';self.log=(out/'steam-proxy.log').open('wb')
  helper=Path(os.environ.get('WRATH_TEST_STEAM_HELPER',str(root/'build/RelWithDebInfo/WrathSteam.exe'))).resolve()
  if helper!=root/'build/RelWithDebInfo/WrathSteam.exe' and not helper.is_relative_to(root/'diagnostics'):raise ValueError('Owned helper required')
  self.process=subprocess.Popen([str(helper),'--parent',str(os.getpid())],env=env,stdout=self.log,stderr=self.log,creationflags=subprocess.CREATE_NO_WINDOW)
  response=self.request(f'TEST_PROXY\t{backend}\t{self.port}')
  if response!='OK':self.close();raise RuntimeError(response)
 def request(self,text):
  k=C.WinDLL('kernel32',use_last_error=True);k.CreateFileW.argtypes=[W.LPCWSTR,W.DWORD,W.DWORD,W.LPVOID,W.DWORD,W.DWORD,W.HANDLE];k.CreateFileW.restype=W.HANDLE;k.CloseHandle.argtypes=[W.HANDLE]
  k.TransactNamedPipe.argtypes=[W.HANDLE,W.LPVOID,W.DWORD,W.LPVOID,W.DWORD,C.POINTER(W.DWORD),W.LPVOID];k.TransactNamedPipe.restype=W.BOOL;k.SetNamedPipeHandleState.argtypes=[W.HANDLE,C.POINTER(W.DWORD),W.LPVOID,W.LPVOID]
  end=time.monotonic()+20
  while time.monotonic()<end:
   h=k.CreateFileW(fr'\\.\pipe\WrathSteam-{os.getpid()}',0xC0000000,0,None,3,0,None)
   if h!=C.c_void_p(-1).value:break
   time.sleep(.05)
  else:raise RuntimeError('Steam test helper did not start')
  try:
   mode=W.DWORD(2);k.SetNamedPipeHandleState(h,C.byref(mode),None,None);payload=text.encode();source=C.create_string_buffer(payload);reply=C.create_string_buffer(65536);n=W.DWORD()
   if not k.TransactNamedPipe(h,source,len(payload),reply,65535,C.byref(n),None):raise C.WinError(C.get_last_error())
   return reply.raw[:n.value].decode()
  finally:k.CloseHandle(h)
 def close(self):
  if self.process:
   if self.process.poll() is None:self.process.terminate();self.process.wait(timeout=10)
   self.process=None
  if self.log:self.log.close();self.log=None
  if self.delay_relay:self.delay_relay.close();self.delay_relay=None
