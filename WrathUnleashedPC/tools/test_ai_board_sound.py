"""Compare strategy sound-set calls during an AI turn on host and client."""
from pathlib import Path
import argparse,json,os,subprocess,sys,time,socket,secrets,hashlib,shutil
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--source',required=True);p.add_argument('--output',required=True);p.add_argument('--players',type=int,choices=[3,4],default=3);p.add_argument('--seconds',type=int,default=30);args=p.parse_args()
source=(ROOT/'diagnostics'/args.source).resolve();out=(ROOT/'diagnostics'/args.output).resolve()
assert source.is_relative_to(ROOT/'diagnostics') and out.is_relative_to(ROOT/'diagnostics') and source!=out
if out.exists():raise ValueError('Use a fresh diagnostic output folder')
roles=['host','join'];processes=[]
with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
proxy=None
if os.environ.get('WRATH_TEST_STEAM_PROXY'):
    out.mkdir(parents=True,exist_ok=True)
    from steam_game_proxy import SteamProxy
    proxy=SteamProxy(ROOT,out,port)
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
        env=os.environ.copy();env.update(WRATH_PROBE_BOARD='1',WRATH_PROBE_LAUNCH_PAGE=str(next((source/r/'SaveData').glob('OnlineTestData-*/relaunch-last.bin'))),WRATH_PROBE_SAVE_SOURCE=str(source/r/'SaveData'),RECOMP_RENDER_HEIGHT='720',WRATH_NET_BOTS=str(sum(1<<i for i in range(2,args.players))),WRATH_NET_BOT_DIFFICULTY='2',WRATH_TEST_BOARD_SOUND='1',WRATH_TEST_BOARD_MOVES='1',RECOMP_MENU_TRACE='1',RECOMP_BOARD_STATE_TRACE=str(folder/'board.csv'))
        env.update(WRATH_NET_LAB_ROLE="host" if r=="host" else "join",WRATH_NET_SLOT=str(roles.index(r)),WRATH_NET_PLAYERS=str(args.players),RECOMP_USB_PADS=str(args.players),WRATH_NET_LAB_PORT=str(proxy.port if proxy and r=="join" else port),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_ADDRESS='127.0.0.1',WRATH_NET_LAB_INPUT='live',WRATH_NET_LAB_STABLE_RNG='1',WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1')
        with (folder/'runner.log').open('w') as log:processes.append(subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
    wait(lambda:all('[NET LAB] session verified' in text(r) for r in roles),120)
    def board_rows(role):
        path=out/role/'board.csv';return path.read_text().splitlines() if path.exists() else []
    wait(lambda:any(len(row.split(','))>2 and row.split(',')[2]=='2' for row in board_rows('host')),90)
    time.sleep(args.seconds)
    import re,collections
    summary={}
    for r in roles:
        events=re.findall(r'\[BOARD SOUND\] frame=(\d+) turn=(\d+) caller=([0-9A-F]+) set=([0-9A-F]+)',text(r))
        summary[r]=dict(collections.Counter(caller+':'+sound for f,t,caller,sound in events if int(t)>=2))
    rows={r:board_rows(r) for r in roles}
    common=min(len(v) for v in rows.values())
    mismatches=sum(a!=b for a,b in zip(rows['host'],rows['join']))
    assert common>300 and mismatches==0, (common,mismatches)
    confirmed={r:re.findall(r'\[BOARD SOUND CONFIRMED\] frame=(\d+) event=(\d+) set=([0-9A-F]+) sample=(\d+)',text(r)) for r in roles}
    final_frame=min(int(rows[r][-1].split(',')[0]) for r in roles)
    confirmed={r:[v for v in confirmed[r] if int(v[0])<=final_frame] for r in roles}
    assert len(confirmed['host'])>=3, 'AI sound path was not exercised'
    assert confirmed['host']==confirmed['join'], confirmed
    assert any(v[2]=='00001358' for v in confirmed['join']), 'Missing selection clicks' 
    assert all('[NET LAB] FAILED' not in text(r) and '[CRASH]' not in text(r) for r in roles)
    camera={r:{int(f):(int(finalized),matrix.strip()) for f,finalized,matrix in re.findall(r'\[CAMERA DRAW\] frame=(\d+) finalized=(\d)([^\n]*)',text(r))} for r in roles}
    camera_frames=sorted(camera['host'].keys()&camera['join'].keys())
    camera_mismatches=[f for f in camera_frames if camera['host'][f]!=camera['join'][f]]
    if os.environ.get('WRATH_TEST_CAMERA_RENDER_AUDIT'):
        assert len(camera_frames)>300 and not camera_mismatches, (len(camera_frames),camera_mismatches[:10])
        assert all(camera[r][f][0]==1 for r in roles for f in camera_frames), 'Camera was corrected after drawing'
        assert len({camera['host'][f][1] for f in camera_frames})>50, 'Camera did not move'
    result=dict(passed=True,board_rows=common,board_mismatches=mismatches,ai_sounds=summary,confirmed_events=confirmed,camera_draw_frames=len(camera_frames),camera_draw_mismatches=camera_mismatches)
    (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result),flush=True)

finally:
    for r in roles:(out/r/'stop').write_text('stop')
    for proc in processes:
        try:proc.wait(timeout=12)
        except subprocess.TimeoutExpired:proc.terminate();proc.wait()

    if proxy:proxy.close()
