"""Validate completed native bot takeover evidence without requiring bot input scripts."""
from pathlib import Path
import json,re,sys
root=Path(__file__).resolve().parents[1]/'diagnostics';folder=(root/sys.argv[1]).resolve()
if not folder.is_relative_to(root):raise ValueError('Diagnostic folder required')
result=json.loads((folder/'result.json').read_text());count=result['players'];dropped=result['dropped_guest'];roles=['host']+['join' if i==1 else f'join{i}' for i in range(1,count)]
logs={r:(folder/r/'run.log').read_text(errors='replace') for r in roles if r!=dropped}
boards=[(folder/r/'board.csv').read_text().splitlines()[1:] for r in logs]
frames=min(map(len,boards));mismatches=sum(any(row!=rows[0] for row in rows[1:]) for rows in zip(*boards))
turns=[int(row.split(',')[2]) for row in boards[0]];slot=roles.index(dropped)
# The host records the native takeover frame through the immediately preceding
# input trace if available; require a bot turn completion and actual unit movement.
ai=all('[ONLINE AI]' in log for log in logs.values());moves=set(map(int,re.findall(r'\[BOARD TEST\] native move player=(\d+)',logs['host'])))
completed=any(a==slot and b!=a for a,b in zip(turns,turns[1:]));seen=set(turns)
check=dict(frames=frames,mismatches=mismatches,turns=sorted(seen),scripted_humans=sorted(moves),native_ai=ai,bot_completed_turn=completed,no_crash_or_network_error=all('[CRASH]' not in log and '[NET LAB] FAILED' not in log for log in logs.values()))
check['passed']=frames>1200 and mismatches==0 and set(range(count)).issubset(seen) and ai and completed and len(moves)>=min(2,count-1) and check['no_crash_or_network_error']
(folder/'takeover-validation.json').write_text(json.dumps(check,indent=2));print(json.dumps(check,indent=2));raise SystemExit(not check['passed'])
