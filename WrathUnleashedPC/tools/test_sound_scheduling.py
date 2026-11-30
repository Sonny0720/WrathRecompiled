"""A/B the pending-notification fix under an opt-in delayed sound DPC."""
from pathlib import Path
import subprocess,sys,os,json
ROOT=Path(__file__).resolve().parents[1]
for mode in ['0','1']:
 for attempt in range(4):
  out=ROOT/f'diagnostics/sound-scheduling-{mode}-{attempt}';out.mkdir(exist_ok=True)
  env=os.environ.copy();env.update(WRATH_SOUND_PENDING_FIX=mode,WRATH_SOUND_LIFETIME_TRACE='1',WRATH_BAD_CALL_TRACE='1',RECOMP_DPC_DELAY_VA='0x4647A4',RECOMP_DPC_DELAY_MS='50')
  with (out/'runner.log').open('w') as log:
   subprocess.run([sys.executable,str(ROOT/'tools/test_character_matchups.py'),'--variants','--case-index','48','--seconds','30','--output',str(out)],cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT)
  report=out/'results.json';print('fix',mode,'attempt',attempt,json.loads(report.read_text())[0]['status'] if report.exists() else 'runner failed',flush=True)
