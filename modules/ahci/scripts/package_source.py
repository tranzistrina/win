#!/usr/bin/env python3
"""Ship exactly the tested source inputs, independent of temporary build directories."""
import hashlib,sys,stat,zipfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
modules=Path(sys.argv[1]).resolve();dep=set()
for k in ('app','ne','x86','win16','tasking/src','fat/include','launcher/src','launcher_iso','iso9660'):
    for path in (modules/k).glob('*.h'):
        if path.name not in ('iso_blockio.h','w31fat_ram.h'):dep.add(path.relative_to(modules))
for k in ('launcher_iso/launcher_iso.c','launcher_iso/tests/probe.c','iso9660/iso9660.c','launcher/src/launcher.c','app/app.c','ne/ne.c','ne/examples/make_probe.py','x86/x86.c','win16/memory.c','win16/local.c','win16/objects.c','win16/dispatch.c','tasking/src/task.c','fat/src/w31fat.c'):
    dep.add(Path(k))
def sha(b):return hashlib.sha256(b).hexdigest()
(root/'DEPENDENCIES.sha256').write_text(''.join(f'{sha((modules/p).read_bytes())}  {p.as_posix()}\n' for p in sorted(dep)))
files={}
for name in ['README.md','LICENSE','NO_CLAUDE.md','ahci.c','ahci.h','pci_ahci.c','pci_ahci.h','DEPENDENCIES.sha256']:
    files[name]=(root/name).read_bytes()
for parent in ('evidence','tests','scripts'):
    for p in sorted((root/parent).rglob('*')):
        if p.is_file() and '__pycache__' not in p.parts:
            files[p.relative_to(root).as_posix()]=p.read_bytes()
for p in dep:files['modules/'+p.as_posix()]=(modules/p).read_bytes()
for mod in ('app','ne','x86','win16','tasking','fat','launcher','launcher_iso','iso9660'):
    for name in ('LICENSE','NO_CLAUDE.md'):
        f=modules/mod/name
        if f.is_file():files['modules/'+mod+'/'+name]=f.read_bytes()
files['MANIFEST.sha256']=''.join(f'{sha(b)}  {p}\n' for p,b in sorted(files.items())).encode('ascii')
out=root/'inh-Desk-ARM64-SATA-CD-source.zip'
with zipfile.ZipFile(out,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=9) as z:
    for p,b in sorted(files.items()):
        inf=zipfile.ZipInfo('inh-Desk-ARM64-SATA-CD-source/'+p,(2024,1,1,0,0,0))
        inf.compress_type=zipfile.ZIP_DEFLATED;inf.external_attr=(0o100755 if p.endswith(('.sh','.py')) else 0o100644)<<16
        z.writestr(inf,b,compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)
local={p:b for p,b in files.items() if not p.startswith('modules/') and p!='MANIFEST.sha256'}
for p in (out,root/'inh-Desk-ARM64-SATA-CD-Probe.iso'):local[p.name]=p.read_bytes()
(root/'MANIFEST.sha256').write_text(''.join(f'{sha(b)}  {p}\n' for p,b in sorted(local.items())))
print(f'{sha(out.read_bytes())}  {out.name} ({out.stat().st_size} bytes, {len(files)} files)')
