"""Replay client selection/camera panning and verify synchronized board state."""
from pathlib import Path
import argparse,json,os,subprocess,sys,time,socket,secrets,hashlib,shutil
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--source',required=True);p.add_argument('--output',required=True);p.add_argument('--players',type=int,choices=[2,3,4],default=3);args=p.parse_args()
source=(ROOT/'diagnostics'/args.source).resolve();out=(ROOT/'diagnostics'/args.output).resolve()
assert source.is_relative_to(ROOT/'diagnostics') and out.is_relative_to(ROOT/'diagnostics') and source!=out
if out.exists():raise ValueError('Use a fresh diagnostic output folder')
roles=['host','join']+['join'+str(i) for i in range(2,args.players)];processes=[]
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
        env=os.environ.copy();env.update(WRATH_PROBE_BOARD='1',WRATH_PROBE_LAUNCH_PAGE=str(next((source/r/'SaveData').glob('OnlineTestData-*/relaunch-last.bin'))),WRATH_PROBE_SAVE_SOURCE=str(source/r/'SaveData'),RECOMP_RENDER_HEIGHT='720',WRATH_TEST_HOLD_SLOT='1',WRATH_TEST_BOARD_MOVES='1',WRATH_TEST_BOARD_SELECTION='1',WRATH_TEST_BOARD_CAMERA_FOLLOW='1',RECOMP_MENU_TRACE='1',RECOMP_BOARD_STATE_TRACE=str(folder/'board.csv'))
        env.update(WRATH_NET_LAB_ROLE="host" if r=="host" else "join",WRATH_NET_SLOT=str(roles.index(r)),WRATH_NET_PLAYERS=str(args.players),RECOMP_USB_PADS=str(args.players),WRATH_NET_LAB_PORT=str(port),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_ADDRESS='127.0.0.1',WRATH_NET_LAB_INPUT='live',WRATH_NET_LAB_STABLE_RNG='1',WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1')
        with (folder/'runner.log').open('w') as log:processes.append(subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
    wait(lambda:all('[NET LAB] session verified' in text(r) for r in roles),120)
    def board_rows(role):
        path=out/role/'board.csv';return path.read_text().splitlines() if path.exists() else []
    wait(lambda:len(board_rows('host'))>1 and int(board_rows('host')[-1].split(',')[2])==1,90)
    with (out/'join/pad.txt').open('a') as f:f.write('a:700\n')
    time.sleep(1)
    with (out/'join/pad.txt').open('a') as f:f.write('a:300\n')
    import re
    wait(lambda:all(re.search(r'\[AI RANGE\] frame=([3-5]\d\d|6[0-4]\d) turn=1 matched=1 visible=[1-9]\d* active=1',text(r)) for r in roles),12)
    with (out/'join/pad.txt').open('a') as f:f.write('lleft:450\na:300\n')
    time.sleep(10)
    for r in roles:
        shutil.copy2(out/r/'screen.bmp',out/r/'client-move.bmp')
    rows={}
    pattern=r'\[BOARD CAMERA FOLLOW\] frame=(\d+) turn=(\d+) target=([-\d.]+),([-\d.]+) controller=([-\d.]+),([-\d.]+)'
    for r in roles:
        rows[r]={int(f):(int(t),float(x),float(z),float(a),float(b)) for f,t,x,z,a,b in re.findall(pattern,text(r))}
    common=sorted(set.intersection(*(set(rows[r]) for r in roles)))
    mismatches=[f for f in common if any(rows[r][f]!=rows['host'][f] for r in roles[1:])]
    moves=re.findall(r'\[BOARD MOVE\] frame=(\d+) unit=(\d+) from=(\d+) to=(\d+)',text('host'))
    boards=[(out/r/'board.csv').read_text().splitlines() for r in roles]
    board_mismatches=sum(any(row!=group[0] for row in group[1:]) for group in zip(*boards))
    assert len(common)>300 and board_mismatches==0
    assert all('[NET LAB] FAILED' not in text(r) and '[CRASH]' not in text(r) for r in roles)
    assert len({rows['host'][f][1:3] for f in common if rows['host'][f][0]==1})>10
    result=dict(passed=True,board_mismatches=board_mismatches,frames=len(common),camera_mismatches=len(mismatches),examples=[(f,rows['host'][f],rows['join'][f]) for f in mismatches[:8]],moves=moves)
    (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result),flush=True)

finally:
    for r in roles:(out/r/'stop').write_text('stop')
    for proc in processes:
        try:proc.wait(timeout=12)
        except subprocess.TimeoutExpired:proc.terminate();proc.wait()
