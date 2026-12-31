"""J140 beta v1.11.54. Offline image assembly and cross-checks."""
import gzip
import hashlib
from pathlib import Path
import struct
import sys
import zlib
from zipfile import ZipFile, ZipInfo, ZIP_STORED

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import icom_format
import mkbl
import mkmod

STOCK = '2522f62211ad5fdb313e793f94bb0574a22327660bdbde47ba9124f424114e45'
LEGACY = 'd3852e9a8b9fcb6a2aa4ba682e54f8af5f14ee4d2392cf2d2f55684902b0ef96'
WORKER = '44ec59651cb3de5d8b92627db2f5e6c9f8af12c709b0ec0cfa796111aa8e8bc8'
BOOT = '9ac2b70225cf92ed90b4ab8d199ae6681f080f37e0ad4e294f18bc47ad6ca0c0'
SHARED = 'd622ca2afa354ff20b7113558ded7ab09a9e7e935ebb85a70ffa565a6cbaf991'
PROGRAM = 'f0cb0dbedaf475a6e58132c0684ca63a1845131fff58cecb192ff3415c231301'
FINAL = '04648147e3f34cdc9e57b8a20dda2fb5ea73ce4f7d72a5889a6df500b6726ccb'
TITLE = 'Open705CN-J140-beta-v1.11.54-source'
DAT = 'IC-705/705J140B1-11-54.dat'
CARD = 'OPEN705/BIRESC.BIN'
TAIL = 0x1c0000
BANK = 0x5f0000
SIZE = 12259086


def check(ok, detail):
    if not ok:
        raise ValueError(detail)


def sha(data):
    return hashlib.sha256(data).digest()


def verify(data, expected, desc):
    actual = sha(data).hex()
    check(actual == expected, f'{desc}: SHA-256 {actual}, expected {expected}')
    print(desc, len(data), actual, flush=True)
    return data


def factory(data):
    verify(data, STOCK, '原厂日版 705J140.dat')
    check(not icom_format.check(data, 'JA'), 'Unexpected stock header')
    body, start, end, *_ = mkbl.dat_decode(data)
    check((start, end-start) == (100, 0x9c0000), 'J140 layout')
    length = struct.unpack_from('<I', body, 0x10004)[0]
    main, _ = mkbl.lzss_decompress(body[0x10008:], length)
    return verify(main, 'd25971deae61ab0db52ed80338516119367887728da6e67a29d05710aceac4a9', 'J140 main')


def legacy(stock, delta):
    # The public v1.10.0 converter defines the legacy dual-boot compatibility
    # areas. Keep only these areas. Never install the intermediate image.
    changes = gzip.decompress(delta)
    check(len(changes) == len(stock) == SIZE, 'Legacy patch length')
    base = bytes(a ^ b for a, b in zip(stock, changes))
    verify(base, LEGACY, 'v1.10.0 compatibility input')
    old, start, end, *_ = mkbl.dat_decode(base)
    check(base[:start] == stock[:start] and base[end+16:] == stock[end+16:], 'Stock auxiliary groups')
    return old[:65536], verify(old[0x600000:], SHARED, 'Shared area')


def launcher(root, previous, worker):
    stage = (root/'build/boot.bin').read_bytes()
    service = mkbl.pad_body((root/'build/svc.bin').read_bytes())
    stream = mkbl.lzss_compress(service)
    check(len(stage) <= 0x1fc0 and len(service) <= 0x28000 and len(stream) <= 0xaef8, 'Boot limits')
    check(previous[0x2000:0x4000] == b'\xff'*8192 and previous[0x5000:] == b'\xff'*45056, 'Boot footprint')
    sector = bytearray(previous)
    sector[:4096] = stage[:64].ljust(4096, b'\xff')
    sector[0x2000:0x2000+len(stage)] = stage
    sector[0x2400:0x2444] = mkbl.header(len(service), zlib.crc32(service),
                                       'Open705 Boot 0.1.0 J', len(stream), body_off=0x5000)
    sector[0x3fc0:0x3ff0] = b'O705JR01J140ABI1' + sha(worker)
    sector[0x5000:0x5008] = struct.pack('<II', len(stream), len(service))
    sector[0x5008:0x5008+len(stream)] = stream
    verify(sector, BOOT, 'Boot 0.1.0 ABI1')
    check(service[64:96] == icom_format.FAMILY['JA']['id_hdr'], 'Boot region')
    fragment = mkbl.lzss_compress(service[:128])
    check(len(fragment) <= 248, 'Service prefix')
    return bytes(sector), (struct.pack('<II', len(fragment), 128)+fragment).ljust(256,b'\xff')


