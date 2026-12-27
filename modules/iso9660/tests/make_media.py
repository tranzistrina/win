"""Generate original test tree and an ECMA-119 level 1 image with xorriso."""
from pathlib import Path
import os, runpy, subprocess, sys
here = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]).resolve(); out.mkdir(parents=True, exist_ok=True)
tree = out / "tree"
apps = tree / "APPS"; apps.mkdir(parents=True, exist_ok=True)
probe = runpy.run_path(str(here.parent / "ne/examples/make_probe.py"))["build"]()
(apps / "PROBE.EXE").write_bytes(probe)
(tree / "README").write_bytes(b"Original ISO file reader fixture.\n")
(tree / "ZERO.TXT").write_bytes(b"")
pattern = bytes((i * 13 + 19) & 255 for i in range(5003))
(apps / "MULTI.BIN").write_bytes(pattern)
# Force APPS directory over multiple sectors even with minimum record lengths.
for i in range(82):
    (apps / ("F%03d.TXT" % i)).write_bytes(("item %03d\n" % i).encode())
for p in [*tree.rglob("*"), tree]:
    os.utime(p, (946684800,946684800))
file = out/"fixture.iso"
subprocess.run([os.environ.get("XORRISO","xorriso"), "-as","mkisofs",
                "-iso-level","1","--norock","--modification-date=2000010100000000",
                "-V","INHDESK","-no-pad","-o",str(file),str(tree)],check=True)
print("Created %s (%d blocks); PROBE.EXE %d bytes" %
       (file.name,file.stat().st_size//2048,len(probe)))
