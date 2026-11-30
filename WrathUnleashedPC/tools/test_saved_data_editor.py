"""Read and click only an owned disposable save-menu diagnostic."""
from pathlib import Path
import ctypes as C,sys,re,time,json,struct,hashlib
from ctypes import wintypes as W
folder=sys.argv[1];stage=sys.argv[2] if len(sys.argv)>2 else 'inventory'
sys.argv=[sys.argv[0],folder,'0','0','--inspect'];import probe_window_input as p
pid=W.DWORD();p.u.GetWindowThreadProcessId(p.h,C.byref(pid));k=p.k;h=k.OpenProcess(0x410,False,pid.value)
k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',(p.folder/'run.log').read_text(errors='replace'))[-1],16)
def data(a,n):
 b=C.create_string_buffer(n);got=C.c_size_t();assert k.ReadProcessMemory(h,offset+a,b,n,C.byref(got)) and got.value==n;return b.raw
def word(a):return int.from_bytes(data(a,4),'little')
def name(a):return data(word(a),64).split(b'\0')[0].decode(errors='replace') if word(a)>=0x10000 else ''
m=word(0x5A9BC8)
def profile(a):
 return dict(name=name(a+4),progress=data(a+8,0x1d8).hex(),armies=[dict(slot=i,empty=data(a+0x1e0+i*0x38,1)[0],name=name(a+0x1e4+i*0x38),layout=data(a+0x1e8+i*0x38,0x30).hex()) for i in range(8)],battles=[data(a+0x540+i*0x34,1)[0] for i in range(8)],campaigns=[data(a+0x3a0+i*0x34,1)[0] for i in range(8)],sessions=[dict(kind=kind,slot=i,valid=data(a+base+i*0x34,1)[0],name=name(a+base+i*0x34+0x10)) for kind,base in [('battle',0x540),('campaign',0x3a0)] for i in range(8)])
def state():
 return dict(stored=[dict(device=d,slot=s,**profile(m+0x14+d*0x1d04+s*0x738)) for d in range(9) for s in range(4) if data(m+0x14+d*0x1d04+s*0x738+0x720,1)[0]],loaded=[dict(player=i,**profile(m+0x2c328+i*0x748)) for i in range(4) if data(m+0x2c328+i*0x748+0x720,1)[0]])
def click(x,y):
 rect=W.RECT();p.u.GetClientRect(p.h,C.byref(rect));scale=min(rect.right/640,rect.bottom/480);xx=int(x*scale+(rect.right-640*scale)/2);yy=int(y*scale+(rect.bottom-480*scale)/2);l=xx|(yy<<16)
 p.u.PostMessageW(p.h,0x200,0,l);time.sleep(.1);p.u.PostMessageW(p.h,0x201,1,l);time.sleep(.16);p.u.PostMessageW(p.h,0x202,0,l);time.sleep(.65)
def text(value):
 for ch in value:p.u.PostMessageW(p.h,0x102,ord(ch),0);time.sleep(.04)
 time.sleep(.2)
def rows():
 out=[]
 for pr in state()['stored']:
  out.append(('profile',pr['name'],pr['name']))
  out += [('army',a['name'],pr['name']) for a in pr['armies'] if not a['empty']]
  out += [(a['kind'],a['name'],pr['name']) for a in pr['sessions'] if a['valid']]
 return out
current_page=0
def select(kind,label,owner=None):
 global current_page
 matches=[i for i,r in enumerate(rows()) if r[:2]==(kind,label) and (owner is None or r[2]==owner)];assert len(matches)==1,(kind,label,owner,rows());index=matches[0];page=index//8
 while current_page<page:click(510,375);current_page+=1
 while current_page>page:click(120,375);current_page-=1
 click(320,137+(index%8)*26)