def application(root, prefix):
    raw = verify((root/'build/fw_owner/fw.bin').read_bytes(), PROGRAM, 'Open705CN')
    full = (root/'build/fw_owner/fw_full.bin').read_bytes()
    check(full.startswith(raw) and len(raw)*10 <= 9*2097152, 'Resident layout')
    check(bytes.fromhex(BOOT) in raw and bytes.fromhex(WORKER) in raw, 'Unpaired boot')
    check(b'beta v1.11.54\0' in raw and b'fw 20261226v03 17b8b934d252\0' in raw, 'Wrong build')
    directory = full[mkmod.find_mdir(full):]
    tail = mkmod.mdir([directory[o:o+n] for _,o,n in mkmod.parse_mdir(directory)
                       if directory[o:o+8] == b'O705MODZ'])
    entries = mkmod.parse_mdir(tail)
    check(len(set(name for name,_,_ in entries)) == len(entries) == 12, 'Expected 12 modules')
    for name, offset, size in entries:
        mod = tail[offset:offset+size]
        tag, payload = mkmod.unpack_modz(mod)
        check(tag == name == mkmod.parse_hdr(payload)['name'] and sha(payload) == mod[40:72]
              and sha(payload) in raw, 'Wrong module: ' + name)
    print('Modules:', ', '.join(name for name,_,_ in entries))
    packed = mkbl.lzss_compress(raw)
    check(mkbl.lzss_decompress(packed,len(raw)) == (raw,len(packed)), 'LZSS round trip')
    check(len(packed)+512 <= TAIL and TAIL+len(tail) <= BANK, 'Slot overflow')
    hdr = struct.pack('<8s2sBB6I16s16s', b'O7CACHE1', b'J*', 1, 1, 0x20100000, 0x20100000,
                      len(raw), len(packed), len(tail), len(entries), b'v1.11.54', b'20261226v03')
    hdr = (hdr+sha(packed)+sha(raw)+sha(tail)).ljust(252, b'\0')
    hdr += struct.pack('<I', zlib.crc32(hdr))
    return ((prefix+hdr+packed).ljust(TAIL,b'\xff')+tail).ljust(BANK,b'\xff')


def assemble(root, stock, delta):
    previous, shared = legacy(stock, delta)
    worker = verify((root/'BIRESC.BIN').read_bytes(), WORKER, CARD)
    sector, prefix = launcher(root, previous, worker)
    slot = application(root, prefix)
    plain = sector + slot + shared
    _, start, end, key, iv = mkbl.dat_decode(stock)
    encoded = mkbl.autokey_encode(plain, start, key, iv)
    dat = stock[:start] + encoded + hashlib.md5(encoded).digest() + stock[end+16:]
    check(len(dat) == SIZE and not icom_format.check(dat, 'JA', exact=False), 'J140 DAT')
    check(mkbl.dat_decode(dat)[0] == plain, 'Final DAT readback failed')
    return verify(dat, FINAL, DAT), worker


def deliver(dat, worker, destination):
    assets = HERE/'assets'
    root = HERE.parents[1]
    wall = 'OPEN705/WALL/SCOPE.BMP'
    background = verify((root/'tf-card'/wall).read_bytes(),
                        '2abc3e85345ac37b0cf2d9c27e897d01973c23131162aa517dd8fcd4548e88c3',wall)
    files = {DAT: dat, CARD: worker, wall: background, 'README.txt': (HERE/'INSTALL.txt').read_bytes()}
    for path in [root/'LICENSE', root/'NOTICE', root/'main/fonts/nunito/OFL.txt',
                 root/'docs/cn/PICTOGRAMMERS-LICENSE.txt', assets/'Noto-OFL.txt', assets/'APRS-COPYRIGHT.md']:
        files['NOTICES/'+path.name] = path.read_bytes()
    files['SHA256.txt'] = ''.join(f'{sha(v).hex()}  {k}\n' for k,v in files.items()).encode()
    with ZipFile(destination,'x',compression=ZIP_STORED) as z:
        for name, data in files.items():
            entry = ZipInfo(name)
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            z.writestr(entry, data)
    with ZipFile(destination) as z:
        check(z.namelist() == list(files) and all(z.read(k) == v for k,v in files.items()), 'ZIP readback')
