"""Two actual copies exchanging frame inputs over loopback, with isolated saves.
Checks input, timing and character health/positions; not an online certification.
"""
from pathlib import Path
import argparse, ctypes as C, hashlib, json, os, secrets, shutil, socket, struct, subprocess, sys, time
from ctypes import wintypes as W
from test_character_matchups import k,Extended
ROOT=Path(__file__).resolve().parents[1]
def main():
    parser=argparse.ArgumentParser();parser.add_argument('--pose-only',action='store_true');parser.add_argument('--steam-proxy',action='store_true');parser.add_argument('--pair',default='');parser.add_argument('--arena',default='E_Desert_2');parser.add_argument('--group',action='store_true');parser.add_argument('--frames',type=int,default=300);parser.add_argument('--output',default='netlab-two-copy');parser.add_argument('--two-human',action='store_true');parser.add_argument('--live-source',action='store_true');parser.add_argument('--stable-rng',action='store_true');parser.add_argument('--combat-stress',action='store_true');parser.add_argument('--reconcile',action='store_true');parser.add_argument('--authoritative',action='store_true');args=parser.parse_args()
    if not 300<=args.frames<=12000:parser.error('frames must be 300..12000')
    out=(ROOT/'diagnostics'/args.output).resolve()
    if not out.is_relative_to(ROOT/'diagnostics'):parser.error('output must stay in diagnostics')
    out.mkdir(exist_ok=True)
    source=Path(os.environ.get('WRATH_TEST_GAME_SOURCE',str(ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe'))).resolve()
    if source!=ROOT/'build/RelWithDebInfo/WrathUnleashedPC.exe' and not source.is_relative_to(ROOT/'diagnostics'):parser.error('alternate executable must be an owned diagnostic copy')
    page=(ROOT/'assets/online-duel.bin').read_bytes()
    if not __import__('re').fullmatch(r'E_[A-Za-z]+_[123]',args.arena):parser.error('invalid arena')
    kind,number=args.arena.split('_')[1:];page=page.replace(b'E_Desert_2',args.arena.encode()).replace(b'at;Desert_arena|an;2',f'at;{kind}_arena|an;{number}'.encode());end=page.find(b'\0',1024)
    page=(page[:end]+b' restrictorSeed:12345 '+page[end:])[:4096]
    if args.pair:
        import re
        from test_character_matchups import roster
        choices=roster(True);pair=args.pair.split(',')
        if len(pair)!=2:parser.error('pair requires two creature names')
        for i,name in enumerate(pair,1):
            matches=[c for c in choices if c.lower()==name.lower() or c.split('(')[0].lower()=='i'+name.lower()]
            if not matches:parser.error('unknown creature: '+name)
            page=re.sub(rb'w_p'+str(i).encode()+rb':\S+',('w_p'+str(i)+':'+matches[0]).encode(),page)
        page=page.ljust(4096,b'\0')
    if args.two_human:
        page=page.replace(b'stream1:-1 ',b'stream1:3 ').replace(b'w_stream2:-1 ',b'w_stream2:3 ').replace(b'w_AILevel2:2 ',b'w_AILevel2:0 ')
        page=page.ljust(4096,b'\0')
    if os.environ.get('WRATH_TEST_TWO_AI'):
        import re
        page=re.sub(rb'(?<![A-Za-z0-9_])((?:stream[12]|w_stream[12])):[0-9]+',lambda m:m[1]+b':-1',page)
        page=re.sub(rb'(w_AILevel[12]):[0-9]+',lambda m:m[1]+b':2',page)
        page=page[:4096].ljust(4096,b'\0')
    identity=hashlib.sha256(source.read_bytes()+page).hexdigest();token=os.environ.get("WRATH_TEST_SESSION_TOKEN") or secrets.token_hex(16)
    (out/"test-session.json").write_text(json.dumps({"token":token,"build":identity,"arena":args.arena,"pair":args.pair},indent=2))
    with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
    jobs=[];processes=[];logs=[];steam_proxy=None;measured_at=None;measured_first=measured_last=0;measured_seconds=0
    if args.steam_proxy:
        if not args.group:parser.error('Steam proxy requires group transport')
        from steam_game_proxy import SteamProxy
        steam_proxy=SteamProxy(ROOT,out,port)
    try:
        for role in ['host','join']:
            folder=out/role;folder.mkdir(exist_ok=True);engine=folder/'sync-probe.exe';shutil.copy2(source,engine)
            shutil.copytree(ROOT/'SaveData',folder/'SaveData',dirs_exist_ok=True,ignore=shutil.ignore_patterns('Cache-before-*','Partition*.img','OnlineTestData*'))
            launch=folder/'launch.bin';launch.write_bytes(page)
            for trace in ['inputs.csv','timing.csv','state.csv']:(folder/trace).unlink(missing_ok=True)
            env=os.environ.copy();env.update(WRATH_SAVE_DIR=str(folder/'SaveData'),RECOMP_AUDIO_VOLUME='0',RECOMP_RENDER_HEIGHT='720',RECOMP_WATCHDOG_SECS='120',WRATH_NET_LAB_ROLE=role,WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=identity,WRATH_NET_LAB_PORT=str(steam_proxy.port if steam_proxy and role=='join' else port),WRATH_NET_LAB_TRACE=str(folder/'inputs.csv'),RECOMP_SYNC_TRACE=str(folder/'timing.csv'))
            if args.group:env.update(WRATH_NET_PLAYERS='2',WRATH_NET_SLOT='0' if role=='host' else '1',WRATH_HAZARD_AUDIT='1',RECOMP_USB_PADS='2',RECOMP_MENU_TRACE='1')
            env['RECOMP_STATE_TRACE']=str(folder/'state.csv');env['RECOMP_WATCHDOG_SECS']='300'
            env['RECOMP_NET_DETAIL_TRACE']=str(folder/'detail.csv')
            env['RECOMP_COMBAT_POSE_TRACE']=str(folder/'pose.csv')
            env['WRATH_NET_LAB_VERIFY_STATE']='1'
            if args.stable_rng:env['WRATH_NET_LAB_STABLE_RNG']='1'
            if args.reconcile or args.authoritative:env['WRATH_NET_LAB_RECONCILE']='2' if args.authoritative else '1'
            if args.two_human:env['RECOMP_USB_PADS']='2'
            for name in ['RECOMP_PAD_LIVE','RECOMP_PAD_SCRIPT','RECOMP_GPU_WINDOW_DUMP','RECOMP_WINDOW_PARENT','RECOMP_WINDOW_LAUNCH','RECOMP_SHADOW_TRACE']:env.pop(name,None)
            if os.environ.get('WRATH_TEST_COMBAT_HUD_CAPTURE'):env['RECOMP_GPU_WINDOW_DUMP']=str(folder/'screen.bmp')
            if os.environ.get('WRATH_TEST_SHADOW_CAPTURE'):
                masks=folder/'masks';masks.mkdir(exist_ok=True);env.update(RECOMP_GPU_WINDOW_DUMP=str(folder/'screen.bmp'),RECOMP_SHADOW_DUMP=str(masks),RECOMP_SHADOW_TRACE='1')
            if args.live_source:
                (folder/'local-pad.txt').write_text('');env['RECOMP_PAD_LIVE']=str(folder/'local-pad.txt');env['WRATH_NET_LAB_INPUT']='live'
            job=k.CreateJobObjectW(None,None);limits=Extended();limits.basic.flags=0x2000
            if not k.SetInformationJobObject(job,9,C.byref(limits),C.sizeof(limits)):raise C.WinError(C.get_last_error())
            log=(folder/'run.log').open('wb');logs.append(log)
            proc=subprocess.Popen([str(engine),'--wrath-relaunch',str(launch)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
            if not k.AssignProcessToJobObject(job,W.HANDLE(int(proc._handle))):proc.kill();raise C.WinError(C.get_last_error())
            jobs.append(job);processes.append(proc)
        start=time.monotonic();phases=set()
        while time.monotonic()-start<280:
            counts=[len((out/r/'timing.csv').read_text().splitlines())-1 if (out/r/'timing.csv').exists() else 0 for r in ['host','join']]
            if os.environ.get('WRATH_TEST_COMBAT_HUD_CAPTURE'):
                for role, frame in zip(['host','join'], counts):
                    capture=out/role/'screen.bmp'
                    if capture.exists():
                        try:
                            data=capture.read_bytes()
                            if len(data)>54 and data[:2]==b'BM' and len(data)==int.from_bytes(data[2:6],'little'):
                                bucket=frame//45
                                target=out/role/f'capture-{bucket:04d}.bmp'
                                if not target.exists():target.write_bytes(data)
                        except OSError:pass
            if measured_at is None and min(counts)>=60:measured_at=time.monotonic();measured_first=min(counts)
            if measured_at is not None:measured_last=min(counts);measured_seconds=time.monotonic()-measured_at
            if args.live_source:
                if args.combat_stress:
                    phase=min(counts)//180
                    if phase not in phases:
                        phases.add(phase)
                        axes=['lup','ldown','lright','lleft']
                        for player,role in enumerate(['host','join']):
                            command=axes[(phase+player*2)%4]+'+a+x+y:2500'
                            if os.environ.get('WRATH_TEST_ATTACK_CYCLE'):
                                command=['a:1800','x:1800','y:1800','b:1200','lt+a:1800','lt+x:1800','lt+y:1800'][phase%7]
                                if phase%7==0:command=('lright' if player==0 else 'lleft')+'+a:1800'
                            with (out/role/'local-pad.txt').open('a') as local:local.write(command+'\n')
                for phase,at in enumerate([120,400]):
                    if not args.combat_stress and min(counts)>=at and phase not in phases:
                        phases.add(phase)
                        commands=(['lright+a:12000','lleft+a:12000'] if phase==0 else ['lleft+x:8000','lright+a:8000']) if args.frames>=2400 else (['lright+a:2000','lleft+b:2000'] if phase==0 else ['lleft+x:1500','lright+a:1500'])
                        for role,command in zip(['host','join'],commands):
                            with (out/role/'local-pad.txt').open('a') as local:local.write(command+'\n')
            if min(counts)>=args.frames or any(p.poll() is not None for p in processes):break
            time.sleep(.2)
    finally:
        for job in jobs:k.TerminateJobObject(job,777);k.CloseHandle(job)
        for p in processes:p.wait(timeout=5)
        for f in logs:f.close()
        if steam_proxy:steam_proxy.close()
    inputs=[];timings=[]
    for role in ['host','join']:
        f=out/role/'inputs.csv';inputs.append(f.read_text().splitlines()[1:] if f.exists() else [])
        f=out/role/'timing.csv';timings.append(f.read_text().splitlines()[1:] if f.exists() else [])
    n=min(args.frames,*map(len,inputs),*map(len,timings))
    result=dict(compared_frames=n,input_mismatches=sum(inputs[0][i]!=inputs[1][i] for i in range(n)),delta_mismatches=sum(timings[0][i].split(',')[1]!=timings[1][i].split(',')[1] for i in range(n)),input_hashes=len(set(r.split(',')[1] for r in inputs[0][:n])),scope='loopback frame/input agreement; no gameplay state checksum, full-match, relaunch or Internet test')
    states=[[line for line in (out/r/'state.csv').read_text().splitlines()[1:] if len(line.split(','))==4] if (out/r/'state.csv').exists() else [] for r in ['host','join']]
    sn=min(args.frames,*map(len,states));active=[i for i in range(sn) if int(states[0][i].split(',')[1])>0 and int(states[1][i].split(',')[1])>0]
    mismatches=[i for i in range(sn) if states[0][i]!=states[1][i]]
    result.update(state_frames=sn,active_character_frames=len(active),state_mismatches=len(mismatches),first_state_mismatch=mismatches[0] if mismatches else None)
    result['arena']=args.arena
    result['encrypted_steam_proxy']=bool(args.steam_proxy)
    result['simulated_rtt_ms']=float(os.environ.get('WRATH_TEST_STEAM_RTT_MS','0')) if args.steam_proxy else 0
    result['simulation_fps']=(measured_last-measured_first)/measured_seconds if measured_seconds else 0
    if args.group:
        import re,collections
        audits=[]
        for role in ['host','join']:
            rows=collections.defaultdict(list)
            for frame,values in re.findall(r'\[ARENA AUDIT\] frame=(\d+) (.+)',(out/role/'run.log').read_text(errors='replace')):rows[int(frame)].append(values)
            audits.append({frame:values for frame,values in rows.items() if frame<=args.frames})
        frames=sorted(set(audits[0])&set(audits[1]));result['hazard_samples']=sum(len(audits[0][f]) for f in frames);result['hazard_frames']=frames
        result['hazard_pre_reconcile_mismatches']=[f for f in frames if sorted(audits[0][f])!=sorted(audits[1][f])]
        # The final registry census includes dormant hazards that have no Tick
        # observation. Compare final native presentation directly by identity.
        hazard_bad=set();hazard_corrected=0;final_hazards=[]
        for role in ['host','join']:
            corrected=collections.defaultdict(list)
            for f,index,kind,matched,x,y,z in re.findall(r'\[ARENA SYNC\] frame=(\d+) index=(\d+) type=([0-9A-F]+) matched=(\d) xyz=([0-9A-F]+),([0-9A-F]+),([0-9A-F]+)',(out/role/'run.log').read_text(errors='replace')):
                if int(f)>args.frames:continue
                corrected[int(f)].append((int(index),kind,x,y,z));hazard_corrected+=1
                if matched!='1':hazard_bad.add(int(f))
            final_hazards.append(corrected)
        final_frames=set(final_hazards[0])&set(final_hazards[1])
        hazard_bad|={f for f in final_frames if sorted(final_hazards[0][f])!=sorted(final_hazards[1][f])}
        # Other hazard types retain their existing native-state comparison.
        for f in frames:
            other=lambda side:sorted(r for r in audits[side][f] if not r.startswith(('type=0052F020 ','type=0052B128 ','type=0052A740 ','type=00529468 ')))
            if other(0)!=other(1):hazard_bad.add(f)
        result['hazard_authority_samples']=hazard_corrected
        result['hazard_mismatches']=sorted(hazard_bad)
    result['two_human_launch']=args.two_human
    result['live_local_source']=args.live_source;result['online_character_state_checks']=True
    result['isolated_simulation_rng']=args.stable_rng
    movement=[]
    for actor in range(2):
        points=[]
        for row in states[0][:sn]:
            actors=row.split(',')[3].split(';')
            if len(actors)>actor and actors[actor]:
                values=actors[actor].split(':')[2:5]
                points.append([struct.unpack('<f',bytes.fromhex(v)[::-1])[0] for v in values])
        movement.append(max((max(p[d] for p in points)-min(p[d] for p in points) for d in range(3) if points),default=0))
    result['character_position_ranges']=movement
    result['scope']='loopback input, fixed timing, and character health/physics position comparison; no Internet or full match certification'
    result['passed']=n==args.frames and sn==args.frames and result['input_mismatches']==0 and result['delta_mismatches']==0 and result['input_hashes']>=(2 if args.live_source else 3) and len(active)>0 and not mismatches and len(active)>=args.frames//2
    poses=[(out/r/'pose.csv').read_text().splitlines() if (out/r/'pose.csv').exists() else [] for r in ['host','join']]
    pn=min(args.frames,*map(len,poses));result['full_pose_frames']=pn
    result['full_pose_mismatches']=sum(poses[0][i]!=poses[1][i] or poses[1][i].split(',')[-1]!='1' for i in range(pn))
    if args.pose_only:
        result['scope']='exact articulated physics, current/previous visible pose, freeze presentation, input, timing and health; arena audits reported separately'
        result['passed']&=pn==args.frames and result['full_pose_mismatches']==0
    if os.environ.get('WRATH_TEST_COMBAT_HUD_DRIFT') and args.frames>=420:
        import re
        log=(out/'join'/'run.log').read_text(errors='replace')
        start=re.search(r'\[COMBAT IMPACT\] confirmed frame=400 kind=1 message=4 owner=64 matched=1 instance=(\d+)',log)
        serial=start[1] if start else None
        updates={int(f):int(matched) for f,matched,instance in re.findall(r'\[COMBAT IMPACT\] confirmed frame=(\d+) kind=1 message=256 owner=64 matched=(\d) instance=(\d+)',log) if instance==serial}
        missing=[f for f in range(402,410) if updates.get(f)!=1]
        result['moving_hit_effect']={'instance':serial,'expected_updates':8,'missing_or_mismatched_frames':missing}
        result['passed']&=bool(serial) and not missing
    if args.group:result['passed']&=not result['hazard_mismatches']
    if args.two_human:result['passed']=result['passed'] and all(v>5 for v in movement)
    if os.environ.get('WRATH_TEST_COMBAT_FREEZE'):
        import re
        samples=[];logs_text=[]
        for role in ['host','join']:
            log=(out/role/'run.log').read_text(errors='replace');logs_text.append(log);rows={}
            for values in re.findall(r'\[FREEZE STATE\] frame=(\d+) timer=([0-9A-F]+) ticks=(\d+) active=(\d) fade=([0-9A-F]+) total=([0-9A-F]+) slow=([0-9A-F]+) shell=(\d)',log):
                f,timer,ticks,active,fade,total,slow,shell=values
                if active=='0' and int(fade,16)&0x80000000:total='00000000'
                rows[int(f)]=(timer,ticks,active,fade,total,slow,shell)
            samples.append(rows)
        common=sorted(set(samples[0])&set(samples[1]));mismatches=[f for f in common if samples[0][f]!=samples[1][f]]
        frozen=[f for f in common if samples[0][f][2]=='1'];thawed=[f for f in common if f>480 and samples[0][f][2]=='0']
        applied=re.findall(r'\[FREEZE TEST\] native apply frame=(\d+)',logs_text[0]);repaired=re.findall(r'\[FREEZE TEST\] client drift injected frame=(\d+)',logs_text[1])
        result['freeze_sync']=dict(samples=len(common),frozen_samples=len(frozen),thawed_samples=len(thawed),mismatches=mismatches,native_applications=applied,client_drift_frames=repaired)
        result['passed']&=len(common)>=30 and len(frozen)>=4 and bool(thawed) and not mismatches and applied==['180','360'] and repaired==['210','390']
    (out/'comparison.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2));return 0 if result['passed'] else 1
if __name__=='__main__':sys.exit(main())

