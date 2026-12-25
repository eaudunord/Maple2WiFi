import os,socket,subprocess,sys,tempfile,time,select
from pathlib import Path
with tempfile.TemporaryDirectory() as d:
    link=Path(d)/'modem'
    p=subprocess.Popen([sys.executable,'dreampi/maple_pty.py','--bind','127.0.0.1','--link',str(link)],stdout=subprocess.PIPE)
    try:
        assert b'listening' in p.stdout.readline()
        fd=os.open(link,os.O_RDWR|os.O_NOCTTY)
        for _ in range(3):
            with socket.create_connection(('127.0.0.1',20001),timeout=3) as s:
                assert b'Connected' in p.stdout.readline()
                for data in [b'ATZ\r\n',b'CONNECT 115200\r\n\x7e\xff\x03',bytes(range(256))*512]:
                    s.sendall(data)
                    seen=b''
                    while len(seen)<len(data):
                        assert select.select([fd],[],[],3)[0]
                        seen+=os.read(fd,4096)
                    assert seen==data
                    i=0
                    while i<len(data):i+=os.write(fd,data[i:])
                    seen=b''
                    while len(seen)<len(data):
                        part=s.recv(4096)
                        assert part
                        seen+=part
                    assert seen==data
            print(p.stdout.readline().decode().strip())
        os.close(fd)
    finally:
        p.terminate();p.wait()
