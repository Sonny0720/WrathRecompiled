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
 return dict(name=name(a+4),progress=data(a+8,0x1d8).hex(),armies=[dict(slot=i,empty=data(a+0x1e0+i*0x38,1)[0],name=name(a+0x1e4+i*0x38),layout=data(a+0x1e8+i*0x38,0x30).hex()) for i in range(8)],battles=[data(a+0x3a0+i*0x34,1)[0] for i in range(8)],campaigns=[data(a+0x540+i*0x34,1)[0] for i in range(8)])
def state():
 return dict(stored=[dict(device=d,slot=s,**profile(m+0x14+d*0x1d04+s*0x738)) for d in range(9) for s in range(4) if data(m+0x14+d*0x1d04+s*0x738+0x720,1)[0]],loaded=[dict(player=i,**profile(m+0x2c328+i*0x748)) for i in range(4) if data(m+0x2c328+i*0x748+0x720,1)[0]])
def click(x,y):
 rect=W.RECT();p.u.GetClientRect(p.h,C.byref(rect));scale=min(rect.right/640,rect.bottom/480);xx=int(x*scale+(rect.right-640*scale)/2);yy=int(y*scale+(rect.bottom-480*scale)/2);l=xx|(yy<<16)
 p.u.PostMessageW(p.h,0x200,0,l);time.sleep(.1);p.u.PostMessageW(p.h,0x201,1,l);time.sleep(.16);p.u.PostMessageW(p.h,0x202,0,l);time.sleep(.65)
def text(value):
 for ch in value:p.u.PostMessageW(p.h,0x102,ord(ch),0);time.sleep(.04)
 time.sleep(.2)
def rows():
 st=state();out=[]
 for pr in st['stored']:
  out.append(('profile',pr['name']))
  for loaded in st['loaded']:
   if loaded['name']==pr['name']:
    out += [('army',a['name']) for a in loaded['armies'] if not a['empty'] and a['name']];break
 return out
current_page=0
def select(kind,label):
 global current_page
 index=rows().index((kind,label));page=index//8
 while current_page<page:click(510,375);current_page+=1
 while current_page>page:click(120,375);current_page-=1
 click(320,137+(index%8)*26)
def edit(kind,label,action,value=None,cancel=False):
 select(kind,label)
 if action in ['rename','copy']:
  click(215 if action=='rename' else 418,285)
  if kind=='profile' and action=='copy':text('\b'*20)
  text(value or '')
 click(418 if cancel else 215,375)
def snapshot(label):
 st=state();(p.folder/(label+'.json')).write_text(json.dumps(st,indent=2));return st
