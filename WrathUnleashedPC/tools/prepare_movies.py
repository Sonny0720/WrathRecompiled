"""Convert retail XMV containers to Windows-decodable playback copies."""
from pathlib import Path
import argparse, subprocess, json
ROOT=Path(__file__).resolve().parents[1]
def main():
    parser=argparse.ArgumentParser();parser.add_argument('--ffmpeg',required=True);args=parser.parse_args()
    out=ROOT/'MoviesPC';out.mkdir(exist_ok=True);report=[]
    for movie in sorted((ROOT.parent/'OriginalGame/Wrath Unleashed Xbox/Movies').glob('*.xmv')):
        dest=out/(movie.stem+'.mp4')
        if not dest.exists():
            temporary=dest.with_suffix('.partial.mp4')
            cmd=[args.ffmpeg,'-nostdin','-v','warning','-y','-i',str(movie),'-c:v','libx264','-preset','fast','-crf','16','-pix_fmt','yuv420p','-c:a','aac','-b:a','192k','-movflags','+faststart',str(temporary)]
            with (out/(movie.stem+'.conversion.log')).open('w') as log:subprocess.run(cmd,stdout=log,stderr=log,check=True)
            temporary.replace(dest)
        report.append(dict(original=str(movie),playback=str(dest),bytes=dest.stat().st_size))
        print(movie.name,'ready',flush=True)
    (out/'manifest.json').write_text(json.dumps(report,indent=2))
if __name__=='__main__':main()
