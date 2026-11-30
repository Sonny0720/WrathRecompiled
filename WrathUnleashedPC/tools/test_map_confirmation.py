"""Exercise map selection in an owned disposable diagnostic game."""
import sys,time,re,json,contextlib,io
folder=sys.argv[1]
sys.argv=[sys.argv[0],folder,'inventory']
with contextlib.redirect_stdout(io.StringIO()):import test_saved_data_editor as t
t.h=t.k.OpenProcess(0x410,False,t.pid.value)
t.click(320,190);t.click(320,250);t.click(90,390);time.sleep(2)
menu=int(re.findall(r'menu=([0-9A-F]+) callback=0022ABA0',(t.p.folder/'run.log').read_text(errors='replace'))[-1],16);shell=t.word(0x5aabf0)
cs=[t.word(t.word(menu+0x2c)+i*4) for i in range(t.word(menu+0x28))];lst=next(c for c in cs if t.name(c+0x34)=='MapList')
def st():return dict(index=t.word(lst+0xc4),focus=t.name(t.word(menu+0x50)+0x34),transition=t.word(shell+0xc5c))
def hover(x,y):t.p.u.PostMessageW(t.p.h,0x200,0,int(x*1.5)|(int(y*1.5)<<16));time.sleep(.4)
hover(160,395);away=st();print('away',away)
hover(400,128);returned=st();print('returned',returned);assert away['transition']==0 and returned['focus']=='MapList'
t.click(400,128);time.sleep(2);confirmed=st();print('confirmed',confirmed);assert confirmed['transition']!=0
for y in range(145,380,20):hover(400,y)
locked=st();assert locked['index']==confirmed['index'] and locked['focus']!='Mapname'
t.p.u.PostMessageW(t.p.h,0x204,2,600|(300<<16));time.sleep(.6);t.p.u.PostMessageW(t.p.h,0x205,0,600|(300<<16));time.sleep(2)
print('back',st());assert st()['transition']==0
hover(460,395);hover(400,88);assert st()['focus']=='MapList'
t.click(400,88);time.sleep(2);changed=st();print('changed',changed);assert changed['index']!=confirmed['index']
(t.p.folder/'result.json').write_text(json.dumps(dict(passed=True,away=away,returned=returned,confirmed=confirmed,locked=locked,changed=changed),indent=2));print('PASS')
