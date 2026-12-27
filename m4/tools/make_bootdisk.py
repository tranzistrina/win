#!/usr/bin/env python3
"""Build a NEW deterministic GPT/FAT32 EFI virtual boot disk from original files.
No mount, sudo, loop device, direct block device, or existing disk mutation.
APPS.IMG is a small strictly bounded read-only prefetch volume.
"""
import argparse, struct, uuid, zlib
from pathlib import Path
ESP_GUID=uuid.UUID('52a4bc55-9c06-4ed8-901a-494e48455350')
DISK_GUID=uuid.UUID('5ec05e10-93cc-41fd-b242-52444f424f54')
EFI_TYPE=uuid.UUID('c12a7328-f81f-11d2-ba4b-00a0c93ec93b')
SECTOR=512; START=2048; ESP_SECTORS=131072; DISK_SECTORS=START+ESP_SECTORS+2048
LABEL32=b'INHBOOT    ';LABEL12=b'INHAPPS    '
MARKER=b'INH DESK BOOT APPS V1\n'
REQUIRED=('BITS.EXE','DECI.EXE','FILEPROB.EXE','GDITEST.EXE','MSGDEMO.EXE','NOTES.EXE')
def p32(b,i,x):struct.pack_into('<I',b,i,x)
def p16(b,i,x):struct.pack_into('<H',b,i,x)
def name83(name):
 if name in ('.','..'):return name.encode().ljust(11,b' ')
 parts=name.split('.')
 if len(parts)>2 or not (1<=len(parts[0])<=8) or len(parts[-1])>8 or (len(parts)==2 and not 1<=len(parts[1])<=3):raise ValueError(name)
 if not all(c in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_' for c in ''.join(parts)):raise ValueError(name)
 return parts[0].encode().ljust(8,b' ')+(parts[1].encode() if len(parts)==2 else b'').ljust(3,b' ')
def item(name,attrs,first,size):
 n=bytearray(32);n[:11]=name83(name);n[11]=attrs
 for d in (16,18,24):p16(n,d,0x5821)
 p16(n,20,first>>16);p16(n,26,first&65535);p32(n,28,size)
 return n
def volume_label(label):
 n=bytearray(32);n[:11]=label;n[11]=8;return n
class Fat:
 def __init__(self,bits,sectors,hidden=0):
  self.bits=bits; self.sectors=sectors; self.image=bytearray(sectors*512)
  self.res=32 if bits==32 else 1;self.spc=1;self.nf=2;self.rootentries=0 if bits==32 else 64
  self.rootsecs=(self.rootentries*32+511)//512;fat=1
  while True:
   data=self.res+2*fat+self.rootsecs;clusters=(sectors-data)
   needed=((clusters+2)*bits+4095)//4096
   if needed<=fat:break
   fat=needed
  if bits==32 and not 65525<=clusters<0xfffffff5:raise ValueError('FAT32 cluster count')
  if bits==12 and not 1<=clusters<4085:raise ValueError('FAT12 cluster count')
  self.fatsz=fat;self.data=data;self.clusters=clusters
  self.fat=bytearray(fat*512);self.next=2;self.eoc=0xfffffff if bits==32 else 0xfff
  self.set(0,0xffffff8 if bits==32 else 0xff8);self.set(1,self.eoc)
  b=self.image;b[:3]=b'\xeb\x58\x90' if bits==32 else b'\xeb\x3c\x90';b[3:11]=b'INHDESK '
  struct.pack_into('<HBHBHHBHHHII',b,11,512,1,self.res,2,self.rootentries,0 if bits==32 else sectors,0xf8,0 if bits==32 else fat,32,64,hidden,sectors if bits==32 else 0)
  if bits==32:
   p32(b,36,fat);p32(b,44,2);p16(b,48,1);p16(b,50,6)
   b[64]=0x80;b[66]=0x29;p32(b,67,0x3444534b);b[71:82]=LABEL32;b[82:90]=b'FAT32   '
  else:
   b[36]=0x80;b[38]=0x29;p32(b,39,0x41505053);b[43:54]=LABEL12;b[54:62]=b'FAT12   '
  b[510:512]=b'\x55\xaa'
 def set(self,c,x):
  if self.bits==32:p32(self.fat,4*c,x)
  else:
   at=c+c//2;v=struct.unpack_from('<H',self.fat,at)[0]
   p16(self.fat,at,((v&15)|(x<<4)) if c&1 else ((v&0xf000)|x))
 def allocate(self,count):
  if count<1 or self.next+count>self.clusters+2:raise ValueError('volume full')
  first=self.next;self.next+=count
  for c in range(first,self.next):self.set(c,c+1 if c+1<self.next else self.eoc)
  return first
 def offset(self,c):return (self.data+c-2)*512
 def write(self,c,blob):
  at=self.offset(c);self.image[at:at+len(blob)]=blob
 def file(self,name,blob):
  if not blob:raise ValueError('empty fixture')
  c=self.allocate((len(blob)+511)//512);self.write(c,blob);return item(name,0x21,c,len(blob))
 def directory(self,c,items):
  raw=b''.join(items)
  if len(raw)>=512:raise ValueError('directory overflow')
  self.write(c,raw)
 def finish(self):
  for i in range(2):
   off=(self.res+i*self.fatsz)*512;self.image[off:off+len(self.fat)]=self.fat
  if self.bits==32:
   b=self.image;p32(b,512,0x41615252);p32(b,512+484,0x61417272)
   p32(b,512+488,self.clusters-(self.next-2));p32(b,512+492,self.next)
   p32(b,512+508,0xaa550000)
   b[6*512:8*512]=b[:2*512]
  return self.image
def app_bundle(apps,mode):
 if mode=='bad-fat': bad=True
 else:bad=False
 f=Fat(12,512);d=f.allocate(1)
 root=[volume_label(LABEL12),item('APPS',16,d,0)]
 if mode=='bad-marker':root.append(f.file('DISK.ID',b'UNRECOGNIZED\n'))
 else:root.append(f.file('DISK.ID',MARKER))
 files=[item('.',16,d,0),item('..',16,0,0)]
 for n in sorted(apps):files.append(f.file(n,apps[n]))
 f.directory(d,files);off=(f.res+2*f.fatsz)*512
 f.image[off:off+len(root)*32]=b''.join(root)
 result=f.finish()
 if bad:result[510]=0
 return result
def build(efi,apps,mode):
 f=Fat(32,ESP_SECTORS,START);root=f.allocate(1);efidir=f.allocate(1);bootdir=f.allocate(1)
 assert root==2
 entries=[volume_label(LABEL32),item('EFI',16,efidir,0)]
 if mode!='missing':
  data=app_bundle(apps,mode)
  if mode=='truncated':data=data[:-512]
  elif mode=='oversized':data=data+b'X'
  entries.append(f.file('APPS.IMG',data))
 f.directory(root,entries)
 f.directory(efidir,[item('.',16,efidir,0),item('..',16,0,0),item('BOOT',16,bootdir,0)])
 f.directory(bootdir,[item('.',16,bootdir,0),item('..',16,efidir,0),f.file('BOOTAA64.EFI',efi)])
 im=bytearray(DISK_SECTORS*512);im[START*512:(START+ESP_SECTORS)*512]=f.finish()
 # Protective MBR. Both GPT headers and entry tables are generated and validated.
 mbr=memoryview(im)[:512];mbr[446:462]=struct.pack('<B3sB3sII',0,b'\0\x02\0',0xee,b'\xff\xff\xff',1,DISK_SECTORS-1);mbr[510:512]=b'\x55\xaa'
 ent=bytearray(128*128);part_id=uuid.UUID('52a4bc55-9c06-4ed8-901a-494e48544f4f') if mode=='wrong-partition' else ESP_GUID
 part=EFI_TYPE.bytes_le+part_id.bytes_le+struct.pack('<QQQ',START,START+ESP_SECTORS-1,0)+'inh Desk EFI'.encode('utf-16le')
 ent[:len(part)]=part;crc=zlib.crc32(ent)
 def header(cur,alt,elba):
  h=bytearray(512);struct.pack_into('<8sIIIIQQQQ16sQIII',h,0,b'EFI PART',0x10000,92,0,0,cur,alt,34,DISK_SECTORS-34,DISK_GUID.bytes_le,elba,128,128,crc)
  p32(h,16,zlib.crc32(h[:92]));return h
 im[512:1024]=header(1,DISK_SECTORS-1,2);im[1024:1024+len(ent)]=ent
 backup=DISK_SECTORS-33;im[backup*512:(backup+32)*512]=ent;im[-512:]=header(DISK_SECTORS-1,1,backup)
 return im
def main():
 ap=argparse.ArgumentParser();ap.add_argument('--efi',required=True,type=Path);ap.add_argument('--out',required=True,type=Path)
 ap.add_argument('--app',action='append',type=Path,required=True)
 ap.add_argument('--external-app',type=Path,help='only the locally validated optional WIN16APP.EXE')
 ap.add_argument('--fixture',choices=['missing','bad-fat','bad-marker','truncated','oversized','wrong-partition'],help='separate negative test image, never a release')
 a=ap.parse_args();apps={p.name.upper():p.read_bytes() for p in a.app}
 if sorted(apps)!=list(REQUIRED) or len(a.app)!=len(REQUIRED):raise SystemExit('exact original demo fixture set required')
 if a.external_app:
  import stat,os
  fd=os.open(a.external_app,os.O_RDONLY|os.O_NONBLOCK|os.O_NOFOLLOW)
  with os.fdopen(fd,'rb') as f:
   info=os.fstat(f.fileno())
   if not stat.S_ISREG(info.st_mode) or not 128<=info.st_size<=65536:raise SystemExit('bounded regular external file required')
   ext=f.read(65537)
  if len(ext)!=info.st_size or ext[:2]!=b'MZ':raise SystemExit('invalid external image')
  off=struct.unpack_from('<I',ext,60)[0]
  if not 64<=off<=len(ext)-64 or ext[off:off+2]!=b'NE' or ext[off+54]!=2:raise SystemExit('invalid Win16 NE header')
  apps['WIN16APP.EXE']=ext

 efi=a.efi.read_bytes()
 if not 64<len(efi)<=1024*1024 or efi[:2]!=b'MZ':raise SystemExit('invalid EFI size/header')
 out=build(efi,apps,a.fixture)
 # Exclusive creation only: refuses existing path, symlink or block device.
 with a.out.open('xb') as f:f.write(out)
 print(f'{len(out)} bytes GPT/EFI FAT32 ({a.fixture or "normal"}), written to new regular image {a.out.name}')
if __name__=='__main__':main()
