from pathlib import Path
import runpy
import sys
probe = runpy.run_path(str(Path(__file__).resolve().parents[2] / "ne/examples/make_probe.py"))["build"]()
Path(sys.argv[1]).write_text("static const unsigned char probe_data[] = {\n" +
    "".join("    " + ",".join("0x%02x" % b for b in probe[i:i+16])+",\n" for i in range(0,len(probe),16))+"};\n")
