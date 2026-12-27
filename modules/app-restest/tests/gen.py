#!/usr/bin/env python3
"""Handwritten original NE applications. No historical binaries, tools or bytes."""
from pathlib import Path
import struct
import sys

def build(mode):
    code=bytearray()
    fixes=[]
    def emit(s): code.extend(bytes.fromhex(s))
    def call(ordn, named=False):
        fixes.append((len(code)+1,ordn,named))
        emit("9a ff ff 00 00")
    def store(off): emit("a3"); code.extend(struct.pack("<H",off))
    def load(off): emit("a1"); code.extend(struct.pack("<H",off))
    # FindResource(NULL, MAKEINTRESOURCE(1), MAKEINTRESOURCE(RT_RCDATA=10)).
    # FAR Pascal: push module, then selector/offset for each pointer.
    emit("6a 00 6a 00 6a 01 6a 00 6a 0a")
    call(60,True); store(0)
    emit("6a 00 50");call(65);store(2);emit("89 16 04 00")
    # Two loads of one HRSRC yield same HGLOBAL.
    emit("6a 00");load(0);emit("50");call(61);store(6)
    emit("6a 00");load(0);emit("50");call(61);store(8)
    emit("50");call(62);store(10);emit("89 16 0c 00")
    # ES:BX points to resource; read four bytes by actual guest MOVs.
    emit("8e c2 89 c3 26 8b 07");store(14)
    emit("26 8b 47 02");store(16)
    load(6);emit("50");call(63);store(18)
    # After first FreeResource, the mapping remains valid due to second ref.
    emit("26 8b 07");store(20)
    if mode!="leak":
        load(8);emit("50");call(63);store(22)
    if mode=="stale":
        emit("26 8b 07")    # attempt to read the freed selector
    emit("b8 2a 4c cd 21")
    h=0x40; code_at=0x200; data_at=0x400; payload_at=0x500
    out=bytearray(payload_at+4)
    def w(at,val):struct.pack_into("<H",out,at,val)
    out[:2]=b"MZ";w(2,0x40);w(4,1);w(8,4);w(0x0c,0xffff);w(0x10,0x100)
    w(0x18,0x40);w(0x3c,h)
    out[h:h+2]=b"NE";out[h+2]=5;out[h+54]=2
    seg=0x40;res=0x50;resident=0x68
    names=b"\x08RESCHECK\0\0\0"
    modref=resident+len(names);imports=modref+2
    strings=b"\0\x06KERNEL\x0cFindResource"
    entries=imports+len(strings);ent=b"\x01\x01\x01\0\0\0"
    for off,val in {4:entries,6:len(ent),12:1,14:2,18:128,22:1,26:2,28:2,30:1,
                    34:seg,36:res,38:resident,40:modref,42:imports,50:4,62:0x030a}.items():w(h+off,val)
    struct.pack_into("<8H",out,h+seg,code_at//16,len(code),0x0100,len(code),data_at//16,32,1,32)
    # One resource, exact four bytes, numeric type and id. Shift=0.
    struct.pack_into("<HHHIHHHHI H",out,h+res,0,0x800a,1,0,payload_at,4,0x0040,0x8001,0,0)
    out[h+resident:h+modref]=names;w(h+modref,1)
    out[h+imports:h+entries]=strings;out[h+entries:h+entries+len(ent)]=ent
    out[code_at:code_at+len(code)]=code
    at=code_at+len(code);w(at,len(fixes));at+=2
    for where,ordn,named in fixes:
        struct.pack_into("<BBHHH",out,at,3,2 if named else 1,where,1,8 if named else ordn);at+=8
    assert at<=data_at
    out[payload_at:payload_at+4]=b"ROK!"
    return bytes(out)

if __name__=="__main__":
    d=Path(sys.argv[1]);d.mkdir(parents=True,exist_ok=True)
    lines=[]
    for mode in ("normal","stale","leak"):
        content=build(mode);(d/(mode+".exe")).write_bytes(content)
        lines.append("static const unsigned char res_"+mode+"[] = {\n"+"".join("    "+",".join(f"0x{x:02x}" for x in content[i:i+16])+",\n" for i in range(0,len(content),16))+"};\n")
    (d/"fixtures.h").write_text("".join(lines))