def edit(kind,label,action,value=None,cancel=False,owner=None):
 select(kind,label,owner)
 if action in ['rename','copy']:
  click(215 if action=='rename' else 418,285)
  if kind=='profile' and action=='copy':text('\b'*20)
  text(value or '')
 click(418 if cancel else 215,375)
 global current_page
 current_page=min(current_page,max(0,(len(rows())-1)//8))
def snapshot(label):
 st=state();(p.folder/(label+'.json')).write_text(json.dumps(st,indent=2));return st
def army(st,label):return next(a for pr in st['loaded'] for a in pr['armies'] if not a['empty'] and a['name']==label)

def profiles():return {x['name']:x for x in state()['stored']}
def snapshot(label):
 st=state();(p.folder/(label+'.json')).write_text(json.dumps(st,indent=2));return st
def files():
 out={}
 for meta in (p.folder/'SaveData/UDATA/4c41000f').glob('*/SaveMeta.xbx'):
  n=meta.read_text(encoding='utf-16').split('Name=')[1].strip();out[n]=(meta.parent/'data.bin').read_bytes()
 return out
try:
 if stage not in ['inventory','signature']:
  click(320,412);click(320,165);current_page=0
 if stage=='copy':
  before=files();snapshot('before-copy');edit('profile','STEVEN','copy','COPYTEST');snapshot('after-copy');after=files()
  assert 'COPYTEST' in profiles(),profiles().keys()
  for key in ['progress','armies','battles','campaigns','sessions']:assert profiles()['COPYTEST'][key]==profiles()['STEVEN'][key],key
  assert after['STEVEN']==before['STEVEN'],'Source file changed'
  print('Complete profile copied, original file unchanged; session flags and names preserved')
 elif stage=='rename':
  before=files();edit('profile','STEVEN','rename','RENAMED');snapshot('after-rename');after=files()
  assert 'RENAMED' in profiles() and 'STEVEN' not in profiles()
  assert profiles()['RENAMED']['battles']==[1,0,0,0,1,0,0,0]
  assert state()['loaded'][0]['name']=='RENAMED';print('Loaded profile with campaigns renamed and remains selected')
 elif stage=='copy_read':
  edit('profile','COPYTEST','rename','COPY2');snapshot('copy-read');print(list(profiles()))
 elif stage=='signature':
  obj=word(m+0x2e054);print(hex(obj),hex(word(obj)),hex(word(word(obj)+0x38)),hex(word(0x4c65bc)));print(data(word(0x4c65bc),16).hex())
 elif stage=='capacity':
  before=state()['loaded'][0]['name'];edit('profile','PROFILE1','copy','FOURTH');assert len(profiles())==4;assert state()['loaded'][0]['name']==before
  unchanged=files();edit('profile','PROFILE1','copy','FIFTH');assert files()==unchanged and len(profiles())==4
  edit('profile','RENAMED','rename','FINAL');assert len(profiles())==4 and state()['loaded'][0]['name']=='FINAL'
  edit('profile','COPYTEST','rename','COPYNEW');assert len(profiles())==4 and state()['loaded'][0]['name']=='FINAL'
  snapshot('capacity-passed');print('Unloaded profile copy/rename passed; fifth rejected without changes; full-capacity rename keeps selection')
 elif stage=='entries':
  owner='COPYNEW';original=profiles()[owner]['armies'][0]['layout'];campaigns=profiles()[owner]['battles']
  edit('army','MAIN','copy','ARMYCOPY',owner=owner);assert next(a for a in profiles()[owner]['armies'] if a['name']=='ARMYCOPY')['layout']==original
  edit('army','ARMYCOPY','rename','ARMYREN',owner=owner);edit('army','ARMYREN','delete',owner=owner);assert not any(a['name']=='ARMYREN' and not a['empty'] for a in profiles()[owner]['armies'])
  edit('battle','SAVE1','copy','GAMECOPY',owner=owner);assert sum(profiles()[owner]['battles'])==3
  full=m+0x10530;source=word(full+0x700);copy=word(full+0x704);assert data(source,0x1838)==data(copy,0x1838),'Copied campaign payload differs'
  payload=data(source,0x1838);assert payload in files()['FINAL'] and payload in files()[owner],'Native campaign payload absent from file'
  edit('battle','GAMECOPY','rename','GAMEREN',owner=owner);assert any(x['name']=='GAMEREN' and x['valid'] for x in profiles()[owner]['sessions'])
  edit('battle','SAVE5','delete',owner=owner);assert profiles()[owner]['battles'][4]==0 and profiles()['FINAL']['battles'][4]==1
  assert state()['loaded'][0]['name']=='FINAL';snapshot('entries-passed');print('Army and campaign copy/rename/delete passed on unloaded profile; copied game payload identical; active profile unchanged')
 elif stage=='back':
  start_log=(p.folder/'run.log').read_text(errors='replace');before=files();select('profile','COPYNEW');click(215,285);text('DONTWRITE');p.u.PostMessageW(p.h,0x100,27,0);time.sleep(.1);p.u.PostMessageW(p.h,0x101,27,0);time.sleep(.7)
  select('profile','COPYNEW');click(418,285);text('DONTWRITE');p.u.PostMessageW(p.h,0x204,2,0);time.sleep(.1);p.u.PostMessageW(p.h,0x205,0,0);time.sleep(.7)
  assert files()==before
  select('profile','COPYNEW');click(418,375);assert files()==before
  time.sleep(1);trace=(p.folder/'run.log').read_text(errors='replace')[len(start_log):];assert trace.count('[SAVE EDIT BACK] open=1 dialog=-1')==2,trace[-3000:];assert '[SAVE EDIT CANCEL] dialog=-1' in trace
  import shutil
  shutil.copy2(p.folder/'screen.bmp',p.folder/'back-cancel.bmp');print('Escape, RMB and Cancel left all saved files unchanged and returned to list')
 elif stage=='edges':
  owner='COPYNEW';before=files()
  edit('profile',owner,'rename','');assert files()==before
  edit('profile',owner,'rename','FINAL');assert files()==before
  edit('battle','SAVE1','rename','GAMEREN',owner=owner);assert files()==before
  edit('army','MAIN','rename','',owner=owner);assert files()==before
  edit('battle','GAMEREN','rename','GAME-REN',owner=owner)
  assert any(x['valid'] and x['name']=='GAME-REN' for x in profiles()[owner]['sessions'])
  for i in range(6):edit('battle','SAVE1','copy','FILL'+str(i),owner=owner)
  assert sum(profiles()[owner]['battles'])==8
  before=files();edit('battle','SAVE1','copy','OVERFLOW',owner=owner);assert files()==before
  edit('battle','FILL5','rename','FULLREN',owner=owner)
  assert any(x['valid'] and x['name']=='FULLREN' for x in profiles()[owner]['sessions'])
  edit('battle','FULLREN','delete',owner=owner);assert sum(profiles()[owner]['battles'])==7
  snapshot('edges-passed');print('Blank/duplicate names rejected; hyphen accepted; eight battle slots enforced; full-slot rename/delete passed')
 elif stage=='campaign':
  active=state()['loaded'][0]['name'];edit('profile','FOURTH','delete')
  before=profiles()['COPYNEW'];edit('profile','COPYNEW','copy','CAMPRO');after=profiles()['CAMPRO']
  for key in ['progress','armies','battles','campaigns','sessions']:assert before[key]==after[key],key
  edit('profile','CAMPRO','rename','CAMNEW');assert state()['loaded'][0]['name']==active
  edit('campaign','SAVE1','copy','C-COPY',owner='CAMNEW')
  full=m+0x10530;assert data(word(full+0x6e0),0x1838)==data(word(full+0x6e4),0x1838)
  edit('campaign','C-COPY','rename','C-REN',owner='CAMNEW')
  edit('campaign','SAVE1','delete',owner='CAMNEW')
  assert profiles()['CAMNEW']['campaigns']==[0,1,0,0,0,0,0,0]
  assert profiles()['COPYNEW']['campaigns']==[1,0,0,0,0,0,0,0]
  snapshot('campaign-passed');print('Full profile copy preserves battle AND campaign data; campaign copy/rename/delete passed with identical payload and unchanged source')
 elif stage=='failure':
  before=files();st=state()
  for kind,label,action,value in [('profile','FINAL','rename','FAIL'),('army','MAIN','rename','FAIL'),('battle','SAVE1','copy','FAIL'),('profile','COPYNEW','delete',None)]:
   edit(kind,label,action,value,owner='FINAL' if kind!='profile' else None);assert files()==before and state()==st
  snapshot('failure-passed');print('Injected write failure: profile/army rename, battle copy and profile deletion preserve files and loaded state')
 elif stage=='delete':
  active=state()['loaded'][0]['name'];other=next(n for n in profiles() if n!=active)
  before=files();edit('profile',other,'delete',cancel=True);assert files()==before
  edit('profile',other,'delete');assert other not in profiles() and state()['loaded'][0]['name']==active
  edit('profile',active,'delete');assert active not in profiles() and not state()['loaded']
  for label in list(profiles()):edit('profile',label,'delete')
  assert not profiles() and not state()['loaded'];snapshot('delete-passed');time.sleep(1)
  import shutil
  shutil.copy2(p.folder/'screen.bmp',p.folder/'empty-menu.bmp');print('Loaded/unloaded profile deletion, cancellation, and empty-list passed')
 elif stage=='inventory':print([(n,x['battles'],[(s['kind'],s['slot'],s['name']) for s in x['sessions'] if s['valid']]) for n,x in profiles().items()]);snapshot('inventory')
finally:k.CloseHandle(h)
