"""Check stale/deleted army slots in an isolated native menu process."""
from pathlib import Path
import ctypes as C,sys,time,re,subprocess,json,os,struct,shutil
from ctypes import wintypes as W
root=Path(__file__).resolve().parents[1];name=sys.argv[1];out=(root/'diagnostics'/name).resolve()
assert out.is_relative_to(root/'diagnostics') and not out.exists();out.mkdir(parents=True)
env=os.environ.copy();env.update(WRATH_SKIP_INTROS='1',RECOMP_MENU_TRACE='1',RECOMP_RENDER_HEIGHT='720')
with (out/'runner.log').open('w') as log:proc=subprocess.Popen([sys.executable,str(root/'tools/probe_menu_scenes.py'),name],cwd=root,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
h=None
try:
    end=time.monotonic()+120
    while time.monotonic()<end:
        log=(out/'run.log').read_text(errors='replace') if (out/'run.log').exists() else ''
        if 'callback=001FABC0' in log:break
        if (out/'pad.txt').exists():
            with (out/'pad.txt').open('a') as f:f.write('start\n')
        time.sleep(1)
    else:raise AssertionError('Title menu not ready')
    sys.argv=[sys.argv[0],name,'0','0','--inspect'];import probe_window_input as p
    pid=W.DWORD();p.u.GetWindowThreadProcessId(p.h,C.byref(pid));k=p.k;h=k.OpenProcess(0x438,False,pid.value)
    k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)];k.WriteProcessMemory.argtypes=k.ReadProcessMemory.argtypes
    offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',log)[-1],16)
    def read(a,n):
        b=C.create_string_buffer(n);got=C.c_size_t();assert k.ReadProcessMemory(h,offset+a,b,n,C.byref(got));return b.raw
    def word(a):return int.from_bytes(read(a,4),'little')
    def write(a,data):
        b=C.create_string_buffer(data);got=C.c_size_t();assert k.WriteProcessMemory(h,offset+a,b,len(data),C.byref(got))
    def click(x,y,flag='--click'):
        subprocess.run([sys.executable,str(root/'tools/probe_window_input.py'),name,str(x),str(y),flag],capture_output=True,check=True);time.sleep(1)
    def string(a):return read(a,64).split(b'\0')[0] if a>=0x10000 else b''
    click(320,190);click(320,367)
    shell=word(0x5AABF0);manager=word(0x5A9BC8);player=word(shell+0xEB8);assert player<4
    entry=manager+0x2C328+player*0x748+0x1E0+0x38
    counts=struct.pack('<10I',4,0,5,0,0,3,0,0,1,0)
    write(entry,b'\0');write(entry+12,counts);write(entry+0x34,struct.pack('<I',2))
    old_name=string(word(entry+4))
    click(80,390)
    # Same record transition as deletion: mark empty, retaining its prior payload.
    write(entry,b'\1')
    before=read(shell+0xE44,0x70)
    click(160,248)
    assert read(shell+0xE44,0x70)==before,'Empty slot replaced current/undo army'
    trace=(out/'run.log').read_text(errors='replace')
    assert '[ARMY LOAD] ignored empty slot' in trace,'Empty record was not exercised'
    shutil.copy2(out/'screen.bmp',out/'empty-slot.bmp')
    write(entry,b'\0');click(160,248)
    assert read(shell+0xE50,40)==counts,'Valid slot no longer loads'
    assert string(word(shell+0xE48))==old_name,'Valid slot name mismatch'
    shutil.copy2(out/'screen.bmp',out/'valid-slot.bmp')
    result=dict(passed=True,empty_preserves_current_and_undo=True,valid_counts_and_name_load=True,name=old_name.decode(errors='replace'))
    (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result),flush=True)
finally:
    if h:k.CloseHandle(h)
    (out/'stop').write_text('stop')
    try:proc.wait(timeout=12)
    except subprocess.TimeoutExpired:proc.terminate();proc.wait()
