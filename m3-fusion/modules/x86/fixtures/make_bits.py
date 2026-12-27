#!/usr/bin/env python3
"""Wrap a locally assembled .code16 program in a two-segment Windows-target NE."""
from pathlib import Path
import struct
import sys

def build(code):
    # The assembly explicitly marks its single genuine far-call relocation.
    gate = b'\x9a\xff\xff\0\0'
    if code.count(gate) != 1 or len(code) > 400:
        raise ValueError("unexpected fixture code size or call placeholders")
    h, c, data, ndata = 0x80, 0x200, 0x400, 0x40
    out = bytearray(data + ndata)
    def u(pos, n): struct.pack_into('<H', out, pos, n)
    out[0:2] = b'MZ'
    for pos,val in {2:128,4:1,8:4,12:65535,16:256,24:64}.items(): u(pos,val)
    struct.pack_into('<I',out,0x3c,h)
    out[0x40:0x45] = b'\xb8\x01\x4c\xcd\x21'
    tab = 0x40
    names = tab + 16
    resident = b'\x04BITS\0\0\0'
    modref = names + len(resident)
    imp = modref + 2
    imports = b'\0\x06KERNEL\x0aGetVersion'
    ents = imp + len(imports)
    out[h:h+2] = b'NE'; out[h+2] = 5; out[h+0x36] = 2
    for pos,val in {4:ents,6:1,0xc:1,0xe:2,0x12:256,0x16:1,0x1a:2,0x1c:2,0x1e:1,
                    0x22:tab,0x24:names,0x26:names,0x28:modref,0x2a:imp,0x32:4,
                    0x3e:0x030a}.items(): u(h+pos,val)
    struct.pack_into('<8H',out,h+tab,c//16,len(code),0x100,len(code),data//16,ndata,1,ndata)
    out[h+names:h+modref] = resident; u(h+modref,1)
    out[h+imp:h+ents] = imports
    out[c:c+len(code)] = code
    u(c+len(code),1)
    struct.pack_into('<BBHHH',out,c+len(code)+2,3,2,code.index(gate)+1,1,8)
    return bytes(out)

if __name__ == '__main__':
    Path(sys.argv[2]).write_bytes(build(Path(sys.argv[1]).read_bytes()))
