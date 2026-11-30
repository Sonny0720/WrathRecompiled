"""Owned, isolated interactive menu diagnostic. Append pad commands to pad.txt."""
from pathlib import Path
import ctypes as C, os, shutil, subprocess, time, sys
from ctypes import wintypes as W
from test_character_matchups import k, Extended
ROOT=Path(__file__).resolve().parents[1]
out=ROOT/'diagnostics'/ (sys.argv[1] if len(sys.argv)>1 else 'menu-scenes-before')
out.mkdir(parents=True,exist_ok=True)
exe_source=Path(os.environ.get('WRATH_PROBE_EXE_SOURCE',str(ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe'))).resolve()
if exe_source!=ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe' and not exe_source.is_relative_to(ROOT/'diagnostics'):raise ValueError('Alternate executable must be an owned diagnostic copy')
shutil.copy2(exe_source,out/'menu-probe.exe')
if os.environ.get('WRATH_STEAM_DISABLE')=='0':
    for companion in ['WrathSteam.exe','steam_api64.dll','steam_appid.txt']:shutil.copy2(exe_source.parent/companion,out/companion)
if (exe_source.parent/'WrathUnleashedPC.pdb').exists():shutil.copy2(exe_source.parent/'WrathUnleashedPC.pdb',out/'WrathUnleashedPC.pdb')
source=Path(os.environ.get('WRATH_PROBE_SAVE_SOURCE',str(ROOT/'SaveData'))).resolve()
if source!=ROOT/'SaveData' and not source.is_relative_to(ROOT/'diagnostics'):raise ValueError('Save source must be normal saves or an owned diagnostic clone')
shutil.copytree(source,out/'SaveData',dirs_exist_ok=True,ignore=shutil.ignore_patterns('Cache-before-*','Partition*.img','OnlineTestData*'))
pad=out/'pad.txt';pad.write_text('')
save_override=os.environ.get('WRATH_PROBE_SAVE_DIR')
if save_override and Path(save_override).resolve()!=ROOT/'SaveDataUnlocked':raise ValueError('Only the independent unlocked save is a supported override')
env=os.environ.copy();env.setdefault('WRATH_STEAM_DISABLE','1');env.update(WRATH_SAVE_DIR=save_override or str(out/'SaveData'),RECOMP_AUDIO_VOLUME='0',RECOMP_RENDER_HEIGHT=env.get('RECOMP_RENDER_HEIGHT','1440'),RECOMP_GPU_WINDOW_DUMP=str(out/'screen.bmp'),RECOMP_PAD_LIVE=str(pad),RECOMP_RENDER_PROFILE='1',RECOMP_WATCHDOG_SECS='920')
job=k.CreateJobObjectW(None,None);limits=Extended();limits.basic.flags=0x2000
if not k.SetInformationJobObject(job,9,C.byref(limits),C.sizeof(limits)):raise C.WinError(C.get_last_error())
try:
    with (out/'run.log').open('wb') as log:
        arguments=[str(out/'menu-probe.exe')]
        if os.environ.get('WRATH_PROBE_BOARD')=='1' or os.environ.get('WRATH_PROBE_DUEL')=='1':
            page=ROOT/('assets/online-duel.bin' if os.environ.get('WRATH_PROBE_DUEL')=='1' else 'assets/online-board.bin')
            if os.environ.get('WRATH_PROBE_LAUNCH_PAGE'):
                page=Path(os.environ['WRATH_PROBE_LAUNCH_PAGE']).resolve()
                if not page.is_relative_to(ROOT/'diagnostics'):raise ValueError('Custom launch page must be an owned diagnostic')
            shutil.copy2(page,out/'launch.bin');arguments+=['--wrath-relaunch',str(out/'launch.bin')]
        proc=subprocess.Popen(arguments,cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
        if not k.AssignProcessToJobObject(job,W.HANDLE(int(proc._handle))):proc.kill();raise C.WinError(C.get_last_error())
        (out/'pid.txt').write_text(str(proc.pid));print('Diagnostic running',proc.pid,flush=True)
        start=time.monotonic()
        while proc.poll() is None and time.monotonic()-start<900 and not (out/'stop').exists():time.sleep(.3)
        if proc.poll() is not None:print('Diagnostic native exit',proc.returncode,flush=True)
finally:k.TerminateJobObject(job,777);k.CloseHandle(job)
