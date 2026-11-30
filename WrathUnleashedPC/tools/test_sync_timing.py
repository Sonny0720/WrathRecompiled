"""Compare independent copies' frame time series. Does not certify determinism."""
from pathlib import Path
import os,subprocess,sys,time,shutil,json,ctypes as C
from ctypes import wintypes as W
from test_character_matchups import k,Extended
ROOT=Path(__file__).resolve().parents[1]
def main():
    jobs=[];processes=[];handles=[];out=ROOT/'diagnostics/sync-timing';out.mkdir(exist_ok=True)
    try:
        for i in range(2):
            d=out/str(i);d.mkdir(exist_ok=True);shutil.copy2(ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe',d/'sync-probe.exe')
            shutil.copytree(ROOT/'SaveData',d/'SaveData',dirs_exist_ok=True,ignore=shutil.ignore_patterns('Cache-before-*','Partition*.img'))
            page=(ROOT/'tests/fixtures/combat-launch.bin').read_bytes();end=page.find(b'\0',1024)
            page=page[:end]+b' restrictorSeed:12345 '+page[end:];launch=d/'launch.bin';launch.write_bytes(page[:4096])
            env=os.environ.copy();env.update(WRATH_SAVE_DIR=str(d/'SaveData'),RECOMP_AUDIO_VOLUME='0',RECOMP_RENDER_HEIGHT='480',RECOMP_SYNC_TRACE=str(d/'timing.csv'),RECOMP_WATCHDOG_SECS='90')
            for key in ['RECOMP_PAD_LIVE','RECOMP_PAD_SCRIPT','RECOMP_GPU_WINDOW_DUMP','RECOMP_WINDOW_PARENT']:env.pop(key,None)
            log=(d/'run.log').open('wb');handles.append(log)
            job=k.CreateJobObjectW(None,None);limits=Extended();limits.basic.flags=0x2000
            if not k.SetInformationJobObject(job,9,C.byref(limits),C.sizeof(limits)):raise C.WinError(C.get_last_error())
            proc=subprocess.Popen([str(d/'sync-probe.exe'),'--wrath-relaunch',str(launch)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
            if not k.AssignProcessToJobObject(job,W.HANDLE(int(proc._handle))):proc.kill();raise C.WinError(C.get_last_error())
            jobs.append(job);processes.append(proc)
        start=time.monotonic()
        while time.monotonic()-start<75:
            if all((out/str(i)/'timing.csv').exists() and len((out/str(i)/'timing.csv').read_text().splitlines())>200 for i in range(2)):break
            time.sleep(.5)
    finally:
        for job in jobs:k.TerminateJobObject(job,777);k.CloseHandle(job)
        for proc in processes:proc.wait(timeout=5)
        for log in handles:log.close()
    rows=[]
    for i in range(2):
        f=out/str(i)/'timing.csv';rows.append(f.read_text().splitlines()[1:] if f.exists() else [])
    count=min(map(len,rows));different=sum(rows[0][i].split(',')[1]!=rows[1][i].split(',')[1] for i in range(count))
    result=dict(compared_frames=count,different_delta_frames=different,scope='frame delta only; not a gameplay-state checksum or lockstep proof')
    (out/'comparison.json').write_text(json.dumps(result,indent=2));print(result)
if __name__=='__main__':main()
