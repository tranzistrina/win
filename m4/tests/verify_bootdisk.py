#!/usr/bin/env python3
"""Independent verifier for the exact release GPT disk (no generator import).
Follow both GPTs, FAT32 directories, both FATs and every cluster of APPS.IMG and
EFI/BOOT/BOOTAA64.EFI; follow the inner FAT12 volume and compare original apps.
"""
import argparse,hashlib,struct,uuid,zlib
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('disk',type=Path);p.add_argument('--efi',required=True,type=Path)
p.add_argument('--app',type=Path,action='append',required=True)
p.add_argument('--external-app',type=Path)
a=p.parse_args()
def check(v,m):
 if not v:raise SystemExit('FAIL: '+m)
def u16(b,i):return struct.unpack_from('<H',b,i)[0]
def u32(b,i):return struct.unpack_from('<I',b,i)[0]
def u64(b,i):return struct.unpack_from('<Q',b,i)[0]
raw=a.disk.read_bytes();check(len(raw)%512==0 and len(raw)==69206016,'virtual disk size');ns=len(raw)//512
check(raw[510:512]==b'\x55\xaa' and raw[450]==0xee and u32(raw,454)==1 and u32(raw,458)==ns-1 and not any(raw[462:510]),'protective MBR')
def gpt(lba,other,entries):
 b=bytearray(raw[lba*512:(lba+1)*512])
 check(b[:8]==b'EFI PART' and u32(b,8)==0x10000 and u32(b,12)==92,'GPT signature/size')
 crc=u32(b,16);b[16:20]=bytes(4)
 check(zlib.crc32(b[:92])==crc and u32(b,20)==0,'GPT header CRC')
 check((u64(b,24),u64(b,32),u64(b,40),u64(b,48))==(lba,other,34,ns-34),'GPT header LBA fields')
 check(uuid.UUID(bytes_le=bytes(b[56:72]))==uuid.UUID('5ec05e10-93cc-41fd-b242-52444f424f54'),'disk GUID')
 check((u64(b,72),u32(b,80),u32(b,84))==(entries,128,128),'GPT entry location/count/size')
 t=raw[entries*512:(entries+32)*512];check(zlib.crc32(t)==u32(b,88),'GPT partition array CRC')
 return t
