#!/usr/bin/env python3
"""Package verified positive release only; deterministic ZIP metadata."""
import hashlib
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
root=Path(__file__).resolve().parents[1]
files=[root/x for x in ('LICENSE','NO_CLAUDE.md','README.md')]
for d in ('docs','src','modules','tests','tools','out'):
 files += [p for p in (root/d).rglob('*') if p.is_file() and '__pycache__' not in p.parts
           and not any(k.startswith('.') and k!='.gitignore' for k in p.relative_to(root).parts)]
# An initial experiment without the QEMU module path is not a release test.
ev=root/'evidence'
files += [p for p in ev.iterdir() if p.is_file() and p.name!='virtio-test.txt']
for d in ('shift','plain','unplug','missing','reference','negative','platform-reject'):
 files += [p for p in (ev/d).rglob('*') if p.is_file()]
files=sorted(set(files))
def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
manifest=root/'MANIFEST.sha256'
manifest.write_text(''.join(f'{digest(p)}  {p.relative_to(root).as_posix()}\n' for p in files),encoding='ascii')
files.append(manifest)
out=root/'inh-Desk-M2.3-arm64.zip'
with ZipFile(out,'w',compression=ZIP_DEFLATED,compresslevel=9) as z:
 for p in sorted(files):
  info=ZipInfo('inh-Desk-M2.3-arm64/'+p.relative_to(root).as_posix(),(2024,1,1,0,0,0))
  info.compress_type=ZIP_DEFLATED;info.external_attr=(0o100755 if p.stat().st_mode&0o111 else 0o100644)<<16
  z.writestr(info,p.read_bytes(),compress_type=ZIP_DEFLATED,compresslevel=9)
with ZipFile(out) as z:
 assert z.testzip() is None
print(digest(out),out.name)
