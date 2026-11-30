"""Read completion flags from an isolated native load of the unlocked save."""
from pathlib import Path
import ctypes as C, os, re, shutil, struct, subprocess, time, json, sys
from ctypes import wintypes as W
from test_character_matchups import k, Extended
ROOT=Path(__file__).resolve().parents[1]
out=ROOT/'diagnostics/unlocked-save';out.mkdir(parents=True,exist_ok=True)
source=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else ROOT/'SaveDataUnlocked'
assert source.is_relative_to(ROOT.parent)
if (out/'SaveData').exists():shutil.rmtree(out/'SaveData')
shutil.copytree(source,out/'SaveData',ignore=shutil.ignore_patterns('Partition*.img','ShaderCache','OnlineTestData*'))
exe=out/'save-probe.exe';shutil.copy2(ROOT.parent/'Wrath Unleashed/Wrath Unleashed.exe',exe)
pad=out/'pad.txt';pad.write_text('')
env={key:value for key,value in os.environ.items() if not key.startswith(('WRATH_','RECOMP_'))}
env.update(WRATH_SAVE_DIR=str(out/'SaveData'),WRATH_SKIP_INTROS='1',RECOMP_MENU_TRACE='1',RECOMP_PAD_LIVE=str(pad),RECOMP_AUDIO_VOLUME='0',RECOMP_KERNEL_LOG_PATH=str(out/'kernel.log'))
job=k.CreateJobObjectW(None,None);limits=Extended();limits.basic.flags=0x2000
assert k.SetInformationJobObject(job,9,C.byref(limits),C.sizeof(limits))
try:
 with (out/'run.log').open('wb') as log:
  proc=subprocess.Popen([str(exe)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
  assert k.AssignProcessToJobObject(job,W.HANDLE(int(proc._handle)))
  end=time.monotonic()+100
  while time.monotonic()<end and proc.poll() is None:
   text=(out/'run.log').read_text(errors='replace')
   if 'callback=001FABC0' in text:break
   with pad.open('a') as f:f.write('start\n')
   time.sleep(2)
  assert 'callback=001FABC0' in text,'Main menu did not load'
  offset=int(re.findall(r'Xbox memory mapped. Offset: 0x([0-9a-fA-F]+)',text)[-1],16)
  k.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD];k.OpenProcess.restype=W.HANDLE
  k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
  u=C.WinDLL('user32');u.GetClassNameW.argtypes=[W.HWND,W.LPWSTR,C.c_int];u.GetWindowThreadProcessId.argtypes=[W.HWND,C.POINTER(W.DWORD)]
  k.QueryFullProcessImageNameW.argtypes=[W.HANDLE,W.DWORD,W.LPWSTR,C.POINTER(W.DWORD)]
  found=[];callback=C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM)
  def visit(h,l):
   name=C.create_unicode_buffer(256);u.GetClassNameW(h,name,256)
   if name.value=='XboxRecompFramebuffer':
    pid=W.DWORD();u.GetWindowThreadProcessId(h,C.byref(pid));p=k.OpenProcess(0x1410,False,pid.value)
    path=C.create_unicode_buffer(32768);n=W.DWORD(32768)
    if p and k.QueryFullProcessImageNameW(p,0,path,C.byref(n)) and Path(path.value).resolve()==exe:found.append(p)
    elif p:k.CloseHandle(p)
   return True
  child=callback(visit)
  def top(h,l):visit(h,l);u.EnumChildWindows(h,child,0);return True
  u.EnumWindows(callback(top),0);assert len(found)==1
  process=found[0]
  def read(address,n):
   data=C.create_string_buffer(n);got=C.c_size_t();assert k.ReadProcessMemory(process,address+offset,data,n,C.byref(got));return data.raw
  def word(address):return struct.unpack('<I',read(address,4))[0]
  manager=word(0x5A9BC8);profiles=[]
  for i in range(4):
   p=manager+0x2C328+i*0x748
   if read(p+0x720,1)!=b'\x01':continue
   name=read(word(p+4),64).split(b'\0')[0].decode(errors='replace')
   flags=list(read(p+0x44,16));wins=list(struct.unpack('<4I',read(p+8,16)));uses=list(struct.unpack('<40I',read(p+0x5C,160)));total=word(p+0x1A4)
   profiles.append(dict(name=name,flags=flags,wins=wins,min_use=min(uses),total=total,complete=all(flags) and min(wins)>=100 and min(uses)>=100 and total>=100))
  k.CloseHandle(process)
  print(json.dumps(profiles,indent=2),flush=True)
  (out/'verification.json').write_text(json.dumps(profiles,indent=2))
  assert any(p['complete'] for p in profiles),'No completed profile found'
  if os.environ.get('WRATH_UNLOCK_HOLD'):
   (out/'pid.txt').write_text(str(proc.pid))
   deadline=time.monotonic()+600
   while time.monotonic()<deadline and not (out/'stop').exists():time.sleep(.3)
finally:
 k.TerminateJobObject(job,777);k.CloseHandle(job)
 if 'proc' in locals():proc.wait(timeout=12)
