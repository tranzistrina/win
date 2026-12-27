"""Compare two locally compiled release fixtures without modifying either.
Accept ONLY the 8-byte VS_FIXEDFILEINFO.dwFileDateMS/LS timestamp variation
emitted by the exact Watcom resource compiler."""
from pathlib import Path
import hashlib,sys,struct
a=Path(sys.argv[1]).read_bytes();b=Path(sys.argv[2]).read_bytes()
assert len(a)==len(b)
marker=bytes.fromhex('bd04effe')
assert a.count(marker)==b.count(marker)==1
p=a.index(marker);assert p==b.index(marker)
dif=[i for i,(x,y) in enumerate(zip(a,b)) if x!=y]
assert all(p+44<=i<p+52 for i in dif),dif
print('Lengths',len(a),len(b),'SHA-256',hashlib.sha256(a).hexdigest(),hashlib.sha256(b).hexdigest())
print('Differing offsets:',','.join(hex(i) for i in dif) or 'none')
print('Only timestamp field differs; original compiled files not altered.')
