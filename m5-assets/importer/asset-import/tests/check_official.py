"""Optional independent Pillow oracle for official MIT assets."""
from pathlib import Path
import sys,json,hashlib
from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import asset_import as a
p=Path(__file__).resolve().parents[1]/'official-winfile'
fixed={
'assets/wbbitmap.bmp':'ed3048f4734d41be5390216eb0e76cc23d645679cbfc7fc9e8df6dbe6f4943b3',
'assets/wfdir.ico':'2ead260376d9db3b5863ce931b5c8680376eab37c1b6c9df10f99b46fbd69e71',
'assets/winfile.ico':'5b902d451f753fbf90f6f556fa0d0c93e30f7d33d9e6e79a197cad6c494e88d4',
'LICENSE':'27ebda9d51f0a56b7e281ccd8230a27236dcb51c05f64b07869ecf6e965d68b0'
}
for f,h in fixed.items():assert hashlib.sha256((p/f).read_bytes()).hexdigest()==h,f
mapping=json.loads((p/'mapping.json').read_text())['slots']
n=0
for slot,obj,prov in a.load_map(p/'mapping.json'):
    m=mapping[slot];im=Image.open(p/m['file'])
    if m['type']=='ICON':
        im=im.ico.getimage((32,32),bpp=4).convert('RGBA')
        assert im.size==(obj.w,obj.h)
        for rgba,v,k in zip(im.getdata(),obj.rgb,obj.mask):
            r,g,b,alpha=rgba;assert alpha==(0 if k else 255),(slot,rgba,v,k)
            if not k:assert v==(r<<16|g<<8|b)
            else:assert v==0,(slot,rgba,v,k) # these specific licensed icons are non-inverting
    else:
        x,y,w,h=m['crop'];im=im.convert('RGB').crop((x,y,x+w,y+h));keys={int(v,16) for v in m['color_key']}
        for (r,g,b),v,k in zip(im.getdata(),obj.rgb,obj.mask):
            raw=r<<16|g<<8|b;assert (v,k)==((0,1) if raw in keys else (raw,0)),(slot,raw,v,k)
    n+=obj.w*obj.h;print('PASS',slot,obj.w,obj.h,prov['converted']['decoded_sha256'])
print('PASS 8 slots,',n,'pixels, 4 source hashes')
