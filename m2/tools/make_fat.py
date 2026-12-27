#!/usr/bin/env python3
"""A deterministic FAT16 El Torito boot image, built from the public FAT layout.
No system disks, loop devices, mtools, sudo, host timestamps, or mounted paths.
"""
import argparse, struct
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('efi',type=Path);p.add_argument('image',type=Path)
ns=p.parse_args(); payload=ns.efi.read_bytes()
SECS=16384; SECTOR=512; SPC=2; FATSZ=32; ROOT=1+2*FATSZ; DATA=ROOT+32
per=SECTOR*SPC; cap=(SECS-DATA)//SPC
count=(len(payload)+per-1)//per
if not 1<=count<=cap-2: raise SystemExit('EFI payload does not fit')
out=bytearray(SECS*SECTOR); boot=memoryview(out)[:512]
boot[:3]=b'\xeb\x3c\x90'; boot[3:11]=b'INHDESK '
struct.pack_into('<HBHBHHBHHHII',boot,11,SECTOR,SPC,1,2,512,SECS,0xf8,FATSZ,32,64,0,0)
boot[36]=0x80;boot[38]=0x29
struct.pack_into('<I',boot,39,0x4445534b)
boot[43:54]=b'INH_DESK   ';boot[54:62]=b'FAT16   ';boot[510:512]=b'\x55\xaa'
fat=bytearray(FATSZ*SECTOR)
def chain(cluster,value):struct.pack_into('<H',fat,cluster*2,value)
chain(0,0xfff8);chain(1,0xffff);chain(2,0xffff);chain(3,0xffff)
for j in range(count):chain(4+j,4+j+1 if j+1<count else 0xffff)
for f in range(2):
 start=(1+f*FATSZ)*SECTOR;out[start:start+len(fat)]=fat
def item(name,attrs,first,size):
 n=bytearray(32); assert len(name)==11; n[:11]=name; n[11]=attrs
 for d in (16,18,24):struct.pack_into('<H',n,d,0x5821) # 2024-01-01 fixed FAT directory date
 struct.pack_into('<H',n,26,first);struct.pack_into('<I',n,28,size)
 return n
def put(off,*items):
 for v in items:out[off:off+len(v)]=v;off+=len(v)
def loc(cluster):return (DATA+(cluster-2)*SPC)*SECTOR
dot=b'.          ';dotdot=b'..         '
put(ROOT*SECTOR,item(b'INH_DESK   ',8,0,0),item(b'EFI        ',16,2,0))
put(loc(2),item(dot,16,2,0),item(dotdot,16,0,0),item(b'BOOT       ',16,3,0))
put(loc(3),item(dot,16,3,0),item(dotdot,16,2,0),item(b'BOOTAA64EFI',32,4,len(payload)))
put(loc(4),payload);ns.image.write_bytes(out)

