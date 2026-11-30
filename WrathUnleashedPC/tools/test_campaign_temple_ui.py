"""Inspect native temple HUD counters on all four Epothos campaign maps."""
from pathlib import Path
import os,subprocess,sys,time,json,shutil,re
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'diagnostics'/(sys.argv[1] if len(sys.argv)>1 else 'campaign-temples')
OUT.mkdir(exist_ok=True)
base=(ROOT/'tests/fixtures/campaign-epothos.bin').read_bytes()
results=[]
for level,name in enumerate(['Crossing','Elements','Inferno','Armageddon'],1):
 folder=OUT/f'LC{level}';folder.mkdir(exist_ok=True)
 page=base.replace(b'M_LC1_Crossing_SP',f'M_LC{level}_{name}_SP'.encode()).replace(b'w_campaignLevel:0',f'w_campaignLevel:{level-1}'.encode())
 page=page[:4096].ljust(4096,b'\0');launch=OUT/f'LC{level}.bin';launch.write_bytes(page)
 env=os.environ.copy();env.update(WRATH_PROBE_BOARD='1',WRATH_PROBE_LAUNCH_PAGE=str(launch),WRATH_TEMPLE_UI_TRACE='1',RECOMP_RENDER_HEIGHT='720',WRATH_SKIP_INTROS='1')
 log=(folder/'runner.log').open('w')
 p=subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
 try:
  deadline=time.monotonic()+100
  while time.monotonic()<deadline:
   text=(folder/'run.log').read_text(errors='replace') if (folder/'run.log').exists() else ''
   if '[TEMPLE UI]' in text:break
   if p.poll() is not None:break
   time.sleep(1)
  time.sleep(3)
  snapshot=subprocess.run([sys.executable,str(ROOT/'tools/probe_temple_state.py'),str(folder)],cwd=ROOT,capture_output=True,text=True)
  (folder/'temple-state.txt').write_text(snapshot.stdout+snapshot.stderr)
  rows=re.findall(r'\[TEMPLE UI\] object=([0-9A-F]+) mana=(\d+) owned=(\d+) target=(\d+)(?: display-total=(\d+))? state=(\d+)',text)
  result=dict(level=level,map=name,counters=sorted(set(rows)),snapshot_ok=snapshot.returncode==0,crash='[CRASH]' in text)
  results.append(result);print(result,flush=True)
 finally:
  (folder/'stop').write_text('stop')
  try:p.wait(timeout=12)
  except subprocess.TimeoutExpired:p.kill();p.wait()
  log.close()
(OUT/'results.json').write_text(json.dumps(results,indent=2))
