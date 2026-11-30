"""Two-PC synchronization coverage across all 27 numbered retail arenas."""
from pathlib import Path
import concurrent.futures, json, os, subprocess, sys
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'diagnostics'/os.environ.get('WRATH_SWEEP_OUTPUT','sync-completion-arenas')
if not OUT.resolve().is_relative_to((ROOT/'diagnostics').resolve()):raise ValueError('Output must stay in diagnostics')
PAIRS=['Elementa,FireGian','LCgod,LOgod','Dragon,ArchDemon','Genie,Djinn','Giantess,Cyclops','Nightmar,OgreMage','Juggerna,SpiritAr','Centaur,Unicorn','DCarch,DOarch']
def run(case):
    i,arena=case
    output=OUT/arena;output.mkdir(parents=True,exist_ok=True)
    env=os.environ.copy();env.update(WRATH_TEST_ATTACK_CYCLE='1',WRATH_TEST_COMBAT_SYNC_AUDIT='1',WRATH_TEST_STEAM_RTT_MS='95',WRATH_TEST_SESSION_TOKEN=f'{0x127000+i:032x}')
    command=[sys.executable,str(ROOT/'tools/test_netlab.py'),'--group','--frames',os.environ.get('WRATH_SWEEP_FRAMES','600'),'--pair',PAIRS[i%len(PAIRS)],'--arena',arena,'--two-human','--live-source','--stable-rng','--combat-stress','--authoritative','--pose-only','--steam-proxy','--output',str(output)]
    with (output/'runner.log').open('w') as log:code=subprocess.call(command,cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT)
    path=output/'comparison.json';result=json.loads(path.read_text()) if path.exists() else {'passed':False,'error':'no comparison'}
    result.update(returncode=code,pair=PAIRS[i%len(PAIRS)],arena=arena)
    result['passed']=result['passed'] and not result.get('hazard_mismatches')
    print(arena,result['passed'],flush=True)
    return result
if __name__=='__main__':
    names=['E_'+p.stem[6:].rsplit('_',1)[0].title()+'_'+p.stem.rsplit('_',1)[1] for p in sorted((ROOT.parent/'OriginalGame/Wrath Unleashed Xbox/pak').glob('res_e_*_[123].pak'))]
    OUT.mkdir(parents=True,exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        results=[]
        for result in pool.map(run,enumerate(names)):
            results.append(result);(OUT/'summary.json').write_text(json.dumps(results,indent=2))
    raise SystemExit(0 if all(x['passed'] for x in results) else 1)
