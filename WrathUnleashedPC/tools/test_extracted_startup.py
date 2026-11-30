"""Relocated portable startup, stale ZIP timestamps and shader reuse.
Only diagnostic clones are written. GameData hardlinks are read-only inputs;
install.dat is a separate ZIP-round-tripped file with a changed timestamp.
"""
from pathlib import Path
import ctypes as C, os, shutil, subprocess, time, json, hashlib, zipfile,sys
from ctypes import wintypes as W
from test_character_matchups import k, Extended
ROOT=Path(__file__).resolve().parents[1]
out=(ROOT/'diagnostics'/(sys.argv[1] if len(sys.argv)>1 else 'extracted-startup')).resolve()
if not out.is_relative_to(ROOT/'diagnostics'):raise ValueError('Owned diagnostic folder required')
out.mkdir(parents=True,exist_ok=True)
package=ROOT.parent/'Wrath Unleashed'
def link(source,target):
    if Path(source).name.lower()=='install.dat':return shutil.copyfile(source,target)
    os.link(source,target);return target
if not (out/'GameData').exists():shutil.copytree(package/'GameData',out/'GameData',copy_function=link)
shutil.copy2(ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe',out/'Wrath Unleashed.exe')
for name in ['assets','MoviesPC']:
    if not (out/name).exists():shutil.copytree(package/name,out/name,copy_function=os.link)
for name in ['vcruntime140.dll','settings.ini']:
    if (package/name).exists():shutil.copy2(package/name,out/name)
if not (out/'SaveData').exists():shutil.copytree(package/'SaveData',out/'SaveData',ignore=shutil.ignore_patterns('Partition*.img','OnlineTestData*','ShaderCache'))
archive=out/'timestamp-roundtrip.zip'
with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_STORED) as z:z.write(out/'GameData/install.dat','install.dat')
with zipfile.ZipFile(archive) as z:
    with z.open('install.dat') as source,(out/'GameData/install.dat').open('wb') as target:shutil.copyfileobj(source,target)
os.utime(out/'GameData/install.dat',(time.time(),time.time()))
marker=out/'SaveData/Cache/version.dat'
marker.write_bytes(bytes.fromhex('0b0001000000000001000000'))
profile=out/'SaveData/Cache/profiles.bin'
if not profile.exists():shutil.copy2(ROOT/'SaveData/Cache/profiles.bin',profile)
before=hashlib.sha256(profile.read_bytes()).hexdigest()
rows=[]
for run in ['cold','warm']:
    pad=out/'pad.txt';pad.write_text('')
    env={a:b for a,b in os.environ.items() if not a.startswith(('WRATH_','RECOMP_'))}
    env.update(WRATH_SKIP_INTROS='1',RECOMP_MENU_TRACE='1',RECOMP_AUDIO_VOLUME='0',RECOMP_PAD_LIVE=str(pad),RECOMP_GPU_WINDOW_DUMP=str(out/(run+'.bmp')))
    job=k.CreateJobObjectW(None,None);limits=Extended();limits.basic.flags=0x2000
    if not k.SetInformationJobObject(job,9,C.byref(limits),C.sizeof(limits)):raise C.WinError()
    begin=time.monotonic();ready=False;text=''
    try:
        proc=subprocess.Popen([str(out/'Wrath Unleashed.exe')],cwd='C:/Windows',env=env,creationflags=subprocess.CREATE_NO_WINDOW)
        if not k.AssignProcessToJobObject(job,W.HANDLE(int(proc._handle))):proc.kill();raise C.WinError()
        deadline=begin+100
        while time.monotonic()<deadline and proc.poll() is None:
            time.sleep(.25)
            log=out/'Logs/last-run.log';text=log.read_text(errors='replace') if log.exists() else ''
            if 'callback=001FABC0' in text:ready=True;break
            if 'callback=001F5E80' in text:
                with pad.open('a') as f:f.write('start\n')
        time.sleep(1)
        text=(out/'Logs/last-run.log').read_text(errors='replace')
        (out/(run+'.log')).write_text(text,encoding='utf-8')
        rows.append(dict(run=run,main_menu=ready,seconds=round(time.monotonic()-begin,3),disc_error='[DISC ERROR]' in text,crash='[CRASH]' in text,shader_hits=text.count('shader cache hit'),profiles_preserved=before==hashlib.sha256(profile.read_bytes()).hexdigest()))
    finally:
        k.TerminateJobObject(job,777);k.CloseHandle(job);proc.wait(timeout=15)
evidence=ROOT/('verification/2026-10-19/menu-variants' if len(sys.argv)>1 else 'verification/2026-10-18');evidence.mkdir(parents=True,exist_ok=True)
(evidence/'extracted-startup-results.json').write_text(json.dumps(rows,indent=2))
print(json.dumps(rows,indent=2),flush=True)
assert all(r['main_menu'] and r['profiles_preserved'] and not r['disc_error'] and not r['crash'] for r in rows)
assert rows[1]['shader_hits']>=3
