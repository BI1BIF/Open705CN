#!/bin/bash
set -eu
base="$(cd "$(dirname "$0")"/../../.. && pwd)"
tmp="$(mktemp -d)"
trap 'rm -f "$tmp/cache" "$tmp/MAP.PAK"; rmdir "$tmp"' EXIT
gcc -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
  "$base/emu/fw/map_host/cache.c" "$base/main/installer/inflate.c" -lm -o "$tmp/cache"
python3 - "$tmp/MAP.PAK" <<'PY'
import struct,zlib,sys
d=zlib.compressobj(wbits=-15)
v=d.compress(bytes([0x23])*32768)+d.flush()
hdr=struct.pack('<8sIIBBH12x16H',b'O7MAP1',1,64,12,12,256,*range(16))
open(sys.argv[1],'wb').write(hdr+struct.pack('<4I',12<<24|3000,1900,80,len(v))+v)
PY
for f in "$@";do "$tmp/cache" "$f" "$tmp/MAP.PAK";done
