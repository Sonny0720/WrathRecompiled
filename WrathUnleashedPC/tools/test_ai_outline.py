"""Replay an owned four-seat board and recover missing client AI outline buffers."""
from pathlib import Path
import argparse,hashlib,json,os,secrets,socket,subprocess,sys,time
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--source',required=True);p.add_argument('--output',required=True);args=p.parse_args()
source=(ROOT/'diagnostics'/args.source).resolve();out=(ROOT/'diagnostics'/args.output).resolve()
assert source.is_relative_to(ROOT/'diagnostics') and out.is_relative_to(ROOT/'diagnostics') and source!=out
if out.exists():raise ValueError('Use a fresh output folder')
roles=['host','join','join2'];processes=[]
with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
token=secrets.token_hex(16);build=hashlib.sha256((ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe').read_bytes()).hexdigest()
def text(r):
    path=out/r/'run.log';return path.read_text(errors='replace') if path.exists() else ''
try:
    for index,role in enumerate(roles):
        folder=out/role;folder.mkdir(parents=True)
        env=dict(os.environ,WRATH_PROBE_BOARD='1',WRATH_PROBE_LAUNCH_PAGE=str(next((source/role/'SaveData').glob('OnlineTestData-*/relaunch-last.bin'))),WRATH_PROBE_SAVE_SOURCE=str(source/role/'SaveData'),RECOMP_RENDER_HEIGHT='720',WRATH_TEST_BOARD_MOVES='1',WRATH_TEST_AI_PRESENTATION='1',WRATH_TEST_AI_RANGE_PREPARE='1',RECOMP_BOARD_STATE_TRACE=str(folder/'board.csv'))
        env.update(WRATH_NET_LAB_ROLE='host' if not index else 'join',WRATH_NET_SLOT=str(index),WRATH_NET_PLAYERS='4',WRATH_NET_BOTS='8',RECOMP_USB_PADS='4',WRATH_NET_LAB_PORT=str(port),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_ADDRESS='127.0.0.1',WRATH_NET_LAB_INPUT='live',WRATH_NET_LAB_STABLE_RNG='1',WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1')
        with (folder/'runner.log').open('w') as log:processes.append(subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
    start=time.monotonic()
    while time.monotonic()-start<180:
        if any(proc.poll() is not None for proc in processes):raise RuntimeError('Owned board process ended early')
        if any('[NET LAB] FAILED' in text(r) or '[ONLINE OUTLINE] invalid' in text(r) for r in roles):raise RuntimeError('Board synchronization failed')
        rows=[(out/r/'board.csv').read_text().splitlines() if (out/r/'board.csv').exists() else [] for r in roles]
        if min(map(len,rows))>=1800:break
        time.sleep(.5)
    else:raise RuntimeError('Board did not reach 1800 frames')
    rows=[(out/r/'board.csv').read_text().splitlines() for r in roles]
    mismatches=sum(any(row!=values[0] for row in values[1:]) for values in zip(*rows));assert not mismatches
    os.environ['WRATH_TEST_AI_OUTPUT']=args.output
    import test_ai_presentation
    test_ai_presentation.verify()
    result=dict(passed=True,board_frames=min(map(len,rows))-1,board_mismatches=mismatches)
    (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result))
finally:
    for role in roles:
        folder=out/role
        if folder.exists():(folder/'stop').write_text('stop')
    for proc in processes:
        try:proc.wait(timeout=12)
        except subprocess.TimeoutExpired:proc.terminate();proc.wait()
