#!/usr/bin/env python3
"""Assemble original BIOS-independent Win16 apps and wrap them as NE.
No third-party linked runtime or code. GNU as, ld, objcopy, nm, Python 3."""
from pathlib import Path
import struct
import subprocess
import re,sys
ROOT=Path(__file__).resolve().parent
def put(buf,off,val):struct.pack_into('<H',buf,off,val)
def align(x):return (x+15)&~15
# Pixel art in original 16x16, transparent dot. DIB palette BGR0.
PALETTE={
 '.':(0,0,0),'k':(18,45,56),'g':(93,126,126),
 'w':(235,240,217),'b':(53,100,170),'y':(237,186,72),
 's':(177,190,181),'r':(184,52,48),'n':(31,35,34)
}
ICONS={
 'CALC':[
 '................','...kkkkkkkkkk...','..kgsssssssgk...','..kgwwwwwwwgk...',
 '..kgwwnnnwwgk...','..kgsssssssgk...','..kgwgwgwgwgk...','..kgwgwgwgwgk...',
 '..kgsssssssgk...','..kgwgwgwgygk...','..kgwgwgwgygk...','..kgsssssssgk...',
 '..kgwgwgwgygk...','..kgwgwgwgygk...','...kkkkkkkkk....','................'],
 'CLOCK':[
 '................','.....kkkkkk.....','....kgssssgk....','...kgwwwwwwgk...',
 '..kgwgnwwgwgk...','.kgwwwnwwwwgk...','.kgwwwnwwwwgk...','.kgwwwnrrwwgk...',
 '.kgwwwnnrrwgk...','.kgwwwwwwrrgk...','..kgwgwgwgwgk...','...kgwwwwgk.....',
 '....kggggk......','.....kkkk.......','................','................']
}
def icon(name):
 pixels=ICONS[name]
 assert len(pixels)==16 and all(len(row)==16 for row in pixels)
 palette=list(PALETTE)
 cmap=b''.join(bytes([PALETTE[p][2],PALETTE[p][1],PALETTE[p][0],0]) for p in palette)
 cmap+=bytes(64-len(cmap))
 xor=bytearray(); mask=bytearray()
 for row in reversed(pixels):
  xor+=bytes((palette.index(row[i])<<4)|palette.index(row[i+1]) for i in range(0,16,2))
  value=sum((1<<(15-i)) for i,p in enumerate(row) if p=='.')
  mask+=value.to_bytes(2,'big')+b'\0\0'
 dib=struct.pack('<IIIHHIIIIII',40,16,32,1,4,0,len(xor)+len(mask),0,0,16,0)+cmap+xor+mask
 grp=struct.pack('<HHHBBBBHHIH',0,1,1,16,16,16,0,1,4,len(dib),1)
 return dib,grp
def build_ne(name,code,data):
 h=0x80;c=0x300
 patches=[]
 valid={6,10,12,13,39,40,41,53,57,107,108,113,114,125,173,174,1027,1033}
 for m in re.finditer(rb'\x9a\xff\xff(..)',code,re.DOTALL):
  ordinal=int.from_bytes(m.group(1),'little')-0xe000
  assert ordinal in valid,(name,ordinal)
  patches.append((m.start()+1,1 if ordinal<1000 else 2,ordinal%1000))
 reloc=struct.pack('<H',len(patches))+b''.join(struct.pack('<BBHHH',3,1,o,lib,ordinal) for o,lib,ordinal in patches)
 d=align(c+len(code)+len(reloc))
 dib,grp=icon(name); ri=align(d+len(data));rg=align(ri+len(dib));end=align(rg+len(grp))
 out=bytearray(end)
 out[:2]=b'MZ';put(out,2,end%512);put(out,4,(end+511)//512);put(out,8,4);put(out,12,65535);put(out,16,256);put(out,24,64)
 struct.pack_into('<I',out,60,h);out[0x40:0x45]=b'\xb8\x01\x4c\xcd\x21'
 out[h:h+3]=b'NE\5';out[h+0x36]=2
 seg=0x40;res=seg+16
 rests=struct.pack('<H',4)
 for t,i,off,sz in [(3,1,ri,len(dib)),(14,101,rg,len(grp))]:
  rests+=struct.pack('<HHI',0x8000|t,1,0)+struct.pack('<6H',off//16,align(sz)//16,0x30,0x8000|i,0,0)
 rests+=b'\0\0'
 resident=res+len(rests)
 resident_name=bytes([len(name)])+name.encode()+b'\0\0\0'
 mod=resident+len(resident_name);imp=mod+4
 imp_names=b'\0\x04USER\x03GDI';ent=imp+len(imp_names)
 entries=b'\0'
 fields={4:ent,6:len(entries),0xc:1,0xe:2,0x12:2048,0x16:1,0x1a:2,0x1c:2,0x1e:2,0x22:seg,
         0x24:res,0x26:resident,0x28:mod,0x2a:imp,0x32:4,0x3e:0x030a}
 for k,x in fields.items():put(out,h+k,x)
 struct.pack_into('<8H',out,h+seg,c//16,len(code),0x140,len(code),d//16,len(data),0x41,len(data))
 out[h+res:h+resident]=rests
 out[h+resident:h+mod]=resident_name
 struct.pack_into('<HH',out,h+mod,1,6)
 out[h+imp:h+ent]=imp_names;out[h+ent:h+ent+len(entries)]=entries
 out[c:c+len(code)]=code;out[c+len(code):c+len(code)+len(reloc)]=reloc
 out[d:d+len(data)]=data;out[ri:ri+len(dib)]=dib;out[rg:rg+len(grp)]=grp
 return bytes(out),patches
def main(dest):
 dest.mkdir(parents=True,exist_ok=True)
 bld=dest/'.build';bld.mkdir(exist_ok=True)
 defs=[];headers=[]
 for name in ('CALC','CLOCK'):
  obj=bld/(name+'.o');elf=bld/(name+'.elf')
  subprocess.run(['as','--32','-I',str(ROOT),str(ROOT/(name.lower()+'.S')),'-o',str(obj)],check=True)
  subprocess.run(['ld','-m','elf_i386','-e','_start','--no-check-sections','-Ttext=0','-Tdata=0','-o',str(elf),str(obj)],check=True)
  blobs=[]
  for seg in ('text','data'):
   out=bld/(name+'.'+seg)
   subprocess.run(['objcopy','-O','binary','-j','.'+seg,str(elf),str(out)],check=True)
   blobs.append(out.read_bytes())
  # own data symbols, allowing the test harness to inspect the actual guest results.
  for row in subprocess.check_output(['nm','-g',str(elf)],text=True).splitlines():
   parts=row.split()
   if len(parts)==3 and parts[1] in ('D','B'):
    defs.append('#define '+name+'_'+parts[2]+' 0x'+parts[0]+'u')
  exe,patch=build_ne(name,*blobs)
  (dest/(name+'.EXE')).write_bytes(exe)
  headers.append('static const unsigned char '+name.lower()+'_exe[] = {\n'+''.join(','.join('0x%02x'%i for i in exe[j:j+16])+',\n' for j in range(0,len(exe),16))+'};\n')
  rgb=b''.join(bytes(PALETTE[i] if i!='.' else (192,192,192)) for row in ICONS[name] for i in row)
  (dest/(name+'.ppm')).write_bytes(b'P6\n16 16\n255\n'+rgb)
  print(name,len(exe),'bytes','code',len(blobs[0]),'data',len(blobs[1]),'relocations',len(patch))
 (dest/'apps_data.h').write_text('\n'.join(defs+headers)+'\n')
if __name__=='__main__':main(Path(sys.argv[1]))
