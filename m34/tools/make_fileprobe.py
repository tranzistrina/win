#!/usr/bin/env python3
"""Original Windows-target NE probe. No historical binary is consumed."""
from pathlib import Path
import struct
import sys

def build():
    code = bytearray()
    fix = []
    modules = bytearray(b"\0\x06KERNEL")
    names = {}
    for name in (b"_lcreat", b"_lwrite", b"_llseek", b"_lclose", b"_lopen", b"_lread"):
        names[name] = len(modules)
        modules.extend(bytes([len(name)]) + name)
    def b(x): code.append(x)
    def w(x): code.extend(struct.pack("<H",x))
    def push(x): b(0x68); w(x)
    def far(offset): b(0x1e); push(offset) # Pascal far pointer: selector then low word
    def handle(offset): b(0xa1); w(offset); b(0x50)
    def call(target):
        b(0x9a); site=len(code); w(0xffff); w(0)
        fix.append((3,2 if isinstance(target,bytes) else 1,site,1,names[target] if isinstance(target,bytes) else target))
    def store(offset): b(0xa3); w(offset)
    def storedx(offset): code.extend(b"\x89\x16"); w(offset)
    # Result words: handle 0; first write 2; seek AX 4+DX 6; overwrite 8;
    # close 10; reopened handle 12; read count 14; readonly write 16; close 18;
    # final open handle 20. Final handle intentionally left open.
    far(0x80); push(0); call(b"_lcreat"); store(0)
    handle(0); far(0x90); push(14); call(86); store(2)
    handle(0); push(0); push(4); push(0); call(b"_llseek"); store(4); storedx(6)
    handle(0); far(0xB0); push(4); call(b"_lwrite"); store(8)
    handle(0); call(81); store(10)
    far(0x80); push(0); call(b"_lopen"); store(12)
    handle(12); far(0xC0); push(32); call(82); store(14)
    handle(12); far(0xB0); push(4); call(86); store(16)
    handle(12); call(b"_lclose"); store(18)
    far(0x80); push(0); call(85); store(20)
    code.extend(b"\xb8\x2a\x4c\xcd\x21")  # DOS exit 42, no OS files outside sandbox
    H=0x80; C=0x200; D=0x500; S=0x100
    out=bytearray(D+S)
    def u(at,x): struct.pack_into("<H",out,at,x)
    out[:2]=b"MZ"
    for off,x in {2:128,4:1,8:4,12:65535,16:256,24:64}.items():u(off,x)
    struct.pack_into("<I",out,0x3c,H)
    out[0x40:0x45]=b"\xb8\x01\x4c\xcd\x21"
    out[H:H+2]=b"NE";out[H+2]=5;out[H+0x36]=2
    table=0x40; resident=table+16
    resident_names=b"\x09FILEPROBE\x00\x00\x00"
    modref=resident+len(resident_names)
    imported=modref+2; entry=imported+len(modules)
    entries=b"\x00"
    for off,x in {4:entry,6:len(entries),0xc:1,0xe:2,0x10:0,0x12:256,
                  0x16:1,0x1a:2,0x1c:2,0x1e:1,0x22:table,0x24:resident,
                  0x26:resident,0x28:modref,0x2a:imported,0x32:4,0x3e:0x030a}.items():u(H+off,x)
    struct.pack_into("<8H",out,H+table,C//16,len(code),0x100,len(code),D//16,S,1,S)
    out[H+resident:H+modref]=resident_names;u(H+modref,1)
    out[H+imported:H+entry]=modules;out[H+entry:H+entry+len(entries)]=entries
    assert H+entry+len(entries)<C and C+len(code)+2+8*len(fix)<D
    out[C:C+len(code)]=code
    at=C+len(code);u(at,len(fix));at+=2
    for item in fix:
        struct.pack_into("<BBHHH",out,at,*item);at+=8
    out[D+0x80:D+0x80+11]=b"C:\\log.txt\0"
    out[D+0x90:D+0x90+14]=b"ABCDEFGHIJKLMN"
    out[D+0xB0:D+0xB4]=b"WXYZ"
    return bytes(out),C+len(code)+2

if __name__ == "__main__":
    path=Path(sys.argv[1]);hdr=Path(sys.argv[2])
    data,fix=build();path.write_bytes(data)
    hdr.write_text("#define FILEPROBE_FIRST_FIXUP %du\n"%fix +
                   "static const unsigned char fileprobe[] = {\n" +
                   "".join("    "+",".join("0x%02x"%x for x in data[i:i+16])+",\n" for i in range(0,len(data),16))+
                   "};\n")
