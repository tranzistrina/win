#!/usr/bin/env python3
"""Read only explicitly named local NE/PE/ICO/CUR/BMP/FNT resources. No loading,
execution, network, external programs or archive extraction. Keep output private."""
from __future__ import annotations
import argparse,hashlib,json,os,re,stat,struct,sys
from pathlib import Path
from dataclasses import dataclass

MAX_FILE=64<<20;MAX_RES=16<<20;MAX_COUNT=4096;MAX_DIM=1024
TYPES={1:"CURSOR",2:"BITMAP",3:"ICON",8:"FONT",12:"GROUP_CURSOR",14:"GROUP_ICON"}
class Bad(ValueError): pass
def need(test,why):
    if not test:raise Bad(why)
def check(b,p,n):
    need(0<=p<=len(b) and 0<=n<=len(b)-p,"invalid/truncated span")
def area(b,p,n):check(b,p,n);return b[p:p+n]
def u8(b,p):return area(b,p,1)[0]
def u16(b,p):return struct.unpack("<H",area(b,p,2))[0]
def u32(b,p):return struct.unpack("<I",area(b,p,4))[0]
def i32(b,p):return struct.unpack("<i",area(b,p,4))[0]
def sha(b):return hashlib.sha256(b).hexdigest()
def read(path,maximum):
    fd=os.open(path,os.O_RDONLY|getattr(os,"O_NONBLOCK",0))
    with os.fdopen(fd,"rb") as f:
        st=os.fstat(f.fileno())
        need(stat.S_ISREG(st.st_mode) and st.st_size<=maximum,"not regular local file or byte limit")
        b=f.read(maximum+1)
    need(len(b)<=maximum,"input byte limit")
    return b
def intervals(rows):
    end=0;last=None
    for p,q in sorted(rows):
        if last==(p,q):continue
        need(p>=end,"partially overlapping spans")
        last=(p,q);end=q
@dataclass(frozen=True)
class Resource:
    typ:int;ident:int|str;lang:int|str|None;offset:int;data:bytes
    shape:tuple|None=None;hot:tuple|None=None;pixels:int|None=None
    def meta(self):
        r={"type":TYPES[self.typ],"id":self.ident,"language":self.lang,
           "offset":self.offset,"size":len(self.data),"sha256":sha(self.data)}
        if self.shape:r["directory_dimensions"]=self.shape
        if self.hot:r["directory_hotspot"]=self.hot
        if self.pixels is not None:r["DIB_pixel_offset"]=self.pixels
        return r
@dataclass
class Source:
    basename:str;sha256:str;kind:str;rows:list
    def find(self,t,i,lang=None):
        a=[r for r in self.rows if r.typ==t and r.ident==i and (lang is None or r.lang==lang)]
        need(len(a)==1,"missing or ambiguous ID/language")
        return a[0]

def parse_ne(b,h):
    check(b,h,64);need(u8(b,h+54) in (2,4),"not Windows NE")
    r=u16(b,h+36);e=u16(b,h+38)
    if r==e:return []
    need(64<=r<e,"NE resource table offsets")
    tab=area(b,h+r,e-r);shift=u16(tab,0);need(shift<=15,"NE alignment")
    p=2;items=[]
    while True:
        t=u16(tab,p);p+=2
        if not t:break
        n=u16(tab,p);p+=6
        need(0<n<=MAX_COUNT-len(items),"NE resource count");check(tab,p,n*12)
        for _ in range(n):
            off=u16(tab,p)<<shift;sz=u16(tab,p+2)<<shift;idx=u16(tab,p+6)
            need(0<sz<=MAX_RES and off>=h+e,"NE payload limits");check(b,off,sz)
            items.append((t,idx,off,sz));p+=12
    start=p
    def name(v):
        if v&0x8000:return v&0x7fff
        need(start<=v<len(tab),"NE name offset")
        n=u8(tab,v);need(n>0,"empty NE name")
        return area(tab,v+1,n).decode("latin-1")
    out=[];seen=set();spans=[];total=0
    for t,i,off,sz in items:
        t,i=name(t),name(i);need((t,i) not in seen,"duplicate NE ID")
        seen.add((t,i));spans.append((off,off+sz))
        if t in TYPES:
            total+=sz;need(total<=MAX_FILE,"aggregate resource size")
            out.append(Resource(t,i,None,off,area(b,off,sz)))
    intervals(spans);return out