primary=gpt(1,ns-1,2);backup=gpt(ns-1,1,ns-33)
check(primary==backup and not any(primary[128:]),'same single-partition array in both GPTs')
check(uuid.UUID(bytes_le=primary[:16])==uuid.UUID('c12a7328-f81f-11d2-ba4b-00a0c93ec93b'),'EFI partition type')
check(uuid.UUID(bytes_le=primary[16:32])==uuid.UUID('52a4bc55-9c06-4ed8-901a-494e48455350'),'EFI partition unique identity')
lo,hi=u64(primary,32),u64(primary,40);check((lo,hi)==(2048,133119) and hi<ns-33,'ESP range')
print('PASS protective MBR, reciprocal GPT headers & array CRC; one exactly bounded EFI partition')
class Reader:
 def __init__(self,img,bits):
  self.img=img;self.bits=bits
  check(img[510:512]==b'\x55\xaa' and u16(img,11)==512 and img[13]==1 and img[16]==2,'FAT BPB')
  sec=u16(img,19) or u32(img,32);check(sec*512==len(img),'exact FAT size')
  res=u16(img,14);rootentries=u16(img,17);fatsz=u16(img,22) or u32(img,36)
  a=res*512;b=a+fatsz*512;c=b+fatsz*512
  fat=img[a:b];check(fat==img[b:c],'identical FAT mirrors')
  self.fat=fat;self.data=c+((rootentries+15)//16)*512;self.count=(len(img)-self.data)//512
  self.root=(img[c:self.data] if bits==12 else None);self.used=set()
  check((0<self.count<4085) if bits==12 else self.count>=65525,'FAT cluster classification')
  if bits==32:
   check(rootentries==0 and u32(img,44)==2 and u16(img,48)==1 and u16(img,50)==6 and img[6*512:8*512]==img[:1024],'FAT32 root and boot/FSInfo backup')
   self.root=self.chain(2)
   check(u32(img,512)==0x41615252 and u32(img,512+484)==0x61417272 and u32(img,512+508)==0xaa550000,'FSInfo')
 def entry(self,c):
  if self.bits==32:return u32(self.fat,4*c)&0xfffffff
  x=u16(self.fat,c+c//2);return x>>4 if c&1 else x&0xfff
 def chain(self,c):
  chunks=[];term=0xfffffff8 if False else (0xffffff8 if self.bits==32 else 0xff8)
  while c<term:
   check(2<=c<self.count+2 and c not in self.used,'invalid/cross-linked cluster');self.used.add(c)
   a=self.data+(c-2)*512;chunks.append(self.img[a:a+512]);c=self.entry(c)
  check(chunks,'empty allocated chain')
  return b''.join(chunks)
 def dir(self,data):
  entries={}
  for i in range(0,len(data),32):
   e=data[i:i+32]
   if not e[0]:break
   check(e[0]!=229 and e[11]!=15,'unexpected deleted/LFN entry')
   if e[11]&8:continue
   name=e[:8].decode('ascii').rstrip();ext=e[8:11].decode('ascii').rstrip()
   if name in ('.','..'):continue
   name+=('.'+ext if ext else '')
   check(name not in entries,'duplicate short name')
   c=u16(e,26)|(u16(e,20)<<16);size=u32(e,28)
   payload=self.chain(c)
   if e[11]&16:
    check(size==0,'directory size');entries[name]=self.dir(payload)
   else:
    check(0<size<=len(payload)<size+512,'file exact cluster allocation')
    entries[name]=payload[:size]
  return entries
 def verify(self):
  entries=self.dir(self.root)
  for c in range(2,self.count+2):
   check(bool(self.entry(c))==(c in self.used),'orphan allocation or free cluster in chain')
  if self.bits==32:check(u32(self.img,512+488)==self.count-len(self.used),'FSInfo available allocation count')
  return entries
outer=Reader(raw[lo*512:(hi+1)*512],32).verify()
check(set(outer)=={'APPs.IMG'.upper(),'EFI'} and set(outer['EFI'])=={'BOOT'} and set(outer['EFI']['BOOT'])=={'BOOTAA64.EFI'},'ESP paths')
efi=outer['EFI']['BOOT']['BOOTAA64.EFI']
check(efi==a.efi.read_bytes(),'exact fallback EFI byte identity')
pe=u32(efi,60);check(efi[:2]==b'MZ' and efi[pe:pe+4]==b'PE\0\0' and u16(efi,pe+4)==0xaa64 and u16(efi,pe+24)==0x20b and u16(efi,pe+24+68)==10,'ARM64 EFI application')
inner=Reader(outer['APPS.IMG'],12).verify()
check(set(inner)=={'APPS','DISK.ID'} and inner['DISK.ID']==b'INH DESK BOOT APPS V1\n','prefetch manifest')
expected={f.name.upper():f.read_bytes() for f in a.app}
check(set(expected)=={'BITS.EXE','DECI.EXE','FILEPROB.EXE','GDITEST.EXE','MSGDEMO.EXE','NOTES.EXE'},'six original fixture inputs')
if a.external_app:expected['WIN16APP.EXE']=a.external_app.read_bytes()
check(inner['APPS']==expected,'original and explicit optional NE fixtures exact')
for n,b in expected.items():check(b[:2]==b'MZ' and b[u32(b,60):u32(b,60)+2]==b'NE','NE signature '+n)
print('PASS FAT32 fallback EFI, exact ARM64 bytes; full FAT allocations/mirrors/backup verified')
print('PASS APPS.IMG FAT12 identity and all selected NE bytes; no orphan allocations')
print('SHA256',hashlib.sha256(raw).hexdigest())
