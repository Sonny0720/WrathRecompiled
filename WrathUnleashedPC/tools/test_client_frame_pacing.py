"""Regression for client frame spacing when TCP batches authoritative frames.
Run normally for old/new comparisons, or --verify-only to recheck saved results.
"""
from pathlib import Path
import json,os,re,statistics,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
labels=('camera-pacing-before','camera-pacing-final')
if '--verify-only' not in sys.argv:
 for i,label in enumerate(labels):
  env=dict(os.environ,WRATH_TEST_FRAME_CADENCE='1')
  env.pop('WRATH_TEST_CLIENT_BURST_PACING',None)
  if i==0:env['WRATH_TEST_CLIENT_BURST_PACING']='1'
  subprocess.run([sys.executable,str(ROOT/'tools/benchmark_net_latency.py'),'--label',label,'--rtt','50','--packet-batch-ms','40','--input-latency','--fast-host','--precise-timer','--seconds','10'],env=env,cwd=ROOT,check=True)
rows=[]
for label in labels:
 folder=ROOT/'diagnostics'/label
 result=json.loads((folder/'result.json').read_text())
 values=[float(ms) for frame,ms in re.findall(r'FRAME_CADENCE frame=(\d+) ms=([\d.]+)',(folder/'p1.log').read_text()) if int(frame)>60]
 assert len(values)>300 and not result['failed'] and result['simulation_fps']>55
 rows.append(dict(samples=len(values),burst_frames=sum(v<5 for v in values),long_frames=sum(v>30 for v in values),spacing_stddev_ms=statistics.pstdev(values),fps=result['simulation_fps'],client_input_ms=result['input_latency_ms']['client_view']['guest']))
before,after=rows
assert before['burst_frames']>50, 'Baseline did not reproduce batched frames'
assert after['burst_frames']==0, after
assert after['spacing_stddev_ms']<before['spacing_stddev_ms']*.5, rows
assert after['client_input_ms']<before['client_input_ms']+35, rows
report=dict(passed=True,before=before,after=after)
(ROOT/'diagnostics/camera-pacing-final/regression.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
