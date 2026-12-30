"""Lossless glyph-local coding for the 4-bit HarmonyOS coverage atlas."""
from pathlib import Path
import re,sys,collections,heapq,itertools
assert __debug__
nunito=sys.argv[2:]==['nunito']
source=Path(sys.argv[1]).read_text()
if nunito:
    # Keep every face and metric. Only re-encode alpha coverage per glyph.
    header=source.split("static const struct ufglyph ufg_",1)[0]
    footer="static const struct ufont ufonts"+source.split("static const struct ufont ufonts")[1]
    raw=bytearray()
    meta=[]
    faces=[]
    for tag,num,rows,nb,bits in re.findall(
        r'static const struct ufglyph ufg_(\w+)\[(\d+)\] = \{(.*?)\};\s*'
        r'static const uint8_t ufb_\1\[(\d+)\] = \{(.*?)\};',source,re.S):
        pix=bytes(int(x,16) for x in re.findall(r'0x([0-9a-fA-F]+)',bits))
        assert len(pix)==int(nb)
        metrics=[list(map(int,re.findall(r'-?\d+',x))) for x in rows.splitlines() if '{' in x]
        assert len(metrics)==int(num)
        faces.append((tag,len(meta),len(metrics)))
        for o,w,h,x,y,a in metrics:
            assert (w*h+1)//2+o<=len(pix)
            meta.append([len(meta),o+len(raw),x,y,w,h,a])
        raw.extend(pix)
    assert len(faces)==len(re.findall('static const struct ufglyph ufg_',source))>0
else:
    head,data=source.split("ink[]={")
    raw=bytes(map(int,re.findall(r'\d+',data)))
    meta=[list(map(int,re.findall(r'-?\d+',x))) for x in head.splitlines() if x.startswith('{')]
raw=bytes(raw)
def tokens(buf):
    for k,g in itertools.groupby(buf):
        n=len(list(g))
        if k in (0,255):
            while n>=3:
                m=min(n,18)
                yield 257+2*(m-3)+(k==255)
                n-=m
        for _ in range(n):yield k
parts=[raw[o:o+(w*h+1)//2] for key,o,x,y,w,h,adv in meta]
cnt=collections.Counter(t for b in parts for t in tokens(b))
esc=256
def tree(high):
    freq={k:v for k,v in cnt.items() if k>esc or k in high}
    freq[esc]=sum(cnt.values())-sum(freq.values())
    # Raise the floor on short tails until one nine-bit lookup suffices.
    floor=10
    while True:
        q=[(max(n,floor),[k]) for k,n in freq.items()];heapq.heapify(q)
        codes={k:'' for k in freq}
        while len(q)>1:
            a,l=heapq.heappop(q);b,r=heapq.heappop(q)
            for k in l:codes[k]='0'+codes[k]
            for k in r:codes[k]='1'+codes[k]
            heapq.heappush(q,(a+b,l+r))
        if max(map(len,codes.values()))<=9:return codes
        floor+=10
def cost(c):
    return sum(n*len(c.get(k,c[esc]+'0'*8)) for k,n in cnt.items())
rank=[k for k,v in cnt.most_common() if k<256]
codes=min((tree(set(rank[:n])) for n in range(32,225,16)),key=cost)
table=[None]*512
for k,bits in codes.items():
    for pos in range(int(bits[::-1],2),512,1<<len(bits)):
        assert table[pos] is None
        table[pos]=k*16+len(bits)
encoded=bytearray()
seen={}
for m,b in zip(meta,parts):
    if b in seen:
        m[1]=seen[b]
        continue
    s=''.join(codes[t] if t in codes else codes[esc]+format(t,'08b')[::-1] for t in tokens(b))
    s+='0'*(-len(s)%8)
    out=bytes(int(s[i:i+8][::-1],2)for i in range(0,len(s),8))
    # Small or high-entropy glyphs stay raw.
    if len(out)>=len(b):m[1]=seen[b]=len(encoded)|0x80000000;encoded.extend(b);continue
    m[1]=seen[b]=len(encoded);encoded.extend(out)
    bits=int.from_bytes(out,'little')
    check=bytearray()
    while len(check)<len(b):
        t=table[bits&511];bits>>=t&15;k=t>>4
        if k==esc:check.append(bits&255);bits>>=8
        elif k<esc:check.append(k)
        else:check.extend(bytes([255 if (k-257)&1 else 0])*(3+(k-257)//2))
    assert check==b
encoded.extend(b'\0\0\0')
print('font: %d glyphs %d -> %d + %d bytes, verified'%(len(parts),len(raw),len(encoded),2*len(table)),file=sys.stderr)
# Keep the atlas, advances and binary-search keys identical. Store the raw
# bit separately from the offset. HarmonyOS sizes share geometry, while
# Nunito's entire encoded atlas fits a 16-bit offset.
def split(m):
    key,o,x,y,w,h,adv=m
    assert 0<=key<=0xffffffff and -128<=x<128 and -128<=y<128
    assert 0<=w<=255 and 0<=h<=255 and 0<=adv<=255
    off=o&0x7fffffff
    assert off<len(encoded) and off<1<<24
    return key,off&65535,off>>16,o>>31,x,y,w,h,adv

if nunito:
    assert header.count('struct ufglyph {')==1
    print(re.sub(r'struct ufglyph \{[^}]*\};',
          'struct ufglyph { uint16_t off; uint8_t w,h; int8_t x,y; uint8_t adv,raw; };',header))
    print('_Static_assert(sizeof(struct ufglyph)==8, "Nunito glyph stride");')
    for tag,start,n in faces:
        print('static const struct ufglyph ufg_%s[%d]={'%(tag,n))
        for m in meta[start:start+n]:
            _,lo,hi,raw_flag,x,y,w,h,a=split(m)
            assert hi==0
            print('{%du,%d,%d,%d,%d,%d,%d},'%(lo,w,h,x,y,a,raw_flag))
        print('};')
    print('#define UF_GLYPH_SCRATCH',max(map(len,parts)))
else:
    shapes={}
    print('static const struct glyph glyphs[]={')
    for m in meta:
        key,lo,hi,raw_flag,x,y,w,h,a=split(m)
        shape=shapes.setdefault((x,y,w,h,hi,raw_flag),len(shapes))
        assert shape<1024 and a<64
        print('{%du,%d,%d,%d},'%(key,lo,a,shape))
    print('};')
    print('static const struct glyph_shape glyph_shapes[]={')
    for s in shapes:print('{'+','.join(map(str,s))+'},')
    print('};\n#define GLYPH_SCRATCH',max(map(len,parts)))
for ty,name,values in [('uint16_t','coverage',table),('uint8_t','ink',encoded)]:
    print('static const',ty,name+'[]={')
    for i in range(0,len(values),48):print(','.join(map(str,values[i:i+48]))+',')
    print('};')

if nunito: print(re.sub(r'ufb_\w+', 'ink', footer))
