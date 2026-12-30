"""Rasterize the loader type at build time. No system font file is copied."""
import base64
import io
import itertools
import os
from pathlib import Path
import re
import sys

from fontTools.ttLib import TTFont
from PIL import ImageFont

SOURCE = Path(__file__).resolve().parents[2] / "firmware/setup_ui.h"


def face(size, logo=False):
    if logo:
        data = SOURCE.read_text().replace('"\n"', '')
        raw = re.search(r'base64,([a-zA-Z0-9+/=]+)', data)[1]
        font = TTFont(io.BytesIO(base64.b64decode(raw)))
        font.flavor = None
        buf = io.BytesIO()
        font.save(buf)
        return ImageFont.truetype(io.BytesIO(buf.getvalue()), size)
    path = os.environ.get("M2W_UI_FONT") or Path(__file__).with_name("Rajdhani-SemiBold.ttf")
    return ImageFont.truetype(str(path), size)


def glyph(font, c):
    mask, (x, y) = font.getmask2(c, mode='L', anchor='ls')
    w, h = mask.size
    alpha = [(a * 3 + 127) // 255 for a in bytes(mask)]
    return (x, y, w, h, round(font.getlength(c))), alpha


def splash():
    # Runs of 1..64 pixels, 2-bit coverage. The bootstrap links the compressed
    # glyphs into its read-only data. Check the stack margin in dcload.map.
    out = bytearray()
    for text, baseline, font in [('Maple2WiFi', 249, face(105, True)),
                                 ('Loading...', 324, face(26))]:
        x = (640 - round(font.getlength(text))) // 2
        for c in text:
            (dx, dy, w, h, advance), pixels = glyph(font, c)
            start = (baseline + dy) * 640 + x + dx
            assert x + dx >= 0 and x + dx + w <= 640 and 0 < start < (480-h)*640
            out.extend(start.to_bytes(3, 'little'))
            out.extend([w, h, 1 if c == '2' else int(baseline == 324)*2])
            for a, group in itertools.groupby(pixels):
                n = len(list(group))
                while n:
                    take = min(64, n)
                    out.append((a << 6) | (take - 1))
                    n -= take
            x += advance
    return out + bytes(3)


def generate(path):
    data = bytearray()
    with path.open('w', encoding='ascii') as f:
        for name, font in [('body', face(21)), ('heading', face(38)), ('logo', face(42, True))]:
            print('static const Glyph ' + name + '[95]={', file=f)
            for i in range(32, 127):
                if name == 'logo' and chr(i) not in 'Maple2WiFi':
                    continue
                metrics, pixels = glyph(font, chr(i))
                print('[%d]={%d,%s},' % (i-32, len(data), ','.join(map(str, metrics))), file=f)
                for k in range(0, len(pixels), 4):
                    data.append(sum(a << (j*2) for j, a in enumerate(pixels[k:k+4])))
            print('};', file=f)
        assert len(data) < 65536
        print('static const unsigned char coverage[]={', file=f)
        for i in range(0, len(data), 32):
            print(','.join(map(str, data[i:i+32])) + ',', file=f)
        print('};', file=f)


if __name__ == '__main__':
    generate(Path(sys.argv[1]))