def army(st,label):return next(a for pr in st['loaded'] for a in pr['armies'] if not a['empty'] and a['name']==label)
try:
 if stage=='inventory':print(json.dumps(snapshot('inventory'),indent=2))
 elif stage=='armies':
  results={};before=snapshot('armies-before');original=army(before,'MAIN')['layout']
  edit('army','MAIN','rename','CANCELLED',True);results['cancel_rename_unchanged']=state()==before
  edit('army','MAIN','rename','');results['blank_name_rejected']=state()==before
  edit('army','MAIN','copy','AUDITCOPY');st=snapshot('army-copied');results['copy_preserves_source_and_layout']=army(st,'MAIN')['layout']==original and army(st,'AUDITCOPY')['layout']==original
  edit('army','AUDITCOPY','rename','AUDITNAME');st=snapshot('army-renamed');results['rename_preserves_layout']=army(st,'AUDITNAME')['layout']==original
  edit('army','AUDITNAME','rename','MAIN');results['duplicate_name_rejected']=state()==st
  edit('army','AUDITNAME','delete',cancel=True);results['cancel_delete_unchanged']=state()==st
  edit('army','AUDITNAME','delete');st=snapshot('army-deleted');results['delete_removes_only_target']=all(a['name']!='AUDITNAME' or a['empty'] for pr in st['loaded'] for a in pr['armies']) and army(st,'MAIN')['layout']==original
  edit('army','MAIN','copy','PERSIST');snapshot('armies-persist')
  (p.folder/'army-results.json').write_text(json.dumps(results,indent=2));print(results);assert all(results.values())
 elif stage=='profiles':
  results={};before=snapshot('profiles-before')
  edit('profile','PROFILE1','rename','UNLOADED');results['unloaded_rename_rejected']=state()==before
  edit('profile','STEVEN','copy','AUDITPRO');st=snapshot('profile-copied');src=next(x for x in before['loaded'] if x['name']=='STEVEN');dst=next((x for x in st['loaded'] if x['name']=='AUDITPRO'),None)
  results['copy_created']=dst is not None and any(x['name']=='STEVEN' for x in st['stored'])
  results['copy_preserves_progress_armies']=dst is not None and all(dst[key]==src[key] for key in ['progress','armies','battles','campaigns'])
  edit('profile','AUDITPRO','rename','AUDITNEW');st=snapshot('profile-renamed');results['rename_created']=any(x['name']=='AUDITNEW' for x in st['stored']) and not any(x['name']=='AUDITPRO' for x in st['stored'])
  (p.folder/'profile-results.json').write_text(json.dumps(results,indent=2));print(results)
 elif stage=='profile_edges':
  results={};before=snapshot('profile-edges-before')
  edit('profile','AUDITNEW','rename','STEVEN');results['duplicate_profile_rejected']=state()==before
  edit('profile','AUDITNEW','rename','');results['blank_profile_rejected']=state()==before
  edit('profile','AUDITNEW','delete',cancel=True);results['cancel_profile_delete_unchanged']=state()==before
  edit('profile','AUDITNEW','copy','FOURTH');st=snapshot('four-profiles');results['fourth_profile_created']=len(st['stored'])==4
  edit('profile','FOURTH','copy','FIFTH');results['full_profile_copy_rejected_without_change']=state()==st
  edit('profile','FOURTH','rename','RENFULL');results['rename_when_full']=any(x['name']=='RENFULL' for x in state()['stored'])
  snapshot('profile-full-after')
  (p.folder/'profile-edge-results.json').write_text(json.dumps(results,indent=2));print(results)
 elif stage=='delete_profiles':
  results={};before=snapshot('delete-before')
  active=before['loaded'][0]['name'];edit('profile',active,'delete');st=snapshot('active-profile-deleted');results['active_profile_removed_and_unloaded']=not st['loaded'] and not any(x['name']==active for x in st['stored'])
  edit('profile','AUDITNEW','delete');st=snapshot('unloaded-profile-deleted');results['unloaded_profile_deleted']=not any(x['name']=='AUDITNEW' for x in st['stored'])
  results['source_profile_preserved']=any(x['name']=='STEVEN' and x['campaigns']==[1,0,0,0,1,0,0,0] for x in st['stored'])
  (p.folder/'profile-delete-results.json').write_text(json.dumps(results,indent=2));print(results)
 elif stage=='army_full':
  results={}
  for i in range(5):edit('army','MAIN','copy','FILL'+str(i))
  st=snapshot('army-full');results['all_eight_slots_filled']=sum(not a['empty'] for a in st['loaded'][0]['armies'])==8
  edit('army','MAIN','copy','OVERFLOW');results['full_army_copy_rejected_without_change']=state()==st
  edit('army','FILL4','rename','FULLREN');st=snapshot('army-full-renamed');results['rename_with_full_army_slots']=any(not a['empty'] and a['name']=='FULLREN' for a in st['loaded'][0]['armies'])
  results['pagination_reached_last_army']=current_page>0
  select('army','FULLREN');click(418,375)
  while current_page>0:click(120,375);current_page-=1
  (p.folder/'army-full-results.json').write_text(json.dumps(results,indent=2));print(results)
 elif stage=='full_profiles_resume':
  results={};st=snapshot('full-profile-before');active=st['loaded'][0]['name'];results['four_profiles_present']=len(st['stored'])==4
  edit('profile',active,'copy','FIFTH');results['full_profile_copy_rejected_without_change']=state()==st
  edit('profile',active,'rename','RENFULL');results['rename_when_full']=any(x['name']=='RENFULL' for x in state()['stored'])
  snapshot('profile-full-after');(p.folder/'profile-full-results.json').write_text(json.dumps(results,indent=2));print(results)
 elif stage=='rename_full_loaded':
  before=snapshot('loaded-full-rename-before');active=before['loaded'][0]['name'];edit('profile',active,'rename','RENFULL');after=snapshot('loaded-full-rename-after');print('Stored:',[x['name'] for x in after['stored']],'Loaded:',[x['name'] for x in after['loaded']])
 elif stage=='back_navigation':
  before=state();select('army','MAIN');click(215,285);text('CANCELME');p.u.PostMessageW(p.h,0x100,27,0);time.sleep(.1);p.u.PostMessageW(p.h,0x101,27,0);time.sleep(1)
  import shutil
  shutil.copy2(p.folder/'screen.bmp',p.folder/'escape-from-rename.bmp');print('Escape leaves records unchanged:',state()==before)
 elif stage=='delete_finish':
  # Prior navigation case left the rename dialog open; test RMB then cancel it.
  p.u.PostMessageW(p.h,0x204,2,0);time.sleep(.15);p.u.PostMessageW(p.h,0x205,0,0);time.sleep(1)
  import shutil
  shutil.copy2(p.folder/'screen.bmp',p.folder/'rmb-from-rename.bmp');click(418,375)
  before=snapshot('delete-final-before');active=before['loaded'][0]['name'];edit('profile',active,'delete');st=snapshot('delete-active-after')
  results={'active_profile_deleted':not any(x['name']==active for x in st['stored']),'active_player_unloaded':not st['loaded']}
  edit('profile','AFOURTH','delete');st=snapshot('delete-unloaded-after');results['unloaded_profile_deleted']=not any(x['name']=='AFOURTH' for x in st['stored']);results['original_profile_reappeared']=any(x['name']=='STEVEN' for x in st['stored'])
  (p.folder/'delete-results.json').write_text(json.dumps(results,indent=2));print(results)
  click(320,412)
 elif stage=='campaign_rename':
  before=snapshot('campaign-rename-before');assert before['loaded'][0]['name']=='STEVEN';assert any(before['loaded'][0]['campaigns'])
  edit('profile','STEVEN','rename','NEWSTEVEN');after=snapshot('campaign-rename-after');result={'saved_campaign_profile_rename_rejected_without_change':before==after};(p.folder/'campaign-rename-result.json').write_text(json.dumps(result));print(result)
  click(320,412)
 elif stage=='persist_prepare':
  click(320,165)
  edit('army','PERSIST','rename','KEPTARMY');edit('army','CUSTOM1','delete');edit('profile','STEVEN','copy','KEPTPRO')
  # The native list refresh has settled before selecting the newly copied row.
  time.sleep(1);edit('profile','KEPTPRO','rename','KEPTNAME');snapshot('expected-persistent');print('Prepared army rename/deletion and profile copy/rename for restart')
 elif stage=='empty_menu':
  click(320,280);time.sleep(1);click(320,165)
  for label in ['KEPTNAME','STEVEN','PROFILE1']:edit('profile',label,'delete')
  st=snapshot('empty-menu');assert not st['stored'] and not st['loaded'];time.sleep(1)
  import shutil
  shutil.copy2(p.folder/'screen.bmp',p.folder/'empty-menu.bmp');click(320,412);time.sleep(1);shutil.copy2(p.folder/'screen.bmp',p.folder/'closed-menu.bmp');print('All cloned profiles removed; empty menu and Close tested')
finally:k.CloseHandle(h)