def parse_pe(b,h):
    check(b,h,24);n=u16(b,h+6);olen=u16(b,h+20);op=h+24
    need(1<=n<=96,"PE section count");opt=area(b,op,olen)
    magic=u16(opt,0);need(magic in (0x10b,0x20b),"PE optional header")
    dd=96 if magic==0x10b else 112
    if u32(opt,dd-4)<3:return []
    rva=u32(opt,dd+16);sz=u32(opt,dd+20)
    if not rva and not sz:return []
    need(rva and 16<=sz<=MAX_RES,"PE resource directory")
    sec=op+olen;check(b,sec,n*40);sections=[]
    for j in range(n):
        p=sec+j*40;va=u32(b,p+12);size=u32(b,p+16);raw=u32(b,p+20)
        if size:
            check(b,raw,size);need(raw>=sec+40*n and va+size<=1<<32,"PE section bounds")
            sections.append((va,size,raw))
    intervals([(p,p+s)for v,s,p in sections])
    def fileoff(v,s):
        need(0<s<=MAX_RES and v+s<=1<<32,"PE payload size")
        m=[raw+v-va for va,n,raw in sections if va<=v and v-va+s<=n]
        need(len(m)==1,"PE RVA not uniquely file-backed")
        return m[0]
    root=fileoff(rva,sz);tab=area(b,root,sz)
    seen=set();leaves=set();out=[];spans=[];count=total=0
    def label(v):
        if not v&0x80000000:need(v<=65535,"PE ID");return v
        off=v&0x7fffffff;n=u16(tab,off);need(0<n<=256,"PE name size")
        try:return area(tab,off+2,n*2).decode("utf-16-le")
        except UnicodeError as e:raise Bad("bad UTF16 name") from e
    def walk(off,path):
        nonlocal count,total
        need(off not in seen and len(path)<3,"PE directory cycle/depth")
        seen.add(off);check(tab,off,16);named=u16(tab,off+12);n=named+u16(tab,off+14)
        count+=n;need(count<=MAX_COUNT*3,"PE entry limit");check(tab,off+16,n*8)
        labels=set()
        for i in range(n):
            p=off+16+i*8;k=u32(tab,p);v=u32(tab,p+4)
            need(bool(k&0x80000000)==(i<named),"PE named ordering")
            lab=label(k);need(lab not in labels,"duplicate PE label");labels.add(lab)
            nxt=path+(lab,)
            if len(nxt)<3:
                need(v&0x80000000,"PE premature leaf");walk(v&0x7fffffff,nxt)
            else:
                need(not v&0x80000000 and nxt not in leaves and len(leaves)<MAX_COUNT,"PE leaf")
                leaves.add(nxt);check(tab,v,16);z=u32(tab,v+4);p=fileoff(u32(tab,v),z)
                spans.append((p,p+z));t,i,l=nxt
                if t in TYPES:
                    total+=z;need(total<=MAX_FILE,"aggregate PE payload size")
                    out.append(Resource(t,i,l,p,area(b,p,z)))
    walk(0,());intervals(spans);return out

def parse_ico(b):
    kind=u16(b,2);n=u16(b,4)
    need(kind in (1,2) and 0<n<=256,"ICO/CUR directory")
    end=6+n*16;check(b,0,end);rows=[];spans=[];total=0
    for i in range(n):
        p=6+i*16;w=u8(b,p) or 256;h=u8(b,p+1) or 256
        sz=u32(b,p+8);off=u32(b,p+12)
        need(0<sz<=MAX_RES and off>=end,"ICO/CUR payload limits")
        total+=sz;need(total<=MAX_FILE,"aggregate ICO/CUR size")
        hot=(u16(b,p+4),u16(b,p+6)) if kind==2 else None
        if hot:need(hot[0]<w and hot[1]<h,"CUR hotspot")
        rows.append(Resource(3 if kind==1 else 1,i+1,None,off,area(b,off,sz),(w,h),hot))
        spans.append((off,off+sz))
    intervals(spans);return ("ICO" if kind==1 else "CUR"),rows

