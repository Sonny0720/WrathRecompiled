"""Smoke each converted movie through the same embedded native player."""
from pathlib import Path
import json,subprocess
ROOT=Path(__file__).resolve().parents[1]
out=ROOT/'diagnostics/movie-decoder-check';out.mkdir(exist_ok=True)
rows=[]
for movie in sorted((ROOT/'MoviesPC').glob('*.mp4')):
    log=out/(movie.stem+'.log')
    with log.open('w') as stream:
        result=subprocess.run([str(ROOT/'build/RelWithDebInfo/wrath_movie_regression.exe'),str(movie)],cwd=ROOT,stdout=stream,stderr=stream,timeout=25)
    text=log.read_text()
    rows.append(dict(movie=movie.name,passed=result.returncode==0 and 'started=1' in text and 'result=00000000' in text,log=str(log)))
    print(movie.name,rows[-1]['passed'],flush=True)
(out/'results.json').write_text(json.dumps(rows,indent=2))
raise SystemExit(0 if len(rows)==10 and all(r['passed'] for r in rows) else 1)
