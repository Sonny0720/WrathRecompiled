from pathlib import Path
import os,subprocess,time,json,sys
from ctypes import wintypes as W
import ctypes as C
sys.path.insert(0,str(Path('WrathUnleashedPC/tools').resolve()))
from test_character_matchups import k,Extended
root=Path('.').resolve();package=root/'Wrath Unleashed';evidence=root/'WrathUnleashedPC/verification/2026-10-17';evidence.mkdir(parents=True,exist_ok=True)
probe=root/'WrathUnleashedPC/diagnostics/portable-smoke';probe.mkdir(parents=True,exist_ok=True);pad=probe/'pad.txt';pad.write_text('')
env={key:value for key,value in os.environ.items() if not key.startswith(('RECOMP_','WRATH_'))};env.update(WRATH_SKIP_INTROS='1',RECOMP_MENU_TRACE='1',RECOMP_PAD_LIVE=str(pad),RECOMP_AUDIO_VOLUME='0')
job=k.CreateJobObjectW(None,None);limits=Extended();limits.basic.flags=0x2000
if not k.SetInformationJobObject(job,9,C.byref(limits),C.sizeof(limits)):raise C.WinError()
try:
 proc=subprocess.Popen([str(package/'Wrath Unleashed.exe')],cwd='C:/Windows',env=env,creationflags=subprocess.CREATE_NO_WINDOW)
 if not k.AssignProcessToJobObject(job,W.HANDLE(int(proc._handle))):proc.kill();raise C.WinError()
 log=package/'Logs/last-run.log';end=time.monotonic()+100;ready=False
 while time.monotonic()<end and proc.poll() is None:
  time.sleep(2)
  text=log.read_text(errors='replace') if log.exists() else ''
  if 'callback=001FABC0' in text:ready=True;break
  with pad.open('a') as f:f.write('start\n')
 u=C.WinDLL('user32');roots=[];callback=C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM)
 def visit(window,param):
  owner=W.DWORD();name=C.create_unicode_buffer(100);u.GetWindowThreadProcessId(window,C.byref(owner));u.GetClassNameW(window,name,100)
  if owner.value==proc.pid and name.value=='WrathPersistentWindow':roots.append(window)
  return True
 u.EnumWindows(callback(visit),0)
 result={'launch_from_unrelated_directory':True,'main_menu_reached':ready,'persistent_window':len(roots)==1,'crash':'[CRASH]' in text,'log_in_logs_folder':log.exists(),'kernel_log_in_logs_folder':(package/'Logs/xbox_kernel.log').exists(),'exit_before_cleanup':proc.poll()}
 (evidence/'portable-launch-results.json').write_text(json.dumps(result,indent=2));(evidence/'portable-launch.log').write_text(text,encoding='utf-8');print(json.dumps(result,indent=2),flush=True)
 if not ready or result['crash'] or not result['persistent_window']:raise RuntimeError('Portable startup test failed')
finally:
 k.TerminateJobObject(job,777);k.CloseHandle(job)
 if 'proc' in locals():proc.wait(timeout=12)