def load_source(path):
    path=Path(path);b=read(path,MAX_FILE)
    if len(b)>=6 and u16(b,0) in (0x0200,0x0300):
        need(0<u32(b,2)<=len(b)<=MAX_RES,"FNT length")
        kind,rows="FNT",[Resource(8,1,None,0,b)]
    elif area(b,0,2)==b"BM":
        n=u32(b,2);off=u32(b,10);need(14<=off<n<=len(b) and n<=MAX_RES,"BMP file header")
        kind,rows="BMP",[Resource(2,1,None,14,area(b,14,n-14),pixels=off-14)]
    elif u16(b,0)==0 and u16(b,2) in (1,2):
        kind,rows=parse_ico(b)
    else:
        need(area(b,0,2)==b"MZ","expected local NE/PE/ICO/CUR/BMP/FNT")
        h=u32(b,60)
        if area(b,h,2)==b"NE":kind,rows="NE",parse_ne(b,h)
        elif area(b,h,4)==b"PE\0\0":kind,rows="PE",parse_pe(b,h)
        else:raise Bad("not a supported resource container")
    return Source(path.name,sha(b),kind,rows)

@dataclass
class Image:
    w:int;h:int;hotx:int;hoty:int;rgb:list;mask:list
    def composite(self,bg):return [(bg if m else 0)^v for v,m in zip(self.rgb,self.mask)]
    def meta(self):return {"kind":"image","width":self.w,"height":self.h,"hotspot":[self.hotx,self.hoty],
        "decoded_sha256":sha(b"".join(struct.pack("<IB",v,m)for v,m in zip(self.rgb,self.mask)))}
