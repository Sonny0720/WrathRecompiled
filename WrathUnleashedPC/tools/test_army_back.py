"""Check Army Builder right-click over controls and background in an isolated game."""
from pathlib import Path
import sys, subprocess, time, re, json
root=Path(__file__).resolve().parents[1]
folder=sys.argv[1]; out=root/'diagnostics'/folder
assert out.resolve().is_relative_to((root/'diagnostics').resolve())
def log(): return (out/'run.log').read_text(errors='replace')
def action(x,y,flag='--click'):
 subprocess.run([sys.executable,str(root/'tools/probe_window_input.py'),folder,str(x),str(y),flag],check=True,capture_output=True)
 time.sleep(.7)
def wait_for(text):
 end=time.monotonic()+30
 while time.monotonic()<end:
  if text in log(): return
  with (out/'pad.txt').open('a') as f:f.write('start\n')
  time.sleep(1)
 raise AssertionError('Missing '+text)
wait_for('callback=001FABC0')
action(320,190)
wait_for('callback=002264B0')
results=[]
for name,x,y in [('player',150,120),('layout',320,275),('load',80,390),('save',320,390),('undo',560,390),('background',620,450)]:
 action(320,367)
 assert 'callback=00204870' in log()
 before=len(log())
 action(x,y,'--right-click')
 action(320,367,'--inspect')
 # Hovering the Wargames Army Builder entry after exiting confirms the
 # parent page, and would fail if Back stayed put or skipped two pages.
 action(320,367,'--hover')
 tail=log()[before:]
 assert tail.count('[ARMY BACK] native page exit')==1,(name,tail[-1000:])
 assert '[MENU HOVER] Army' in tail,(name,tail[-1500:])
 results.append(name)
action(320,367)
before=len(log())
subprocess.run([sys.executable,str(root/'tools/probe_window_input.py'),folder,'150','120','--key','27'],check=True,capture_output=True)
time.sleep(1)
action(320,367,'--hover')
assert '[ARMY BACK] native page exit' in log()[before:]
assert '[MENU HOVER] Army' in log()[before:]
results.append('escape')
(out/'result.json').write_text(json.dumps({'passed':True,'right_click_regions':results},indent=2))
print(results)
