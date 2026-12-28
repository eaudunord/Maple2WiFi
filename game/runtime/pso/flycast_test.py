"""Windows offline Flycast harness. Run from an isolated emulator directory."""
import socket,time,struct
class Debug:
 def __init__(self):
  self.s=socket.create_connection(('127.0.0.1',43967),5);self.s.settimeout(1200)
 def cmd(self,c):
  b=c.encode();self.s.sendall(b'$'+b+b'#'+f'{sum(b)&255:02x}'.encode())
  while True:
   v=self.s.recv(1)
   if not v:raise RuntimeError('debugger connection closed')
   if v==b'$':break
  b=b''
  while True:
   v=self.s.recv(1)
   if v==b'#':break
   if not v:raise RuntimeError('closed')
   b+=v
  self.s.recv(2);self.s.sendall(b'+')
  if b.startswith(b'S'):time.sleep(.03)
  return b.decode()
 def read(self,a,n):return b''.join(bytes.fromhex(self.cmd(f'm{a+i:x},{min(1024,n-i):x}')) for i in range(0,n,1024))
 def write(self,a,b):assert self.cmd(f'M{a:x},{len(b):x}:{b.hex()}')=='OK'
 def bp(self,a,on=True):assert self.cmd(f'{"Z" if on else "z"}0,{a:x},2')=='OK'
 def pc(self):return struct.unpack_from('<I',bytes.fromhex(self.cmd('g')),64)[0]

import time,struct,threading,sys,subprocess,socket
from pathlib import Path
if len(sys.argv)<3 or not __debug__:
 raise SystemExit("Use python flycast_test.py GAME.gdi PSOv2PAL.m2w [peer command...] with assertions enabled")
p=Path.cwd()
with socket.socket() as s:s.bind(('127.0.0.1',43967))
si=subprocess.STARTUPINFO();si.dwFlags|=1;si.wShowWindow=0
log=open('repeat.log','wb')
proc=subprocess.Popen([p/'flycast.exe',str(Path(sys.argv[1]).resolve())],cwd=p,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW,startupinfo=si)
def go(t):
 timer=threading.Timer(t,lambda:g.s.sendall(b'\x03'));timer.start()
 try:
  status=g.cmd('c'); time.sleep(.2)
  regs=struct.unpack_from('<23I',bytes.fromhex(g.cmd('g')))
  print(status,'pc/pr/gbr/vbr/mach/macl/sr',*[hex(v) for v in regs[16:]],flush=True)
  return regs
 finally:timer.cancel()
def word(addr):return int.from_bytes(g.read(addr,4),'little')
try:
 for _ in range(35):
  try:g=Debug();break
  except OSError:
   if proc.poll()!=None:raise RuntimeError(proc.returncode)
   time.sleep(.15)
 g.s.settimeout(35)
 time.sleep(1)  # Let the debugger finish attaching before the first interrupt.
 print('initial',g.cmd('?'),hex(g.pc()),flush=True)
 exec(compile(Path(__file__).with_name('repeat.py').read_text(),str(Path(__file__).with_name('repeat.py')),'exec'))
finally:
 if proc.poll()==None:proc.kill()
 proc.wait();log.close()
