"""Exercise each god's first campaign through its actual menu start action."""
from pathlib import Path
import concurrent.futures,json,os,re,shutil,subprocess,sys,time
from test_character_matchups import visible
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'diagnostics/campaign-four-gods'
def run(item):
    realm,y=item;folder=OUT/realm;folder.mkdir(parents=True,exist_ok=True)
    (folder/'stop').unlink(missing_ok=True)
    for name in ['screen.bmp','overview.bmp','gameplay.bmp','result.json']:(folder/name).unlink(missing_ok=True)
    for path in folder.glob('pad.txt*'):path.unlink()
    env=os.environ.copy();env.update(WRATH_SKIP_INTROS='1',RECOMP_MENU_TRACE='1')
    for name in ['WRATH_PROBE_SAVE_DIR','WRATH_CREATE_UNLOCKED_SAVE']:env.pop(name,None)
    log=(folder/'runner.log').open('w');probe=subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
    def button(command):
        with (folder/'pad.txt').open('a') as stream:stream.write(command+'\n')
    def click(x,y):
        subprocess.run([sys.executable,str(ROOT/'tools/probe_window_input.py'),str(folder),str(x),str(y),'--click'],cwd=ROOT,stdout=log,stderr=log,check=True);time.sleep(1.3)
    def menu(callback):
        deadline=time.monotonic()+20
        while time.monotonic()<deadline:
            if f'callback={callback}' in (folder/'run.log').read_text(errors='replace'):
                time.sleep(2);return
            time.sleep(.3)
        raise RuntimeError(f'Menu {callback} did not open')
    try:
        deadline=time.monotonic()+90
        while not (folder/'screen.bmp').exists() and time.monotonic()<deadline:
            if probe.poll() is not None:raise RuntimeError('Game exited before first frame')
            time.sleep(.5)
        if not (folder/'screen.bmp').exists():raise RuntimeError('No first rendered frame within 90 seconds')
        deadline=time.monotonic()+30
        while 'callback=001FABC0' not in (folder/'run.log').read_text(errors='replace') and time.monotonic()<deadline:
            button('start');time.sleep(2)
        menu('001FABC0');click(317,185);menu('002264B0');click(317,280);menu('00227650');click(334,y);menu('00222500')
        shutil.copyfile(folder/'screen.bmp',folder/'overview.bmp');click(160,395)
        start=time.monotonic();last_skip=0;shown=False;metrics={}
        while time.monotonic()-start<160:
            text=(folder/'run.log').read_text(errors='replace');elapsed=time.monotonic()-start
            live=re.findall(r'\[RELAUNCH\] gameplay live input: ([^\r\n]+)',text)
            if elapsed>15 and elapsed-last_skip>6 and live:
                with Path(live[-1]).open('a') as stream:stream.write('start\n')
                last_skip=elapsed
            shown,metrics=visible(folder/'screen.bmp')
            launch=(folder/'SaveData/relaunch-last.bin')
            page=launch.read_bytes()[1024:].split(b'\0')[0].decode(errors='replace') if launch.exists() else ''
            board=f'packfilename:strat_M_{realm}1_' in page
            if shown and elapsed>45 and board:break
            if probe.poll() is not None:break
            time.sleep(.5)
        text=(folder/'run.log').read_text(errors='replace')
        errors=sorted(set(re.findall(r'(?:Failed to resolve VA 0x[0-9A-F]+|\[CRASH\].*)',text)))
        shutil.copyfile(folder/'screen.bmp',folder/'gameplay.bmp')
        result=dict(realm=realm,visible=shown,board_launch=board,relaunched='[RELAUNCH] preserved' in text,errors=errors,**metrics)
        result['passed']=shown and board and result['relaunched'] and not errors
        (folder/'result.json').write_text(json.dumps(result,indent=2));print(result,flush=True);return result
    finally:
        (folder/'stop').write_text('stop')
        try:probe.wait(timeout=10)
        except subprocess.TimeoutExpired:probe.kill();probe.wait()
        log.close()
def main():
    OUT.mkdir(exist_ok=True)
    items=[('LO',160),('LC',230),('DO',300),('DC',370)]
    if len(sys.argv)>1:items=[item for item in items if item[0] in sys.argv[1:]]
    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:results=list(pool.map(run,items))
    (OUT/'results.json').write_text(json.dumps(results,indent=2))
    return 0 if all(r['passed'] for r in results) else 1
if __name__=='__main__':raise SystemExit(main())
