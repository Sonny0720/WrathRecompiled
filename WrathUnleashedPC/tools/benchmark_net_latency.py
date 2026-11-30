"""Run only owned local endpoints through a constant-delay TCP relay."""
from pathlib import Path
import asyncio,os,secrets,socket,json,argparse,time,re
ROOT=Path(__file__).resolve().parents[1]
async def main():
 p=argparse.ArgumentParser();p.add_argument('--label',required=True);p.add_argument('--packet-batch-ms',type=float,default=0);p.add_argument('--startup-stall',action='store_true');p.add_argument('--precise-timer',action='store_true');p.add_argument('--legacy-pacing',action='store_true');p.add_argument('--recover-client',action='store_true');p.add_argument('--warmup',type=float,default=1);p.add_argument('--steam-proxy',action='store_true');p.add_argument('--players',type=int,choices=[2,3,4],default=2);p.add_argument('--input-latency',action='store_true');p.add_argument('--slow-client-ms',type=int,default=0);p.add_argument('--fast-host',action='store_true');p.add_argument('--jitter',action='store_true');p.add_argument('--legacy-buffered',action='store_true');p.add_argument('--rtt',type=float,default=50);p.add_argument('--seconds',type=float,default=10);a=p.parse_args()
 out=(ROOT/'diagnostics'/a.label).resolve();assert out.is_relative_to(ROOT/'diagnostics');out.mkdir(parents=True,exist_ok=True)
 with socket.socket() as reserve:reserve.bind(('127.0.0.1',0));port=reserve.getsockname()[1]
 async def pipe(reader,writer):
  queue=asyncio.Queue()
  async def read():
   try:
    while data:=await reader.read(65536):await queue.put((asyncio.get_running_loop().time()+a.rtt/2000,data))
   finally:await queue.put((0,None))
  async def write():
   while True:
    due,data=await queue.get()
    if a.packet_batch_ms and data is not None:
     import math
     step=a.packet_batch_ms/1000;due=math.ceil(due/step)*step
    if data is None:break
    await asyncio.sleep(max(0,due-asyncio.get_running_loop().time()));writer.write(data);await writer.drain()
  try:await asyncio.gather(read(),write())
  except (ConnectionError,OSError):pass
  finally:writer.close()
 tasks=[]
 async def accept(reader,writer):
  try:
   upstream_r,upstream_w=await asyncio.open_connection('127.0.0.1',port)
   for w in [writer,upstream_w]:w.get_extra_info('socket').setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
   task=asyncio.gather(pipe(reader,upstream_w),pipe(upstream_r,writer));tasks.append(task);await task
  except (ConnectionError,OSError):writer.close()
 relay=await asyncio.start_server(accept,'127.0.0.1',0);proxy_port=relay.sockets[0].getsockname()[1]
 common=dict(os.environ,WRATH_NET_PLAYERS=str(a.players),WRATH_NET_LAB_TOKEN=secrets.token_hex(16),WRATH_NET_LAB_BUILD=secrets.token_hex(32),WRATH_NET_LAB_RECONCILE='2',WRATH_NET_LAB_VERIFY_STATE='1',WRATH_NET_TEST_PACE='1')
 if a.input_latency:common.update(WRATH_NET_LAB_INPUT="live",WRATH_GROUP_TEST_INPUT_LATENCY="1")
 if a.slow_client_ms:common['WRATH_TEST_SLOW_CLIENT_MS']=str(a.slow_client_ms)
 if a.fast_host:common['WRATH_TEST_FAST_HOST']='1'
 if a.jitter:common['WRATH_GROUP_TEST_JITTER']='1'
 if a.legacy_pacing:common['WRATH_NET_LEGACY_PACING']='1'
 if a.recover_client:common['WRATH_TEST_CLIENT_RECOVERY']='1'
 if a.precise_timer:common['WRATH_TEST_PRECISE_TIMER']='1'
 if a.startup_stall:common['WRATH_TEST_INITIAL_STALL']='1'
 if a.legacy_buffered:common["WRATH_NET_LEGACY_BUFFERED_INPUT"]="1"
 processes=[];logs=[];steam_proxy=None
 try:
  client_port=proxy_port
  if a.steam_proxy:
   from steam_game_proxy import SteamProxy
   steam_proxy=SteamProxy(ROOT,out,proxy_port);client_port=steam_proxy.port
  for slot in range(a.players):
   log=(out/f'p{slot}.log').open('wb');logs.append(log);env=dict(common,WRATH_NET_SLOT=str(slot),WRATH_NET_LAB_ROLE='join' if slot else 'host',WRATH_NET_LAB_PORT=str(client_port if slot else port),WRATH_NET_LAB_TRACE=str(out/f'p{slot}.csv'))
   processes.append(await asyncio.create_subprocess_exec(os.environ.get('WRATH_TEST_ENDPOINT',str(ROOT/'build/RelWithDebInfo/wrath_netlab_endpoint.exe')),cwd=ROOT,env=env,stdout=log,stderr=log,creationflags=0x08000000));await asyncio.sleep(.2)
  deadline=time.monotonic()+20
  while not all((out/f'p{i}.csv').exists() for i in range(a.players)):
   if time.monotonic()>deadline:raise RuntimeError('Latency relay startup failed')
   await asyncio.sleep(.1)
  def frames():return max(0,len((out/'p0.csv').read_text().splitlines())-1)
  await asyncio.sleep(a.warmup);start_frames=frames();start=time.monotonic();await asyncio.sleep(a.seconds);elapsed=time.monotonic()-start;done=frames()-start_frames
  result={'encrypted_steam_proxy':bool(steam_proxy),'simulated_rtt_ms':a.rtt,'seconds':elapsed,'frames':done,'simulation_fps':done/elapsed,'failed':any(b'[NET LAB] FAILED' in (out/f'p{i}.log').read_bytes() for i in range(a.players))}
  if a.input_latency:
   result['input_latency_ms']={}
   for i in range(a.players):
    values=re.findall(r'INPUT_LATENCY host_ms=([0-9.]+) guest_ms=([0-9.]+) samples=(\d+)',(out/f'p{i}.log').read_text())
    if not values:raise RuntimeError('No measured input samples')
    host,guest,samples=values[-1];result['input_latency_ms']['host_view' if i==0 else 'client_view' if i==1 else f'client{i}_view']=dict(host=float(host),guest=float(guest),samples=int(samples))
   result['legacy_buffered']=a.legacy_buffered
   result['legacy_pacing']=a.legacy_pacing
   result['last_latency_window']={}
   for i in range(a.players):
    values=re.findall(r'LATENCY_WINDOW host_ms=([0-9.]+) guest_ms=([0-9.]+) fps=([0-9.]+)',(out/f'p{i}.log').read_text())
    if values:
     host,guest,fps=values[-1];result['last_latency_window'][f'p{i}']=dict(host=float(host),guest=float(guest),fps=float(fps))
  (out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
 finally:
  for proc in processes:
   if proc.returncode is None:proc.kill()
   await proc.wait()
  relay.close();await relay.wait_closed()
  for task in tasks:task.cancel()
  for log in logs:log.close()
  if steam_proxy:steam_proxy.close()
asyncio.run(main())
