"""Loopback-only constant propagation delay for owned native Steam tests."""
import queue,socket,threading,time,math
class DelayRelay:
 def __init__(self,backend,rtt_ms,batch_ms=0,stall_ms=0,stall_every_ms=2000):
  assert 0<rtt_ms<=2000
  assert 0<=batch_ms<=500 and 0<=stall_ms<=1000 and stall_every_ms>stall_ms
  self.batch=batch_ms/1000;self.stall=stall_ms/1000;self.stall_every=stall_every_ms/1000;self.epoch=time.monotonic()
  self.backend=backend;self.delay=rtt_ms/2000;self.stop=threading.Event();self.sockets=[];self.threads=[]
  self.listeners=[]
  for attempt in range(64):
   first=socket.socket();second=socket.socket()
   try:
    first.bind(('127.0.0.1',0));port=first.getsockname()[1]
    if port==65535:raise OSError('Adjacent relay port unavailable')
    second.bind(('127.0.0.1',port+1));self.listeners=[first,second];self.port=port;break
   except OSError:first.close();second.close()
  else:raise RuntimeError('No loopback relay port pair available')
  for lane,listener in enumerate(self.listeners):listener.listen();listener.settimeout(.1);self.start(self.accept,listener,lane)
 def start(self,fn,*args):
  t=threading.Thread(target=fn,args=args,daemon=True);self.threads.append(t);t.start()
 def accept(self,listener,lane):
  while not self.stop.is_set():
   try:client,_=listener.accept()
   except socket.timeout:continue
   except OSError:break
   server=None;deadline=time.monotonic()+30
   while not self.stop.is_set() and time.monotonic()<deadline:
    try:server=socket.create_connection(('127.0.0.1',self.backend+lane),timeout=.2);server.settimeout(None);break
    except OSError:self.stop.wait(.05)
   if server is None:client.close();continue
   for s in [client,server]:s.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1);self.sockets.append(s)
   self.start(self.pipe,client,server);self.start(self.pipe,server,client)
 def pipe(self,source,dest):
  pending=queue.Queue()
  def read():
   try:
    while not self.stop.is_set():
     data=source.recv(65536)
     if not data:break
     due=time.monotonic()+self.delay
     elapsed=due-self.epoch
     if self.stall and elapsed%self.stall_every<self.stall:
      due+=self.stall-elapsed%self.stall_every
     if self.batch:due=self.epoch+math.ceil((due-self.epoch)/self.batch)*self.batch
     pending.put((due,data))
   except OSError:pass
   finally:pending.put((0,None))
  self.start(read)
  try:
   while not self.stop.is_set():
    try:due,data=pending.get(timeout=.1)
    except queue.Empty:continue
    if data is None:break
    if self.stop.wait(max(0,due-time.monotonic())):break
    dest.sendall(data)
  except OSError:pass
  finally:
   try:dest.shutdown(socket.SHUT_WR)
   except OSError:pass
 def close(self):
  self.stop.set()
  for listener in self.listeners:listener.close()
  for s in self.sockets:
   try:s.shutdown(socket.SHUT_RDWR)
   except OSError:pass
   s.close()
  for t in list(self.threads):t.join(timeout=1)