def dib(b,typ,hot=None,pixels=None):
    hx=hy=0;masked=typ in (1,3)
    if typ==1:
        if hot is None:hx=u16(b,0);hy=u16(b,2);b=b[4:]
        else:hx,hy=hot
    head=u32(b,0)
    if head==12:
        w=u16(b,4);h=u16(b,6);planes=u16(b,8);bits=u16(b,10);used=0;bottom=True;entry=3
    elif head==40:
        check(b,0,40);w=i32(b,4);h=i32(b,8);planes=u16(b,12);bits=u16(b,14)
        need(u32(b,16)==0,"only BI_RGB supported")
        used=u32(b,32);bottom=h>0;h=abs(h);entry=4
    else:raise Bad("unsupported DIB header (DDB/PNG/compressed unsupported)")
    need(planes==1 and bits in (1,4,8,16,24,32),"DIB planes/bpp")
    if masked:need(bottom and h%2==0,"masked image positive double height");h//=2
    need(1<=w<=MAX_DIM and 1<=h<=MAX_DIM,"DIB dimensions")
    if typ==1:need(hx<w and hy<h,"cursor hotspot")
    if bits<=8:
        n=used or 1<<bits;need(1<=n<=1<<bits,"palette size")
    else:need(not used,"truecolor palette unsupported");n=0
    pal=area(b,head,n*entry);pal=[pal[p+2]<<16|pal[p+1]<<8|pal[p]for p in range(0,len(pal),entry)]
    start=head+n*entry
    if pixels is not None:need(pixels>=start,"BMP pixel offset before palette");start=pixels
    stride=((w*bits+31)//32)*4;raw=area(b,start,stride*h)
    astride=((w+31)//32)*4;a=area(b,start+stride*h,astride*h) if masked else b""
    rgb=[];mask=[]
    for y in range(h):
        r=h-1-y if bottom else y;row=r*stride
        for x in range(w):
            if bits==1:k=(raw[row+x//8]>>(7-x%8))&1
            elif bits==4:k=(raw[row+x//2]>>(4 if x%2==0 else 0))&15
            elif bits==8:k=raw[row+x]
            else:k=-1
            if k>=0:need(k<len(pal),"palette index");v=pal[k]
            elif bits==16:
                q=u16(raw,row+2*x);v=(((q>>10)&31)*255//31)<<16|(((q>>5)&31)*255//31)<<8|(q&31)*255//31
            else:
                p=row+x*(bits//8);need(bits!=32 or raw[p+3]==0,"modern alpha unsupported")
                v=raw[p+2]<<16|raw[p+1]<<8|raw[p]
            rgb.append(v);mask.append((a[r*astride+x//8]>>(7-x%8))&1 if masked else 0)
    return Image(w,h,hx,hy,rgb,mask)

@dataclass
class Glyph:
    code:int;w:int;h:int;advance:int;rows:list
@dataclass
class Font:
    face:str;charset:int;h:int;glyphs:list
    def meta(self):
        packed=b"".join(struct.pack("<BBBB32I",g.code,g.w,g.h,g.advance,*g.rows)for g in self.glyphs)
        return {"kind":"font","face":self.face,"charset":self.charset,"height":self.h,
                "glyph_codes":[g.code for g in self.glyphs],"decoded_sha256":sha(packed)}
def font(b):
    ver=u16(b,0);need(ver in (0x200,0x300),"FNT v2/v3 only")
    size=u32(b,2);head=118 if ver==0x200 else 148;step=4 if ver==0x200 else 6
    need(head<=size<=len(b),"FNT declared size");b=area(b,0,size)
    need(not u16(b,66)&7,"device/vector font unsupported")
    h=u16(b,88);first=u8(b,95);last=u8(b,96);charset=u8(b,85)
    need(1<=h<=32 and first<=last,"FNT height/character range")
    if ver==0x300:need(not u32(b,118)&0xec,"ABC/color font unsupported")
    count=last-first+1;end=head+(count+1)*step;check(b,head,(count+1)*step)
    bits=u32(b,113);need(end<=bits<=size,"FNT bitmap pointer")
    faceoff=u32(b,105);face=""
    if faceoff:
        need(end<=faceoff<size,"FNT face pointer")
        s=area(b,faceoff,min(256,size-faceoff));q=s.find(b"\0");need(q>=0,"FNT face unterminated");face=s[:q].decode("latin-1")
    glyphs=[];spans=[]
    for i in range(count):
        off=head+i*step;w=u16(b,off);p=u16(b,off+2) if step==4 else u32(b,off+2)
        need(w<=32,"FNT glyph width")
        if not w:continue
        need(p>=bits,"FNT glyph overlaps metadata");raw=area(b,p,((w+7)//8)*h)
        if faceoff:need(p+len(raw)<=faceoff or p>=faceoff+len(face)+1,"FNT glyph overlaps face")
        spans.append((p,p+len(raw)));rows=[0]*32
        for x in range(w):
            for y in range(h):
                if raw[(x//8)*h+y]&(128>>(x%8)):rows[y]|=1<<x
        glyphs.append(Glyph(first+i,w,h,w,rows))
    need(glyphs,"empty font");intervals(spans);return Font(face,charset,h,glyphs)

def group(r):
    b=r.data;need(u16(b,0)==0 and u16(b,2)==(1 if r.typ==14 else 2),"group header")
    n=u16(b,4);need(0<n<=256,"group count");check(b,6,n*14);rows=[];seen=set()
    for i in range(n):
        p=6+i*14
        w,h=(u8(b,p) or 256,u8(b,p+1) or 256) if r.typ==14 else (u16(b,p),u16(b,p+2))
        sz=u32(b,p+8);i=u16(b,p+12)
        need(0<w<=MAX_DIM and 0<h<=2*MAX_DIM and 0<sz<=MAX_RES and i and i not in seen,"group member")
        rows.append({"member":i,"width":w,"height":h,"size":sz});seen.add(i)
    return rows

def select(s,t,i,lang=None,member=None):
    r=s.find(t,i,lang);prov={"source_file":s.basename,"source_sha256":s.sha256,"source_kind":s.kind,"resource":r.meta()}
    if t in (12,14):
        rows=group(r)
        if member is not None:rows=[a for a in rows if a["member"]==member]
        need(len(rows)==1,"ambiguous/missing group member; select explicitly")
        info=rows[0];rr=s.find(3 if t==14 else 1,info["member"],r.lang)
        need(info["size"]<=len(rr.data),"group size exceeds member")
        obj=dib(rr.data[:info["size"]],rr.typ)
        need(obj.w==info["width"] and (obj.h==info["height"] or t==12 and 2*obj.h==info["height"]),"group dimensions")
        prov["member"]=rr.meta();prov["group_entry"]=info
    else:
        need(member is None,"member only valid for group")
        obj=font(r.data) if t==8 else dib(r.data,t,r.hot,r.pixels)
        if r.shape:need((obj.w,obj.h)==r.shape,"standalone directory dimensions disagree")
    prov["converted"]=obj.meta();return obj,prov
def transform(obj,prov,t,crop=None,key=None):
    if crop is None and key is None:return obj,prov
    need(t==2 and isinstance(obj,Image),"crop/color-key only valid on bitmap")
    orig=obj.meta()
    if crop is not None:
        need(isinstance(crop,list) and len(crop)==4 and all(type(v)is int for v in crop),"crop must be [x,y,w,h]")
        x,y,w,h=crop
        need(x>=0 and y>=0 and w>=1 and h>=1 and x+w<=obj.w and y+h<=obj.h,"crop outside image")
        idx=[(y+i)*obj.w+x+j for i in range(h) for j in range(w)]
        obj=Image(w,h,0,0,[obj.rgb[i] for i in idx],[obj.mask[i] for i in idx])
    if key is not None:
        need(isinstance(key,list) and 1<=len(key)<=8 and all(isinstance(v,str) and re.fullmatch(r"[a-fA-F0-9]{6}",v) for v in key),"color key RRGGBB list")
        ks={int(v,16) for v in key}
        obj=Image(obj.w,obj.h,0,0,[0 if v in ks else v for v in obj.rgb],[1 if v in ks else m for v,m in zip(obj.rgb,obj.mask)])
    prov["original_decoded"]=orig
    prov["transform"]={"crop":crop,"color_key":key}
    prov["converted"]=obj.meta()
    return obj,prov
def inventory(s):
    out=[]
    for r in s.rows:
        m=r.meta()
        if r.typ in (12,14):
            try:m["members"]=group(r)
            except Bad as e:m["unsupported"]=str(e)
        out.append(m)
    return {"source_file":s.basename,"source_sha256":s.sha256,"source_kind":s.kind,"resources":out}
def ppm(obj,bg=0xc0c0c0):
    if isinstance(obj,Image):w,h=obj.w,obj.h;pix=obj.composite(bg)
    else:
        cw=max(g.w for g in obj.glyphs)+2;ch=obj.h+2;w=cw*16;h=ch*((len(obj.glyphs)+15)//16);pix=[bg]*(w*h)
        for i,g in enumerate(obj.glyphs):
            x0=i%16*cw+1;y0=i//16*ch+1
            for y in range(g.h):
                for x in range(g.w):
                    if g.rows[y]>>x&1:pix[(y0+y)*w+x0+x]=0
    raw=bytearray()
    for v in pix:raw.extend((v>>16&255,v>>8&255,v&255))
    return f"P6\n{w} {h}\n255\n".encode()+raw


def typename(v):
    if type(v)is int:t=v
    elif isinstance(v,str):
        n=v.upper().removeprefix("RT_")
        t={n:i for i,n in TYPES.items()}.get(n)
        if t is None:
            try:t=int(v,0)
            except ValueError:raise Bad("unsupported resource type")
    else:raise Bad("bad type")
    need(t in TYPES,"unsupported resource type");return t
def idok(v,optional=False):
    if optional and v is None:return v
    need(type(v)is int and 0<=v<=65535 or isinstance(v,str) and 0<len(v)<=256 and "\0" not in v,"bad ID/language")
    return v
def cli_id(v):
    if v.startswith("name:"):return idok(v[5:])
    try:n=int(v,0)
    except ValueError:return idok(v)
    return idok(n)
def cvalues(values,fmt,width):
    return "\n".join("    "+",".join(fmt(x)for x in values[off:off+width])+"," for off in range(0,len(values),width))
def emit_header(assets):
    lines=["/* Local converted resources. PRIVATE: do not distribute generated artwork. */",
        "#ifndef INH_PRIVATE_ASSETS_H","#define INH_PRIVATE_ASSETS_H","#include <stdint.h>",
        "#define INH_PRIVATE_ASSETS_ENABLED 1",
        "typedef struct { uint16_t w,h,hotx,hoty; const uint32_t *xor_rgb; const uint8_t *and_mask; uint32_t count; } inh_asset_image;",
        "typedef struct { uint8_t w,h,advance; uint32_t rows[32]; } inh_asset_glyph;",
        "typedef struct { unsigned code; inh_asset_glyph glyph; } inh_asset_font_entry;",
        "static inline int inh_asset_equal(const char*a,const char*b){if(!a||!b)return 0;while(*a&&*a==*b){a++;b++;}return *a==*b;}"]
    im=[];ft=[]
    for i,(slot,obj,prov) in enumerate(assets):
        n=f"inh_asset_{i}"
        if isinstance(obj,Image):
            count=obj.w*obj.h
            lines += [f"static const uint32_t {n}_rgb[{count}]={{",cvalues(obj.rgb,lambda x:f"0x{x:06x}u",12),"};",
                f"static const uint8_t {n}_and[{count}]={{",cvalues(obj.mask,str,32),"};",
                f"static const inh_asset_image {n}={{{obj.w},{obj.h},{obj.hotx},{obj.hoty},{n}_rgb,{n}_and,{count}}};"]
            im.append((slot,n))
        else:
            lines.append(f"static const inh_asset_font_entry {n}[{len(obj.glyphs)}]={{")
            for g in obj.glyphs:
                rows=",".join(f"0x{x:08x}u" for x in g.rows)
                lines.append(f"    {{{g.code},{{{g.w},{g.h},{g.advance},{{{rows}}}}}}},")
            lines.append("};");ft.append((slot,n,len(obj.glyphs)))
    lines+=["static inline const inh_asset_image *inh_asset_find_image(const char *slot){"]
    for slot,n in im:lines.append(f' if(inh_asset_equal(slot,"{slot}"))return &{n};')
    lines+=[" (void)slot;return 0;}","static inline int inh_asset_find_glyph(const char *slot,unsigned code,inh_asset_glyph *out){"," if(!out)return 0;"]
    for slot,n,count in ft:lines.append(f' if(inh_asset_equal(slot,"{slot}")){{for(unsigned i=0;i<{count}u;i++)if({n}[i].code==code){{*out={n}[i].glyph;return 1;}}return 0;}}')
    lines+=[" (void)slot;(void)code;return 0;}","#endif",""]
    return "\n".join(lines).encode("ascii")
def unique(items):
    r={}
    for k,v in items:need(k not in r,"duplicate JSON key");r[k]=v
    return r
def load_map(path):
    try:x=json.loads(read(path,256*1024),object_pairs_hook=unique)
    except (ValueError,UnicodeError,RecursionError) as e:raise Bad("invalid mapping JSON") from e
    need(isinstance(x,dict) and set(x)=={"slots"} and isinstance(x["slots"],dict) and 1<=len(x["slots"])<=32,"mapping requires 1..32 slots")
    assets=[];total=0;seen={}
    for slot,a in sorted(x["slots"].items()):
        need(re.fullmatch(r"(?:IC_[A-Z0-9_]+|CURSOR_[A-Z0-9_]+|TOOLBAR_[A-Z0-9_]+|[A-Z0-9_]*FONT|DESKTOP_BITMAP)",slot) and len(slot)<=48,"invalid slot")
        need(isinstance(a,dict) and {"file","type","id"}<=set(a)<={"file","type","id","language","member","crop","color_key"},"mapping row keys")
        t=typename(a["type"])
        if slot.startswith("IC_"):need(t in (3,14),"icon slot type")
        elif slot.startswith("CURSOR_"):need(t in (1,12),"cursor slot type")
        elif slot.endswith("FONT"):need(t==8,"font slot type")
        else:need(t==2,"bitmap slot type")
        i=idok(a["id"]);lang=idok(a.get("language"),True);m=a.get("member")
        need(m is None or type(m)is int and 1<=m<=65535,"group member")
        name=a["file"];need(isinstance(name,str) and 0<len(name)<=4096 and "\0" not in name,"source path")
        f=Path(name)
        if not f.is_absolute():f=Path(path).parent/f
        s=load_source(f);key=f.resolve()
        if key in seen:need(seen[key]==s.sha256,"source changed during pack")
        seen[key]=s.sha256
        obj,prov=select(s,t,i,lang,m)
        obj,prov=transform(obj,prov,t,a.get("crop"),a.get("color_key"))
        if isinstance(obj,Image):
            total+=obj.w*obj.h;need(total<=2*1024*1024,"pack pixel limit")
            if slot.startswith("IC_"):need(obj.w<=256 and obj.h<=256,"desktop icon dimensions")
            if slot.startswith("CURSOR_"):need(obj.w<=64 and obj.h<=64,"desktop cursor dimensions")
        assets.append((slot,obj,prov))
    return assets
def output_preview(path,obj,meta,bg):
    side=path.with_name(path.name+".json")
    need(not path.exists() and not side.exists(),"preview/sidecar already exists")
    content=ppm(obj,bg)
    with path.open("xb")as f:f.write(content)
    with side.open("x",encoding="utf-8")as f:json.dump({**meta,"background":f"#{bg:06x}","preview_sha256":sha(content)},f,indent=2);f.write("\n")
def pack(path,out,previews=False):
    assets=load_map(path);header=emit_header(assets);out=Path(out)
    out.mkdir(mode=0o700,parents=False,exist_ok=False)
    (out/".gitignore").write_text("*\n")
    (out/"PRIVATE.txt").write_text("Local assets may contain copyrighted material. Use only under your license. Do not commit or publish.\n")
    (out/"private_assets.h").write_bytes(header)
    m={"format":"inh-private-assets-1","private":True,"generated_header_sha256":sha(header),"slots":{k:p for k,o,p in assets}}
    if previews:
        for slot,o,p in assets:
            data=ppm(o);(out/(slot+".ppm")).write_bytes(data);m["slots"][slot]["preview_sha256"]=sha(data)
    (out/"manifest.json").write_text(json.dumps(m,indent=2)+"\n")
    return m
def main(argv=None):
    p=argparse.ArgumentParser(description=__doc__);sp=p.add_subparsers(dest="cmd",required=True)
    a=sp.add_parser("inventory");a.add_argument("files",type=Path,nargs="+")
    b=sp.add_parser("preview");b.add_argument("file",type=Path);b.add_argument("--type",required=True)
    b.add_argument("--id",required=True,type=cli_id);b.add_argument("--language",type=cli_id)
    b.add_argument("--member",type=int);b.add_argument("--crop",type=int,nargs=4);b.add_argument("--color-key",nargs="+");b.add_argument("--out",required=True,type=Path);b.add_argument("--background",default="c0c0c0")
    c=sp.add_parser("pack");c.add_argument("mapping",type=Path);c.add_argument("--out",required=True,type=Path)
    c.add_argument("--previews",action="store_true");c.add_argument("--ack-local-only",action="store_true",required=True)
    args=p.parse_args(argv)
    try:
        if args.cmd=="inventory":
            need(len(args.files)<=32,"input count");v=[inventory(load_source(f))for f in args.files]
        elif args.cmd=="preview":
            need(re.fullmatch(r"[a-fA-F0-9]{6}",args.background),"background RRGGBB")
            o,v=select(load_source(args.file),typename(args.type),args.id,args.language,args.member)
            o,v=transform(o,v,typename(args.type),args.crop,args.color_key)
            output_preview(args.out,o,v,int(args.background,16))
        else:v=pack(args.mapping,args.out,args.previews)
        print(json.dumps(v,indent=2,ensure_ascii=True));return 0
    except (Bad,OSError,UnicodeError,OverflowError)as e:
        print(f"asset import rejected: {e}",file=sys.stderr);return 2
if __name__=="__main__":sys.exit(main())

