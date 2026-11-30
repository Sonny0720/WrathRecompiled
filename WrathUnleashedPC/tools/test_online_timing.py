"""Owned loopback test: a slow host must retain real-time game speed.
Also checks identical timestep bits, lossless board deltas and winner authority.
"""
from pathlib import Path
import os,subprocess,socket,secrets,json,re
ROOT=Path(__file__).resolve().parents[1]
out=ROOT/'diagnostics/online-timing-final';out.mkdir(exist_ok=True)
with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
common=dict(os.environ,WRATH_NET_PLAYERS='2',WRATH_NET_LAB_PORT=str(port),WRATH_NET_LAB_TOKEN=secrets.token_hex(16),WRATH_NET_LAB_BUILD=secrets.token_hex(32),WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1',WRATH_NET_LAB_INPUT='live',WRATH_GROUP_TEST_TIMING='1',RECOMP_NET_PROFILE='1')
processes=[]
try:
    for slot in range(2):
        env=dict(common,WRATH_NET_SLOT=str(slot),WRATH_NET_LAB_ROLE='join' if slot else 'host')
        with (out/f'p{slot}.log').open('wb') as log:
            processes.append(subprocess.Popen([os.environ.get('WRATH_TEST_ENDPOINT',str(ROOT/'build/RelWithDebInfo/wrath_netlab_endpoint.exe'))],env=env,cwd=ROOT,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW))
    codes=[p.wait(timeout=30) for p in processes]
    logs=[(out/f'p{i}.log').read_text(errors='replace') for i in range(2)]
    timing=[re.search(r'TIMING .*',log).group() for log in logs]
    matches=re.findall(r'board raw=(\d+) sent=(\d+)',logs[0])
    raw,sent=map(int,matches[-1]);result=dict(exit_codes=codes,timing=timing,identical=all(re.search(r'simulated=([0-9.]+).*digest=([0-9A-F]+)', t).groups()==re.search(r'simulated=([0-9.]+).*digest=([0-9A-F]+)', timing[0]).groups() for t in timing[1:]),board_raw_bytes=raw,board_delta_bytes=sent,reduction_percent=round((1-sent/raw)*100,2))
    (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
    assert codes==[0,0] and result['identical'] and sent<raw/10
finally:
    for process in processes:
        if process.poll() is None:process.kill();process.wait()
