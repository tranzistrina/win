#!/usr/bin/env python3
"""Public SOURCE-ONLY archive. No generated ISO, external executable or binary header.
Use a separate verified public-media package; never ZIP build folders."""
import argparse,hashlib,zipfile
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--out',type=Path,required=True,help='new source archive path')
a=p.parse_args()
root=Path(__file__).resolve().parents[1]
files=[root/x for x in ('README.md','README-UNIFIED.md','LICENSE','NO_CLAUDE.md','PUBLIC-MEDIA.sha256')]
original={
 'modules/user_msg/fixtures/NOTES.EXE',
 'modules/user_msg/fixtures/MSGDEMO.EXE',
 'modules/x86/fixtures/BITS.EXE',
 'modules/x86/fixtures/DECI.EXE',
}
source_suffix={'.c','.h','.s','.sh','.py','.ld','.md','.txt','.def','.rc','.json','.ppm','.sha256'}
for dirname in ('src','modules','tests','tools','docs','third-party'):
 for f in (root/dirname).rglob('*'):
  if not f.is_file() or f.is_symlink():continue
  path=f.relative_to(root); parts=[x.lower() for x in path.parts]
  if any(x in ('.build','build','build-local','out','evidence','upstream','watcom','__pycache__') or x.startswith('.') and x!='.gitignore' for x in parts):continue
  if 'win16app.exe' in parts or 'upstream_exe.h' in parts or f.name=='watcom-linux-x64':continue
  if path.as_posix() in original or f.suffix.lower() in source_suffix or f.name in ('Makefile','LICENSE','.gitignore'):files.append(f)
# Reproducible public proof only, never raw/VMDK/ISO or temporary data images.
for f in (root/'evidence').rglob('*'):
 if f.is_file() and not f.is_symlink() and f.suffix.lower() in ('.log','.txt','.json','.png'):
  files.append(f)
files=sorted(set(files))
data={}
for f in files:
 name=f.relative_to(root).as_posix()
 blob=f.read_bytes()
 if blob.startswith(b'MZ') and name not in original:raise SystemExit('unexpected binary '+name)
 if f.suffix.lower()=='.h' and ('upstream_exe' in f.name.lower() or 'win16app_data' in f.name.lower()):raise SystemExit('external binary header '+name)
 data[name]=(blob,0o100755 if f.stat().st_mode&0o111 else 0o100644)
assert original<=data.keys()
manifest=''.join(hashlib.sha256(blob).hexdigest()+'  '+name+'\n' for name,(blob,_) in sorted(data.items()))
data['MANIFEST.sha256']=(manifest.encode(),0o100644)
prefix='inh-desk-M4-source/'
with a.out.open('xb') as raw,zipfile.ZipFile(raw,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
 for name,(blob,mode) in sorted(data.items()):
  zi=zipfile.ZipInfo(prefix+name,(2024,1,1,0,0,0));zi.external_attr=mode<<16
  z.writestr(zi,blob,zipfile.ZIP_DEFLATED,9)
with zipfile.ZipFile(a.out) as z:
 assert z.testzip() is None
 for row in z.read(prefix+'MANIFEST.sha256').decode().splitlines():
  digest,name=row.split('  ',1);assert hashlib.sha256(z.read(prefix+name)).hexdigest()==digest
 binaries={n.removeprefix(prefix) for n in z.namelist() if n.lower().endswith('.exe')}
 assert binaries==original,binaries
 assert not any(n.lower().endswith(('win16app.exe','upstream_exe.h','.iso','.raw','.vmdk','.obj','.elf')) for n in z.namelist())
print(f'PASS source-only archive {len(data)} entries; only four original prebuilt NE fixtures, no external EXE/header')
print(hashlib.sha256(a.out.read_bytes()).hexdigest(),a.out.name)
