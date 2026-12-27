#!/usr/bin/env python3
"""Verify a release zip without extracting it (Python 3 on macOS/Linux)."""
import argparse,hashlib,zipfile
from pathlib import PurePosixPath
p=argparse.ArgumentParser()
p.add_argument('archive');args=p.parse_args()
def check(v,s):
 if not v:raise SystemExit('FAIL: '+s)
with zipfile.ZipFile(args.archive) as z:
 names=z.namelist()
 check(len(names)==len(set(names)),'duplicate ZIP entries')
 for n in names:
  path=PurePosixPath(n)
  check(not path.is_absolute() and '..' not in path.parts and not n.endswith('/'),'unsafe/unexpected ZIP path')
 check(z.testzip() is None,'ZIP CRC mismatch')
 def checksums(n):
  pairs=[]
  for line in z.read(n).decode('utf-8').splitlines():
   digest,name=line.split('  ',1)
   check(len(digest)==64 and all(c in '0123456789abcdef' for c in digest),'invalid sha256 record')
   pairs.append((name,digest))
  check(len(pairs)==len(dict(pairs)),'duplicate manifest names')
  return dict(pairs)
 manifests=checksums('MANIFEST.sha256')
 check(set(manifests)==set(names)-{'MANIFEST.sha256'},'manifest coverage differs from ZIP entries')
 for f,expected in manifests.items():
  check(hashlib.sha256(z.read(f)).hexdigest()==expected,'wrong hash '+f)
 expected=checksums('out/SHA256SUMS')
 check(set(expected)=={'inh-desk-arm64.iso','BOOTAA64.EFI'},'unexpected boot outputs')
 for name,digest in expected.items():check(manifests['out/'+name]==digest,'boot hash differs '+name)
 print(f'PASS: CRC, {len(manifests)} SHA-256 records, no duplicate members, release ISO and EFI checksums.')
 print('ISO SHA256:',expected['inh-desk-arm64.iso'])
