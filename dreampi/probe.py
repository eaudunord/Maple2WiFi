"""Optional first test. Run as the ONLY PTY reader. Does not start PPP."""
import os,sys,tty
fd=os.open(sys.argv[1] if len(sys.argv)>1 else '/run/maple-modem',os.O_RDWR|os.O_NOCTTY)
tty.setraw(fd)
buf=bytearray()
print('Waiting for Hayes commands. Dial attempts receive NO CARRIER.',flush=True)
while True:
    b=os.read(fd,1)
    if b in (b'\r',b'\n'):
        cmd=bytes(buf).upper().strip(b'\0 ')
        buf.clear()
        if not cmd.startswith(b'AT'):continue
        dial=b'D' in cmd[2:].split(b'=',1)[0] and (cmd.startswith(b'ATD') or b'DT' in cmd)
        print('Dial attempt' if dial else 'AT command received',flush=True)
        os.write(fd,b'\r\nNO CARRIER\r\n' if dial else b'\r\nOK\r\n')
    elif len(buf)<512:buf.extend(b)
