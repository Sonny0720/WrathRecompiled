"""Real Steam host UI, public discovery and lobby lifetime (one account)."""
from pathlib import Path
import ctypes as C,hashlib,json,os,secrets,subprocess,sys,time
from ctypes import wintypes as W
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'diagnostics/steam-menu';OUT.mkdir(exist_ok=True)
def wait(test,seconds=60):
 end=time.monotonic()+seconds
 while time.monotonic()<end:
  try:
   if test():return
  except (OSError,RuntimeError,subprocess.SubprocessError):pass
  time.sleep(.4)
 raise RuntimeError('Timed out')
def text():
 p=OUT/'host/run.log';return p.read_text(errors='replace') if p.exists() else ''
def action(script,*args):
 r=subprocess.run([sys.executable,str(ROOT/'tools'/script),str(OUT/'host'),*map(str,args)],cwd=ROOT,capture_output=True,text=True,timeout=20)
 if r.returncode:raise RuntimeError(r.stdout+r.stderr)
 return r.stdout
def panel(*args):return action('probe_online_panel.py',*args)
k=C.WinDLL('kernel32',use_last_error=True);k.CreateFileW.argtypes=[W.LPCWSTR,W.DWORD,W.DWORD,W.LPVOID,W.DWORD,W.DWORD,W.HANDLE];k.CreateFileW.restype=W.HANDLE;k.CloseHandle.argtypes=[W.HANDLE]
k.TransactNamedPipe.argtypes=[W.HANDLE,W.LPVOID,W.DWORD,W.LPVOID,W.DWORD,C.POINTER(W.DWORD),W.LPVOID];k.TransactNamedPipe.restype=W.BOOL
k.SetNamedPipeHandleState.argtypes=[W.HANDLE,C.POINTER(W.DWORD),W.LPVOID,W.LPVOID]
def command(value):
 pid=int((OUT/'host/pid.txt').read_text());deadline=time.monotonic()+20
 while True:
  h=k.CreateFileW(fr'\\.\pipe\WrathSteam-{pid}',0xC0000000,0,None,3,0,None)
  if h!=C.c_void_p(-1).value:break
  if time.monotonic()>deadline:raise OSError(C.get_last_error())
  time.sleep(.05)
 try:
  mode=W.DWORD(2);k.SetNamedPipeHandleState(h,C.byref(mode),None,None);request=C.create_string_buffer(value.encode());reply=C.create_string_buffer(65536);n=W.DWORD()
  if not k.TransactNamedPipe(h,request,len(value),reply,65535,C.byref(n),None):raise OSError(C.get_last_error())
  return reply.raw[:n.value].decode()
 finally:k.CloseHandle(h)
folder=OUT/'host';folder.mkdir(exist_ok=True)
for name in ['stop','run.log','screen.bmp','pid.txt','lobby-controls.json']:(folder/name).unlink(missing_ok=True)
env=os.environ.copy();env.update(WRATH_SKIP_INTROS='1',RECOMP_MENU_TRACE='1',RECOMP_RENDER_HEIGHT='720',WRATH_STEAM_DISABLE='0')
log=(OUT/'driver.log').open('wb');p=subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),'steam-menu/host'],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
try:
 wait(lambda:(folder/'screen.bmp').exists(),90)
 end=time.monotonic()+40
 while 'callback=001FABC0' not in text() and time.monotonic()<end:
  with (folder/'pad.txt').open('a') as f:f.write('start\n')
  time.sleep(2)
 wait(lambda:'callback=001FABC0' in text());time.sleep(1)
 action('probe_window_input.py',220,390,'--click');wait(lambda:'HOST ONLINE' in panel(),10)
 panel('steam=1','public=1',f'code={secrets.token_hex(16)}','button=connect');wait(lambda:'Steam room open.' in text(),30)
 panel();controls=json.loads((folder/'lobby-controls.json').read_text());invite=next(v for v in controls if isinstance(v,str) and v.startswith('steam:'))
 h=hashlib.sha256()
 for file in [folder/'menu-probe.exe',ROOT/'assets/online-duel.bin',ROOT/'assets/online-board.bin',folder/'WrathSteam.exe',folder/'steam_api64.dll']:h.update(file.read_bytes())
 build=h.hexdigest();wait(lambda:invite in command('LIST\t'+build),20)
 rejected=command('JOIN\t'+invite[6:]+'\t'+build);assert rejected.startswith('ERR Join from a different Steam account'),rejected
 assert 'You are player 1.' in panel()
 panel('public=0');wait(lambda:invite not in command('LIST\t'+build),20)
 panel('button=destroy');wait(lambda:'Host destroyed.' in panel(),20)
 assert command('PING').startswith('OK')
 panel('steam=0','port=27880',f'code={secrets.token_hex(16)}','button=connect');wait(lambda:'Room open. Waiting for players...' in panel(),20)
 panel('button=destroy');wait(lambda:'Host destroyed.' in panel(),20)
 panel('button=back');time.sleep(1);action('probe_window_input.py',400,390,'--click');wait(lambda:'JOIN ONLINE' in panel(),10)
 assert command('HOST\t27880\t2\t0\t'+build+'\t'+'b'*32+'\tFilter UI test\t1').startswith('OK')
 panel('button=public')
 def rooms():
  panel();return json.loads((folder/'lobby-controls.json').read_text())[-1]['_public_rooms']
 wait(lambda:any('Filter UI test' in row and 'Steam:' in row and '1/2 players' in row for row in rooms()),25)
 panel('filtermap=2');wait(lambda:not rooms(),20)
 panel('filtermap=1');wait(lambda:bool(rooms()),20)
 panel('filterplayers=2');wait(lambda:not rooms(),20)
 panel('filterplayers=1');wait(lambda:bool(rooms()),20)
 panel('filtermap=0','filterplayers=0');wait(lambda:bool(rooms()),20)
 (OUT/'browser-result.json').write_text(json.dumps({'rows':rooms(),'map_filter':True,'player_filter':True,'passed':True},indent=2))
 assert command('LEAVE').startswith('OK')
 print(json.dumps({'steam_host_ui':True,'worldwide_search_found_room':True,'same_account_rejected_without_destroying_host':True,'private_hidden_from_search':True,'host_destroyed_kept_menu':True,'steam_to_direct_without_restart':True,'passed':True}))
finally:
 (folder/'stop').write_text('stop')
 try:p.wait(timeout=10)
 except subprocess.TimeoutExpired:p.kill();p.wait()
 log.close()
