"""Exercise optional presence against an owned mock pipe, never real Discord."""
from pathlib import Path
import ctypes as C,struct,os,secrets,subprocess,json
from ctypes import wintypes as W
ROOT=Path(__file__).resolve().parents[1];k=C.WinDLL('kernel32',use_last_error=True)
k.CreateNamedPipeW.argtypes=[W.LPCWSTR,W.DWORD,W.DWORD,W.DWORD,W.DWORD,W.DWORD,W.DWORD,C.c_void_p];k.CreateNamedPipeW.restype=W.HANDLE
k.ConnectNamedPipe.argtypes=[W.HANDLE,C.c_void_p];k.ReadFile.argtypes=[W.HANDLE,C.c_void_p,W.DWORD,C.POINTER(W.DWORD),C.c_void_p];k.WriteFile.argtypes=k.ReadFile.argtypes;k.CloseHandle.argtypes=[W.HANDLE]
name='wrath-presence-test-'+secrets.token_hex(8);h=k.CreateNamedPipeW('\\\\.\\pipe\\'+name,3,0,1,16384,16384,0,None)
if h==W.HANDLE(-1).value:raise C.WinError(C.get_last_error())
def read(n):
 out=b''
 while len(out)<n:
  b=C.create_string_buffer(n-len(out));got=W.DWORD()
  if not k.ReadFile(h,b,len(b),C.byref(got),None) or not got.value:raise C.WinError(C.get_last_error())
  out+=b.raw[:got.value]
 return out
def recv():
 op,n=struct.unpack('<II',read(8));return op,json.loads(read(n))
def send(op,obj):
 b=json.dumps(obj).encode();b=struct.pack('<II',op,len(b))+b;done=W.DWORD();assert k.WriteFile(h,b,len(b),C.byref(done),None) and done.value==len(b)
env=os.environ.copy();env.update(WRATH_DISCORD_APP_ID='123456789012345678',WRATH_DISCORD_TEST_PIPE=name)
p=subprocess.Popen([str(ROOT/'build/RelWithDebInfo/wrath_discord_endpoint.exe')],cwd=ROOT,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
try:
 if not k.ConnectNamedPipe(h,None) and C.get_last_error()!=535:raise C.WinError(C.get_last_error())
 op,hello=recv();assert op==0 and hello=={'v':1,'client_id':'123456789012345678'}
 send(1,{'evt':'READY'});op,activity=recv();assert op==1 and activity['cmd']=='SET_ACTIVITY' and activity['args']['activity']['details']=='Playing Wrath Unleashed'
 send(1,{'cmd':'SET_ACTIVITY','data':{}});send(3,{'ping':'echo'});assert recv()==(4,{'ping':'echo'})
 op,clear=recv();assert clear['args']['activity'] is None
 output=p.communicate(timeout=6)[0].decode();assert p.returncode==0 and 'connected' in output
 result={'handshake':True,'activity':True,'ping_pong':True,'clear_on_exit':True,'real_discord_contacted':False,'passed':True}
 out=ROOT/'verification/2026-10-17/discord-ipc-result.json';out.write_text(json.dumps(result,indent=2));print(json.dumps(result))
finally:
 if p.poll() is None:p.kill();p.wait()
 k.CloseHandle(h)
