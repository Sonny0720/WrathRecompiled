"""Owned Steam host with AI fill: native pause Quit must restart the title."""
from pathlib import Path
import os,sys,subprocess,time,json,re
ROOT=Path(__file__).resolve().parents[1]
case=sys.argv[1] if len(sys.argv)>1 else 'steam-pause-quit104'
baseline='--baseline' in sys.argv;combat='--combat' in sys.argv
out=ROOT/'diagnostics'/case;folder=out/'host';folder.mkdir(parents=True,exist_ok=True)
for name in ['stop','run.log','screen.bmp','pid.txt']:(folder/name).unlink(missing_ok=True)
def text():return (folder/'run.log').read_text(errors='replace') if (folder/'run.log').exists() else ''
def wait(test,seconds=90):
 end=time.monotonic()+seconds
 while time.monotonic()<end:
  if test():return
  time.sleep(.4)
 raise RuntimeError('Timed out: '+text()[-500:])
def action(script,*args):
 r=subprocess.run([sys.executable,str(ROOT/'tools'/script),str(folder),*map(str,args)],cwd=ROOT,capture_output=True,text=True,timeout=20)
 if r.returncode:raise RuntimeError(r.stdout+r.stderr)
 return r.stdout
def panel(*args):return action('probe_online_panel.py',*args)
env=os.environ.copy();env.update(WRATH_STEAM_DISABLE='0',WRATH_SKIP_INTROS='1',RECOMP_MENU_TRACE='1',RECOMP_RENDER_HEIGHT='720')
if combat:env['WRATH_TEST_BOARD_COLLISION']='1'
if baseline:env['WRATH_PROBE_EXE_SOURCE']=str(ROOT/'diagnostics/baseline104/WrathUnleashedPC.exe')
with (out/'driver.log').open('w') as log:
 p=subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
 try:
  wait(lambda:(folder/'screen.bmp').exists())
  end=time.monotonic()+50
  while 'callback=001FABC0' not in text() and time.monotonic()<end:
   with (folder/'pad.txt').open('a') as f:f.write('start\n')
   time.sleep(2)
  wait(lambda:'callback=001FABC0' in text());time.sleep(1)
  action('probe_window_input.py',220,390,'--click');wait(lambda:'HOST ONLINE' in panel(),15)
  panel('steam=1','players=2','bots=1','difficulty=2','button=connect');wait(lambda:'Steam room open.' in text(),40)
  panel('button=start');wait(lambda:'[NET LAB] session verified' in text(),180)
  if combat:wait(lambda:text().count('[NET LAB] session verified')>=2,180)
  time.sleep(3)
  callback='001D4A10' if combat else '001EC130';pad=folder/('pad.txt.next.next' if combat else 'pad.txt.next')
  end=time.monotonic()+35
  while ('callback='+callback) not in text() and time.monotonic()<end:
   with pad.open('a') as f:f.write('start:200\n')
   time.sleep(3)
  wait(lambda:('callback='+callback) in text(),2);time.sleep(1)
  controls=re.findall(r'callback='+callback+r' control=[0-9A-F]+ id=Quit selectable=1 hidden=0 xy=(-?\d+),(-?\d+)',text())
  assert controls,'Missing native Quit button'
  x,y=map(int,controls[-1]);action('probe_window_input.py',x,y+5,'--click')
  wait(lambda:'local player chose Quit' in text(),20)
  end=time.monotonic()+25
  while time.monotonic()<end and 'returning to the title screen in the same window' not in text():time.sleep(.4)
  restarted='returning to the title screen in the same window' in text()
  if baseline:assert not restarted,'Baseline did not reproduce black-screen wait'
  else:
   assert restarted,'Quit did not restart title worker'
   wait(lambda:'callback=001F5E80' in text().rsplit('returning to the title screen in the same window',1)[-1],90)
   action('probe_window_input.py',0,0,'--check-no-leave')
  result={'steam_host_pause_quit':True,'black_screen_reproduced':not restarted,'title_restarted':restarted,'baseline':baseline,'combat':combat,'passed':True}
  (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result))
 finally:
  (folder/'stop').write_text('stop')
  try:p.wait(timeout=12)
  except subprocess.TimeoutExpired:p.kill();p.wait()
