"""Read-only native menu metadata from the original XBE."""
from pathlib import Path
import struct,sys,re
p=Path(__file__).resolve().parents[2]/'OriginalGame/Wrath Unleashed Xbox/default.xbe'
b=p.read_bytes();u=lambda o:struct.unpack_from('<I',b,o)[0]
base=u(0x104);sections=[]
for i in range(u(0x11c)):
 o=u(0x120)-base+i*56;sections.append((u(o+4),u(o+12),u(o+16)))
def raw(va,n=4):
 for v,o,s in sections:
  if v<=va<v+s:return b[o+va-v:o+va-v+n]
 raise ValueError(hex(va))
if len(sys.argv)>1 and sys.argv[1]=='--hud-variants':
 data=(p.parent/'pak/res_strat_m_mapa_mp3.pak').read_bytes()
 for realm in ['lo','lc','do','dc']:
  names=sorted(set(m.group().decode().lower() for m in re.finditer(rb'c_128_[A-Za-z0-9_]+_v[0-9]+',data) if m.group().decode().lower().startswith('c_128_'+realm+'_')))
  print(realm,len(names),[n for n in names if 'nightmare' in n or 'demigod' in n or 'genie' in n])
elif len(sys.argv)>1 and sys.argv[1]=='--portrait-names':
 for file in [p.parent/'install.dat',*p.parent.glob('pak/*.pak')]:
  data=file.read_bytes()
  names=set(m.group().decode(errors='replace') for m in re.finditer(rb'[A-Za-z0-9_/\\.]{3,100}',data) if b'nightmar' in m.group().lower() or b'archdem' in m.group().lower())
  if names:print(file.name,sorted(names)[:100])
elif len(sys.argv)>1 and sys.argv[1]=='--disasm':
 from capstone import Cs,CS_ARCH_X86,CS_MODE_32
 start,end=(int(x,16) for x in sys.argv[2:4])
 for i in Cs(CS_ARCH_X86,CS_MODE_32).disasm(raw(start,end-start),start):print(f'{i.address:08X} {i.mnemonic} {i.op_str}')
elif len(sys.argv)>1 and sys.argv[1]=='--palette':
 for faction in range(4):
  print(faction,[[round(x*255) for x in struct.unpack('<3f',raw(0x582380+(faction*4+c)*12,12))] for c in range(4)])
elif len(sys.argv)>1 and sys.argv[1]=='--symbols':
 text=p.with_name('xbox_wrath.map').read_text(errors='replace')
 for line in text.splitlines():
  m=re.match(r'\s*([0-9a-fA-F]{4}):([0-9a-fA-F]{8})\s+(\S+)',line)
  if m and any(word.lower() in line.lower() for word in sys.argv[2:]):
   index=int(m[1],16)-1
   if 0<=index<len(sections):print(hex(sections[index][0]+int(m[2],16)),m[3])
elif len(sys.argv)>1:
 for arg in sys.argv[1:]:
  va=int(arg,16);print(hex(va),raw(va,96),[hex(x) for x in struct.unpack('<16I',raw(va,64))])
else:
 for m in re.finditer(rb'[^\x00-\x1f]{0,20}(?:w_color|[Cc]olour|[Cc]olor)[^\x00-\x1f]{0,40}',b):
  for v,o,s in sections:
   if o<=m.start()<o+s:print(hex(v+m.start()-o),m.group())
