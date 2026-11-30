"""Compare an isolated MP4 board against the completed four-copy diagnostic."""
from pathlib import Path
import os,sys,time,subprocess,re,json,statistics
ROOT=Path(__file__).resolve().parents[1]
source=(ROOT/'diagnostics'/sys.argv[1]).resolve()
if not source.is_relative_to(ROOT/'diagnostics'):raise ValueError('Diagnostic comparison required')
end=time.monotonic()+480
while not (source/'result.json').exists():
 if time.monotonic()>end:raise RuntimeError('Four-copy test did not finish')
 time.sleep(1)
time.sleep(8)
folder=ROOT/'diagnostics/board-single-performance';folder.mkdir(exist_ok=True);(folder/'stop').unlink(missing_ok=True)
env=os.environ.copy();env.update(WRATH_PROBE_BOARD='1',WRATH_PROBE_LAUNCH_PAGE=str(ROOT/'tests/fixtures/board-benchmark-page.bin'),RECOMP_RENDER_HEIGHT='720',RECOMP_USB_PADS='4')
for key in list(env):
 if key.startswith('WRATH_NET_') or key.startswith('WRATH_TEST_'):env.pop(key)
with (folder/'runner.log').open('w') as log:
 proc=subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
 try:
  time.sleep(65)
  text=(folder/'run.log').read_text(errors='replace')
  rates=lambda text:[float(f)for f,d in re.findall(r'\[FRAME RATE\] ([0-9.]+) FPS, (\d+) draws',text) if int(d)>1000 and float(f)>5]
  single=rates(text)[-25:]
  host=(source/'host/run.log').read_text(errors='replace');board=host.split('[COLLISION TEST]')[0];four=rates(board)[-15:]
  result={'height':720,'board':'War Field MP4','single_samples':single,'four_copy_host_samples':four,'single_median':statistics.median(single) if single else None,'four_copy_median':statistics.median(four) if four else None,'same_pc_only':True,'diagnostic_profiling_enabled':True}
  (folder/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2),flush=True)
 finally:
  (folder/'stop').write_text('stop')
  proc.wait(timeout=15)
