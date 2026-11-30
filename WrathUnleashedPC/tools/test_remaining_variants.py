"""Complete the faction-variant unordered-pair matrix beyond the prior family sweep."""
from pathlib import Path
import concurrent.futures,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
def run(shard):
    out=ROOT/f'diagnostics/matrix-variants-{shard}'
    out.mkdir(parents=True,exist_ok=True)
    with (out/'runner.log').open('w') as log:
        return subprocess.call([sys.executable,str(ROOT/'tools/test_character_matchups.py'),'--variants','--remaining-variants','--shard',str(shard),'--shards','4','--seconds','16','--output',str(out)],stdout=log,stderr=subprocess.STDOUT,cwd=ROOT)
if __name__=='__main__':
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for result in pool.map(run,range(4)):print('shard finished',result,flush=True)
