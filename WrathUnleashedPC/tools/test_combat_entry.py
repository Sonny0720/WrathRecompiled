"""Direct-IP native battle entry when only the host receives the trigger."""
from pathlib import Path
import hashlib,json,os,re,secrets,socket,subprocess,sys,time,shutil
ROOT=Path(__file__).resolve().parents[1];out=(ROOT/'diagnostics'/sys.argv[1]).resolve()
if not out.is_relative_to(ROOT/'diagnostics') or out.exists():raise ValueError('Fresh owned diagnostic folder required')
out.mkdir();page=out/'board.bin';shutil.copy2(ROOT/'assets/online-board.bin',page)
with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
token=secrets.token_hex(16);build=hashlib.sha256((ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe').read_bytes()).hexdigest()
roles=['host','join'];processes=[]
def text(r):
    f=out/r/'run.log';return f.read_text(errors='replace') if f.exists() else ''
def wait(test,seconds=90):
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        if test():return
        if any(p.poll() is not None for p in processes):raise RuntimeError('Owned process exited early')
        time.sleep(.1)
    raise RuntimeError('Combat-entry regression timed out')
try:
    for slot,r in enumerate(roles):
        folder=out/r;folder.mkdir();env=os.environ.copy()
        env.update(WRATH_PROBE_BOARD='1',WRATH_PROBE_LAUNCH_PAGE=str(page),RECOMP_RENDER_HEIGHT='720',WRATH_TEST_BOARD_COLLISION='1',WRATH_TEST_BOT_COLLISION='1',WRATH_TEST_BOARD_MOVES='1',WRATH_TEST_HOLD_SLOT='1',WRATH_NET_PLAYERS='2',WRATH_NET_SLOT=str(slot),RECOMP_USB_PADS='2',WRATH_NET_LAB_ROLE=r,WRATH_NET_LAB_ADDRESS='127.0.0.1',WRATH_NET_LAB_PORT=str(port),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_INPUT='live',WRATH_NET_LAB_STABLE_RNG='1',WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1')
        with (folder/'runner.log').open('w') as log:processes.append(subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
    wait(lambda:all('[BOARD BATTLE] shared entry' in text(r) for r in roles))
    entries=[re.findall(r'\[BOARD BATTLE\] shared entry (.+)',text(r)) for r in roles]
    assert entries[0]==entries[1] and len(entries[0])==1,entries
    assert 'entry=1,1 action=6,6 opponent=1,1' in entries[0][0]
    # The guest's fixture deliberately does not invoke entry before frame 610.
    assert '[COLLISION TEST] committing occupied tile' not in text('join')
    for frame in range(8):
        for r in roles:
            f=out/r/'screen.bmp'
            if f.exists():shutil.copy2(f,out/r/f'entry-{frame}.bmp')
        time.sleep(.15)
    # This direct worker exits normally when handing off to the combat loader.
    # The persistent-window lobby fixture separately verifies the replacement.
    wait(lambda:all('[NET LAB] synchronized board/combat reload' in text(r) for r in roles),120)
    assert not any('[NET LAB] FAILED:' in text(r) for r in roles)
    result=dict(passed=True,host_only_trigger=True,shared_entry=entries[0],reload_barrier_reached=True)
    (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result),flush=True)
finally:
    for r in roles:
        if (out/r).exists():(out/r/'stop').write_text('stop')
    for p in processes:
        try:p.wait(timeout=12)
        except subprocess.TimeoutExpired:p.terminate();p.wait()
