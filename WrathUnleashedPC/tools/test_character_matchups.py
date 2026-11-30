"""Repeatable combat startup/short-play smoke tests, with isolated saves.

Every family pair including mirrors is tested. --variants tests every faction
skin pair too; --ordered also reverses player slots. A pass is not a full-match,
all-attacks, visual-correctness or performance certification.
"""
from pathlib import Path
import argparse, ctypes as C, itertools, json, os, re, shutil, subprocess, time
from ctypes import wintypes as W
import struct

ROOT=Path(__file__).resolve().parents[1]
class Limits(C.Structure):
    _fields_=[('times',C.c_longlong*2),('flags',W.DWORD),('minimum',C.c_size_t),('maximum',C.c_size_t),('active',W.DWORD),('affinity',C.c_size_t),('priority',W.DWORD),('scheduling',W.DWORD)]
class Extended(C.Structure):
    _fields_=[('basic',Limits),('io',C.c_ulonglong*6),('process_memory',C.c_size_t),('job_memory',C.c_size_t),('peak_process',C.c_size_t),('peak_job',C.c_size_t)]
k=C.WinDLL('kernel32',use_last_error=True)
k.CreateJobObjectW.argtypes=[C.c_void_p,W.LPCWSTR];k.CreateJobObjectW.restype=W.HANDLE
k.SetInformationJobObject.argtypes=[W.HANDLE,C.c_int,C.c_void_p,W.DWORD]
k.AssignProcessToJobObject.argtypes=[W.HANDLE,W.HANDLE]
k.TerminateJobObject.argtypes=[W.HANDLE,W.UINT];k.CloseHandle.argtypes=[W.HANDLE]

def roster(variants):
    spellings='ArchDemon Centabra Centaur Cyclops DarkUnic DCarch DCgod Djinn DOarch DOgod Dragon Elementa FireGian Genie Giantess IronGole Juggerna LCarch LCgod LOarch LOgod Nightmar OgreMage SpiritAr Unicorn'.split()
    spell={s.lower():s for s in spellings};groups={}
    for pak in sorted((ROOT.parent/'OriginalGame/Wrath Unleashed Xbox/pak').glob('c_i*.pak')):
        m=re.fullmatch(r'c_i([a-z]+)(?:-([a-z]+)_([a-z]+)-)?\.pak',pak.name)
        if not m: continue
        name='I'+spell[m[1]]
        if m[2]:name+=f'({m[2].upper()}_{spell[m[3]]})'
        groups.setdefault(m[1],[]).append(name)
    if variants:return [n for v in groups.values() for n in v]
    return [sorted(v,key=lambda n:('(LC_' not in n,'(DC_' not in n,n))[0] for v in groups.values()]

