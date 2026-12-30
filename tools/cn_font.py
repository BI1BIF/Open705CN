"""Write the input to pack_ink.py using fonts supplied by the researcher."""
import argparse
from pathlib import Path
from PIL import ImageFont


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('text_font', help='CJK typeface (first face for TTC)')
    parser.add_argument('icon_font', help='Icon typeface for the size-16 private-use entries')
    args = parser.parse_args()
    chars = Path(__file__).with_name("cn-glyphs.txt").read_text(encoding="utf-8")
    ink = bytearray()
    rows = {}
    for line in chars.splitlines():
        size, glyphs = line.split(" ", 1)
        size = int(size)
        face = ImageFont.truetype(args.icon_font if size == 16 else args.text_font, size)
        missing = bytes(face.getmask("\U0010ffff", mode="L"))
        for char in glyphs:
            key = (size << 20) | ord(char)
            if key in rows or ord(char) >= 1 << 20:
                raise ValueError(f"Invalid glyph key for {char!r} at size {size}")
            mask, (x, y) = face.getmask2(char, mode="L", anchor="ls")
            if not char.isspace() and (not mask.getbbox() or bytes(mask) == missing):
                raise ValueError(f"Missing U+{ord(char):04X} at size {size}")
            advance = round(face.getlength(char))
            rows[key] = (key, len(ink), x, y, *mask.size, advance)
            pixels = [value >> 4 for value in mask] + [0]
            ink.extend((a << 4) | b for a, b in zip(pixels[::2], pixels[1::2]))
    print("static const struct glyph glyphs[]={")
    for key in sorted(rows):
        print("{" + ",".join(map(str, rows[key])) + "},")
    print("};\nstatic const unsigned char ink[]={")
    for i in range(0, len(ink), 48):
        print(",".join(map(str, ink[i:i+48])) + ",")
    print("};")


if __name__ == "__main__":
    main()
