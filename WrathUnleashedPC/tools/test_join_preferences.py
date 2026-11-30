"""Exercise real Join controls across process restarts using isolated saves."""
from pathlib import Path
import os,subprocess,sys,time,json
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'diagnostics/build-128/join-preferences';OUT.mkdir(parents=True,exist_ok=True)
PY=sys.executable

def run(tool,*args):
 r=subprocess.run([PY,str(ROOT/'tools'/tool),str(OUT),*map(str,args)],cwd=ROOT,capture_output=True,text=True,timeout=30)
 if r.returncode:raise RuntimeError(r.stdout+r.stderr)
 return r.stdout

def snapshot():
 code="""import sys,runpy,json,ctypes as C
sys.path.insert(0,'tools');sys.argv=['probe_online_panel.py',sys.argv[1]]
n=runpy.run_path('tools/probe_online_panel.py');u=n['u'];h=n['h'];values={}
for i in [109,112,111,115]:
 box=u.GetDlgItem(h,i);row=u.SendMessageW(box,0x147,0,0);text=C.create_unicode_buffer(256);u.SendMessageW(box,0x148,row,C.addressof(text));values[str(i)]=[row,text.value]
print('PREFERENCES='+json.dumps(values))
"""
 r=subprocess.run([PY,'-c',code,str(OUT)],cwd=ROOT,capture_output=True,text=True,check=True,timeout=30)
 return json.loads(r.stdout.split('PREFERENCES=')[-1])

def wait_main():
 end=time.monotonic()+90
 while time.monotonic()<end:
  log=(OUT/'run.log').read_text(errors='replace') if (OUT/'run.log').exists() else ''
  if 'callback=001FABC0' in log:return
  with (OUT/'pad.txt').open('a') as f:f.write('start\n')
  time.sleep(2)
 raise RuntimeError('Title did not open')

def launch():
 for name in ['stop','run.log','screen.bmp']:
  for attempt in range(50):
   try:(OUT/name).unlink(missing_ok=True);break
   except PermissionError:time.sleep(.2)
  else:raise RuntimeError('Previous owned process did not release '+name)
 env=dict(os.environ,WRATH_SKIP_INTROS='1',RECOMP_MENU_TRACE='1',RECOMP_RENDER_HEIGHT='720')
 log=(OUT/'runner.log').open('w');proc=subprocess.Popen([PY,str(ROOT/'tools/probe_menu_scenes.py'),str(OUT)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
 return proc,log

def open_join():
 for attempt in range(10):
  run('probe_window_input.py',400,390,'--click');time.sleep(.7)
  try:return snapshot()
  except subprocess.CalledProcessError:pass
 raise RuntimeError('Join menu did not open')

expected=None;result={}
for phase in ['save','restart','missing-profile','missing-army']:
 if phase.startswith('missing'):
  import configparser
  ini=OUT/'SaveData/online-join.ini';cfg=configparser.ConfigParser();cfg.read(ini)
  cfg['Join']['Choice112']='Deleted profile' if phase=='missing-profile' else expected['112'][1]
  cfg['Join']['Choice111']='Deleted army' if phase=='missing-army' else expected['111'][1]
  with ini.open('w') as f:cfg.write(f)
 proc,log=launch()
 try:
  wait_main();run('seed_online_army_fixture.py',0,'--bots');time.sleep(.5);actual=open_join()
  if phase=='save':
   run('probe_online_panel.py','faction=2','profile=1','army=1','color=3');expected=snapshot()
   assert expected['112'][0]==1 and expected['111'][0]==1
   run('probe_online_panel.py','button=back');time.sleep(1);assert open_join()==expected
   assert (OUT/'SaveData/online-join.ini').exists();result['reopen']=True
  elif phase=='restart':assert actual==expected,(actual,expected);result['restart']=True
  else:assert actual['111'][0]==0,actual;result[phase]=True
 finally:
  (OUT/'stop').write_text('stop');proc.wait(timeout=20);log.close()
result.update(passed=True,choices=expected);(OUT/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
