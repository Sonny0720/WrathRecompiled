"""Exercise actual host-routed transport with 2, 3 and 4 isolated endpoints."""
from pathlib import Path
import os,subprocess,socket,secrets,json,time
ROOT=Path(__file__).resolve().parents[1];OUT=(ROOT/'diagnostics'/os.environ.get('WRATH_PROTOCOL_OUTPUT','netgroup-protocol')).resolve()
if not OUT.is_relative_to(ROOT/'diagnostics'):raise ValueError('Diagnostic output must stay inside diagnostics')
OUT.mkdir(exist_ok=True)
results=[]
case_filter=os.environ.get("WRATH_PROTOCOL_CASE")
for case,count in [('combat-pose',4),('board-outline',4),('intro-human',4),('intro-mixed',4),('intro-ai',4),('combat-pause-filter',4),('pause-ui',3),('client-end-turn',2),('client-end-turn',3),('paused-census',2),('slow-combat-load',2),('slow-board-load',2),('auxiliary-skew',2),('auxiliary-persistent',2),('auxiliary-primary',2),('invalid-board-phase',2),('invalid-board-phase',4),('residual-board-load',2),('residual-board-load',4),('host-first-board-load',2),('host-first-board-load',4),('early-board-load',2),('early-board-load',4),('host-first-combat-load',2),('host-first-combat-load',4),('long-combat-result',2),('early-combat-load',2),('early-combat-load',4),('board-move-batch',2),('board-move-batch',4),('terminal-ai',2),('terminal-lifecycle',2),('terminal-lifecycle',4),('final-check-client',2),('final-check-host',2),('final-check-all',4),('pause-filter',3),('agreement',2),('agreement',3),('agreement',4),('state-mismatch',4),('disconnect',3),('silent-disconnect',3),('host-leaves',3),('wrong-build',3),('delayed-start',3),('missing-startup',4)]:
    if case_filter and case!=case_filter:continue
    with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
    token=secrets.token_hex(16);build=secrets.token_hex(32);processes=[]
    try:
        for slot in range(count-(1 if case=='missing-startup' else 0)):
            env=os.environ.copy();env.update(WRATH_NET_PLAYERS=str(count),WRATH_NET_SLOT=str(slot),WRATH_NET_LAB_ROLE='join' if slot else 'host',WRATH_NET_LAB_PORT=str(port),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1')
            if case=='client-end-turn':env.update(WRATH_GROUP_TEST_CLIENT_END_TURN='1',WRATH_NET_LAB_INPUT='live')
            if case.startswith('auxiliary-'):env['WRATH_GROUP_TEST_AUXILIARY']={'auxiliary-skew':'skew','auxiliary-persistent':'persistent','auxiliary-primary':'primary'}[case]
            if case in ['slow-combat-load','slow-board-load']:
                env.update(WRATH_GROUP_TEST_HOST_LOAD='1',WRATH_GROUP_TEST_SLOW_LOAD='1',WRATH_NET_LAB_INPUT='live')
                if case=='slow-board-load':env['WRATH_GROUP_TEST_BOARD_LOAD']='1'
            if case=='invalid-board-phase':env.update(WRATH_GROUP_TEST_NO_LOAD='1',WRATH_GROUP_TEST_RESIDUAL_LOAD='1',WRATH_GROUP_TEST_BOARD_LOAD='1',WRATH_GROUP_TEST_HOST_LOAD='1',WRATH_NET_LAB_INPUT='live')
            if case=='residual-board-load':env.update(WRATH_GROUP_TEST_RESIDUAL_LOAD='1',WRATH_GROUP_TEST_BOARD_LOAD='1',WRATH_GROUP_TEST_HOST_LOAD='1',WRATH_NET_LAB_INPUT='live')
            if case=='host-first-board-load':env.update(WRATH_GROUP_TEST_BOARD_LOAD='1',WRATH_GROUP_TEST_HOST_LOAD='1',WRATH_NET_LAB_INPUT='live')
            if case=='early-board-load':env.update(WRATH_GROUP_TEST_BOARD_LOAD='1',WRATH_GROUP_TEST_EARLY_LOAD='1',WRATH_NET_LAB_INPUT='live')
            if case=='host-first-combat-load':env.update(WRATH_GROUP_TEST_HOST_LOAD='1',WRATH_NET_LAB_INPUT='live')
            if case=='long-combat-result':env.update(WRATH_GROUP_TEST_EARLY_LOAD='1',WRATH_GROUP_TEST_LONG_RESULT='1',WRATH_NET_LAB_INPUT='live')
            if case=='early-combat-load':env.update(WRATH_GROUP_TEST_EARLY_LOAD='1',WRATH_NET_LAB_INPUT='live')
            if case=='board-move-batch':env['WRATH_GROUP_TEST_MOVE_BATCH']='1'
            if case in ['terminal-lifecycle','terminal-ai']:env['WRATH_GROUP_TEST_TERMINAL']='1'
            if case=='terminal-ai':env['WRATH_GROUP_TEST_TERMINAL_AI']='1'
            if case.startswith('final-check-'):
                env['WRATH_GROUP_FINAL_CHECK_OMIT']='0' if case=='final-check-host' else 'all' if case=='final-check-all' else '1'
            if case=='paused-census':env['WRATH_GROUP_TEST_PAUSED_CENSUS']='1'
            if case=='combat-pose':env['WRATH_GROUP_TEST_COMBAT_POSE']='1'
            if case=='board-outline':env.update(WRATH_GROUP_TEST_COMBAT_POSE='1',WRATH_GROUP_TEST_BOARD_OUTLINE='1')
            if case.startswith('intro-'):env['WRATH_GROUP_TEST_INTRO_SKIP']=case.removeprefix('intro-')
            if case=='combat-pause-filter':env.update(WRATH_GROUP_TEST_COMBAT_PAUSE='1',WRATH_NET_LAB_INPUT='live')
            if case=='pause-ui':env['WRATH_GROUP_TEST_PAUSE_UI']='1'
            if case=='pause-filter':env.update(WRATH_GROUP_TEST_PAUSE_FILTER='1',WRATH_NET_LAB_INPUT='live')
            if case=='missing-startup':env.update(WRATH_NET_STARTUP_GRACE_MS='1500',WRATH_GROUP_MISSING_START='1')
            if case=='state-mismatch':env['WRATH_GROUP_TEST_BAD_STATE']='1'
            if case=='delayed-start' and slot==count-1:env['WRATH_GROUP_START_DELAY']='1'
            if case=='disconnect':env['WRATH_GROUP_TEST_DROP']='1'
            if case=='host-leaves':env['WRATH_GROUP_TEST_DROP_HOST']='1'
            if case=='silent-disconnect':env['WRATH_GROUP_TEST_SILENT']='1'
            if case=='wrong-build' and slot==count-1:env['WRATH_NET_LAB_BUILD']=secrets.token_hex(32)
            with (OUT/f'{case}-{count}-p{slot+1}.log').open('wb') as log:processes.append(subprocess.Popen([os.environ.get('WRATH_TEST_ENDPOINT',str(ROOT/'build/RelWithDebInfo/wrath_netlab_endpoint.exe'))],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
        codes=[p.wait(timeout=45) for p in processes];expected=([0]+[81]*(count-1)) if case in ['invalid-board-phase','auxiliary-persistent','auxiliary-primary'] else [0]*(count-1) if case=='missing-startup' else [0]*count if case in ['combat-pose','board-outline','intro-human','intro-mixed','intro-ai','combat-pause-filter','pause-ui','client-end-turn','paused-census','slow-combat-load','slow-board-load','auxiliary-skew','residual-board-load','host-first-board-load','early-board-load','host-first-combat-load','early-combat-load','long-combat-result','board-move-batch','agreement','delayed-start','pause-filter','terminal-lifecycle','terminal-ai','final-check-client','final-check-host','final-check-all'] else ([0]*(count-1)+[17] if case in ['disconnect','silent-disconnect'] else ([17]+[81]*(count-1) if case=='host-leaves' else [81]*count));results.append(dict(test=case,players=count,exit_codes=codes,passed=codes==expected))
    finally:
        for p in processes:
            if p.poll() is None:p.kill();p.wait()
(OUT/'results.json').write_text(json.dumps(results,indent=2));print(json.dumps(results,indent=2));raise SystemExit(not all(r['passed'] for r in results))
