"""Replay an owned online board launch and exercise native dirty-settings prompts."""
from pathlib import Path
import argparse,json,os,subprocess,sys,time,socket,secrets,hashlib,shutil
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--source',required=True);p.add_argument('--output',required=True);args=p.parse_args()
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
    raise RuntimeError('Timed out waiting for pause/settings state')
def action(role,*a):
    result=subprocess.run([sys.executable,str(ROOT/'tools/probe_window_input.py'),str(out/role),*map(str,a)],cwd=ROOT,capture_output=True,text=True)
    if result.returncode:raise RuntimeError(result.stderr)
def state(role):
    result=subprocess.run([sys.executable,str(ROOT/'tools/probe_pause_settings.py'),str(out/role)],cwd=ROOT,capture_output=True,text=True)
    if result.returncode:raise RuntimeError(result.stderr)
    return json.loads(result.stdout)
def pad(command):
    with (out/'host/pad.txt').open('a') as f:f.write(command+'\n')
    time.sleep(1.3)
def snapshot(label):
    states={r:state(r) for r in roles};(out/(label+'.json')).write_text(json.dumps(states,indent=2));print(label,json.dumps(states),flush=True);return states
try:
    for r in roles:
        folder=out/r;folder.mkdir(parents=True,exist_ok=True)
        env=os.environ.copy();env.update(WRATH_PROBE_BOARD='1',WRATH_PROBE_LAUNCH_PAGE=str(next((source/r/'SaveData').glob('OnlineTestData-*/relaunch-last.bin'))),WRATH_PROBE_SAVE_SOURCE=str(source/r/'SaveData'),RECOMP_RENDER_HEIGHT='720',WRATH_TEST_PAUSE_CHOICES='1',WRATH_TEST_HOLD_SLOT='0',WRATH_TEST_PAUSE_SETTINGS_DRIFT='1',RECOMP_MENU_TRACE='1')
        env.update(WRATH_NET_LAB_ROLE=r,WRATH_NET_SLOT=str(roles.index(r)),WRATH_NET_PLAYERS='2',RECOMP_USB_PADS='2',WRATH_NET_LAB_PORT=str(port),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_ADDRESS='127.0.0.1',WRATH_NET_LAB_INPUT='live',WRATH_NET_LAB_STABLE_RNG='1',WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1')
        with (folder/'runner.log').open('w') as log:processes.append(subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
    wait(lambda:all('[NET LAB] session verified' in text(r) for r in roles),120)
    time.sleep(12);pad('start:700');wait(lambda:all('[ONLINE PAUSE UI] rendered on local peer' in text(r) for r in roles))
    action('host',320,266,'--click');time.sleep(3);snapshot('options')
    action('host',320,266,'--click');time.sleep(3);snapshot('video')
    action('host',400,185,'--click');time.sleep(2);pad('a:500');snapshot('changed')
    pad('b:500');time.sleep(3);snapshot('prompt')
    wait(lambda:all('[PAUSE POPUP] vtable=0050E184 choices=2' in text(r) for r in roles))
    for r in roles:shutil.copy2(out/r/'screen.bmp',out/r/'confirmed-prompt.bmp')
    pad('a:500');time.sleep(2);snapshot('cancelled')
    for r in roles:shutil.copy2(out/r/'screen.bmp',out/r/'cancelled.bmp')
    pad('b:500');time.sleep(2);pad('left:500');pad('a:500');time.sleep(2);snapshot('discarded')
    for r in roles:shutil.copy2(out/r/'screen.bmp',out/r/'discarded.bmp')
    pad('b:500');time.sleep(3);pad('b:700')
    wait(lambda:all(state(r)['stage']==0 for r in roles),30)
    final=snapshot('resumed');assert not any('[NET LAB] FAILED:' in text(r) for r in roles)
    (out/'result.json').write_text(json.dumps(dict(passed=True,shared_prompt=True,cancel_and_discard=True,resumed=final),indent=2))
    print('PASS: shared unsaved-settings prompt, cancel, discard and resume',flush=True)
finally:
    for r in roles:(out/r/'stop').write_text('stop')
    for proc in processes:
        try:proc.wait(timeout=12)
        except subprocess.TimeoutExpired:proc.terminate();proc.wait()
