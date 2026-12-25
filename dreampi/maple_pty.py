#!/usr/bin/env python3
"""One stable raw Linux PTY and one accepted Maple TCP connection at a time."""
import argparse, os, select, socket, termios, tty
from pathlib import Path

def relay(sock,master):
    sock.setblocking(False)
    sock.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
    sock.setsockopt(socket.SOL_SOCKET,socket.SO_KEEPALIVE,1)
    for opt,value in [('TCP_KEEPIDLE',15),('TCP_KEEPINTVL',5),('TCP_KEEPCNT',3)]:
        if hasattr(socket,opt):sock.setsockopt(socket.IPPROTO_TCP,getattr(socket,opt),value)
    to_pi,to_dc=bytearray(),bytearray()
    eof=False
    counts=[0,0]
    while not eof or to_pi:
        readers=[];writers=[]
        if not eof and len(to_pi)<32768:readers.append(sock)
        if not eof and len(to_dc)<32768:readers.append(master)
        if to_pi:writers.append(master)
        if to_dc and not eof:writers.append(sock)
        r,w,_=select.select(readers,writers,[],5 if eof else None)
        if eof and not w:break
        for fd in r:
            try:
                if fd==master:to_dc.extend(os.read(master,4096))
                else:
                    chunk=sock.recv(4096)
                    if not chunk:eof=True
                    to_pi.extend(chunk)
            except BlockingIOError:pass
        for fd in w:
            try:
                if fd==master:
                    n=os.write(master,to_pi);del to_pi[:n];counts[0]+=n
                else:
                    n=sock.send(to_dc);del to_dc[:n];counts[1]+=n
            except BlockingIOError:pass
    return counts

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--bind',required=True,help='DreamPi LAN IPv4')
    parser.add_argument('--allow',help='Only accept this Pico IPv4')
    parser.add_argument('--link',type=Path,default=Path('/run/maple-modem'))
    args=parser.parse_args()
    master,slave=os.openpty()
    tty.setraw(slave)
    os.set_blocking(master,False)
    name=os.ttyname(slave)
    with socket.socket() as server:
        server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        server.bind((args.bind,20001));server.listen(1)
        args.link.symlink_to(name)
        try:
            print(args.link,'->',name,'listening',server.getsockname(),flush=True)
            while True:
                sock,peer=server.accept()
                with sock:
                    if args.allow and peer[0]!=args.allow:continue
                    termios.tcflush(slave,termios.TCIOFLUSH)
                    print('Connected',peer,flush=True)
                    try:print('Disconnected. Bytes to Pi and DC',relay(sock,master),flush=True)
                    except OSError as e:print('Disconnected',e,flush=True)
        finally:
            if args.link.is_symlink() and os.readlink(args.link)==name:args.link.unlink()
            os.close(master);os.close(slave)
if __name__=='__main__':
    try:main()
    except KeyboardInterrupt:pass
