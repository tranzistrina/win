#!/usr/bin/env python3
"""Boot M2.1 + candidate CPU + one original extra application from a temporary
real ARM64 optical ISO. The input baseline is never changed. Only test evidence
is written outside this private temporary build tree. Tool overrides match M2.1.
"""
import argparse
import hashlib
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

def hashfile(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('m21', type=Path, help='source root of unmodified inh Desk M2.1')
    parser.add_argument('evidence', type=Path)
    args = parser.parse_args()
    base = args.m21.resolve(); ev = args.evidence.resolve()
    here = Path(__file__).resolve().parents[1]
    fixture = here / 'tests/fixtures/BITS.EXE'
    ev.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(prefix='win16-bits-optical-') as name:
        work = Path(name)
        for folder in ('src', 'modules', 'tools', 'tests'):
            shutil.copytree(base / folder, work / folder)
        shutil.copyfile(here / 'x86.c', work / 'modules/x86/x86.c')
        if hashfile(here / 'x86.h') != hashfile(work / 'modules/x86/x86.h'):
            raise RuntimeError('incompatible M2.1 header')
        subprocess.run(['patch','--batch','--forward','--fuzz=0','-p1','-i',
                        str(here/'tests/m21-boot-probe.patch')], cwd=work, check=True)
        data = fixture.read_bytes()
        (work/'src/bits_data.h').write_text('static const unsigned char bits_exe[] = {\n'+
            ''.join(','.join('0x%02x'%i for i in data[j:j+16])+',\n' for j in range(0,len(data),16))+'};\n')
        subprocess.run(['sh','tools/build.sh'],cwd=work,check=True)
        iso = work/'out/inh-desk-arm64.iso'
        subprocess.run([sys.executable,'tests/qemu_kernel.py','--iso',str(iso),'--out',str(ev)],
                       cwd=work,check=True)
        serial = (ev/'serial.log').read_bytes()
        for marker in (b'M21 APP EXIT 73 INSTRUCTIONS 39 SLICES 13 API CALLS 1',
                       b'X86PLUS OPTICAL FAT12 BITS.EXE 8000:0000:0002 C72A:DC72 PASS'):
            if marker not in serial:
                raise RuntimeError('missing BITS guest marker: '+repr(marker))
        print('PASS optical: BITS.EXE ran between original FILEPROB and GDITEST; '+
              'RAM FAT, loader, interpreter, native import, output words and exit verified.')
        print('BITS.EXE SHA-256:', hashfile(fixture))
        print('Test-only ISO SHA-256:', hashfile(iso))

if __name__ == '__main__':
    main()
