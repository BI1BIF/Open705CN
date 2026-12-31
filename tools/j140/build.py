#!/usr/bin/env python3
"""Build the reproducible J140 source edition in a temporary, networkless compiler."""
import argparse
import io
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
from tempfile import TemporaryDirectory
import urllib.request

sys.dont_write_bytecode = True
import package as pkg

ROOT = Path(__file__).resolve().parents[2]
BASE = 'https://raw.githubusercontent.com/BI1BIF/IC-705-Firmware/30276c9209bda37010460f2716a631ce487dca7b/'
PATCH = '299965a49c8233d37bc3f8e6492d8eca1e214643bce3af632c32f966f4053f9c'
FILES = {
    f'docs/converter/{PATCH}.xor.bin': PATCH,
    'samples/aprs-symbol-art.inc': '1c957943bd8db948cafcbe7efa92bdbfe1707c3c43a86b967b8f33bf0cd1c318',
    'samples/aprs-j140-popup.c': '62624debe16651083c63bfb3dfa52bfa1a5caeb48909ee784bbc41d295732485',
}
IMAGE = 'open705cn-builder:j140-1'


def get_inputs(folder, offline):
    folder.mkdir(exist_ok=True, parents=True)
    for path,digest in FILES.items():
        out = folder / Path(path).name
        if out.exists():
            pkg.verify(out.read_bytes(),digest,out.name)
            continue
        pkg.check(not offline, 'Offline cache missing ' + out.name)
        with urllib.request.urlopen(BASE+path, timeout=45) as response:
            data = response.read(4*1024*1024)
        pkg.verify(data,digest,out.name)
        with out.open('xb') as f:
            f.write(data)


def run(*cmd, **kwargs):
    subprocess.run(cmd, check=True, **kwargs)


def compile_sources(tmp, resources, main):
    # A committed snapshot avoids stale generated headers/objects and excludes
    # user data, the firmware input, and the Git credentials from Docker.
    archive = subprocess.check_output(['git','archive','HEAD','main','dsp','tools','sub','fpga','dsp-dv','research/boot'],cwd=ROOT)
    with tarfile.open(fileobj=io.BytesIO(archive)) as tar:
        for item in tar:
            pkg.check(not (item.name.startswith('/') or '..' in Path(item.name).parts)
                      and (item.isfile() or item.isdir()), 'Unexpected Git entry ' + item.name)
        tar.extractall(tmp, **({'filter':'data'} if hasattr(tarfile,'data_filter') else {}))
    for path in FILES:
        if path.startswith('samples/'):
            shutil.copyfile(resources/Path(path).name, tmp/Path(path).name)
    raw = tmp/'stock-main.tmp'
    raw.write_bytes(main)
    run(sys.executable,'-B','tools/j140/aprs.py',raw.name,cwd=tmp)
    raw.unlink()
    pkg.verify((tmp/'main/firmware/app/owner_aprs_art.inc').read_bytes(),
               '3800ca4b0843c30fd5c48eae14fb3337cdd633396cabe4f6a86a819ecbbe4122','APRS')
    run('docker','run','--rm','--network=none','--pull=never','--cap-drop=ALL',
        '--security-opt=no-new-privileges','--user',f'{os.getuid()}:{os.getgid()}',
        '-v',f'{tmp}:/src',IMAGE,'bash','tools/j140/compile.sh')


def build():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stock',type=Path,help='unmodified Japanese 705J140.dat')
    parser.add_argument('--offline',action='store_true',help='reuse the local builder and verified cache')
    parser.add_argument('--out',type=Path,default=ROOT/'dist')
    parser.add_argument('--cache',type=Path,default=Path.home()/'.cache/open705cn/j140')
    args = parser.parse_args()
    pkg.check(__debug__ and sys.version_info >= (3,10) and sys.platform == 'linux', 'Use Linux/WSL2 Python 3.10+ without -O')
    pkg.check(args.stock.is_file() and args.stock.stat().st_size == pkg.SIZE, 'Expected a 12259086-byte 705J140.dat')
    stock = args.stock.read_bytes()
    main = pkg.factory(stock)
    dest = args.out / (pkg.TITLE+'.zip')
    pkg.check(not dest.exists(), f'Output exists: {dest}. Use a new --out directory.')
    run('git','diff','--exit-code','--stat','HEAD','--','main','tools','dsp','sub','fpga','dsp-dv','research/boot','tf-card','NOTICE','LICENSE',cwd=ROOT)
    get_inputs(args.cache,args.offline)
    if not args.offline:
        # Empty context - only this Dockerfile goes to the engine.
        run('docker','build','-t',IMAGE,'-',input=(pkg.HERE/'Dockerfile').read_bytes())
    with TemporaryDirectory(prefix='cn-j140-') as tmp:
        path = Path(tmp)
        compile_sources(path, args.cache, main)
        delta = pkg.verify((args.cache/(PATCH+'.xor.bin')).read_bytes(),PATCH,'Converter')
        dat, worker = pkg.assemble(path,stock,delta)
        args.out.mkdir(parents=True,exist_ok=True)
        with TemporaryDirectory(dir=args.out) as staging:
            output = Path(staging)/dest.name
            pkg.deliver(dat,worker,output)
            os.link(output,dest)
    print('ZIP',pkg.sha(dest.read_bytes()).hex(),dest)
    print('仅限日版已验证双系统布局。单系统请勿刷入。见 docs/cn/INSTALL.md。')


if __name__ == '__main__':
    try:
        build()
    except (ValueError, OSError, subprocess.CalledProcessError) as e:
        sys.exit(f'Build stopped: {e}')
