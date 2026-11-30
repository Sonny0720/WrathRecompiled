"""Verify a native online save survives complete process restarts on both peers."""
from pathlib import Path
import sys,json
root=Path(__file__).resolve().parents[1]/'diagnostics';saved=(root/sys.argv[1]).resolve();resumed=(root/sys.argv[2]).resolve()
assert saved.is_relative_to(root) and resumed.is_relative_to(root)
source=(saved/'host/board.csv').read_text().splitlines();target=(resumed/'host/board.csv').read_text().splitlines();other=(resumed/'join/board.csv').read_text().splitlines()
a=next(row for row in source if row.startswith('700,'));b=next(row for row in target if row.startswith('3,'));count=min(len(target),len(other));mismatches=sum(x!=y for x,y in zip(target,other));logs=[(resumed/role/'run.log').read_text(errors='replace') for role in ['host','join']]
result=dict(passed=a.split(',',1)[1]==b.split(',',1)[1] and count>300 and mismatches==0 and all('Online match restored.' in log and '[CRASH]' not in log and '[NET LAB] FAILED' not in log for log in logs),exact_saved_board_restored=a.split(',',1)[1]==b.split(',',1)[1],compared_frames=count-1,mismatches=mismatches,injured_creature_saved=any(int(cell.split(':')[1])<int(cell.split(':')[2]) for cell in a.split(',')[4:]))
(resumed/'resume-validation.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2));raise SystemExit(not result['passed'])
