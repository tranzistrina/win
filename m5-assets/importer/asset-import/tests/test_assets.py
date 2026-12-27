"""Original independently generated resource test fixtures; no Windows binaries."""
import struct,sys,random,tempfile,unittest,subprocess,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import asset_import as a
P=lambda fmt,*v:struct.pack('<'+fmt,*v)
def setp(b,o,fmt,*v):struct.pack_into('<'+fmt,b,o,*v)
def dib():
    # 3x2 indexed image. top RGB/red-blue-green; bottom blue-red-black; 2 masked.
    h=P('IiiHHIIiiII',40,3,4,1,4,0,0,0,0,4,0)
    return h+bytes.fromhex('00000000ff0000000000ff0000ff0000')+bytes.fromhex('12000000213000002000000040000000')
def bmp():
    # top-down 2x2 BGR24, 4 bytes gap before pixels
    d=P('IiiHHIIiiII',40,2,-2,1,24,0,16,0,0,0,0)
    d+=b'GAP!'+bytes.fromhex('0000ff00ff000000ff0000ffffff0000')
    return P('2sIHHI',b'BM',14+len(d),0,0,58)+d
def fnt(ver=0x200):
    h=118 if ver==0x200 else 148;step=4 if ver==0x200 else 6
    bits=h+3*step;face=bits+6;size=face+5;b=bytearray(size)
    setp(b,0,'HI',ver,size);setp(b,88,'H',2);b[85]=0;b[95]=65;b[96]=66
    setp(b,105,'I',face);setp(b,113,'I',bits)
    if ver==0x300:setp(b,118,'I',0x12)
    for i,w,p in [(0,10,bits),(1,4,bits+4),(2,0,bits+6)]:setp(b,h+i*step,'HH' if step==4 else 'HI',w,p)
    b[bits:face]=bytes([0x80,1,0x40,0x80,0x90,0x60])
    b[face:]=b'Test\0';return bytes(b)
def ico(kind=1):
    d=dib();return P('HHHBBBBHHII',0,kind,1,3,2,4,0,1,4 if kind==1 else 0,len(d),22)+d
def records():
    d=dib();cur=P('HH',1,0)+d
    return [(3,1,d),(1,2,cur),(8,3,fnt()),(2,4,bmp()[14:54]+bmp()[58:]),(14,5,P('HHHBBBBHHIH',0,1,1,3,2,4,0,1,4,len(d),1)),(12,6,P('HHHHHHHIH',0,2,1,3,4,1,4,len(cur),2))]
def ne(rows=None):
    rows=rows or records();h=64;r=64
    ts=2+len(rows)*20+2;e=r+ts;off=h+e
    b=bytearray(off);b[:2]=b'MZ';setp(b,60,'I',h);b[h:h+2]=b'NE';b[h+54]=2
    setp(b,h+36,'HH',r,e);p=h+r+2
    for t,i,d in rows:
        setp(b,p,'HHI',0x8000|t,1,0)
        setp(b,p+8,'6H',off,len(d),0,0x8000|i,0,0);b.extend(d);off+=len(d);p+=20
    return bytes(b)
def pe(rows=None,magic=0x10b):
    rows=rows or records();h=64;o=224 if magic==0x10b else 240;dd=96 if magic==0x10b else 112
    # one ID per type, unique. root children point to ID dir then language then DATAENTRY.
    rootlen=16+8*len(rows);table=bytearray(rootlen+len(rows)*(24+24+16))
    setp(table,14,'H',len(rows));data=bytearray()
    for j,(t,i,d) in enumerate(sorted(rows)):
        q=rootlen+j*64;z=q+48
        setp(table,16+j*8,'II',t,0x80000000|q)
        setp(table,q+14,'H',1);setp(table,q+16,'II',i,0x80000000|(q+24))
        setp(table,q+38,'H',1);setp(table,q+40,'II',1033,z)
        setp(table,z,'IIII',0x1000+len(table)+len(data),len(d),0,0);data.extend(d)
    table.extend(data);b=bytearray(512);b[:2]=b'MZ';setp(b,60,'I',h);b[h:h+4]=b'PE\0\0'
    setp(b,h+6,'H',1);setp(b,h+20,'H',o);setp(b,h+24,'H',magic)
    setp(b,h+24+dd-4,'I',16);setp(b,h+24+dd+16,'II',0x1000,len(table))
    sec=h+24+o;b[sec:sec+8]=b'.rsrc\0\0\0'
    setp(b,sec+8,'IIII',len(table),0x1000,len(table),512)
    return bytes(b+table)
