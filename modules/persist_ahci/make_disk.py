#!/usr/bin/env python3
"""Offline provisioning of a NEW regular test image only. No raw device path."""
import argparse, os, struct, uuid, zlib
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("output",type=Path)
p.add_argument("--uuid",type=uuid.UUID,required=True,help="trusted explicit per-disk identifier")
p.add_argument("--payload",type=Path,help="exact initial 128 KiB FAT image, else an empty FAT12 image")
a=p.parse_args()
if a.uuid.int==0: p.error("all-zero UUID forbidden")
N=2048; P=256; S=512
def fresh_fat():
    b=bytearray(P*S)
    b[:11]=b"\xeb\x3c\x90INHDESK "
    struct.pack_into("<HBHBHHBHHHII",b,11,512,1,1,2,32,256,0xf0,1,32,64,0,0)
    b[38]=0x29
    struct.pack_into("<I",b,39,0x4445534b)
    b[43:54]=b"INH_PERSIST"
    b[54:62]=b"FAT12   "
    b[510:512]=b"\x55\xaa"
    b[512:515]=b"\xf0\xff\xff"
    b[1024:1027]=b"\xf0\xff\xff"
    return b
initial=a.payload.read_bytes() if a.payload else fresh_fat()
if len(initial)!=P*S:p.error("initial FAT image must be exactly 131072 bytes")
d=bytearray(N*S)
def header_crc(off):
    struct.pack_into("<I",d,off+508,zlib.crc32(d[off:off+508]))
struct.pack_into("<8sIIII16s",d,0,b"INHPST01",1,S,N,P,a.uuid.bytes)
header_crc(0)
struct.pack_into("<8sII16sIIQI",d,S,b"INHSNP01",1,0,a.uuid.bytes,N,P,1,zlib.crc32(initial))
header_crc(S)
d[2*S:(P+2)*S]=initial
# O_EXCL|O_CREAT refuses every existing file (including devices/symlinks).
# Parent directory and filename choose where a new regular file is created.
with a.output.open("xb") as f:
    f.write(d);f.flush();os.fsync(f.fileno())
print(f"New 1 MiB dedicated disk {a.output.name}; UUID {a.uuid}; generation 1")
