"""Rerun flagged initial variant cases with the current build; retain initial evidence."""
from pathlib import Path
import concurrent.futures,subprocess,sys,json
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'diagnostics'/(sys.argv[1] if len(sys.argv)>1 else 'matrix-flagged-retests')
def run(item):
    index,row=item;out=OUT/f'{index:04d}';out.mkdir(parents=True,exist_ok=True)
    (out/'initial-result.json').write_text(json.dumps(row,indent=2))
    with (out/'runner.log').open('w') as log:
        code=subprocess.call([sys.executable,str(ROOT/'tools/test_character_matchups.py'),'--variants','--case-index',str(index),'--seconds','40','--height','720','--output',str(out)],cwd=ROOT,stdout=log,stderr=subprocess.STDOUT)
    print(index,code,flush=True)
if __name__=='__main__':
    flagged={}
    for report in (ROOT/'diagnostics').glob('matrix-variants-*/results.json'):
        for row in json.loads(report.read_text()):
            if row['status']!='visible_smoke':flagged[int(Path(row['log']).stem)]=dict(row,initial_directory=str(report.parent))
    print('Flagged initial cases',len(flagged),flush=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:list(pool.map(run,sorted(flagged.items())))
