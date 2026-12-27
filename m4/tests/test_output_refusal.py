#!/usr/bin/env python3
"""Exercise the image builder's exclusive-create guard with harmless sentinels.
Never creates or addresses a block device. Existing path and symlink contents
must both remain byte-identical.
"""
import argparse,subprocess,tempfile,hashlib
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--efi',required=True,type=Path);p.add_argument('--app',type=Path,action='append',required=True);a=p.parse_args()
tool=Path(__file__).resolve().parents[1]/'tools'/'make_bootdisk.py'
base=['python3',str(tool),'--efi',str(a.efi.resolve())]
for n in a.app:base+=['--app',str(n.resolve())]
with tempfile.TemporaryDirectory() as d:
 d=Path(d);sentinel=d/'untouched';sentinel.write_bytes(b'UNCHANGED EXISTING DISK SENTINEL\x00')
 h=hashlib.sha256(sentinel.read_bytes()).digest();alias=d/'existing-link';alias.symlink_to(sentinel)
 for path in (sentinel,alias):
  r=subprocess.run(base+['--out',str(path)],capture_output=True,timeout=10)
  assert r.returncode!=0 and hashlib.sha256(sentinel.read_bytes()).digest()==h
 print('PASS builder refuses existing regular file and symlink; neither target nor link altered')
