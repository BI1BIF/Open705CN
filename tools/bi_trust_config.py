#!/usr/bin/env python3
"""Generate an offline RELEASE trust header from an operator's Ed25519 public key.

Requires the PEM SubjectPublicKeyInfo from a trusted source. Review the displayed
SHA-256 of its raw 32 bytes out of band. There is no retrieval or signing here.
"""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess


def public_key(path):
    if (path.parent / 'fixture.json').is_file():
        raise ValueError('Do not reuse a test fixture as a release authority')
    pem = path.read_bytes()
    if not re.fullmatch(rb'-----BEGIN PUBLIC KEY-----\r?\n[A-Za-z0-9+/=\r\n]+-----END PUBLIC KEY-----\s*',pem):
        raise ValueError('Only a single PEM public key is accepted')
    openssl = ['openssl','pkey','-pubin','-inform','PEM']
    subprocess.run(openssl+['-pubcheck','-noout'],input=pem,check=True,stdout=subprocess.PIPE)
    der = subprocess.check_output(openssl+['-pubout','-outform','DER'],input=pem)
    if len(der)!=44 or der[:12]!=bytes.fromhex('302a300506032b6570032100') or not any(der[12:]):
        raise ValueError('Expected a nonempty Ed25519 public key')
    return der[12:]


def header(repo, raw):
    if (len(repo)>100 or not re.fullmatch(r'[A-Za-z0-9](?:[A-Za-z0-9-]{0,37}[A-Za-z0-9])?/[A-Za-z0-9_-][A-Za-z0-9_.-]*', repo)
            or '..' in repo or repo.endswith('.')
            or repo != 'BI1BIF/IC-705-Firmware'):
        raise ValueError('Expected BI1BIF/IC-705-Firmware')
    return ('/* RELEASE authority. Generated from a public key only. */\n'
            '#define BI_TRUST_PROFILE 2\n'
            f'#define BI_TRUST_REPO "{repo}"\n'
            '#define BI_TRUST_PUBLIC {'+','.join(map(str,raw))+'}\n')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--repo',default='BI1BIF/IC-705-Firmware')
    p.add_argument('--public',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    args=p.parse_args()
    try:
        key=public_key(args.public.resolve(strict=True))
        config=header(args.repo,key)
        with args.output.open('x',encoding='ascii') as f:
            f.write(config)
        print('Release repository',args.repo)
        print('Raw Ed25519 public key SHA-256',hashlib.sha256(key).hexdigest())
    except (ValueError, OSError, subprocess.CalledProcessError) as err:
        p.error(str(err))