class Test(unittest.TestCase):
    def setUp(self):self.tmp=tempfile.TemporaryDirectory();self.d=Path(self.tmp.name)
    def tearDown(self):self.tmp.cleanup()
    def save(self,name,raw):
        p=self.d/name;p.write_bytes(raw);return p
    def test_decoding(self):
        im=a.dib(dib(),3);self.assertEqual((im.w,im.h),(3,2))
        self.assertEqual(im.rgb,[0xff0000,0xff,0xff00,0xff,0xff0000,0])
        self.assertEqual(im.mask,[0,1,0,0,0,1])
        self.assertEqual(im.composite(0x123456)[1],0x1234a9)
        b=a.select(a.load_source(self.save('a.bmp',bmp())),2,1)[0];self.assertEqual(b.rgb,[0xff0000,0xff00,0xff,0xffffff])
        # independent OS/2 core bitmap, 1bpp bottom up
        core=P('IHHHH',12,2,2,1,1)+bytes.fromhex('000000ffffff')+bytes.fromhex('8000000040000000')
        c=a.dib(core,2);self.assertEqual(c.rgb,[0,0xffffff,0xffffff,0])
        for kind in (1,2):
            s=a.load_source(self.save('raw.ico',ico(kind)));o,_=a.select(s,3 if kind==1 else 1,1)
            self.assertEqual(o.rgb,im.rgb);self.assertEqual(o.hotx,1 if kind==2 else 0)
    def test_fonts(self):
        for v in (0x200,0x300):
            f=a.font(fnt(v));self.assertEqual(f.face,'Test')
            self.assertEqual(f.glyphs[0].rows[:2],[513,384]);self.assertEqual(f.glyphs[1].rows[:2],[9,6])
            for i in range(len(fnt(v))):
                with self.assertRaises(a.Bad):a.font(fnt(v)[:i])
    def test_containers(self):
        for kind,raw in [('NE',ne()),('PE',pe()),('PE',pe(magic=0x20b))]:
            s=a.load_source(self.save('resource.exe',raw));self.assertEqual(s.kind,kind);self.assertEqual(len(s.rows),6)
            lang=1033 if kind=='PE' else None
            self.assertEqual(a.select(s,14,5,lang,1)[0].mask,[0,1,0,0,0,1])
            self.assertEqual(a.select(s,12,6,lang,2)[0].hotx,1)
            self.assertEqual(a.select(s,8,3,lang)[0].glyphs[1].rows[:2],[9,6])
            for i in range(len(raw)):
                with self.assertRaises(a.Bad,msg=(kind,i)):
                    if kind=='NE':a.parse_ne(raw[:i],64)
                    else:a.parse_pe(raw[:i],64)
    def test_mutation(self):
        rng=random.Random(92031);accepted=rejected=0
        for raw,parse in [(ne(),a.parse_ne),(pe(),a.parse_pe),(pe(magic=0x20b),a.parse_pe)]:
            for _ in range(500):
                b=bytearray(raw)
                for k in range(rng.randrange(1,9)):b[rng.randrange(len(b))]=rng.randrange(256)
                try:
                    rr=parse(bytes(b),64)
                    for r in rr:
                        if r.typ in (1,2,3):a.dib(r.data,r.typ)
                        elif r.typ==8:a.font(r.data)
                        else:a.group(r)
                    accepted+=1
                except a.Bad:rejected+=1
        self.assertEqual(accepted+rejected,1500);self.assertGreater(rejected,50);print('MUTATIONS',accepted,rejected)
    def test_mapping_and_cli(self):
        self.save('test.ico',ico());self.save('test.cur',ico(2));self.save('test.fnt',fnt());self.save('test.bmp',bmp())
        slots={'IC_FOLDER':{'file':'test.ico','type':'ICON','id':1},'CURSOR_ARROW':{'file':'test.cur','type':'CURSOR','id':1},'SHELL_FONT':{'file':'test.fnt','type':'FONT','id':1},'TOOLBAR_DRIVE':{'file':'test.bmp','type':'BITMAP','id':1,'crop':[1,0,1,2],'color_key':['00ff00']}}
        p=self.save('mapping.json',json.dumps({'slots':slots}).encode())
        m=a.pack(p,self.d/'pack',True);self.assertEqual(m['generated_header_sha256'],a.sha((self.d/'pack/private_assets.h').read_bytes()))
        self.assertEqual(m['slots']['TOOLBAR_DRIVE']['transform']['crop'],[1,0,1,2])
        self.assertEqual(m['slots']['IC_FOLDER']['source_sha256'],a.sha(ico()))
        code=r'''#include "private_assets.h"
int main(void){ const inh_asset_image *i=inh_asset_find_image("IC_FOLDER"),*b=inh_asset_find_image("TOOLBAR_DRIVE"),*c=inh_asset_find_image("CURSOR_ARROW");inh_asset_glyph g;
return !i||i->count!=6||i->xor_rgb[0]!=0xff0000||i->and_mask[1]!=1||!c||c->hotx!=1||!b||b->count!=2||b->and_mask[0]!=1||b->xor_rgb[0]!=0||b->xor_rgb[1]!=0xffffff||!inh_asset_find_glyph("SHELL_FONT",65,&g)||g.rows[0]!=513||g.rows[1]!=384||inh_asset_find_image("NOPE")||inh_asset_find_glyph("SHELL_FONT",66,0); }'''
        test=self.save('test.c',code.encode());out=self.d/'check'
        subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-pedantic','-I'+str(self.d/'pack'),str(test),'-o',str(out)],check=True);subprocess.run([str(out)],check=True)
        args=[sys.executable,str(Path(a.__file__)),'pack',str(p),'--out',str(self.d/'pack'),'--ack-local-only']
        self.assertEqual(subprocess.run(args,capture_output=True).returncode,2)
        args=[sys.executable,str(Path(a.__file__)),'preview',str(self.d/'test.bmp'),'--type','BITMAP','--id','1','--crop','0','0','1','1','--out',str(self.d/'one.ppm')]
        self.assertEqual(subprocess.run(args,capture_output=True).returncode,0)
        self.assertEqual(subprocess.run(args,capture_output=True).returncode,2)
        for crop in [[0,0,0,1],[-1,0,1,1],[0,0,3,1],[0,0,True,1]]:
            slots['TOOLBAR_DRIVE']['crop']=crop;p.write_text(json.dumps({'slots':slots}))
            with self.assertRaises(a.Bad):a.load_map(p)
    def test_reject(self):
        b=bytearray(dib());setp(b,16,'I',1)
        with self.assertRaises(a.Bad):a.dib(b,3)
        b=bytearray(dib());b[56]=0xff
        with self.assertRaises(a.Bad):a.dib(b,3)
        b=bytearray(ico());setp(b,18,'I',1)
        with self.assertRaises(a.Bad):a.load_source(self.save('bad.ico',b))
        b=bytearray(pe());setp(b,512+20,'I',0x80000000)
        with self.assertRaises(a.Bad):a.parse_pe(b,64)
        with self.assertRaises(a.Bad):a.transform(a.dib(dib(),3),{},3,[0,0,1,1])
if __name__=='__main__':unittest.main(verbosity=2)
