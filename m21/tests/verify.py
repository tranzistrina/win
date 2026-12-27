#!/usr/bin/env python3
"""Read the actual CD boot catalog, FAT16 directory chains and PE headers (stdlib)."""
from pathlib import Path
import struct,sys,hashlib
def check(v,m):
 if not v:raise SystemExit('FAIL: '+m)
def u16(b,i): return struct.unpack_from('<H',b,i)[0]
def u32(b,i):return struct.unpack_from('<I',b,i)[0]
p=Path(sys.argv[1]) if len(sys.argv)>1 else Path('out/inh-desk-arm64.iso')
iso=p.read_bytes()
descs=[iso[n*2048:(n+1)*2048] for n in range(16,32)]
pvd=next(d for d in descs if d[:7]==b'\x01CD001\x01')
check(pvd[40:72].rstrip()==b'INH_DESK_01','volume label')
boot=next(d for d in descs if d[:7]==b'\0CD001\x01' and d[7:39].rstrip(b'\0 ')==b'EL TORITO SPECIFICATION')
cat_sector=u32(boot,71); cat=iso[cat_sector*2048:cat_sector*2048+64]
check(cat[:2]==b'\x01\xef' and cat[30:32]==b'\x55\xaa','UEFI validation entry')
check(sum(struct.unpack_from('<16H',cat))%65536==0,'catalog validation checksum')
check(cat[32:34]==b'\x88\x00','bootable no-emulation entry')
sectors=u16(cat,38);lba=u32(cat,40)
print(f'PASS optical catalog: platform 0xEF, no-emulation, image LBA {lba}, {sectors} sectors')
disk=iso[lba*2048:lba*2048+sectors*512];check(disk[510:512]==b'\x55\xaa','BPB')
bps=u16(disk,11);spc=disk[13];nres=u16(disk,14);nfat=disk[16];roots=u16(disk,17);fatsz=u16(disk,22)
check(bps==512 and nfat==2 and u16(disk,19)==sectors,'BPB geometry')
fatstart=nres*bps;fat=disk[fatstart:fatstart+fatsz*bps]
check(disk[fatstart+fatsz*bps:fatstart+2*fatsz*bps]==fat,'FAT copies')
rootoff=(nres+nfat*fatsz)*bps;dataoff=rootoff+((roots*32+bps-1)//bps)*bps
def chain(first):
 data=bytearray();seen=set()
 while 2<=first<0xfff8:
  check(first not in seen and first<(len(disk)-dataoff)//(bps*spc)+2,'cluster valid');seen.add(first)
  a=dataoff+(first-2)*bps*spc;data.extend(disk[a:a+spc*bps]);first=u16(fat,first*2)
 check(first>=0xfff8,'cluster EOC');return bytes(data)
def child(buf,name,dir):
 for i in range(0,len(buf),32):
  ent=buf[i:i+32]
  if not ent or ent[0]==0:break
  if ent[:11]==name and bool(ent[11]&16)==dir:
   d=chain(u16(ent,26));return d if dir else d[:u32(ent,28)]
 raise ValueError('missing FAT entry '+repr(name))
efi=child(child(child(disk[rootoff:dataoff],b'EFI        ',True),b'BOOT       ',True),b'BOOTAA64EFI',False)
# Independently follow the outer ISO9660 tree; firmware boot bytes must match its visible copy.
def record(r):return iso[u32(r,2)*2048:u32(r,2)*2048+u32(r,10)]
def isochild(blob,name):
 i=0
 while i<len(blob):
  n=blob[i]
  if not n:i=(i//2048+1)*2048;continue
  r=blob[i:i+n];i+=n
  if r[33:33+r[32]].split(b';',1)[0]==name:return record(r)
 raise ValueError('missing outer entry '+repr(name))
outer=isochild(isochild(isochild(record(pvd[156:]),b'EFI'),b'BOOT'),b'BOOTAA64.EFI')
check(efi==outer,'embedded and visible EFI differ')
print('PASS FAT16: /EFI/BOOT/BOOTAA64.EFI == ISO-visible fallback file')
check(efi[:2]==b'MZ','DOS signature in standard PE header')
pe=u32(efi,60); opt=pe+24
check(efi[pe:pe+4]==b'PE\0\0' and u16(efi,pe+4)==0xaa64,'PE machine 0xAA64');check(u32(efi,pe+8)==0,'deterministic PE timestamp')
check(u16(efi,opt)==0x20b and u16(efi,opt+68)==10,'EFI application subsystem');
entry=u32(efi,opt+16); n=u16(efi,pe+6); si=opt+u16(efi,pe+20)
sections=[efi[si+i*40:si+(i+1)*40] for i in range(n)]
check(any(u32(h,12)<=entry<u32(h,12)+u32(h,8) and u32(h,36)&0x20000000 for h in sections),'executable entry point')
check(u32(efi,opt+112+8)==0 and u32(efi,opt+112+8*5)!=0,'no host imports, base relocations present')
print(f'PASS executable: ARM64 PE32+, EFI Application, entry RVA 0x{entry:x}, no imports, relocatable')
print('EFI '+hashlib.sha256(efi).hexdigest()); print('ISO '+hashlib.sha256(iso).hexdigest())

