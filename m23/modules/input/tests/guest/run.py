#!/usr/bin/env python3
"""Boot optical media, issue host QMP keyboard/pointer events, examine UART and GOP.
Requires QEMU, arm64 EDK2, and Pillow. Never uses the host input devices or disks."""
import argparse, json, os, re, select, shutil, subprocess, tempfile, time
from pathlib import Path
from PIL import Image,ImageChops
P=argparse.ArgumentParser()
P.add_argument('--iso',type=Path,required=True);P.add_argument('--out',type=Path,required=True)
P.add_argument('--device',choices=('keyboard','mouse','missing'),default='keyboard')
P.add_argument('--firmware',type=Path,default=Path(os.environ.get('AAVMF','/usr/share/AAVMF')))
A=P.parse_args();A.out.mkdir(parents=True,exist_ok=True); A.out=A.out.resolve()
with tempfile.TemporaryDirectory(prefix='win-hid-') as name:
 d=Path(name);var=d/'vars.fd';shutil.copyfile(A.firmware/'AAVMF_VARS.fd',var)
 log=A.out/'serial.log';err=A.out/'qemu.log'
 if log.exists():log.unlink()
 cmd=[os.getenv('QEMU','qemu-system-aarch64')]
 if os.getenv('QEMU_DATA_DIR'):cmd+=['-L',os.environ['QEMU_DATA_DIR']]
 cmd+=['-M','virt,accel=tcg','-cpu','cortex-a72','-m','256','-nodefaults','-display','none','-monitor','none','-net','none',
 '-drive',f'if=pflash,unit=0,format=raw,readonly=on,file={A.firmware}/AAVMF_CODE.fd',
 '-drive',f'if=pflash,unit=1,format=raw,file={var}',
 '-device','virtio-scsi-pci,id=scsi','-drive',f'if=none,id=cd,format=raw,media=cdrom,readonly=on,file={A.iso.resolve()}',
 '-device','scsi-cd,drive=cd,bootindex=1','-device','ramfb','-serial',f'file:{log}','-qmp','stdio']
 if A.device!='missing':cmd+=['-device','qemu-xhci,id=ctl','-device',('usb-kbd' if A.device=='keyboard' else 'usb-mouse')+',id=hid,bus=ctl.0']
 with err.open('wb') as E:
  p=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=E,bufsize=0)
 def recv():
  if not select.select([p.stdout],[],[],10)[0]:raise RuntimeError('QMP timeout')
  l=p.stdout.readline()
  if not l:raise RuntimeError('QEMU stopped: '+err.read_text()[-500:])
  return json.loads(l)
 def rpc(c,args=None):
  p.stdin.write((json.dumps({'execute':c,'arguments':args or {}})+'\n').encode())
  while True:
   ans=recv()
   if 'return' in ans:return ans['return']
   if 'error' in ans:raise RuntimeError(ans)
 def serial():return log.read_text(errors='replace') if log.exists() else ''
 def wait(s,start=0,t=35):
  until=time.monotonic()+t
  while time.monotonic()<until:
   text=serial()[start:]
   if s in text:return text
   if 'FAIL' in text or 'UNSUPPORTED:' in text and 'UNSUPPORTED:' not in s:raise RuntimeError(text[-1600:])
   if p.poll() is not None:raise RuntimeError('VM exited')
   time.sleep(.025)
  raise RuntimeError('timeout for '+s+': '+serial()[-1600:]+'; '+err.read_text()[-300:])
 def snap():
  f=d/'view.ppm';rpc('screendump',{'filename':str(f)})
  with Image.open(f) as im:return im.convert('RGB')
 def key(q,down):return {'type':'key','data':{'down':down,'key':{'type':'qcode','data':q}}}
 def inp(events):rpc('input-send-event',{'events':events})
 def output(x):print(x,flush=True)
 try:
  assert 'QMP' in recv();rpc('qmp_capabilities')
  if A.device=='missing':
   wait('UNSUPPORTED: dedicated QEMU xHCI not found')
   assert 'AFTER ExitBootServices' not in serial();output('PASS no dedicated controller: clean refusal before ExitBootServices')
  else:
   wait('ARM64 INPUT READY');initial=serial()
   assert initial.index('AFTER ExitBootServices PRIVATE STACK')<initial.index('ARM64 INPUT READY')
   assert ('XHCI BOOT PROTOCOL '+('1' if A.device=='keyboard' else '2')) in initial
   output('PASS optical UEFI, ExitBootServices, native xHCI enumeration/EP0 and boot '+A.device)
   before=snap()
   if A.device=='keyboard':
    start=len(serial());inp([key('shift',True),key('a',True)]);wait('WM CHAR 65',start)
    inp([key('a',False),key('shift',False)]);wait('WM UP 225',start)
    text=serial()[start:]
    for sig in ('WM DOWN 225','WM DOWN 4','WM CHAR 65','WM UP 4','WM UP 225'):assert sig in text
    # Redraw is committed before the next report; proof: exactly the A glyph's ink.
    after=snap();after.save(A.out/'A.png')
    pix=after.crop((18,88,28,102)); old=before.crop((18,88,28,102))
    assert old.getbbox() and ImageChops.difference(pix,old).getbbox()
    rows=[14,17,17,31,17,17,17]
    for y,row in enumerate(rows):
     for x in range(5):
      for dy in (0,1):
       for dx in (0,1):
        col=pix.getpixel((x*2+dx,y*2+dy));expected=(16,32,52) if row&(1<<(4-x)) else old.getpixel((x*2+dx,y*2+dy))
        assert col==expected,(x,y,col,expected)
    output('PASS host Shift+A -> USB interrupt report -> focused WM -> all 140 GOP pixels match original A glyph')
    # 40 separate presses/releases cross both 31 usable transfer and 32 event slots.
    start=len(serial())
    for i in range(40):
     j=len(serial());inp([key('b',True)]);wait('WM CHAR 98',j,5);inp([key('b',False)]);wait('WM UP 5',j,5)
    text=serial()[start:];assert text.count('WM DOWN 5\n')==40 and text.count('WM CHAR 98\n')==40 and text.count('WM UP 5\n')==40
    output('PASS 40 physical-key cycles / 80 transfers, exact ordering and no duplication across ring wrap')
    j=len(serial());inp([key('c',True)]);wait('WM CHAR 99',j,5);rpc('device_del',{'id':'hid'})
    res=wait('XHCI HALT RESULT 0',j,10);assert 'WM UP 6' in res and res.index('WM UP 6')<res.index('USB DETACHED')
    output('PASS device unplug while key held: release delivered, controller halted before reclaim')
   else:
    j=len(serial());inp([{'type':'rel','data':{'axis':'x','value':25}},{'type':'rel','data':{'axis':'y','value':18}}])
    wait('WM MOVE 21 14',j,5)
    j=len(serial());inp([{'type':'btn','data':{'button':'left','down':True}}]);wait('WM BUTTON DOWN 1',j,5)
    # Wait for the button-down paint to finish; later sample must really change.
    end=time.monotonic()+4
    while True:
     after=snap()
     if after.getpixel((26,120))==(255,187,51):break
     if time.monotonic()>end:raise RuntimeError('Button down did not render')
    after.save(A.out/'mouse.png');assert before.getpixel((26,120))==(136,185,149)
    rpc('device_del',{'id':'hid'});res=wait('XHCI HALT RESULT 0',j,10)
    assert 'WM BUTTON UP 1' in res and res.index('WM BUTTON UP 1')<res.index('USB DETACHED')
    output('PASS external USB movement -> window-local coordinates, left click -> GOP color and unplug synthesizes button-up')
  rpc('quit');p.wait(timeout=10)
 finally:
  if p.poll() is None:
   p.terminate()
   try:p.wait(5)
   except subprocess.TimeoutExpired:p.kill();p.wait()
