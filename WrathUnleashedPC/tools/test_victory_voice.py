"""Check Player 1 dialogue requests and decoded audio fingerprints on both online peers."""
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
        env=os.environ.copy();env.update(WRATH_PROBE_BOARD='1',WRATH_PROBE_LAUNCH_PAGE=str(next((source/r/'SaveData').glob('OnlineTestData-*/relaunch-last.bin'))),WRATH_PROBE_SAVE_SOURCE=str(source/r/'SaveData'),RECOMP_RENDER_HEIGHT='720',RECOMP_AUDIO_CAPTURE=str(folder/'audio.pcm'),WRATH_NET_BOTS=str(sum(1<<i for i in range(2,args.players))),WRATH_NET_BOT_DIFFICULTY='2',WRATH_TEST_BOARD_SOUND='1',WRATH_TEST_VICTORY_VOICE='1',WRATH_TEST_VICTORY_VOICE_FIXTURE='1',WRATH_TEST_TEMPLE_VICTORY='1',WRATH_TEST_MATCH_WINNER='0',RECOMP_MENU_TRACE='1',RECOMP_BOARD_STATE_TRACE=str(folder/'board.csv'))
        env.update(WRATH_NET_LAB_ROLE="host" if r=="host" else "join",WRATH_NET_SLOT=str(roles.index(r)),WRATH_NET_PLAYERS=str(args.players),RECOMP_USB_PADS=str(args.players),WRATH_NET_LAB_PORT=str(port),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_ADDRESS='127.0.0.1',WRATH_NET_LAB_INPUT='live',WRATH_NET_LAB_STABLE_RNG='1',WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1')
        with (folder/'runner.log').open('w') as log:processes.append(subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
    wait(lambda:all('[NET LAB] session verified' in text(r) for r in roles),120)
    def board_rows(role):
        path=out/role/'board.csv';return path.read_text().splitlines() if path.exists() else []
    wait(lambda:all('[ONLINE VICTORY] synchronized winner=' in text(r) for r in roles),120)
    time.sleep(18)
    # Fingerprints are of ADPCM block 128, beyond the shared leading silence.
    # This verifies clip identity at that point, not speech recognition or the
    # complete audible output of a real match.
    expected={'280':'80CFE1A4','198':'45C4CDD2','300':'A5558EC2','366':'0746AF5A'}
    results={}
    for role in roles:
        log=text(role);results[role]={}
        for ident,fingerprint in expected.items():
            start=log.find('id='+ident+'\n')
            end=log.find('[VOICE REQUEST]',start+1) if start>=0 else -1
            section=log[start:end if end>=0 else len(log)] if start>=0 else ''
            results[role][ident]=('hash='+fingerprint) in section
    (out/'result.json').write_text(json.dumps({'expected':expected,'peers':results},indent=2))
    if not all(all(items.values()) for items in results.values()):raise RuntimeError('Dialogue identity check failed; see result.json and run.log')
    print('Both peers played the expected turn, Bonus Gallery, near-victory and victory clip fingerprints',flush=True)
finally:
    for r in roles:(out/r/'stop').write_text('stop')
    for proc in processes:
        try:proc.wait(timeout=12)
        except subprocess.TimeoutExpired:proc.terminate();proc.wait()
