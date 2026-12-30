#!/usr/bin/env python3
"""Rebuild the owner-only, PTT + full duplex mic/modulator IF-DSP from the v0.12 dsp_trxconv sources.
No network, no changes outside a temporary directory unless --write is given.
The assembler emits a little-endian loader. RSPI3 wants each octet bit-reversed.
"""
from pathlib import Path
import shutil
import argparse, hashlib, subprocess, sys, tempfile, zlib

root = Path(__file__).resolve().parents[1]
dsp = root / 'dsp'
target = root / 'main/firmware/images/BI27DV.LDR'
expected_sha = 'b9917b5fcc29d3fc495159b21193b12094ca8336326f1406dbf87bac1d8231db'

def prepare(destination):
    shutil.copytree(dsp, destination)
    subprocess.run(['git','apply','--no-index','owner_voice.patch'],cwd=destination,check=True)
    subprocess.run(['git','apply','--no-index','owner_scope41.patch'],cwd=destination,check=True)

def rebuild(folder):
    src=folder/'dsp'
    prepare(src)
    def run(*args):
        subprocess.run([sys.executable, '-I', '-B', *args], cwd=folder, check=True)
    tables = ['rx', 'iq', 'rxf', 'tx']
    for name in tables:
        run(dsp / f'src/gen_{name}_tables.py', f'{name}_tables.inc')
    # Same top-level constants and table order as dsp/build.sh, variant
    # dsp_trxconv. The common assembler tests TX_ENABLE at runtime.
    asm = folder / 'top_dsp_trxconv.asm'
    asm.write_text('\n'.join([
        '.equ TX_ENABLE, 1', '.equ CONV_ENABLE, 1', '.equ C_RECALC, 0', '.equ PROBE, 0',
        *(f'.include "{name}_tables.inc"' for name in tables),
        f'.include "{src}/src/dsp_rx.asm"', f'.include "{src}/src/c/cc_stub.asm"', ''
    ]))
    run(dsp / 'tools/sharc/mkldr.py', asm, '--kernel', dsp / 'src/boot_kernel.asm', '-o', 'rx.ldr')
    run(dsp / 'tools/mkic553.py', 'rx.ldr', '--r1', 'r1.bin')
    data = (folder / 'rx.ldr').read_bytes().translate(bytes(int(f'{i:08b}'[::-1],2) for i in range(256)))
    if data != (folder / 'r1.bin').read_bytes()[8:]:
        raise ValueError('The loader does not match the independently serialized RSPI3 stream')
    print('New DSP',len(data),hex(zlib.crc32(data)),hashlib.sha256(data).hexdigest())
    if hashlib.sha256(data).hexdigest() != expected_sha:
        raise ValueError('Unexpected IF-DSP image, review code and qualification results')
    return data

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--write', action='store_true', help='write the verified owner image')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        image = rebuild(Path(temp))
    if args.write:
        target.write_bytes(image)
    if image != target.read_bytes():
        raise SystemExit('owner image differs from the local rebuild')
    print(target.name, len(image), f'crc32={zlib.crc32(image):08x}', f'sha256={expected_sha}', 'TX_ENABLE=1')