def visible(path):
    try:
        b=path.read_bytes()
        if b[:2]!=b'BM' or len(b)<54:return False,{}
        off=struct.unpack_from('<I',b,10)[0];w,h=struct.unpack_from('<ii',b,18);bits=struct.unpack_from('<H',b,28)[0]
        if bits not in (24,32) or w<1 or h==0:return False,{}
        stride=((w*bits+31)//32)*4;h=abs(h);pixels=[]
        if len(b)<off+stride*h:return False,{}
        for y in range(0,h,max(1,h//60)):
            for x in range(0,w,max(1,w//80)):
                at=off+y*stride+x*(bits//8);pixels.append(tuple(b[at:at+3]))
        bright=sum(max(p)>40 for p in pixels)/len(pixels)
        colors=len(set(tuple(x//16 for x in p) for p in pixels))
        return bright>.35 and colors>120, dict(bright_fraction=round(bright,3),colors=colors)
    except (OSError,ValueError):return False,{}

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--case-index',type=int,default=-1);ap.add_argument('--remaining-variants',action='store_true');ap.add_argument('--arena',default='E_Desert_2');ap.add_argument('--capture-audio',action='store_true');ap.add_argument('--height',default='480');ap.add_argument('--pair');ap.add_argument('--mirrors',action='store_true');ap.add_argument('--alternates',action='store_true');ap.add_argument('--variants',action='store_true');ap.add_argument('--ordered',action='store_true')
    ap.add_argument('--shard',type=int,default=0);ap.add_argument('--shards',type=int,default=1);ap.add_argument('--seconds',type=float,default=18);ap.add_argument('--limit',type=int,default=0);ap.add_argument('--output',default='diagnostics/matchups')
    ap.add_argument('--frame-series',action='store_true')
    ap.add_argument('--engine',type=Path,default=ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe')
    args=ap.parse_args();out=(ROOT/args.output).resolve();out.mkdir(parents=True,exist_ok=True)
    engine=out/'matrix-engine.exe';source=args.engine.resolve()
    if not engine.exists() or engine.stat().st_mtime<source.stat().st_mtime:shutil.copy2(source,engine)
    saves=out/'SaveData';shutil.copytree(ROOT/'SaveData',saves,dirs_exist_ok=True,ignore=shutil.ignore_patterns('Cache-before-*','Partition*.img'))
    baseline=(ROOT/'SaveData/Cache/profiles.bin').read_bytes();page=(ROOT/'tests/fixtures/combat-launch.bin').read_bytes()
    arena=args.arena
    if not re.fullmatch(r'E_[A-Za-z]+(?:_[123])?',arena) or not (ROOT.parent/'OriginalGame/Wrath Unleashed Xbox/pak'/('res_'+arena.lower()+'.pak')).exists():raise ValueError('Unknown arena')
    arena_type=arena.split('_')[1];arena_number=arena.split('_')[2] if len(arena.split('_'))>2 else '1'
    page=page.replace(b'E_Desert_2',arena.encode()).replace(b'at;Desert_arena|an;2',f'at;{arena_type}_arena|an;{arena_number}'.encode())
    names=roster(args.variants)
    if args.alternates:names=[n for n in names if n not in roster(False)]
    pairs=list(itertools.product(names,repeat=2) if args.ordered else itertools.combinations_with_replacement(names,2))
    if args.mirrors:pairs=[(n,n) for n in names]
    if args.pair:
        first,second=args.pair.lower().split(",")
        pairs=[p for p in pairs if p[0].split("(")[0].lower()=="i"+first and p[1].split("(")[0].lower()=="i"+second]
    # Put the reported failure first, then sweep all pairs in a stable order.
    pairs.sort(key=lambda p:not ('IGenie' in p[0] and 'IGiantess' in p[1]))
    report=out/'results.json';results=json.loads(report.read_text()) if report.exists() else []
    done={(r['player1'],r['player2']) for r in results};completed=0
    if args.remaining_variants:
        for source in list((ROOT/'diagnostics').glob('matrix-family-*/results.json'))+[ROOT/'diagnostics/matrix-alternate-skins/results.json']:
            if source.exists():done.update((r['player1'],r['player2']) for r in json.loads(source.read_text()))
    (out/'coverage.json').write_text(json.dumps(dict(roster=names,total=len(pairs),variants=args.variants,ordered=args.ordered,arena=arena,scope='startup and short combat smoke; not exhaustive attacks/full matches or complete visual/audio verification'),indent=2))
    for i,(p1,p2) in enumerate(pairs):
        if i%args.shards!=args.shard:continue
        if args.case_index>=0 and i!=args.case_index:continue
        if (p1,p2) in done:continue
        key=f'{i:04d}';launch=out/(key+'-launch.bin');capture=out/(key+'.bmp');log=out/(key+'.log');best=out/(key+'-combat.bmp')
        b=page.replace(b'IUnicorn(LC_Unicorn)',p1.encode()).replace(b'IUnicorn(LO_Unicorn)',p2.encode());launch.write_bytes(b[:4096].ljust(4096,b'\0'))
        (saves/'Cache/profiles.bin').write_bytes(baseline)
        env=os.environ.copy()
        for v in ['RECOMP_PAD_SCRIPT','RECOMP_PAD_LIVE','RECOMP_RENDER_PROFILE','RECOMP_FB_DUMP','RECOMP_WINDOW_PARENT','RECOMP_WINDOW_LAUNCH','RECOMP_PROMPT_TRACE']:env.pop(v,None)
        env.update(WRATH_SAVE_DIR=str(saves),RECOMP_AUDIO_VOLUME='0',RECOMP_RENDER_HEIGHT=args.height,RECOMP_GPU_WINDOW_DUMP=str(capture),RECOMP_WATCHDOG_SECS=str(int(args.seconds+30)))
        if args.capture_audio:env['RECOMP_AUDIO_CAPTURE']=str(out/(key+'.pcm'))
        live=out/(key+'-pad.txt');live.write_text('');env['RECOMP_PAD_LIVE']=str(live)
        job=k.CreateJobObjectW(None,None);limits=Extended();limits.basic.flags=0x2000
        if not job or not k.SetInformationJobObject(job,9,C.byref(limits),C.sizeof(limits)):raise C.WinError(C.get_last_error())
        start=time.monotonic();exit_code=None
        try:
            with log.open('wb') as errors,(out/(key+'.stdout.log')).open('wb') as stdout:
                startup=subprocess.STARTUPINFO();startup.dwFlags=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
                proc=subprocess.Popen([str(engine),'--wrath-relaunch',str(launch)],cwd=ROOT,env=env,stdout=stdout,stderr=errors,startupinfo=startup,creationflags=subprocess.CREATE_NO_WINDOW)
                if not k.AssignProcessToJobObject(job,W.HANDLE(int(proc._handle))):proc.kill();raise C.WinError(C.get_last_error())
                deadline=start+args.seconds+20
                first_visible=None;sent_input=False;frame_saved=0;last_frame=0
                while time.monotonic()<deadline and proc.poll() is None:
                    time.sleep(.3)
                    if args.frame_series and capture.exists() and time.monotonic()-last_frame>=1:
                        try:shutil.copyfile(capture,out/f'{key}-frame-{frame_saved:03d}.bmp');frame_saved+=1;last_frame=time.monotonic()
                        except OSError:pass
                    shown,_=visible(capture)
                    if shown and first_visible is None:first_visible=time.monotonic()
                    if first_visible and not sent_input and not os.environ.get("WRATH_TEST_NO_INPUT") and time.monotonic()-first_visible>=2:
                        live.write_text('lright:1000\na\nx\ny\nb\nrt\na\nx\ny\nlt\na\nx\n');sent_input=True
                    if shown and first_visible and time.monotonic()-first_visible>=2 and not visible(best)[0]:
                        try:shutil.copyfile(capture,best)
                        except OSError:pass
                    if first_visible and time.monotonic()-first_visible>=10 and time.monotonic()-start>=args.seconds:break
                exit_code=proc.poll()
                if exit_code is None and not visible(best)[0] and not visible(capture)[0]:
                    try:
                        from capture_guest_stacks import capture as capture_stacks
                        (out/(key+'-stacks.json')).write_text(json.dumps(capture_stacks(proc.pid),indent=2))
                    except Exception as error:(out/(key+'-stacks-error.txt')).write_text(str(error))
                k.TerminateJobObject(job,777);proc.wait(timeout=5)
        finally:k.CloseHandle(job)
        text=log.read_text(errors='replace');errors=re.findall(r'(?:\[CRASH\].*|\[ICALL\].*(?:Failed|not code).*|.*Access violation.*)',text)
        chosen=best if visible(best)[0] else capture
        shown,metrics=visible(chosen)
        status='error' if errors else 'visible_smoke' if shown else 'needs_review'
        row=dict(arena=arena,player1=p1,player2=p2,status=status,seconds=round(time.monotonic()-start,2),exit_code=exit_code,errors=errors[:12],capture=chosen.name,final_capture=capture.name,completed_relaunch="[RELAUNCH] preserved" in text,log=log.name,**metrics)
        results.append(row);report.write_text(json.dumps(results,indent=2));completed+=1
        print(f'{len(results)}/{len(pairs)} {status}: {p1} / {p2}',flush=True)
        if args.limit and completed>=args.limit:break
    counts={s:sum(r['status']==s for r in results) for s in ['visible_smoke','needs_review','error']}
    print(json.dumps(dict(tested=len(results),total=len(pairs),**counts)),flush=True)
if __name__=='__main__':main()
