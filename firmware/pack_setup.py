"""Precompress the four setup responses for builds with bundled profiles."""
import gzip
from pathlib import Path
import subprocess
import sys
import tempfile

def pack():
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / 'assets'
        subprocess.run(['cc', '-I', str(Path(__file__).resolve().parent), '-x', 'c', '-', '-o', str(exe)],
                       input=b'''#include <stdio.h>
#define TCP_SND_BUF 65535
#define M2W_DUAL_BOOT 1
#include "setup_ui.h"
int main(void) {
    puts(SETUP_HTTP);
    const char *pages[]={setup_html,setup_js,setup_extra,setup_trust};
    for (int i=0;i<4;i++){fputs(pages[i],stdout);putchar(0);}
}
''',check=True)
        data = subprocess.check_output([str(exe)])
    top, data = data.split(b'\r\n\n', 1)
    out = ['#define SETUP_HTTP "'+top.decode('ascii').replace('\r\n','\\r\\n')+'\\r\\n"']
    pages = data.split(b'\0')
    assert len(pages)==5 and not pages[-1]
    for name, raw in zip(('html','js','extra','trust'),pages):
        headers, body = raw.split(b'\r\n\r\n', 1)
        payload = gzip.compress(body, mtime=0)
        assert gzip.decompress(payload) == body
        response = headers + b'\r\nContent-Encoding: gzip\r\n\r\n' + payload
        out.append('static const char setup_'+name+'[] =')
        for offset in range(0,len(response),32):
            out.append('"'+''.join('\\x%02x'%v for v in response[offset:offset+32])+'"')
        out.append(';')
        out.append('_Static_assert(sizeof setup_'+name+'<=TCP_SND_BUF,"setup page too large");')
    return '\n'.join(out)+'\n'

if __name__ == '__main__':
    Path(sys.argv[1]).write_text(pack(), encoding='ascii')
