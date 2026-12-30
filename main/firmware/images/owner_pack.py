"""Pack approved radio images with independent, watchdog-sized records."""
from pathlib import Path
import sys,zlib,struct
source,target=map(Path,sys.argv[1:])
raw=source.read_bytes()
expected={'OWN22AT.RBF':(396896,0x9565D86D),'BI27DV.LDR':(141668,0x35F9DA90)}
if (len(raw),zlib.crc32(raw))!=expected[source.name]:raise ValueError(source.name)
with target.open("wb") as out:
    for off in range(0,len(raw),8192):
        block=raw[off:off+8192]
        enc=zlib.compressobj(9,zlib.DEFLATED,-15)
        compressed=enc.compress(block)+enc.flush()
        if len(compressed)>8256 or zlib.decompress(compressed,-15)!=block:raise ValueError(off)
        out.write(struct.pack("<H",len(compressed))+compressed)
