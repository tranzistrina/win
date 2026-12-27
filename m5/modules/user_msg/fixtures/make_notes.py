#!/usr/bin/env python3
"""Build original NOTES.EXE with real USER/GDI/KERNEL imports and MENU resource."""
from pathlib import Path
import struct,subprocess,re,sys
def put(b,o,v):struct.pack_into('<H',b,o,v)
def build(code):
 H=0x80;C=0x220
 fix=[]
 for m in re.finditer(rb'\x9a\xff\xff(..)',code,re.DOTALL):
  tag=int.from_bytes(m.group(1),'little')-0xe000
  fix.append(struct.pack('<BBHHH',3,1,m.start()+1,1+tag//1000,tag%1000))
 reloc=struct.pack('<H',len(fix))+b''.join(fix)
 D=(C+len(code)+len(reloc)+15)&~15
 data=bytearray(0x140)
 data[0x90:0x96]=b'Notes\0';title=b'Notes - text editor\0';data[0xa0:0xa0+len(title)]=title
 data[0xc0:0xca]=b'NOTES.TXT\0'
 R=(D+len(data)+15)&~15
 # version-0 menu resource (File/Save and Exit).
 menu=b'\0\0\0\0\x90\0&File\0\0\0'+struct.pack('<H',1001)+b'&Save\0\x80\0'+struct.pack('<H',1002)+b'E&xit\0'
 menu+=b'\0'*((-len(menu))%16)
 b=bytearray(R+len(menu));b[:2]=b'MZ';put(b,2,0x80);put(b,4,1);put(b,8,4);put(b,12,65535);put(b,16,0x100);put(b,24,0x40)
 struct.pack_into('<I',b,60,H);b[0x40:0x45]=b'\xb8\x01\x4c\xcd\x21';b[H:H+3]=b'NE\x05';b[H+0x36]=2
 seg=0x40;res=seg+16
 resbytes=struct.pack('<H4H6HH',4,0x8004,1,0,0,R//16,len(menu)//16,0,0x8065,0,0,0)
 resident=res+len(resbytes);rn=b'\x05NOTES\0\0\x05START\1\0\0';mod=resident+len(rn);imp=mod+6;names=b'\0\4USER\3GDI\6KERNEL';ent=imp+len(names);entries=b'\1\1\1\0\0\0'
 for k,x in {4:ent,6:len(entries),0xc:1,0xe:2,0x12:1024,0x16:1,0x1a:2,0x1c:2,0x1e:3,0x22:seg,0x24:res,0x26:resident,0x28:mod,0x2a:imp,0x32:4,0x3e:0x030a}.items():put(b,H+k,x)
 struct.pack_into('<8H',b,H+seg,C//16,len(code),0x140,len(code),D//16,len(data),0x41,len(data))
 b[H+res:H+resident]=resbytes;b[H+resident:H+mod]=rn;struct.pack_into('<3H',b,H+mod,1,6,10);b[H+imp:H+ent]=names;b[H+ent:H+ent+len(entries)]=entries
 b[C:C+len(code)]=code;b[C+len(code):C+len(code)+len(reloc)]=reloc;b[D:D+len(data)]=data;b[R:]=menu
 return bytes(b)
def main(out):
 out.mkdir(parents=True,exist_ok=True)
 o=out/'notes.o';r=out/'notes.bin'
 subprocess.run(['as','--32',str(Path(__file__).with_name('notes.S')),'-o',str(o)],check=True)
 subprocess.run(['ld','-m','elf_i386','-Ttext','0','--oformat','binary','-o',str(r),str(o)],check=True)
 b=build(r.read_bytes());(out/'NOTES.EXE').write_bytes(b)
 (out/'notes_data.h').write_text('static const unsigned char notes_exe[]={'+','.join(str(x) for x in b)+'};\n')
if __name__=='__main__':main(Path(sys.argv[1]))
