#!/usr/bin/env python3
"""Lossless nearest-neighbor evidence from the P6 host framebuffer dump."""
from pathlib import Path
import struct
import zlib

ppm=Path('.build/gditest.ppm').read_bytes()
magic,wh,maxval,body=ppm.split(b'\n',3)
w,h=map(int,wh.split());assert magic==b'P6' and maxval==b'255' and len(body)==w*h*3
def chunk(tag,b):
    return struct.pack('>I',len(b))+tag+b+struct.pack('>I',zlib.crc32(tag+b)&0xffffffff)
scale=8
rows=[]
for y in range(h):
    row=b'\0'+b''.join(body[(y*w+x)*3:(y*w+x)*3+3]*scale for x in range(w))
    rows.extend([row]*scale)
png=(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w*scale,h*scale,8,2,0,0,0))+
     chunk(b'IDAT',zlib.compress(b''.join(rows),9))+chunk(b'IEND',b''))
Path('evidence/gditest.png').write_bytes(png)
