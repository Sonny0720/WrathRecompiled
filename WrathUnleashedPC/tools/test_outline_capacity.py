"""Exercise native outline capture/upload at the reported size and buffer limits."""
from pathlib import Path
import argparse,hashlib,json,os,re,secrets,socket,subprocess,sys,time
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--output',default='outline-capacity-native');p.add_argument('--frames',type=int,default=180);p.add_argument('--steam-proxy',action='store_true');args=p.parse_args()
assert 180<=args.frames<=1200
out=(ROOT/'diagnostics'/args.output).resolve();assert out.is_relative_to(ROOT/'diagnostics')
if out.exists():raise ValueError('Use a fresh diagnostic output folder')
out.mkdir(parents=True)
roles=['host','join'];processes=[]
with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
steam_proxy=None;measured_at=None;measured_first=measured_last=0;measured_seconds=0
token=secrets.token_hex(16);build=hashlib.sha256((ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe').read_bytes()).hexdigest()
def text(role):
    path=out/role/'run.log';return path.read_text(errors='replace') if path.exists() else ''
try:
    if args.steam_proxy:
        from steam_game_proxy import SteamProxy
        steam_proxy=SteamProxy(ROOT,out,port)
    for index,role in enumerate(roles):
        folder=out/role;folder.mkdir(parents=True,exist_ok=True)
        env=dict(os.environ,WRATH_PROBE_BOARD='1',WRATH_TEST_LARGE_OUTLINE='1',WRATH_TEST_AI_RANGE_PREPARE='1',WRATH_TEST_HOLD_SLOT='0',RECOMP_RENDER_HEIGHT='480',RECOMP_BOARD_STATE_TRACE=str(folder/'board.csv'))
        env.update(WRATH_NET_LAB_ROLE='host' if not index else 'join',WRATH_NET_SLOT=str(index),WRATH_NET_PLAYERS='2',RECOMP_USB_PADS='2',WRATH_NET_LAB_PORT=str(steam_proxy.port if steam_proxy and index else port),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_ADDRESS='127.0.0.1',WRATH_NET_LAB_INPUT='live',WRATH_NET_LAB_STABLE_RNG='1',WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1')
        with (folder/'runner.log').open('w') as log:processes.append(subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
    start=time.monotonic()
    while time.monotonic()-start<120:
        if any(proc.poll() is not None for proc in processes):raise RuntimeError('Owned game ended early')
        if any('[NET LAB] FAILED' in text(role) or '[ONLINE OUTLINE] invalid' in text(role) for role in roles):raise RuntimeError('Outline validation failed')
        rows=[(out/r/'board.csv').read_text().splitlines() if (out/r/'board.csv').exists() else [] for r in roles]
        counts=min(map(len,rows))-1
        if measured_at is None and counts>=60:measured_at=time.monotonic();measured_first=counts
        if measured_at is not None:measured_last=counts;measured_seconds=time.monotonic()-measured_at
        if counts>=args.frames:break
        time.sleep(.3)
    else:raise RuntimeError('Timed out waiting for outline test')
    for frame,vertices,indices in [(30,2304,4608),(60,4000,8000)]:
        assert f'[OUTLINE CAPACITY TEST] frame={frame} vertices={vertices} indices={indices} stride=24 guard=1' in text('host')
        assert f'[AI OUTLINE REPAIR] frame={frame} matched=1 vertices={vertices} indices={indices}' in text('join')
    rows=[(out/r/'board.csv').read_text().splitlines() for r in roles]
    mismatches=sum(a!=b for a,b in zip(*rows));assert not mismatches
    result=dict(passed=True,reported_outline=[2304,4608],maximum_outline=[4000,8000],vertex_stride=24,guards_intact=True,board_frames=min(map(len,rows))-1,board_mismatches=mismatches,encrypted_steam_proxy=bool(steam_proxy),simulated_rtt_ms=float(os.environ.get('WRATH_TEST_STEAM_RTT_MS','0')) if steam_proxy else 0,simulation_fps=(measured_last-measured_first)/measured_seconds if measured_seconds else 0)
    (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
finally:
    for role in roles:
        if (out/role).exists():(out/role/'stop').write_text('stop')
    for proc in processes:
        try:proc.wait(timeout=12)
        except subprocess.TimeoutExpired:proc.terminate();proc.wait()

    if steam_proxy:steam_proxy.close()
