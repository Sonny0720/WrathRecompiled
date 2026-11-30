"""Three real transport endpoints: full/sparse poses, chunking and baseline resets."""
from pathlib import Path
import os,sys,json,secrets,socket,subprocess
ROOT=Path(__file__).resolve().parents[1]
out=ROOT/'diagnostics/combat-pose-protocol';out.mkdir(parents=True,exist_ok=True)
with socket.socket() as reserve:
 reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
common=dict(os.environ,WRATH_NET_PLAYERS='3',WRATH_NET_LAB_PORT=str(port),WRATH_NET_LAB_TOKEN=secrets.token_hex(16),WRATH_NET_LAB_BUILD=secrets.token_hex(32),WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1',WRATH_GROUP_TEST_COMBAT_POSE='1')
processes=[]
try:
 for slot in range(3):
  env=dict(common,WRATH_NET_SLOT=str(slot),WRATH_NET_LAB_ROLE='join' if slot else 'host')
  with (out/f'p{slot}.log').open('wb') as log:
   processes.append(subprocess.Popen([str(ROOT/'build/RelWithDebInfo/wrath_netlab_endpoint.exe')],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
 codes=[p.wait(timeout=45) for p in processes]
 passed=codes==[0,0,0] and all('PASS: full/sparse/chunked/resized combat poses' in (out/f'p{i}.log').read_text(errors='replace') for i in range(3))
 result=dict(exit_codes=codes,passed=passed,players=3,frames=120,max_pose_bytes=68000)
 (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
 sys.exit(0 if passed else 1)
finally:
 for p in processes:
  if p.poll() is None:p.kill();p.wait()
