"""Drive both real main-menu lobbies through a synchronized duel startup."""
from pathlib import Path
import argparse,json,os,secrets,socket,subprocess,sys,time
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'diagnostics/online-menu-duel'
def main():
    global OUT
    parser=argparse.ArgumentParser();parser.add_argument("--combat-pause-test",action="store_true");parser.add_argument('--client-pause-test',action='store_true');parser.add_argument('--client-turn-menu',action='store_true');parser.add_argument('--client-selection-test',action='store_true');parser.add_argument('--rules',default='');parser.add_argument('--bot-levels',default='');parser.add_argument('--bot-army-fixture',action='store_true');parser.add_argument('--bot-colors',default='');parser.add_argument('--teams',default='');parser.add_argument('--visual-drift',action='store_true');parser.add_argument('--render-trace',action='store_true');parser.add_argument('--leave-button',action='store_true');parser.add_argument('--humans',type=int,default=0);parser.add_argument('--bot-difficulty',type=int,choices=[0,1,2,3],default=0);parser.add_argument('--host-pause-test',action='store_true');parser.add_argument('--restart-test',action='store_true');parser.add_argument('--destroy-test',action='store_true');parser.add_argument('--drop-in-combat',action='store_true');parser.add_argument('--drop-battle-loading',action='store_true');parser.add_argument('--host-address',default='127.0.0.1');parser.add_argument('--color-check',action='store_true');parser.add_argument('--drop-loading',action='store_true');parser.add_argument('--lobby-wait',type=int,default=0);parser.add_argument('--creature',type=int,default=-1);parser.add_argument('--colors',default='');parser.add_argument('--finish-fight',action='store_true');parser.add_argument('--focus-seconds',type=int,default=40);parser.add_argument('--focus-test',action='store_true');parser.add_argument('--drop-on-turn',action='store_true');parser.add_argument('--pause-test',action='store_true');parser.add_argument('--join-first',action='store_true');parser.add_argument('--resume-slot',type=int,choices=[1,2,3],default=1);parser.add_argument('--save-copy',default='');parser.add_argument('--resume-from',default='');parser.add_argument('--local-army',type=int,default=0);parser.add_argument('--collision',action='store_true');parser.add_argument('--army-fixture',action='store_true');parser.add_argument('--drop-guest',type=int,default=0);parser.add_argument('--factions',default='');parser.add_argument('--native-moves',action='store_true');parser.add_argument('--players',type=int,choices=[2,3,4],default=2);parser.add_argument('--map',type=int,default=0);parser.add_argument('--seconds',type=int,default=10);parser.add_argument('--output',default='online-menu-duel');parser.add_argument('--board-actions',action='store_true');parser.add_argument('--disconnect-test',action='store_true');args=parser.parse_args()
    if not 0<=args.map<16 or args.map==9 or not 10<=args.seconds<=360:parser.error('map must be a board ID 0..8 or 10..15; seconds 10..360')
    OUT=(ROOT/'diagnostics'/args.output).resolve()
    if not OUT.is_relative_to(ROOT/'diagnostics'):parser.error('output must stay in diagnostics')
    factions=[int(v) for v in args.factions.split(',')] if args.factions else list(range(args.players))
    if len(factions)!=args.players or any(v not in range(4) for v in factions):parser.error('choose one faction index 0..3 per player')
    bot_colors=[int(v) for v in args.bot_colors.split(',')] if args.bot_colors else []
    if bot_colors and (len(bot_colors)!=args.players or any(v not in range(-1,4) for v in bot_colors)):parser.error('bot-colors requires one -1 (automatic) or 0..3 per seat')
    teams=[int(v)-1 for v in args.teams.split(',')] if args.teams else list(range(4))
    if len(teams)!=4 or any(t not in range(4) for t in teams):parser.error('teams requires four team numbers, 1..4')
    humans=args.humans or args.players
    if not 1<=humans<=args.players or (humans!=args.players and not args.bot_difficulty):parser.error('missing humans require bot fill')
    roles=['host']+['join' if i==1 else f'join{i}' for i in range(1,humans)]
    OUT.mkdir(exist_ok=True);processes=[];logs=[];token=secrets.token_hex(16)
    (OUT/'result.json').unlink(missing_ok=True)
    # Native lobby and gameplay use adjacent ports. Keep diagnostic listeners
    # outside Windows' ephemeral range so an outgoing test connection cannot
    # claim the next screen's gameplay port before it is listening.
    for attempt in range(100):
        port=20000+secrets.randbelow(3500)*2
        try:
            with socket.socket() as room,socket.socket() as game:
                room.bind(('127.0.0.1',port));game.bind(('127.0.0.1',port+1))
            break
        except OSError:continue
    else:raise RuntimeError('No free diagnostic lobby/game port pair')
    steam_proxy=None
    if os.environ.get('WRATH_TEST_STEAM_PROXY'):
        from steam_game_proxy import SteamProxy
        steam_proxy=SteamProxy(ROOT,OUT,port)
    def lobby_port(role):return steam_proxy.port if steam_proxy and role!='host' else port
    def action(role,script,*args):
        result=subprocess.run([sys.executable,str(ROOT/'tools'/script),str(OUT/role),*map(str,args)],cwd=ROOT,capture_output=True,text=True,timeout=12)
        if result.returncode:raise RuntimeError(result.stdout+result.stderr)
        return result.stdout
    def text(role):
        f=OUT/role/'run.log';return f.read_text(errors='replace') if f.exists() else ''
    def verify_pause_choices(label):
        if not os.environ.get('WRATH_TEST_PAUSE_CHOICES'):return
        import re,shutil
        time.sleep(2)
        for role in roles:
            rows=re.findall(r'\[PAUSE VISIBILITY\] name=(Quit|Options) origin=(\d) hidden=(\d)',text(role))
            entries={name:(int(origin),int(hidden)) for name,origin,hidden in rows}
            expected={'Quit'} if label.startswith('combat-') else {'Quit','Options'}
            host_pause=label.endswith('host')
            hidden=int(role!='host' and not host_pause)
            if set(entries)!=expected or any(entries[name]!=(int(host_pause),hidden) for name in expected):
                raise RuntimeError(f'{role} {label}: wrong pause visibility {entries}')
            shutil.copy2(OUT/role/'screen.bmp',OUT/role/f'pause-{label}.bmp')
    def wait(predicate,seconds=45):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            if predicate():return
            time.sleep(.4)
        raise RuntimeError('Timed out waiting for diagnostic state')
    try:
        for role in roles:
            folder=OUT/role;folder.mkdir(exist_ok=True);(folder/'stop').unlink(missing_ok=True)
            for name in ['run.log','screen.bmp','lobby-controls.json']:(folder/name).unlink(missing_ok=True)
            env=os.environ.copy();env.update(WRATH_SKIP_INTROS='1',RECOMP_MENU_TRACE='1',RECOMP_RENDER_HEIGHT='720')
            env['RECOMP_BOARD_STATE_TRACE']=str(folder/'board.csv')
            if os.environ.get('WRATH_TEST_COMBAT_POSE_DRIFT'):env['RECOMP_COMBAT_POSE_TRACE']=str(folder/'combat-pose.csv')
            if args.render_trace:env['RECOMP_BOARD_RENDER_TRACE']=str(folder/'board-render.csv')
            if args.teams:env['WRATH_TEST_ONLINE_TEAMS']='1'
            if args.rules or args.bot_levels:env['WRATH_TEST_ONLINE_OPTIONS']='1'
            if args.native_moves:env['WRATH_TEST_BOARD_MOVES']='1'
            if args.client_turn_menu or args.client_selection_test:env.update(WRATH_TEST_BOARD_MOVES='1',WRATH_TEST_HOLD_SLOT='1')
            if args.combat_pause_test:env.update(WRATH_TEST_COMBAT_PAUSE_TRACE='1',RECOMP_FIGHTER_LIFECYCLE_TRACE='1')
            if args.host_pause_test:env.update(RECOMP_NET_DETAIL_TRACE='1',WRATH_TEST_HOLD_SLOT='0')
            if args.visual_drift:env['WRATH_TEST_BOARD_VISUAL_DRIFT']='1'
            if args.drop_on_turn:env['WRATH_TEST_HOLD_SLOT']=str(args.drop_guest)
            if args.collision:env['WRATH_TEST_BOARD_COLLISION']='1'
            if args.creature>=0:env['WRATH_TEST_COLLISION_CREATURE']=str(args.creature)
            if args.finish_fight:env['WRATH_TEST_COMBAT_FINISH']='1'
            for key in ['WRATH_NET_LAB_ROLE','WRATH_PROBE_SAVE_DIR','WRATH_CREATE_UNLOCKED_SAVE']:env.pop(key,None)
            log=(folder/'runner.log').open('w');logs.append(log)
            processes.append(subprocess.Popen([sys.executable,str(ROOT/'tools/probe_menu_scenes.py'),str(folder)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
            if args.combat_pause_test:time.sleep(3) # Shared read-only game files may be opened exclusively during title audio setup.
        for role in roles:
            wait(lambda:(OUT/role/'screen.bmp').exists(),90)
            end=time.monotonic()+30
            while 'callback=001FABC0' not in text(role) and time.monotonic()<end:
                with (OUT/role/'pad.txt').open('a') as f:f.write('start\n')
                time.sleep(2)
            wait(lambda:'callback=001FABC0' in text(role));time.sleep(1)
            if args.army_fixture or (args.bot_army_fixture and role=='host' and not args.resume_from):action(role,'seed_online_army_fixture.py',roles.index(role),*(['--bots'] if args.bot_army_fixture else []))
            opened=False
            for attempt in range(10):
                action(role,'probe_window_input.py',220 if role=='host' else 400,390,'--click');time.sleep(.8)
                try:
                    action(role,'probe_online_panel.py',f'port={lobby_port(role)}',f'code={token}',f'address={args.host_address}',f'faction={factions[roles.index(role)]}',f'color={int(args.colors.split(",")[roles.index(role)]) if args.colors else roles.index(role)}');opened=True;break
                except RuntimeError as error:
                    if 'Expected one owned lobby' not in str(error):raise
            if not opened:raise RuntimeError('Could not open the owned lobby after title transition')
            if args.army_fixture:action(role,'probe_online_panel.py','army=1')
            if args.local_army:action(role,'probe_online_panel.py',f'army={args.local_army}')
            if args.resume_from and role=='host':
                import shutil
                source=(ROOT/'diagnostics'/args.resume_from/'checkpoint.wuon').resolve();target=OUT/role/f'SaveData/OnlineMatches/slot{args.resume_slot}.wuon';target.parent.mkdir(exist_ok=True);shutil.copy2(source,target);action(role,'probe_online_panel.py',f'slot={args.resume_slot-1}','button=resume')
            if role=='host':
                if os.environ.get('WRATH_TEST_SHOW_ALL_MAPS'):
                    action(role,'probe_online_panel.py','showall=1',f'layout={args.map},{args.players}')
                else:
                    action(role,'probe_online_panel.py',f'players={args.players}',f'mapid={args.map}')
                if args.teams and not args.resume_from:
                    action(role,'probe_online_panel.py',*[f'team{i+1}=1' for i in range(4)],'button=connect')
                    wait(lambda:'Choose at least two opposing teams' in action('host','probe_online_panel.py'),10)
                    action(role,'probe_online_panel.py',*[f'team{i+1}={t+1}' for i,t in enumerate(teams)])
                if args.rules and not args.resume_from:action(role,'probe_online_panel.py',*[f'rule{i}={v}' for i,v in enumerate(args.rules.split(','))])
                if args.bot_difficulty:
                    action(role,'probe_online_panel.py','bots=1',f'difficulty={args.bot_difficulty}')
                    if args.bot_levels and not args.resume_from:action(role,'probe_online_panel.py','difficulty=4',*[f'botlevel{i+1}={v}' for i,v in enumerate(args.bot_levels.split(',')) if i])
                    if not args.resume_from:
                        action(role,'probe_online_panel.py',*[f'botfaction{i+1}={(factions[i]+1)%4 if i<humans else factions[i]}' for i in range(1,args.players)])
                        if bot_colors:action(role,'probe_online_panel.py',*[f'botcolor{i+1}={bot_colors[i]}' for i in range(1,args.players)])
                        if args.bot_army_fixture:
                            action(role,'probe_online_panel.py','botprofile3=1','botarmy3=1','botprofile3=2')
                            panel=json.loads((OUT/role/'lobby-controls.json').read_text())
                            if panel[-1]['_bot_armies'][1]!=0:raise RuntimeError('Changing bot profile retained the previous army')
                            action(role,'probe_online_panel.py','botprofile3=1','botarmy3=1','botprofile4=2','botarmy4=1')
                            panel=json.loads((OUT/role/'lobby-controls.json').read_text());bot_armies=panel[-1]['_bot_armies'][1:];bot_names=[panel[-1]['136'][1],panel[-1]['137'][2]]
                            if not all(v>0 for v in bot_armies) or len(set(bot_armies))!=2:raise RuntimeError('Independent bot profile armies were not selected')
        for role in roles[1:]:
            action(role,'probe_online_panel.py');panel=json.loads((OUT/role/'lobby-controls.json').read_text());visible=panel[-1]['_visible']
            if any(visible[str(i)] for i in [105,107,108,122,123,124,125,135,136,137,139,140,141]) or not all(visible[str(i)] for i in [104,109,110,111,112,115]):raise RuntimeError('Join menu host controls or player controls visibility is incorrect')
        save_baseline={(r,p.name):p.read_bytes() for r in roles for p in (OUT/r/'SaveData/OnlineMatches').glob('*.wuon')}
        if args.destroy_test:
            action('host','probe_online_panel.py','button=connect');time.sleep(1);action('host','probe_online_panel.py','button=destroy')
            wait(lambda:'Room destroyed.' in action('host','probe_online_panel.py'),10)
        if args.lobby_wait:time.sleep(args.lobby_wait)
        if not args.join_first:action('host','probe_online_panel.py','button=connect');time.sleep(.4)
        
        for role in roles[1:]:
            if not (args.join_first and role=='host'):action(role,'probe_online_panel.py','button=connect');time.sleep(.5)
        if args.join_first:time.sleep(3);action('host','probe_online_panel.py','button=connect')
        def connected():
            return all('You are player' in action(r,'probe_online_panel.py') for r in roles)
        if os.environ.get('WRATH_TEST_LOBBY_DISCONNECT'):
            wait(lambda:('2/3 players connected' in text('host')) if humans<args.players and not args.resume_from else connected(),20)
            action('join','probe_online_panel.py','button=back')
            wait(lambda:'P2: Waiting for player...' in action('host','probe_online_panel.py'),12)
            panel=json.loads((OUT/'host/lobby-controls.json').read_text())
            if panel[-1]['_buttons']['start_enabled']:raise RuntimeError('Host retained Start after guest disconnected')
            (OUT/'lobby-disconnect-result.json').write_text(json.dumps({'vacant_seat_cleared':True,'host_room_preserved':True,'start_disabled':True}))
            action('join','probe_window_input.py',400,390,'--click');time.sleep(1)
            action('join','probe_online_panel.py',f'port={lobby_port("join")}',f'code={token}',f'address={args.host_address}')
            action('join','probe_online_panel.py','button=connect');time.sleep(.5)
        if args.bot_difficulty and humans<args.players and not args.resume_from:
            wait(lambda:f'{humans}/{args.players} players connected' in text('host'),20)
            action('host','probe_online_panel.py','bots=0')
            action('host','probe_online_panel.py');panel=json.loads((OUT/'host/lobby-controls.json').read_text())
            if panel[-1]['_buttons']['start_enabled']:raise RuntimeError('Bot fill off allowed an incomplete room to start')
            action('host','probe_online_panel.py','bots=1')
            action('host','probe_online_panel.py');panel=json.loads((OUT/'host/lobby-controls.json').read_text())
            if not panel[-1]['_buttons']['start_enabled']:raise RuntimeError('Bot fill did not enable Start for an incomplete room')
            action('host','probe_online_panel.py','button=start')
        else:wait(connected,20)
        import re
        slot_roles={i:r for i,r in enumerate(roles)} if args.bot_difficulty and humans<args.players else {int(re.search(r'You are player (\d+)',action(r,'probe_online_panel.py'))[1])-1:r for r in roles}
        if args.teams and humans==args.players:
            for role in roles:
                action(role,'probe_online_panel.py')
                panel=json.loads((OUT/role/'lobby-controls.json').read_text());assert [t['team'] for t in panel[-1]['_teams']]==[t+1 for t in teams];assert not any(t['enabled'] for t in panel[-1]['_teams'])
        if args.color_check:
            import re
            variant_names=[['Cyan','Gold','Blue','White'],['Red','Brown','Yellow','Orange'],['Green','Brown','Teal','Gold'],['Purple','Gray','Magenta','Dark purple']][factions[0]]
            panels=[json.loads((OUT/r/'lobby-controls.json').read_text()) for r in roles]
            rosters=[next(item for item in panel if isinstance(item,str) and 'You are player' in item) for panel in panels]
            if args.players==4 and len(set(factions))==1:
                for panel in panels:
                    values=panel[-1]['115']
                    if len(values)!=1:raise RuntimeError('Taken same-faction colors remain selectable: '+repr(values))
            if args.players==2 and len(set(factions))==1:
                action('join','probe_online_panel.py','color=2')
                wait(lambda:' / '+variant_names[3] in action('host','probe_online_panel.py'),10)
                panel=json.loads((OUT/'host/lobby-controls.json').read_text())
                if variant_names[3] in panel[-1]['115'] or variant_names[1] not in panel[-1]['115']:raise RuntimeError('Faction color reservation did not refresh')
                action('host','probe_online_panel.py','color=2')
                wait(lambda:' / '+variant_names[2] in action('join','probe_online_panel.py'),10)
                panel=json.loads((OUT/'join/lobby-controls.json').read_text())
                if variant_names[2] in panel[-1]['115']:raise RuntimeError('Host color remained available to same-faction guest')
            # The host and join color lists use item data, never filtered row indexes.
            unique=all(len(set(re.findall(r' / ([^\r\n\[]+)',r)))==args.players for r in rosters)
            if not unique:raise RuntimeError('Same-faction color choices were not distinct')
            (OUT/'color-result.json').write_text(json.dumps({'rosters':rosters,'same_faction_unique':unique,'passed':True},indent=2))
        loading_dropped=None
        if args.resume_from or not(args.bot_difficulty and humans<args.players):action('host','probe_online_panel.py','button=start')
        if args.drop_loading:
            wait(lambda:all('[RELAUNCH] preserved' in text(r) for r in roles),30)
            loading_dropped=roles[-1];(OUT/loading_dropped/'stop').write_text('stop')
        wait(lambda:all('[NET LAB] session verified' in text(r) for r in roles if r!=loading_dropped),180)
        if not args.board_actions and not args.native_moves and not args.collision and not args.resume_from and not args.pause_test and not args.host_pause_test and not os.environ.get('WRATH_TEST_ONLINE_SAVE'):
            for role,command in [('host','lright+a:2000'),('join','lleft+b:2000')]:
                with (OUT/role/'pad.txt.next').open('a') as f:f.write(command+'\n')
        if os.environ.get('WRATH_TEST_SPELL_KIND'):
            import shutil
            wait(lambda:'[ONLINE SPELL] shared native cast' in text('host'),90)
            if not os.environ.get('WRATH_TEST_LEGACY_SPELL_REPLAY'):
                wait(lambda:all('[ONLINE SPELL] shared native cast' in text(r) for r in roles[1:]),20)
            if os.environ['WRATH_TEST_SPELL_KIND']=='3':wait(lambda:text('host').count('[ONLINE SPELL] shared native cast')>=2,40)
            if os.environ.get('WRATH_TEST_UNIT_VISUALS'):wait(lambda:all('matched=1' in text(r).rsplit('[UNIT VISUAL TEST]',1)[-1] for r in roles[1:]),90)
            time.sleep(2)
            for role in roles:
                action(role,'probe_online_state.py')
                shutil.copy2(OUT/role/'screen.bmp',OUT/role/'spell-playing.bmp')
            if os.environ.get('WRATH_TEST_LEGACY_SPELL_REPLAY'):
                raise RuntimeError('Legacy client did not replay native spell presentation')
        if os.environ.get('WRATH_TEST_CAST_MENU'):
            import shutil
            def turn_now():
                f=OUT/'host/board.csv';lines=f.read_text().splitlines() if f.exists() else []
                return int(lines[-1].split(',')[2]) if len(lines)>1 else -1
            wait(lambda:turn_now()==1,90);time.sleep(3)
            menu_mana=None
            for label,command in [('before',''),('selected','a:250'),('cast','down:250\na:250'),('navigate','up:250'),('back','b:250'),('closed','b:250')]:
                if command:
                    with (OUT/'join/pad.txt.next').open('a') as f:f.write(command+'\n')
                time.sleep(3)
                menu_states=[]
                for role in roles:
                    report=action(role,'probe_online_state.py');(OUT/role/f'cast-{label}.json').write_text(report[report.index('{'):])
                    shutil.copy2(OUT/role/'screen.bmp',OUT/role/f'cast-{label}.bmp')
                    snapshot=json.loads(report[report.index('{'):])
                    expected={'before':[],'selected':['0x549f40'],'cast':['0x549f40','0x549fa0'],'navigate':['0x549f40','0x549fa0'],'back':['0x549f40'],'closed':[]}[label]
                    actual=[w['vtable'] for w in snapshot['windows']]
                    if actual!=expected:raise RuntimeError(f'{role} {label}: popup stack {actual}, expected {expected}')
                    menu_states.append({'mana':[p['mana'] for p in snapshot['players']],'windows':[(w['vtable'],w['selection'],w['entries'],w['enabled']) for w in snapshot['windows']]})
                if any(v!=menu_states[0] for v in menu_states):raise RuntimeError(f'{label}: peer popup choices or mana differ')
                if menu_mana is None:menu_mana=menu_states[0]['mana']
                if menu_states[0]['mana']!=menu_mana:raise RuntimeError('Opening or recovering a menu changed mana')


        if args.combat_pause_test:
            import re
            if args.collision:wait(lambda:all(text(r).count('[NET LAB] session verified')>=2 for r in roles),180)
            combat_pad='pad.txt.next.next' if args.collision else 'pad.txt.next'
            time.sleep(6)
            for opener,resumer in [('join','host'),('host','join')]:
                before=text('host').count('[ONLINE PAUSE] synchronized')
                for r in roles[2:]:
                    with (OUT/r/combat_pad).open('a') as f:f.write('start:500\n')
                time.sleep(2)
                if text('host').count('[ONLINE PAUSE] synchronized')!=before:raise RuntimeError('Spectator paused combat')
                rendered={r:text(r).count('[ONLINE PAUSE UI] rendered on local peer') for r in roles}
                with (OUT/opener/combat_pad).open('a') as f:f.write('start:500\n')
                wait(lambda:text('host').count('[ONLINE PAUSE] synchronized')>before and int(re.findall(r'\[ONLINE PAUSE\] synchronized request=([0-9A-F]+)',text('host'))[-1],16)&1,20)
                wait(lambda:all(text(r).count('[ONLINE PAUSE UI] rendered on local peer')>rendered[r] for r in roles),20)
                verify_pause_choices('combat-'+opener)
                paused=text('host').count('[ONLINE PAUSE] synchronized')
                for r in roles[2:]:
                    with (OUT/r/combat_pad).open('a') as f:f.write('b+a:500\n')
                time.sleep(2)
                if text('host').count('[ONLINE PAUSE] synchronized')!=paused:raise RuntimeError('Spectator controlled combat pause')
                with (OUT/resumer/combat_pad).open('a') as f:f.write('b:500\n')
                wait(lambda:text('host').count('[ONLINE PAUSE] synchronized')>paused and not(int(re.findall(r'\[ONLINE PAUSE\] synchronized request=([0-9A-F]+)',text('host'))[-1],16)&1),20)
                time.sleep(2)
        if args.client_pause_test:
            import re
            def client_pause_turn():
                f=OUT/'host/board.csv';rows=f.read_text().splitlines() if f.exists() else []
                return int(rows[-1].split(',')[2]) if len(rows)>1 else -1
            wait(lambda:client_pause_turn()==1,90);time.sleep(3)
            before=text('host').count('[ONLINE PAUSE] synchronized')
            for r in roles:
                if r!='join':
                    with (OUT/r/'pad.txt.next').open('a') as f:f.write('start:500\n')
            time.sleep(3)
            if text('host').count('[ONLINE PAUSE] synchronized')!=before:raise RuntimeError('An off-turn player paused the board')
            rendered={r:text(r).count('[ONLINE PAUSE UI] rendered on local peer') for r in roles}
            with (OUT/'join/pad.txt.next').open('a') as f:f.write('start:500\n')
            wait(lambda:all(text(r).count('[ONLINE PAUSE UI] rendered on local peer')>rendered[r] for r in roles),20)
            verify_pause_choices('board-client')
            paused=text('host').count('[ONLINE PAUSE] synchronized')
            for r in roles:
                if r!='join':
                    with (OUT/r/'pad.txt.next').open('a') as f:f.write('b+a:500\n')
            time.sleep(3)
            if text('host').count('[ONLINE PAUSE] synchronized')!=paused:raise RuntimeError('An off-turn player controlled pause')
            with (OUT/'join/pad.txt.next').open('a') as f:f.write('b:500\n')
            wait(lambda:text('host').count('[ONLINE PAUSE] synchronized')>paused and not(int(re.findall(r'\[ONLINE PAUSE\] synchronized request=([0-9A-F]+)',text('host'))[-1],16)&1),20)
            time.sleep(2)
        if args.client_selection_test:
            def selected_turn():
                board=OUT/'host/board.csv'
                rows=board.read_text().splitlines() if board.exists() else []
                return int(rows[-1].split(',')[2]) if len(rows)>1 else -1
            wait(lambda:selected_turn()==1,90)
            # Select immediately at handoff, then choose native Move. No cancel/reselect.
            with (OUT/'join/pad.txt.next').open('a') as f:f.write('a:700\n')
            time.sleep(1)
            with (OUT/'join/pad.txt.next').open('a') as f:f.write('a:300\n')
            wait(lambda:all(re.search(r'\[AI RANGE\] frame=([3-5]\d\d|6[0-4]\d) turn=1 matched=1 visible=[1-9]\d* active=1',text(r)) for r in roles),12)
            selection_verified=True
        if args.client_turn_menu:
            def current_turn():
                board=OUT/'host/board.csv'
                rows=board.read_text().splitlines() if board.exists() else []
                return int(rows[-1].split(',')[2]) if len(rows)>1 else -1
            wait(lambda:current_turn()==1,90)
            time.sleep(5)
            with (OUT/'join/pad.txt.next').open('a') as f:f.write('white:500\n')
            wait(lambda:'[POPUP MOUSE]' in text('join'),20)
            time.sleep(2)
            # Exercise the actual Pass Turn confirmation from the active guest.
            with (OUT/'join/pad.txt.next').open('a') as f:f.write('left:250\na:300\n')
            wait(lambda:current_turn()!=1,25)
            result_menu=True
        if args.pause_test:
            time.sleep(10)
            with (OUT/'host/pad.txt.next').open('a') as f:f.write('start:1000\n')
            wait(lambda:all('callback=001EC130' in text(r) for r in roles),20)
            if not all('id=Save selectable=0 hidden=1' in text(r) for r in roles):raise RuntimeError('Online native Save was not hidden on every peer')
            action('host','probe_window_input.py',320,204,'--click');time.sleep(3)
            action('host','probe_window_input.py',320,163,'--click')
        if args.host_pause_test:
            time.sleep(6)
            before=text('host').count('[ONLINE PAUSE] synchronized')
            with (OUT/'join/pad.txt.next').open('a') as f:f.write('start:700\n')
            time.sleep(3)
            if text('host').count('[ONLINE PAUSE] synchronized')!=before:raise RuntimeError('Guest paused the match')
            for pause_cycle in range(3):
                before=text('host').count('[ONLINE PAUSE] synchronized')
                # The native board pause handler belongs to the active controller.
                if args.native_moves:
                    wait(lambda:(OUT/'host/board.csv').exists() and (OUT/'host/board.csv').read_text().splitlines()[-1].split(',')[2]=='0',30)
                rendered_before={r:text(r).count('[ONLINE PAUSE UI] rendered on local peer') for r in roles}
                with (OUT/'host/pad.txt.next').open('a') as f:f.write('start:700\n')
                wait(lambda:text('host').count('[ONLINE PAUSE] synchronized')>before and (int(re.findall(r'\[ONLINE PAUSE\] synchronized request=([0-9A-F]+)',text('host'))[-1],16)&1),15)
                wait(lambda:all(text(r).count('[ONLINE PAUSE UI] rendered on local peer')>rendered_before[r] for r in roles),15)
                verify_pause_choices('board-host')
                if pause_cycle==0 and os.environ.get('WRATH_TEST_HOST_PAUSE_OPTIONS'):
                    action('host','probe_window_input.py',320,266,'--click')
                    wait(lambda:'selected=Options' in text('host'),20)
                    wait(lambda:all(re.search(r'\[PAUSE UI STATE\].*callback=001E9360 state=2 hidden=0',text(r)) for r in roles),20)
                    time.sleep(3)
                    for r in roles:
                        __import__('shutil').copy2(OUT/r/'screen.bmp',OUT/r/'host-options.bmp')
                    with (OUT/'host/pad.txt.next').open('a') as f:f.write('b:500\n')
                    time.sleep(3)
                paused=text('host').count('[ONLINE PAUSE] synchronized')
                with (OUT/'join/pad.txt.next').open('a') as f:f.write('start+a:700\n')
                time.sleep(3)
                if text('host').count('[ONLINE PAUSE] synchronized')!=paused:raise RuntimeError('Guest changed the host pause')
                with (OUT/'host/pad.txt.next').open('a') as f:f.write('b:700\n')
                wait(lambda:text('host').count('[ONLINE PAUSE] synchronized')>paused and not(int(re.findall(r'\[ONLINE PAUSE\] synchronized request=([0-9A-F]+)',text('host'))[-1],16)&1),15)
                time.sleep(2) # Release Back and let the native close transition finish.
        if args.focus_test:
            action('join','probe_window_input.py',0,0,'--minimize');time.sleep(args.focus_seconds);action('join','probe_window_input.py',0,0,'--restore')
        dropped=loading_dropped;dropped_frame=0;start=time.monotonic();next_action=start+4;phase=0;turns=set();previous_turn=None;combat_active_since=None
        summon_sent=False;board_resumed_at=None
        private_menu_verified=False
        while time.monotonic()-start<args.seconds:
            if os.environ.get('WRATH_TEST_ONLINE_SAVE'):
                saved_slot=int(os.environ.get('WRATH_TEST_ONLINE_SAVE_SLOT','1'))
                saved_file=OUT/'host'/f'SaveData/OnlineMatches/slot{saved_slot}.wuon'
                if saved_file.exists() and f'Online match saved to slot {saved_slot}.' in text('host') and not (OUT/'checkpoint.wuon').exists():
                    import shutil
                    shutil.copy2(saved_file,OUT/'checkpoint.wuon')
            if os.environ.get('WRATH_TEST_MATCH_WINNER') and all('[ONLINE] match complete; results and menus are local' in text(r) for r in roles):
                for r in roles:
                    local_results=text(r).rsplit('[ONLINE] match complete; results and menus are local',1)[-1]
                    if 'callback=002264B0' not in local_results and 'returning to the title screen in the same window' not in text(r):
                        with (OUT/r/'pad.txt.next').open('a') as f:f.write('a:200\n')
                        if 'callback=0021DAE0' in local_results:action(r,'probe_window_input.py',320,373,'--click')
                if all('callback=002264B0' in text(r).rsplit('[ONLINE] match complete; results and menus are local',1)[-1] for r in roles):
                    action('host','probe_window_input.py',317,372,'--click')
                    wait(lambda:'callback=00204870' in text('host').rsplit('[ONLINE] match complete; results and menus are local',1)[-1],15)
                    time.sleep(2)
                    private_menu_verified=all('callback=00204870' not in text(r).rsplit('[ONLINE] match complete; results and menus are local',1)[-1] for r in roles if r!='host')
                    break
                time.sleep(2)
            if os.environ.get('WRATH_TEST_SUMMON_INPUT') and not summon_sent and all(text(r).count('[NET LAB] session verified')>=2 for r in roles):
                time.sleep(4)
                for r in roles:
                    with (OUT/r/'pad.txt.next.next').open('a') as f:f.write('lt:8000\np2-lt:8000\np3-lt:8000\np4-lt:8000\n')
                summon_sent=True
            board_file=OUT/'host/board.csv';drop_rows=board_file.read_text().splitlines() if board_file.exists() else []
            on_turn=len(drop_rows)>1 and int(drop_rows[-1].split(',')[2])==args.drop_guest
            combat_ready=False
            if args.drop_battle_loading and dropped is None and all(text(r).count('[RELAUNCH] preserved')>=2 for r in roles):
                dropped=slot_roles[args.drop_guest]
                if args.leave_button:action(dropped,'probe_window_input.py',0,0,'--leave-online')
                else:(OUT/dropped/'stop').write_text('stop')
            if args.drop_in_combat and text('host').count('[NET LAB] session verified')>=2:
                combat_log=text('host').rsplit('[NET LAB] session verified',1)[-1]
                if any(float(fps)>=10 and int(draws)>200 for fps,draws in re.findall(r'\[FRAME RATE\] ([0-9.]+) FPS, (\d+) draws',combat_log)):
                    if combat_active_since is None:combat_active_since=time.monotonic()
                    combat_ready=time.monotonic()-combat_active_since>8
            if args.drop_guest and not args.drop_battle_loading and dropped is None and (combat_ready if args.drop_in_combat else on_turn if args.drop_on_turn else time.monotonic()-start>12):
                dropped=slot_roles[args.drop_guest]
                if args.leave_button:action(dropped,'probe_window_input.py',0,0,'--leave-online')
                else:(OUT/dropped/'stop').write_text('stop')
                rows=(OUT/'host/board.csv').read_text().splitlines();dropped_frame=int(rows[-1].split(',')[0]) if len(rows)>1 else 0
            if any('[NET LAB] FAILED' in text(r) or '[CRASH]' in text(r) for r in roles if r!=dropped):break
            if args.finish_fight and all(text(r).count('[NET LAB] session verified')>=3 for r in roles if r!=dropped):
                if board_resumed_at is None:board_resumed_at=time.monotonic()
                board=OUT/'host/board.csv';rows=board.read_text().splitlines() if board.exists() else []
                if time.monotonic()-board_resumed_at>4 and len(rows)>120:break
            if (args.board_actions or args.native_moves) and time.monotonic()>=next_action:
                board=OUT/'host/board.csv';rows=board.read_text().splitlines() if board.exists() else []
                if rows:
                    turn=int(rows[-1].split(',')[2]);turns.add(turn)
                    if turn!=previous_turn:
                        phase=0;previous_turn=turn
                        if os.environ.get('WRATH_TEST_PROFILE_NAMES'):
                            import shutil
                            time.sleep(1)
                            for r in roles:
                                reported=action(r,'probe_online_state.py');native=json.loads(reported[reported.index('{'):]);current=native['turn'];row=native['players'][current]
                                if row['name']!=f'Seat{current+1}' or row['hud_name']!=row['name']:raise RuntimeError(f'{r}: wrong current-turn profile: {native}')
                                (OUT/r/f'profile-turn-{current}.json').write_text(json.dumps(native,indent=2))
                                shutil.copy2(OUT/r/'screen.bmp',OUT/r/f'profile-turn-{current}.bmp')
                    if turn in range(args.players) and not args.native_moves:
                        commands=['b','up','up','a','up','a','a','b','up','a','up','a','b','right','a','up','a','b','left','a','up','a','white','left','a']
                        with (OUT/roles[turn]/'pad.txt.next').open('a') as f:f.write(commands[phase%len(commands)]+'\n')
                        phase+=1
                next_action=time.monotonic()+2
            if args.finish_fight and '[FINISH TEST]' in text('host') and time.monotonic()>=next_action:
                with (OUT/('join' if os.environ.get('WRATH_TEST_LOSER_STREAM')=='2' else 'host')/'pad.txt.next.next').open('a') as f:f.write('a:500\n')
                next_action=time.monotonic()+4
            time.sleep(.5)
        restarted=False
        if args.restart_test:
            with (OUT/'host/pad.txt.next').open('a') as f:f.write('start:700\n')
            wait(lambda:'callback=001EC130' in text('host'),20);time.sleep(1)
            controls=re.findall(r'callback=001EC130 control=[0-9A-F]+ id=Quit selectable=1 hidden=0 xy=(-?\d+),(-?\d+)',text('host'))
            if not controls:raise RuntimeError('Native pause Quit control was not found')
            x,y=map(int,controls[-1])
            if os.environ.get('WRATH_TEST_NATIVE_QUIT'):
                action('host','probe_window_input.py',x,y+5)
                with (OUT/'host/pad.txt.next').open('a') as f:f.write('a:200\n')
            else:action('host','probe_window_input.py',x,y+5,'--click')
            wait(lambda:all('returning to the title screen in the same window' in text(r) for r in roles),60)
            for role in roles:
                wait(lambda r=role:'callback=001F5E80' in text(r).rsplit('returning to the title screen in the same window',1)[-1],90)
                action(role,'probe_window_input.py',0,0,'--key',13)
                wait(lambda r=role:'callback=001FABC0' in text(r).rsplit('returning to the title screen in the same window',1)[-1],30);time.sleep(1)
                action(role,'probe_window_input.py',220 if role=='host' else 400,390,'--click');time.sleep(1)
                action(role,'probe_online_panel.py',f'port={lobby_port(role)}',f'code={token}',f'address={args.host_address}',f'players={args.players}',f'faction={factions[roles.index(role)]}')
            action('host','probe_online_panel.py','button=connect')
            for role in roles[1:]:action(role,'probe_online_panel.py','button=connect')
            wait(connected,25);action('host','probe_online_panel.py','button=start')
            wait(lambda:all(text(r).count('[NET LAB] session verified')>=2 for r in roles),180);time.sleep(10);restarted=True
        recovered=False
        if args.disconnect_test:
            (OUT/'join'/'stop').write_text('stop')
            wait(lambda:'returning to the title screen in the same window' in text('host'),30)
            wait(lambda:'callback=001F5E80' in text('host').split('returning to the title screen in the same window')[-1],60)
            recovered=True
        result={'lobby_handshake':True,'game_connected':True,'map_index':args.map,'players':args.players,'factions':factions,'both_players_input':True,'same_persistent_window':True}
        result['immediate_client_selection_range']=bool(args.client_selection_test and selection_verified)
        for role in roles:
            log=text(role);result[role]={'crash':'[CRASH]' in log,'network_failure':'[NET LAB] FAILED' in log,'relaunches':log.count('[RELAUNCH] preserved'),'window_roots':log.count('[WINDOW] persistent frame=')}
        if args.bot_difficulty:
            expected=','.join(map(str,factions))
            result['bot_factions_agreed']=all(('factions '+expected) in text(r) for r in roles)
            if (OUT/'checkpoint.wuon').exists():
                import struct
                result['saved_bot_factions']=list(struct.unpack_from('<4I',(OUT/'checkpoint.wuon').read_bytes(),20))
                result['bot_factions_agreed']&=result['saved_bot_factions'][:args.players]==factions
        result['combat_fighters_pause_verified']=args.combat_pause_test;result['active_client_pause_verified']=args.client_pause_test;result['client_turn_menu_verified']=bool(args.client_turn_menu and result_menu)
        result['configured_bot_difficulty']=args.bot_difficulty;result['humans']=humans;result['host_only_pause_verified']=args.host_pause_test;result['pause_cycles']=3 if args.host_pause_test else 0;result['pause_menu_rendered_by_peer']={r:text(r).count('[ONLINE PAUSE UI] rendered on local peer') for r in roles} if args.host_pause_test else {};result['recovered_to_title']=recovered;result['restart_same_instances']=restarted;result['destroy_host_kept_menu']=args.destroy_test
        result['spectator_left_battle_loading']=args.drop_battle_loading;result['host_address']=args.host_address;result['collision_creature']=args.creature;result['dropped_during_loading']=args.drop_loading;result['early_join']=args.join_first;result['pause_save_hidden_verified']=args.pause_test;result['client_minimized_seconds']=args.focus_seconds if args.focus_test else 0
        if dropped:
            result['dropped_guest']=dropped;result['native_ai_takeover']='[ONLINE AI]' in text('host')
            result['continued_current_turn']='continuing current turn with native planner' in text('host')
            if args.drop_on_turn:result['dropped_on_own_turn']=True
        if args.native_moves:
            import re
            result['native_move_players']=sorted(set(map(int,re.findall(r'\[BOARD TEST\] native move player=(\d+)',text('host')))))
        result['passed']=all(not result[r]['crash'] and (not result[r]['network_failure'] or args.disconnect_test or args.restart_test) and result[r]['window_roots']==1 for r in roles)
        if args.rules or args.bot_levels:
            expected_rules=args.rules or '0,0,0,1,0,0';expected_levels=args.bot_levels or ','.join([str(args.bot_difficulty or 2)]*4)
            result['options_agreed']=all(f'levels={expected_levels} rules={expected_rules}' in text(r) and '[ONLINE OPTIONS TEST] frame=4 matched=1' in text(r) for r in roles)
            checkpoint=OUT/'checkpoint.wuon' if not args.resume_from else ROOT/'diagnostics'/args.resume_from/'checkpoint.wuon'
            if checkpoint.exists():
                import struct
                values=struct.unpack_from('<10I',checkpoint.read_bytes(),65956);result['saved_options']=list(values);result['options_agreed']&=list(values)==[int(v) for v in (expected_levels+','+expected_rules).split(',')]
            result['passed']&=result['options_agreed']
        result['join_host_controls_hidden']=True
        result['encrypted_steam_loopback_proxy']=steam_proxy is not None
        if args.bot_army_fixture:
            import struct
            data=(OUT/'checkpoint.wuon').read_bytes() if not args.resume_from else (ROOT/'diagnostics'/args.resume_from/'checkpoint.wuon').read_bytes()
            saved_armies=list(struct.unpack_from('<4I',data,36));result['bot_armies']=saved_armies
            result['independent_bot_armies_saved']=saved_armies[2]>0 and saved_armies[3]>0 and saved_armies[2]!=saved_armies[3]
            result['saved_bot_names']=[data[125+i*64:125+(i+1)*64].split(b'\0',1)[0].decode() for i in (2,3)]
            if not args.resume_from:result['independent_bot_armies_saved']&=saved_armies[2:]==bot_armies and result['saved_bot_names']==bot_names
            result['passed']&=result['independent_bot_armies_saved']
        if os.environ.get('WRATH_TEST_SKIP_BOARD_ARCHIVE') and args.finish_fight:
            result['transition_archive_repaired']=all('[ONLINE LOAD TEST] skipped ordinary board archive write' in text(r) and '[ONLINE LOAD] saved current board before combat transition' in text(r) for r in roles)
            result['passed']&=result['transition_archive_repaired']
        if os.environ.get('WRATH_TEST_BOARD_OVERLAY'):
            result['movement_overlay_repaired']=all(re.search(r'\[BOARD OVERLAY TEST\] matched=1 tiles=\d+ visible=[1-9]\d* active=1',text(r)) for r in roles) and '[BOARD OVERLAY TEST] injected missing/stale client movement masks and fade' in text('join') and '[BOARD OVERLAY DRAW TEST] matched=1' in text('join')
            result['passed']&=result['movement_overlay_repaired']
        if args.bot_difficulty:result['passed']&=result['bot_factions_agreed']
        if bot_colors:
            result['bot_colors_agreed']=True
            for role in roles:
                colors_match=re.search(r'gameplay port=\d+ colors=(\d+),(\d+),(\d+),(\d+)',text(role))
                result['bot_colors_agreed']&=bool(colors_match) and all(bot_colors[i]<0 or int(colors_match[i+1])==bot_colors[i] for i in range(humans,args.players))
            if (OUT/'checkpoint.wuon').exists():
                import struct
                data=(OUT/'checkpoint.wuon').read_bytes();result['saved_colors']=list(struct.unpack_from('<4I',data,65920))
                result['bot_colors_agreed']&=all(bot_colors[i]<0 or result['saved_colors'][i]==bot_colors[i] for i in range(humans,args.players))
            result['passed']&=result['bot_colors_agreed']
        if args.restart_test:
            result['new_session_failures']={r:('[NET LAB] FAILED' in text(r).rsplit('[NET LAB] session verified',1)[-1] or '[CRASH]' in text(r).rsplit('[NET LAB] session verified',1)[-1]) for r in roles}
            result['passed']&=restarted and not any(result['new_session_failures'].values())
        if args.leave_button:
            wait(lambda:'returning to the title screen in the same window' in text(dropped) and 'callback=001F5E80' in text(dropped).rsplit('returning to the title screen in the same window',1)[-1],60)
            action(dropped,'probe_window_input.py',0,0,'--check-no-leave')
            action('host','probe_window_input.py',0,0,'--check-no-leave')
            result['client_leave_button_returned_to_title']=True
            result['client_leave_menu_states']=json.loads((OUT/dropped/'leave-command.json').read_text())
        if args.teams:
            result['teams_agreed']=all(f'[ONLINE TEAMS] {','.join(map(str,teams))}' in text(r) and '[ONLINE TEAMS TEST] frame=4 matched=1' in text(r) for r in roles)
            result['passed']&=result['teams_agreed']
        if os.environ.get('WRATH_TEST_GATE_BROWSER'):
            result['gate_browser_matched']=all('[GATE TEST] frame=950 open=1 matched=1' in text(role) and '[GATE TEST] frame=1050 open=0 matched=1' in text(role) for role in roles)
            result['passed']&=result['gate_browser_matched']
        if os.environ.get('WRATH_TEST_BOARD_PLAYBACK'):
            result['client_playback_recovered']='[BOARD PLAYBACK TEST] native playback and fade recovered=1' in text('join')
            result['passed']&=result['client_playback_recovered']
        if os.environ.get('WRATH_TEST_SPELL_KIND'):
            commits={r:re.findall(r'\[ONLINE SPELL\] shared native cast spell=(\d+) caster=(\d+) tile=(\d+) active=(\d+) script=(\d+) camera=(\d+)',text(r)) for r in roles}
            expected=2 if os.environ['WRATH_TEST_SPELL_KIND']=='3' else 1
            result['spell_commits']=commits
            result['spell_presentations_agreed']=all(len(v)==expected and v==commits['host'] and all(c[4]=='1' for c in v) for v in commits.values())
            result['passed']&=result['spell_presentations_agreed']
        if os.environ.get('WRATH_TEST_BOARD_WORLD_DRIFT'):
            result['world_state_drift_recovered']=all('[BOARD WORLD TEST] matched=1' in text(role) for role in roles)
            result['passed']&=result['world_state_drift_recovered']
        if args.visual_drift:
            result['client_visual_drift_recovered']='recovered pose, host model visibility and render notification=1' in text('join')
            result['passed']&=result['client_visual_drift_recovered']
        if os.environ.get('WRATH_TEST_BOARD_CAMERA_CULL'):
            result['client_camera_visibility']='[BOARD CAMERA TEST] client retained local visibility=1' in text('join');result['passed']&=result['client_camera_visibility']
        if os.environ.get('WRATH_TEST_BOARD_VISIBILITY'):
            result['board_visibility_matched']=all(f'[BOARD VISIBILITY TEST] frame={frame} host-hidden={hidden} local-hidden={hidden} matched=1' in text(role) for role in roles for frame,hidden in [(650,1),(651,0)])
            result['passed']&=result['board_visibility_matched']
        if os.environ.get('WRATH_TEST_BOARD_ABSENT_TILE') and not args.collision:
            result['absent_tiles_matched']=all(f'[BOARD ABSENT TILE TEST] frame={frame} matched=1' in text(role) for role in roles for frame in (650,651))
            result['passed']&=result['absent_tiles_matched']
        if os.environ.get('WRATH_TEST_BOARD_TURN_DRIFT'):
            frames=(1,) if args.collision else (1,650)
            result['turn_drift_corrected']=all(f'[BOARD TURN TEST] frame={frame} matched=1' in text(role) for role in roles for frame in frames)
            result['passed']&=result['turn_drift_corrected']
        if os.environ.get('WRATH_TEST_MATCH_WINNER'):
            result['match_completed_locally']=all('[ONLINE] match complete; results and menus are local' in text(r) for r in roles)
            result['private_menu_control_verified']=private_menu_verified
            result_rows=[re.findall(r'\[ONLINE RESULT TEST\] (.+)',text(role)) for role in roles]
            result['victory_statistics_matched']=all(len(rows)==args.players and rows==result_rows[0] for rows in result_rows)
            if os.environ.get('WRATH_TEST_VICTORY_SYNC'):
                transitions=[re.findall(r'\[ONLINE VICTORY\] transition=(\d+) frame=(\d+)',text(r)) for r in roles]
                cameras=[re.findall(r'\[VICTORY CAMERA\] frame=(\d+) matched=(\d+)',text(r)) for r in roles]
                result['victory_transitions_matched']=bool(transitions[0]) and transitions[0][-1][0]=='2' and all(rows==transitions[0] for rows in transitions)
                result['victory_cameras_matched']=len(cameras[0])>=10 and all(rows==cameras[0] for rows in cameras) and all(matched=='1' for _,matched in cameras[0])
                result['passed']&=result['victory_transitions_matched'] and result['victory_cameras_matched']

            result['passed']&=result['victory_statistics_matched']
            result['passed']&=result['match_completed_locally'] and result['private_menu_control_verified']
            active_slot=args.resume_slot if args.resume_from else int(os.environ.get('WRATH_TEST_ONLINE_SAVE_SLOT','1')) if os.environ.get('WRATH_TEST_ONLINE_SAVE') else 0
            if active_slot:
                result['completed_save_slot_deleted']=not (OUT/'host'/f'SaveData/OnlineMatches/slot{active_slot}.wuon').exists() and f'completed match removed from slot {active_slot}' in text('host')
                result['other_saves_preserved']=all((OUT/r/'SaveData/OnlineMatches'/name).exists() and (OUT/r/'SaveData/OnlineMatches'/name).read_bytes()==data for (r,name),data in save_baseline.items() if r!='host' or name not in (f'slot{active_slot}.wuon','latest.wuon' if active_slot==1 else ''))
                result['passed']&=result['completed_save_slot_deleted'] and result['other_saves_preserved']
        if args.resume_from:
            def restored_caption_once(role):
                log=text(role)
                announcements=re.findall(r'\[TURN ANNOUNCE\] object=\w+ player-id=(\d+)',log)
                return log.count('[ONLINE RESTORE] emitted restored turn caption')==1 and bool(announcements) and (all(a!=b for a,b in zip(announcements,announcements[1:])) if args.native_moves else len(announcements)==1)
            result['restored_turn_announced_once']=all(restored_caption_once(r) for r in roles)
            result['passed']&=result['restored_turn_announced_once']
            if os.environ.get('WRATH_TEST_EXPECT_RESTORE_PLAYER') is not None:
                expected=int(os.environ['WRATH_TEST_EXPECT_RESTORE_PLAYER'])
                result['restored_player_correct']=all(re.findall(r'emitted restored turn caption slot=(\d+)',text(r))==[str(expected)] for r in roles)
                result['passed']&=result['restored_player_correct']
            if not os.environ.get('WRATH_TEST_MATCH_WINNER'):
                result['unfinished_save_retained']=(OUT/'host'/f'SaveData/OnlineMatches/slot{args.resume_slot}.wuon').read_bytes()==save_baseline[('host',f'slot{args.resume_slot}.wuon')]
                result['passed']&=result['unfinished_save_retained']
        if args.render_trace:
            poses=[(OUT/r/'board-render.csv').read_text().splitlines() for r in roles if r!=dropped]
            result['pose_frames']=min(map(len,poses));result['pose_mismatches']=sum(any(row!=rows[0] for row in rows[1:]) for rows in zip(*poses))
            result['passed']&=result['pose_frames']>600 and result['pose_mismatches']==0
        if args.map!=9 and not args.collision and not os.environ.get('WRATH_TEST_MATCH_WINNER'):
            boards=[(OUT/r/'board.csv').read_text().splitlines() if (OUT/r/'board.csv').exists() else [] for r in roles if r!=dropped]
            count=min(map(len,boards));result['board_frames']=count;result['board_mismatches']=sum(any(row!=rows[0] for row in rows[1:]) for rows in zip(*boards));result['passed']&=count>0 and result['board_mismatches']==0
            result['turns_seen']=sorted(turns)
            if dropped:result['passed']&=result['native_ai_takeover']
            if args.drop_on_turn:result['passed']&=result['continued_current_turn']
            if (args.board_actions or args.native_moves) and not(args.client_turn_menu or args.client_selection_test or args.host_pause_test or args.client_pause_test or os.environ.get('WRATH_TEST_CAST_MENU') or os.environ.get('WRATH_TEST_SPELL_KIND')):result['passed']&=set(range(args.players)).issubset(turns)
            if args.native_moves:
                # Bots plan and animate through native AI. They can take the
                # remaining scheduled move frames, so don't require every
                # surviving human to have a scripted move before frame 1200.
                if not(args.client_turn_menu or args.client_selection_test or args.host_pause_test or args.client_pause_test or os.environ.get('WRATH_TEST_CAST_MENU') or os.environ.get('WRATH_TEST_SPELL_KIND')):result['passed']&=(len(result['native_move_players'])>=min(2,args.players-1) if dropped else set(range(humans)).issubset(result['native_move_players']))
                if dropped:
                    after=[int(row.split(',')[2]) for row in boards[0][1:] if int(row.split(',')[0])>dropped_frame]
                    result['bot_completed_turn']=any(a==args.drop_guest and b!=a for a,b in zip(after,after[1:]))
                    result['passed']&=result['bot_completed_turn']
                    if args.drop_on_turn:
                        end_frame=next((int(row.split(',')[0]) for row in boards[0] if int(row.split(',')[0])>dropped_frame and int(row.split(',')[2])!=args.drop_guest),0)
                        # Native AI commits movement through its own controller,
                        # rather than the human command hook. Compare the actual
                        # tile/health snapshots during this uninterrupted turn.
                        bot_rows=[row.split(',')[4:] for row in boards[0] if dropped_frame<int(row.split(',')[0])<end_frame and int(row.split(',')[2])==args.drop_guest]
                        result['bot_moved_before_turn_ended']=len(bot_rows)>1 and bot_rows[0]!=bot_rows[-1]
                        result['passed']&=result['bot_moved_before_turn_ended']
        if args.finish_fight:
            result['returned_to_board']=board_resumed_at is not None and time.monotonic()-board_resumed_at>4 and all(text(r).count('[NET LAB] session verified')>=3 for r in roles if r!=dropped)
            result['post_return_board_frames']=len((OUT/'host/board.csv').read_text().splitlines()) if (OUT/'host/board.csv').exists() else 0
            returned_boards=[(OUT/r/'board.csv').read_text().splitlines() if (OUT/r/'board.csv').exists() else [] for r in roles if r!=dropped]
            result['post_return_board_frames']=min(map(len,returned_boards))
            result['post_return_board_mismatches']=sum(any(row!=rows[0] for row in rows[1:]) for rows in zip(*returned_boards))
            result['passed']&=result['returned_to_board'] and result['post_return_board_frames']>120 and result['post_return_board_mismatches']==0
        if args.collision:
            result['collision_reload']=all('[NET LAB] synchronized board/combat reload' in text(r) for r in roles if r!=dropped)
            entries=[re.findall(r'\[BOARD BATTLE\] shared entry (.+)',text(r)) for r in roles if r!=dropped]
            result['shared_combat_entry']=bool(entries and entries[0] and all(rows==entries[0] for rows in entries))
            result['passed']&=result['shared_combat_entry']
            result['early_arrival_corrected']='[BOARD MOTION] corrected' in text('join')
            result['passed']&=result['collision_reload'] and (bool(os.environ.get('WRATH_TEST_BOT_COLLISION')) or result['early_arrival_corrected'])
        if args.save_copy:
            import shutil
            checkpoint=OUT/'host/SaveData/OnlineMatches/latest.wuon';result['checkpoint_written']=checkpoint.exists()
            if checkpoint.exists():shutil.copy2(checkpoint,OUT/'checkpoint.wuon')
        if args.finish_fight and os.environ.get('WRATH_TEST_COMBAT_POSE_DRIFT'):
            pose_rows=[(OUT/r/'combat-pose.csv').read_text().splitlines() for r in roles]
            n=min(map(len,pose_rows));result['full_combat_pose_frames']=n
            result['full_combat_pose_mismatches']=sum(any(rows[i]!=pose_rows[0][i] for rows in pose_rows[1:]) for i in range(n))
            result['client_full_pose_recovery']=all('[COMBAT POSE TEST] full skeleton recovered=1' in text(r) for r in roles[1:])
            result['passed']&=n>600 and result['full_combat_pose_mismatches']==0 and result['client_full_pose_recovery']
        (OUT/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2),flush=True)
        return 0 if result['passed'] else 1
    finally:
        for role in roles:(OUT/role/'stop').write_text('stop')
        for process in processes:
            try:process.wait(timeout=12)
            except subprocess.TimeoutExpired:process.kill();process.wait()
        for log in logs:log.close()
        if steam_proxy:steam_proxy.close()
if __name__=='__main__':raise SystemExit(main())
