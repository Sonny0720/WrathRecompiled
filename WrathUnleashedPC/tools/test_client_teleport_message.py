"""Verify teleport completion and authoritative target feedback on host and client."""
from pathlib import Path
import argparse,json,os,subprocess,sys,time,socket,secrets,hashlib,shutil
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--source',required=True);p.add_argument('--output',required=True);p.add_argument('--players',type=int,choices=[3,4],default=3);p.add_argument('--seconds',type=int,default=30);args=p.parse_args()
source=(ROOT/'diagnostics'/args.source).resolve();out=(ROOT/'diagnostics'/args.output).resolve()
assert source.is_relative_to(ROOT/'diagnostics') and out.is_relative_to(ROOT/'diagnostics') and source!=out
if out.exists():raise ValueError('Use a fresh diagnostic output folder')
roles=['host','join'];processes=[]
with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
token=secrets.token_hex(16);build=hashlib.sha256((ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe').read_bytes()).hexdigest()
def text(r):
    p=out/r/'run.log';return p.read_text(errors='replace') if p.exists() else ''
def wait(check,seconds=35):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        if check():return
        if any(proc.poll() is not None for proc in processes):raise RuntimeError('Owned game launch failed; see runner.log')
        time.sleep(.3)
    raise RuntimeError('Timed out waiting for board selection state')
try:
    for r in roles:
        folder=out/r;folder.mkdir(parents=True,exist_ok=True)
        env=os.environ.copy();env.update(WRATH_PROBE_BOARD='1',WRATH_PROBE_LAUNCH_PAGE=str(next((source/r/'SaveData').glob('OnlineTestData-*/relaunch-last.bin'))),WRATH_PROBE_SAVE_SOURCE=str(source/r/'SaveData'),RECOMP_RENDER_HEIGHT='720',WRATH_NET_BOTS=str(sum(1<<i for i in range(2,args.players))),WRATH_NET_BOT_DIFFICULTY='2',WRATH_TEST_BOARD_SOUND='1',WRATH_TEST_HOLD_SLOT='1',WRATH_TEST_TELEPORT_MESSAGE='1',WRATH_TEST_BOARD_MOVES='1',WRATH_TEST_SPELL_KIND='4',WRATH_TEST_SPELL_OWNER='1',WRATH_TEST_TELEPORT_COMPLETE='1',RECOMP_MENU_TRACE='1',RECOMP_BOARD_STATE_TRACE=str(folder/'board.csv'))
        env.update(WRATH_NET_LAB_ROLE="host" if r=="host" else "join",WRATH_NET_SLOT=str(roles.index(r)),WRATH_NET_PLAYERS=str(args.players),RECOMP_USB_PADS=str(args.players),WRATH_NET_LAB_PORT=str(port),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_ADDRESS='127.0.0.1',WRATH_NET_LAB_INPUT='live',WRATH_NET_LAB_STABLE_RNG='1',WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1')
        with (folder/'runner.log').open('w') as log:processes.append(subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
    wait(lambda:all('[NET LAB] session verified' in text(r) for r in roles),120)
    def board_rows(role):
        path=out/role/'board.csv';return path.read_text().splitlines() if path.exists() else []
    wait(lambda:any(len(row.split(','))>2 and row.split(',')[2]=='1' for row in board_rows('host')),90)
    wait(lambda:all('[BOARD TELEPORT] arrival effects committed' in text(r) for r in roles),90)
    time.sleep(2)
    for r in roles:shutil.copy2(out/r/'screen.bmp',out/r/'teleport-complete.bmp')
    import re
    commits={r:re.findall(r'\[ONLINE SPELL\] shared native cast spell=4 caster=(\d+) tile=(\d+)',text(r)) for r in roles}
    rows=[board_rows(r) for r in roles];common=min(map(len,rows));mismatches=sum(a!=b for a,b in zip(*rows))
    states={r:dict(re.findall(r'\[SPELL MESSAGE STATE\] frame=(\d+) matched=1 hash=([0-9A-F]+)',text(r))) for r in roles}
    common_states=set(states['host'])&set(states['join'])
    message_mismatches=sum(states['host'][f]!=states['join'][f] for f in common_states)
    result=dict(board_rows=common,board_mismatches=mismatches,commits=commits,message_samples=len(common_states),message_mismatches=message_mismatches,arrivals={r:text(r).count('[BOARD TELEPORT] arrival effects committed') for r in roles})
    (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result),flush=True)
    assert common>300 and mismatches==0
    assert len(commits['host'])==2 and commits['host']==commits['join'] and all(result['arrivals'].values()), result
    assert len(common_states)>20 and message_mismatches==0
    if os.environ.get('WRATH_TEST_SPELL_ERROR_DRIFT'):
        assert '[SPELL MESSAGE TEST] injected stale client warning' in text('join')
        for r in roles:
            assert re.search(r'\[SPELL MESSAGE STATE\] frame=510 .*text=TEST authoritative target warning',text(r))
            assert re.search(r'\[SPELL MESSAGE STATE\] frame=555 .*text=\n',text(r))
            assert not re.search(r'\[SPELL MESSAGE STATE\].*text=TEST stale client rejection',text(r))
    assert all('[NET LAB] FAILED' not in text(r) and '[CRASH]' not in text(r) for r in roles)
finally:
    for r in roles:(out/r/'stop').write_text('stop')
    for proc in processes:
        try:proc.wait(timeout=12)
        except subprocess.TimeoutExpired:proc.terminate();proc.wait()
