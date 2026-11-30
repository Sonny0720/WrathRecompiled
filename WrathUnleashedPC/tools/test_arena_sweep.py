"""Run each numbered combat arena with isolated saves, frame and pre-volume audio captures."""
from pathlib import Path
import concurrent.futures,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
def run(name):
    out=ROOT/'diagnostics/arena-sweep'/name
    out.mkdir(parents=True,exist_ok=True)
    with (out/'runner.log').open('w') as log:
        code=subprocess.call([sys.executable,str(ROOT/'tools/test_character_matchups.py'),'--pair','Genie,Giantess','--arena',name,'--seconds','26','--height','720','--capture-audio','--output',str(out)],stdout=log,stderr=subprocess.STDOUT,cwd=ROOT)
    print(name,code,flush=True)
def main():
    names=['E_'+p.stem[6:].rsplit('_',1)[0].title()+'_'+p.stem.rsplit('_',1)[1] for p in sorted((ROOT.parent/'OriginalGame/Wrath Unleashed Xbox/pak').glob('res_e_*_[123].pak'))]
    print('Arenas:',len(names),flush=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:list(pool.map(run,names))
if __name__=='__main__':main()
