"""Maintainer only. Rasterize the CN display cells from OFL fonts and MDI."""
from pathlib import Path
from PIL import Image, ImageFont
import sys
from functools import lru_cache

HERE = Path(__file__).resolve().parent
LATIN = HERE.parents[1] / 'main/fonts/nunito/Nunito-wght.ttf'
SIZES = {9:12, 11:15, 13:18, 15:21, 19:26, 23:26, 28:38, 30:41, 41:55, 44:61}

@lru_cache(None)
def font(path, px):
    face = ImageFont.truetype(str(path), px)
    if path == LATIN:
        face.set_variation_by_axes([780])
    elif px in (16, 18, 27):
        face.set_variation_by_axes([540])
    return face

def generate(noto, mdi):
    ink = bytearray()
    print('/* CN UI: Nunito, Noto Sans SC, Material Design Icons. See tools/j140. */')
    print('static const struct glyph glyphs[]={')
    for line in (HERE / 'cells.txt').read_text().splitlines():
        size, code, adv = (int(x, 0) for x in line.split())
        c = chr(code)
        if size == 16:
            face = font(mdi, 17)
        elif code >= 128:
            face = font(noto, {13:16, 15:18, 23:27}[size])
        else:
            face = font(LATIN, SIZES[size])
        mask, (_, y) = face.getmask2(c, mode='L', anchor='ls')
        w, h = mask.size
        if not c.isspace() and (not mask.getbbox() or bytes(mask) == bytes(face.getmask(chr(0x10ffff), mode='L'))):
            raise ValueError(hex(code))
        pixels = bytes(mask)
        if h and w > adv:
            pixels = Image.frombytes('L',(w,h),pixels).resize((adv,h),Image.Resampling.LANCZOS).tobytes()
            w = adv
        if 128 <= code < 0xf0000:
            # Eight coverage levels for CJK keep the 90% flash limit intact.
            pixels = bytes(round(round(v * 7 / 255) * 255 / 7) for v in pixels)
        row = (size << 20 | code, len(ink), (adv-w)//2, y, w, h, adv)
        print('{' + ','.join(map(str,row)) + '},')
        ink.extend((x & 240) | (y >> 4) for x, y in zip(pixels[::2], (pixels+b'\0')[1::2]))
    print('};\nstatic const unsigned char ink[]={')
    for i in range(0,len(ink),48):
        print(','.join(map(str,ink[i:i+48])) + ',')
    print('};')

if __name__ == '__main__':
    generate(*sys.argv[1:])
