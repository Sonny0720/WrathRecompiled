"""Verify the camera immediately before native view setup, after reconciliation.
Use WRATH_TEST_CAMERA_RENDER_AUDIT=1 with a native board or combat test.
"""
from pathlib import Path
import argparse,json,re
p=argparse.ArgumentParser();p.add_argument('directory',type=Path);a=p.parse_args()
rows={}
for role in ['host','join']:
 text=(a.directory/role/'run.log').read_text(errors='replace')
 rows[role]={int(f):(int(done),matrix.strip()) for f,done,matrix in re.findall(r'\[CAMERA DRAW\] frame=(\d+) finalized=(\d)([^\n]*)',text)}
frames=sorted(rows['host'].keys()&rows['join'].keys())
bad=[f for f in frames if rows['host'][f]!=rows['join'][f]]
late=[f for f in frames if any(rows[r][f][0]!=1 for r in rows)]
moving=len({rows['host'][f][1] for f in frames})
result=dict(frames=len(frames),mismatch_frames=bad,late_correction_frames=late,distinct_camera_transforms=moving)
result['passed']=len(frames)>=300 and moving>50 and not bad and not late
(a.directory/'camera-draw-result.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps(result,indent=2));raise SystemExit(0 if result['passed'] else 1)
