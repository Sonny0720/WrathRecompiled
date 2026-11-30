"""Exercise the actual loopback protocol and its terminal rejection paths."""
from pathlib import Path
import json,os,secrets,socket,struct,subprocess,time
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'diagnostics/netlab-protocol'
def port():
    with socket.socket() as s:s.bind(('127.0.0.1',0));return s.getsockname()[1]
def read(s,n):
    data=b''
    while len(data)<n:
        b=s.recv(n-len(data))
        if not b:raise EOFError()
        data+=b
    return data
def main():
    OUT.mkdir(exist_ok=True);exe=ROOT/'build/RelWithDebInfo/wrath_netlab_endpoint.exe';results=[]
    def launch(name,role,p,token,build,extra=None):
        env=os.environ.copy();env.update(WRATH_NET_LAB_ROLE=role,WRATH_NET_LAB_PORT=str(p),WRATH_NET_LAB_TOKEN=token,WRATH_NET_LAB_BUILD=build,WRATH_NET_LAB_TRACE=str(OUT/(name+'.csv')))
        if extra:env.update(extra)
        log=(OUT/(name+'.log')).open('wb')
        proc=subprocess.Popen([str(exe)],cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
        log.close();return proc
    for name in ['agreement','wrong-token','wrong-build','state-agreement','state-mismatch','relaunch-barrier','fighter-correction','authoritative-input','excessive-pose-drift']:
        p=port();token=secrets.token_hex(16);build=secrets.token_hex(32)
        extra={'WRATH_NET_LAB_VERIFY_STATE':'1'} if name.startswith('state-') else {}
        if name=='relaunch-barrier':extra['WRATH_NET_LAB_TEST_RELAUNCH']='1'
        if name in ['fighter-correction','excessive-pose-drift']:extra.update(WRATH_NET_LAB_RECONCILE='1',WRATH_NET_LAB_TEST_RECONCILE='1')
        if name=='excessive-pose-drift':extra['WRATH_NET_LAB_TEST_BAD_POSE']='1'
        if name=='authoritative-input':extra.update(WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_TEST_RECONCILE='1')
        host=launch(name+'-host','host',p,token,build,extra)
        join=launch(name+'-join','join',p,secrets.token_hex(16) if name=='wrong-token' else token,secrets.token_hex(32) if name=='wrong-build' else build,dict(extra,WRATH_NET_LAB_TEST_STATE_SALT='1' if name=='state-mismatch' else '0'))
        try:
            codes=[host.wait(timeout=20),join.wait(timeout=20)]
            expected=0 if name in ['agreement','state-agreement','relaunch-barrier','fighter-correction','authoritative-input'] else 81
            results.append(dict(test=name,passed=codes==[expected,expected],exit_codes=codes))
        finally:
            for proc in [host,join]:
                if proc.poll() is None:proc.kill();proc.wait()
    for name in ['out-of-order','disconnect']:
        p=port();token=secrets.token_hex(16);build=secrets.token_hex(32);host=launch(name,'host',p,token,build)
        try:
            start=time.monotonic()
            while True:
                try:s=socket.create_connection(('127.0.0.1',p),timeout=2);break
                except OSError:
                    if time.monotonic()-start>10:raise
                    time.sleep(.05)
            with s:
                s.sendall(b'WULAB001'+token.encode()+build.encode()+struct.pack('<I',1));read(s,108);packet=read(s,36)
                if name=='out-of-order':
                    malformed=bytearray(packet);struct.pack_into('<II',malformed,4,999,1)
                    h=2166136261
                    for b in malformed[:32]:h=((h^b)*16777619)&0xffffffff
                    struct.pack_into('<I',malformed,32,h);s.sendall(malformed)
            code=host.wait(timeout=10);results.append(dict(test=name,passed=code==81,exit_code=code))
        finally:
            if host.poll() is None:host.kill();host.wait()
    (OUT/'results.json').write_text(json.dumps(results,indent=2));print(json.dumps(results,indent=2))
    return 0 if all(r['passed'] for r in results) else 1
if __name__=='__main__':raise SystemExit(main())
