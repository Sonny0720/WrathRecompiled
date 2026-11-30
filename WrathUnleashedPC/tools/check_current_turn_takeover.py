"""Check active-turn bot movement from synchronized board snapshots."""
from pathlib import Path
import json,sys
root=Path(__file__).resolve().parents[1]
folder=(root/'diagnostics'/sys.argv[1]).resolve()
if not folder.is_relative_to(root/'diagnostics'):raise ValueError('Diagnostic folder required')
r=json.loads((folder/'result.json').read_text())
slot=['host','join','join2','join3'].index(r['dropped_guest'])
roles=['host','join','join2','join3'][:r['players']]
roles.remove(r['dropped_guest'])
boards=[(folder/role/'board.csv').read_text().splitlines() for role in roles]
rows=[line.split(',') for line in boards[0]]
start=next(i for i,row in enumerate(rows) if int(row[2])==slot)
end=next(i for i in range(start+1,len(rows)) if int(rows[i][2])!=slot)
changed=rows[start][4:]!=rows[end-1][4:]
logs=[(folder/role/'run.log').read_text(errors='replace') for role in roles]
checks=dict(bot_turn_first_frame=int(rows[start][0]),bot_turn_last_frame=int(rows[end-1][0]),native_ai_continued_current_turn=all('continuing current turn with native planner' in log for log in logs),bot_changed_board_before_turn_ended=changed,remaining_peers_synchronized=all(a==b for a,b in zip(*boards)),no_crash_or_network_failure=all('[CRASH]' not in log and '[NET LAB] FAILED' not in log for log in logs))
checks['passed']=all(value for key,value in checks.items() if key not in ('bot_turn_first_frame','bot_turn_last_frame'))
(folder/'current-turn-validation.json').write_text(json.dumps(checks,indent=2))
print(json.dumps(checks,indent=2));raise SystemExit(not checks['passed'])
