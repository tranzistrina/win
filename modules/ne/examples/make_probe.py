#!/usr/bin/env python3
"""Emit an original two-segment Windows-target NE import/return probe, no historical code."""
from pathlib import Path
import struct
import sys

def build():
    code = bytes.fromhex("9a ff ff 00 00 a3 00 00 89 16 02 00 b8 00 4c cd 21")
    # CALL FAR KERNEL.GetVersion; store DX:AX in DGROUP[2]:[0]; INT 21h/4C00 exit.
    h = 0x80
    body = 0x200
    output = bytearray(body + len(code) + 10)
    def w(at, val):
        struct.pack_into("<H", output, at, val)
    output[:2] = b"MZ"
    w(2, 0x80)      # DOS load image only: 128 bytes, 64-byte header
    w(4, 1)
    w(8, 4)
    w(0x0C, 0xFFFF)
    w(0x10, 0x0100)
    w(0x18, 0x40)
    struct.pack_into("<I", output, 0x3C, h)
    output[0x40:0x45] = bytes.fromhex("b8 01 4c cd 21")  # own DOS stub: exit 1
    output[h:h+2] = b"NE"
    output[h+2] = 5
    output[h+0x36] = 2       # Windows
    table = 0x40
    resident = table + 16
    names = b"\x05PROBE\x00\x00\x05START\x01\x00\x00"
    modref = resident + len(names)
    imports = modref + 2
    strings = b"\x00\x06KERNEL"
    ent = imports + len(strings)
    entries = b"\x01\x01\x01\x00\x00\x00"
    for off, val in {4:ent, 6:len(entries), 0x0C:1, 0x0E:2, 0x12:128,
                     0x16:1,0x1A:2,0x1C:2,0x1E:1,0x22:table,0x24:resident,
                     0x26:resident,0x28:modref,0x2A:imports,0x32:4,0x3E:0x030A}.items():
        w(h+off, val)
    # Segment 2 has no file contents. 32 bytes BSS + 128 bytes auto stack.
    struct.pack_into("<8H", output, h+table, body//16, len(code), 0x0140, len(code), 0, 0, 0x41, 32)
    output[h+resident:h+modref] = names
    w(h+modref, 1)
    output[h+imports:h+ent] = strings
    output[h+ent:h+ent+len(entries)] = entries
    output[body:body+len(code)] = code
    # Far 16:16 operand at code+1, import by ordinal, KERNEL #3 (GetVersion).
    struct.pack_into("<HBBHHH", output, body+len(code), 1, 3, 1, 1, 1, 3)
    return bytes(output)

if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: python3 make_probe.py OUTPUT.EXE")
    Path(sys.argv[1]).write_bytes(build())
