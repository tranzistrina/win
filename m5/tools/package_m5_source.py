#!/usr/bin/env python3
"""Deterministic source-only M5 archive; original source-derived NE fixtures included."""
from pathlib import Path
import hashlib,zipfile
root=Path(__file__).resolve().parents[1]
name='inh-Desk-M5-Classic-source'
files=[root/x for x in ('README.md','LICENSE','NO_CLAUDE.md')]
files+=list(root.glob('classic-*.log'))
for folder in ('src','modules','tests','tools','docs','third-party','evidence/classic-reference'):
    for p in (root/folder).rglob('*'):
        if p.is_file() and not p.is_symlink() and not any(x.startswith('.') and x!='.gitignore' for x in p.relative_to(root).parts) and '__pycache__' not in p.parts:
            if p.suffix.lower() not in ('.o','.obj','.iso','.efi','.raw','.img','.zip'):
                files.append(p)
files=sorted(set(files))
allowed={'MSGDEMO.EXE','NOTES.EXE','CALC.EXE','CLOCK.EXE','BITS.EXE','DECI.EXE'}
assert {p.name for p in files if p.suffix.lower()=='.exe'}==allowed
assert all(p.is_file() for p in files)
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
manifest=root/'MANIFEST.sha256'
manifest.write_text(''.join(f'{sha(x)}  {x.relative_to(root).as_posix()}\n' for x in files))
zip_path=root/(name+'.zip')
with zipfile.ZipFile(zip_path,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
    for x in files+[manifest]:
        zi=zipfile.ZipInfo(name+'/'+x.relative_to(root).as_posix(),(2024,1,1,0,0,0))
        zi.external_attr=(0o100755 if x.stat().st_mode&0o111 else 0o100644)<<16
        z.writestr(zi,x.read_bytes(),zipfile.ZIP_DEFLATED,9)
with zipfile.ZipFile(zip_path) as z:
    assert z.testzip() is None
    for row in z.read(name+'/MANIFEST.sha256').decode().splitlines():
        digest,p=row.split('  ',1);assert hashlib.sha256(z.read(name+'/'+p)).hexdigest()==digest,p
print(f'PASS {len(files)} SHA-256 files verified inside source-only archive; 6 original NE fixtures, no ISO, EFI, RAW or external executable')
print(sha(zip_path),zip_path.name)
