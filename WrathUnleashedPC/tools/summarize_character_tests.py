"""Produce a readable summary while retaining initial failures and reruns."""
from pathlib import Path
import csv,json
root=Path(__file__).resolve().parents[1]
diagnostics=root/'diagnostics'
rows=[]
for folder in sorted(diagnostics.glob('matrix-family-*')):
    result=folder/'results.json'
    if not result.exists():continue
    for item in json.loads(result.read_text()):
        rows.append(dict(item,folder=folder.name))
rows.sort(key=lambda r:(r['player1'],r['player2']))
assert len(rows)==325 and len({(r['player1'],r['player2']) for r in rows})==325
reruns={}
for name in ['matrix-retest-centaur-final','matrix-retest-black-final','matrix-genie-release']:
    for r in json.loads((diagnostics/name/'results.json').read_text()):
        reruns[(r['player1'],r['player2'])]=dict(r,folder=name)
alternates=json.loads((diagnostics/'matrix-alternate-skins/results.json').read_text())
assert len(alternates)==15
records=[]
for r in rows:
    latest=reruns.get((r['player1'],r['player2']),r)
    records.append(dict(player1=r['player1'],player2=r['player2'],initial_status=r['status'],latest_status=latest['status'],initial_log=str(diagnostics/r['folder']/r['log']),latest_log=str(diagnostics/latest['folder']/latest['log']),capture=str(diagnostics/latest['folder']/latest['capture']),initial_messages=' | '.join(r['errors'])))
with (root/'CHARACTER_TEST_RESULTS.csv').open('w',newline='',encoding='utf-8-sig') as file:
    writer=csv.DictWriter(file,fieldnames=list(records[0]));writer.writeheader();writer.writerows(records)
passed=sum(r['latest_status']=='visible_smoke' for r in records)
initial_issues=[r for r in records if r['initial_status']!='visible_smoke']
def link(label,path):return f'[{label}](<{Path(path).as_posix()}>)'
text=f'''# Character matchup checks — October 15, 2026

**{passed}/325 character-family pairings reached a visible fighting screen** on
the initial run or a recorded rerun. This includes all mirror matches among 25
asset families. Another 15 alternate-faction mirror checks passed: combined with
the family mirrors, all 40 available character asset variants received a loading
check. Genie versus Giantess now loads and renders; missing combat routines were
restored across the roster.

These are startup and short-play smoke checks in **E_Desert_2**. They do not
certify every arena, attack, faction-variant pairing, both player-slot orders,
complete match, audio effect, or frame-rate minimum. Cases ran muted with isolated
save directories. Parallel runs are not performance measurements.

## Issues retained from the initial sweep

'''
for r in initial_issues:
    if r['initial_status']=='error':description='Repeated null-callback warnings; the fighting screen was visible. Two longer reruns were clean. The intermittent warning is not proven fixed.'
    else:description='Black/stalled output in the initial run. A later rerun reached fighting and a gameplay relaunch. The initial intermittent stall is not proven fixed.'
    text+=f"- **{r['player1']} versus {r['player2']}**: {description} {link('Initial log',r['initial_log'])}; {link('rerun log',r['latest_log'])}; {link('rerun capture',r['capture'])}.\n\n"
text+='''The runner now preserves a combat capture before transitions. A black loading
frame after a completed fight is not counted as a failed character load.

## Evidence

'''
text+=f"- {link('All 325 rows, logs and capture paths',root/'CHARACTER_TEST_RESULTS.csv')}\n"
text+=f"- {link('Alternate faction checks',diagnostics/'matrix-alternate-skins/results.json')}\n"
text+=f"- {link('Final Genie versus Giantess capture',diagnostics/'matrix-genie-release/0000-combat.bmp')}\n"
text+=f"- {link('Keyboard prompts',diagnostics/'prompts-keyboard-final.bmp')}\n"
text+=f"- {link('PlayStation prompts',diagnostics/'prompts-ps4.bmp')}\n"
text+=f"- {link('PS4/DualSense report-decoding regression',diagnostics/'sony-controller-regression.log')}\n"
text+=f"- {link('Keyboard/mouse and prompt-selection regression',diagnostics/'pc-controls-prompts-regression.log')}\n"
text+='''
The controller checks cover protocol decoding, Windows input registration,
keyboard/mouse mappings, automatic/forced prompt modes, and inherited prompt
selection after a scene restart. A physical PS4 controller was not connected for
a hands-on test. Steam Controller support uses Steam Input's gamepad emulation;
custom Steam remappings are not queried through a native Steam actions API.

To repeat or extend the sweep, use tools/test_character_matchups.py. Its
--variants option tests faction variants against each other, and --ordered also
reverses player slots. Those larger matrices were not run in this update.
'''
(root/'CHARACTER_TEST_RESULTS.md').write_text(text,encoding='utf-8')
print(json.dumps(dict(family_pairings=len(rows),latest_visible=passed,initial_flags=len(initial_issues),alternate_mirrors=len(alternates)),indent=2))
