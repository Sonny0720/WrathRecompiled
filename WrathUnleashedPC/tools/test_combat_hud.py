"""Real host/client HUD regression: authoritative damage, healing and impacts.
The legacy control intentionally lets HUD logic read wrong predicted health.
"""
from pathlib import Path
import argparse,json,os,re,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--existing',default='');p.add_argument('--legacy',action='store_true');args=p.parse_args()
name=args.existing or ('combat-hud-legacy' if args.legacy else 'combat-hud-regression')
folder=(ROOT/'diagnostics'/name).resolve()
if not folder.is_relative_to(ROOT/'diagnostics'):p.error('output must stay in diagnostics')
if not args.existing:
 env=dict(os.environ,WRATH_TEST_COMBAT_HUD_DRIFT='1')
 if args.legacy:env['WRATH_TEST_LEGACY_COMBAT_HUD']='1'
 else:env.pop('WRATH_TEST_LEGACY_COMBAT_HUD',None)
 subprocess.run([sys.executable,str(ROOT/'tools/test_netlab.py'),'--group','--frames','900','--pair','Centaur,Centaur','--two-human','--live-source','--stable-rng','--combat-stress','--authoritative','--pose-only','--output',name],cwd=ROOT,env=env,check=True)
logs=[(folder/role/'run.log').read_text(errors='replace') for role in ['host','join']]
def states(log):
 rows={}
 for row in re.findall(r'\[COMBAT HUD TEST STATE\] ([0-9A-F,]+)',log):
  f,stream,*values=row.split(',');f=int(f)
  if f<=900:rows[f,int(stream)]=values
 return rows
host,client=map(states,logs);common=host.keys()&client.keys()
miss=[key for key in sorted(common) if host[key]!=client[key]]
changes={350:'427C0000',500:'42AE0000',650:'42240000'}
health=all(client.get((frame,2),[])[:2]==[bits,'42FA0000'] for frame,bits in changes.items())
impacts=all(re.search(rf'\[COMBAT IMPACT\] confirmed frame={frame} kind={kind} message=4 owner=64 matched=1',logs[1]) for frame,kind in [(400,1),(401,1),(420,2)])
emitted=re.findall(r'\[COMBAT IMPACT HOST\] frame=(\d+) kind=(\d+) message=(\d+) instance=(\d+)',logs[0])
received=re.findall(r'\[COMBAT IMPACT\] confirmed frame=(\d+) kind=(\d+) message=(\d+) owner=\d+ matched=1 instance=(\d+)',logs[1])
# This fixture owns four events. Other real attack effects and per-frame
# emitter position records are validated separately by test_combat_effect_sync.
fixture={('400','1','4'),('401','1','4'),('402','1','5'),('420','2','4')}
expected=[row for row in emitted if row[:3] in fixture]
actual=[row for row in received if row[:3] in fixture]
instances=bool(len(expected)==4 and expected==actual and expected[0][3]==expected[2][3] and expected[0][3]!=expected[1][3])
if args.existing and 'kind=2 message=4' not in logs[1]:impacts='not tested by older fixture'
passed=len(common)>=1700 and health and ((bool(miss)) if args.legacy else (not miss and impacts is True and instances))
result=dict(passed=passed,legacy_control=args.legacy,hud_rows=len(common),hud_mismatches=len(miss),first_mismatch=miss[:1],authoritative_damage_heal_and_max_health=health,strike_and_block_impacts=impacts,impact_restarts_and_stops_match_host=instances)
(folder/'hud-result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2));sys.exit(0 if passed else 1)
