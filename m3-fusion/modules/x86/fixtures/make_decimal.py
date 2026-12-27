"""Reproducibly wrap original decimal.S .text in a Windows-target NE."""
from pathlib import Path
import sys
from make_bits import build
data = build(Path(sys.argv[1]).read_bytes())
marker = b'\x04BITS\0\0\0'
assert data.count(marker)==1
Path(sys.argv[2]).write_bytes(data.replace(marker,b'\x04DECI\0\0\0'))
