#!/usr/bin/env python3
"""Rebuild the owner-only, RX-only IF-DSP from the v0.12 dsp_conv sources.
No network, no changes outside a temporary directory unless --write is given.
The assembler emits a little-endian loader. RSPI3 wants each octet bit-reversed.
"""
from pathlib import Path
import argparse, hashlib, subprocess, sys, tempfile, zlib

root = Path(__file__).resolve().parents[1]
dsp = root / 'dsp'
target = root / 'main/firmware/images/BI27RX.LDR'
expected_sha = '1b1c232e1e0af0f70e046f830be8cd0013c3d839538fb498aec81d70d9bd9f59'

def rebuild(folder):
    def run(*args):
        subprocess.run([sys.executable, '-I', '-B', *args], cwd=folder, check=True)
    tables = ['rx', 'iq', 'rxf', 'tx']
    for name in tables:
        run(dsp / f'src/gen_{name}_tables.py', f'{name}_tables.inc')
    # Same top-level constants and table order as dsp/build.sh, variant
    # dsp_conv. The common assembler tests TX_ENABLE at runtime.
    asm = folder / 'top_dsp_conv.asm'
    asm.write_text('\n'.join([
        '.equ TX_ENABLE, 0', '.equ CONV_ENABLE, 1', '.equ C_RECALC, 0', '.equ PROBE, 0',
        *(f'.include "{name}_tables.inc"' for name in tables),
        f'.include "{dsp}/src/dsp_rx.asm"', f'.include "{dsp}/src/c/cc_stub.asm"', ''
    ]))
    run(dsp / 'tools/sharc/mkldr.py', asm, '--kernel', dsp / 'src/boot_kernel.asm', '-o', 'rx.ldr')
    run(dsp / 'tools/mkic553.py', 'rx.ldr', '--r1', 'r1.bin')
    data = (folder / 'rx.ldr').read_bytes().translate(bytes(int(f'{i:08b}'[::-1],2) for i in range(256)))
    if data != (folder / 'r1.bin').read_bytes()[8:]:
        raise ValueError('The loader does not match the independently serialized RSPI3 stream')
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
    print(target.name, len(image), f'crc32={zlib.crc32(image):08x}', f'sha256={expected_sha}', 'TX_ENABLE=0')
