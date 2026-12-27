#!/usr/bin/env python3
"""Package reviewed source, the release ISO, EFI and evidence, not scratch binaries.
ZIP paths, permissions, timestamps and order are stable for the same source/evidence.
"""
from pathlib import Path
import argparse,hashlib,zipfile
p=argparse.ArgumentParser()
p.add_argument('zip',type=Path)
opts=p.parse_args()
root=Path(__file__).resolve().parents[1]
files=[root/s for s in ('README.md','FUSION.md','LICENSE','NO_CLAUDE.md')]
for s in ('src','tools','tests','out','evidence'):
 files.extend(f for f in (root/s).rglob('*') if f.is_file() and '__pycache__' not in f.parts and f.suffix not in ('.pyc','.o','.obj'))
files=sorted(set(files),key=lambda path:path.relative_to(root).as_posix())
manifest=root/'MANIFEST.sha256'
manifest.write_text(''.join(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+f.relative_to(root).as_posix()+'\n' for f in files),encoding='utf-8')
with zipfile.ZipFile(opts.zip,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=9) as z:
 for f in sorted(files+[manifest],key=lambda path:path.relative_to(root).as_posix()):
  name=f.relative_to(root).as_posix()
  entry=zipfile.ZipInfo(name,date_time=(2024,1,1,0,0,0));entry.create_system=3
  entry.external_attr=(0o100755 if f.stat().st_mode&0o111 else 0o100644)<<16
  z.writestr(entry,f.read_bytes(),compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)
print(f'{len(files)} manifested files; SHA256 {hashlib.sha256(opts.zip.read_bytes()).hexdigest()}  {opts.zip.name}')
