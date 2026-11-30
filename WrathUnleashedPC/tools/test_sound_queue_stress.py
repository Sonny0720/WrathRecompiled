from pathlib import Path
import subprocess,sys,os
ROOT=Path(__file__).resolve().parents[1]
env=os.environ.copy();env['WRATH_BAD_CALL_TRACE']='1'
for i in range(6):
    prefix=sys.argv[1] if len(sys.argv)>1 else 'sound-queue-stress';out=ROOT/f'diagnostics/{prefix}-{i}';out.mkdir(exist_ok=True)
    with (out/'runner.log').open('w') as log:
        subprocess.run([sys.executable,str(ROOT/'tools/test_character_matchups.py'),'--variants','--pair','ArchDemon,Centaur','--seconds','24','--output',str(out)],env=env,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT)
    print('iteration',i,flush=True)
