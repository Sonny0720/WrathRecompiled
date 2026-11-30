"""Check same-frame spirit commands and all fighter states in a native test run."""
from pathlib import Path
import argparse, collections, json, re
p=argparse.ArgumentParser();p.add_argument('directory',type=Path);args=p.parse_args()
r=json.loads((args.directory/'comparison.json').read_text());n=r['compared_frames']
h=(args.directory/'host/run.log').read_text(errors='replace');c=(args.directory/'join/run.log').read_text(errors='replace')
expected=collections.Counter(tuple(map(int,x)) for x in re.findall(r'\[SPIRIT HOST\] frame=(\d+) event=(\d+) serial=(\d+)',h) if int(x[0])<=n)
actual=collections.Counter(tuple(map(int,x)) for x in re.findall(r'\[SPIRIT SYNC\] frame=(\d+) event=(\d+) serial=(\d+) matched=1',c) if int(x[0])<=n)
missing=list((expected-actual).elements());unexpected=list((actual-expected).elements())
result=dict(frames=n,commands=sum(expected.values()),births=sum(v for k,v in expected.items() if k[1]==1),retirements=sum(v for k,v in expected.items() if k[1]==3),missing=missing,unexpected=unexpected,state_mismatches=r['state_mismatches'],pose_mismatches=r['full_pose_mismatches'])
result['passed']=bool(result['births'] and result['retirements'] and not missing and not unexpected and r['passed'] and not r['hazard_mismatches'])
(args.directory/'spirit-sync-result.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2));raise SystemExit(0 if result['passed'] else 1)
