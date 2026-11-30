"""Read temple ownership and victory target from an owned diagnostic window."""
import sys,json
import probe_online_state as state
state.process=state.k.OpenProcess(0x410,False,state.pid.value)
r=state.read
config=r(r(0x5A5FF0)+0x50);manager=r(0x5B3AC8);rule=r(config+0x274)
rows=[]
for i in range(min(r(manager+0x304),256)):
 obj=r(r(manager+0x308)+4*i)
 if r(obj+0x34c) in (2,3):rows.append(dict(object=hex(obj),kind=r(obj+0x34c),owner=r(obj+0x344),visible=r(obj+0x332,1)))
print(json.dumps(dict(rule=hex(rule),rule_words=[r(rule+4*i) for i in range(10)],temples=rows),indent=2))

state.k.CloseHandle(state.process)
