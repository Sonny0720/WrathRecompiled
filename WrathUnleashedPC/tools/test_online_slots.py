"""Exercise all three real host save commands in an owned online test."""
from pathlib import Path
import sys,time,ctypes as C,json
folder=sys.argv[1];root=Path(__file__).resolve().parents[1];out=root/'diagnostics'/folder
end=time.monotonic()+200
while time.monotonic()<end:
 text=(out/'run.log').read_text(errors='replace') if (out/'run.log').exists() else ''
 if '[NET LAB] session verified' in text and '[FRAME RATE]' in text.split('[NET LAB] session verified')[-1]:break
 time.sleep(.5)
time.sleep(8)
sys.argv=[sys.argv[0],folder,'0','0'];import probe_window_input as p
u=p.u;u.GetAncestor.argtypes=[p.W.HWND,p.W.UINT];u.GetAncestor.restype=p.W.HWND;parent=u.GetAncestor(p.h,2)
paths=[]
for slot in range(1,4):
 path=out/'SaveData/OnlineMatches'/f'slot{slot}.wuon';u.PostMessageW(parent,0x111,1061+slot,0)
 end=time.monotonic()+10
 while time.monotonic()<end and not path.exists():time.sleep(.2)
 assert path.exists(),f'Slot {slot} did not save'
 paths.append(path)
 time.sleep(.5)
assert len({x.resolve() for x in paths})==3
r={'passed':True,'slots':[{'slot':i+1,'size':p.stat().st_size} for i,p in enumerate(paths)]}
(out/'three-slot-result.json').write_text(json.dumps(r,indent=2));print(json.dumps(r,indent=2))
