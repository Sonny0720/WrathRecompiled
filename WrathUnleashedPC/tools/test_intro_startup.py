"""Owned startup with real movies and a cold shader cache; preserves user saves."""
from pathlib import Path
import os,sys,subprocess,time,json,shutil
ROOT=Path(__file__).resolve().parents[1];out=ROOT/'diagnostics/intro106';out.mkdir(exist_ok=True)
seed=ROOT/'diagnostics/intro106-seed';seed.mkdir(exist_ok=True)
if not (seed/'Cache').exists():shutil.copytree(ROOT/'SaveData/Cache',seed/'Cache')
env=dict(os.environ,WRATH_SKIP_INTROS='0',WRATH_STEAM_DISABLE='1',WRATH_PROBE_SAVE_SOURCE=str(seed),RECOMP_MENU_TRACE='1',RECOMP_RENDER_HEIGHT='720')
(out/'stop').unlink(missing_ok=True)
log=(out/'driver.log').open('wb');p=subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(out)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
begin=time.monotonic();last_movie=None;warm=False;ready=False;skips=0
try:
 while time.monotonic()-begin<150:
  time.sleep(.5);path=out/'run.log';text=path.read_text(errors='replace') if path.exists() else ''
  warm|='common shaders prepared during movies' in text
  if '[FMV] embedded start' in text:
   n=text.count('[FMV] embedded end')
   if n>skips:last_movie=time.monotonic();skips=n
   subprocess.run([sys.executable,str(ROOT/'tools/probe_window_input.py'),str(out),'0','0','--skip-movie'],cwd=ROOT,capture_output=True,timeout=10)
  if 'callback=001F5E80' in text:
   with (out/'pad.txt').open('a') as f:f.write('start\n')
  if 'callback=001FABC0' in text:ready=True;break
 result=dict(main_menu=ready,shader_warmup_during_movies=warm,movies_completed=skips,total_seconds=round(time.monotonic()-begin,2),seconds_after_last_movie=round(time.monotonic()-last_movie,2) if last_movie else None)
 (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result));assert ready and warm
finally:
 (out/'stop').write_text('stop')
 try:p.wait(timeout=12)
 except subprocess.TimeoutExpired:p.kill();p.wait()
 log.close()
