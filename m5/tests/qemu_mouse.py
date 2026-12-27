#!/usr/bin/env python3
"""Boot M3 optical media, test with actual QEMU xHCI keyboard input."""
import argparse,json,os,select,shutil,subprocess,tempfile,time
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--gic-version',type=int,choices=[2,3],default=3)
ap.add_argument('--iso',type=Path,default=Path('out/inh-desk-arm64.iso'))
ap.add_argument('--firmware',type=Path,default=Path(os.environ.get('AAVMF','/usr/share/AAVMF')))
ap.add_argument('--out',type=Path,default=Path('evidence/mouse'))
a=ap.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
def require(cond,why):
 if not cond: raise RuntimeError(why)
with tempfile.TemporaryDirectory(prefix='inh-m3-') as name, open(out/'qemu.log','w') as err:
 t=Path(name);var=t/'vars.fd';shutil.copyfile(a.firmware/'AAVMF_VARS.fd',var)
 cmd=[os.getenv('QEMU','qemu-system-aarch64'),'-machine',f'virt,accel=tcg,gic-version={a.gic_version},secure=off','-cpu','cortex-a72','-m','256','-nodefaults',
   '-drive',f'if=pflash,unit=0,format=raw,readonly=on,file={a.firmware/"AAVMF_CODE.fd"}',
   '-drive',f'if=pflash,unit=1,format=raw,file={var}',
   '-device','virtio-scsi-pci,id=scsi','-drive',f'if=none,id=cd,format=raw,media=cdrom,readonly=on,file={a.iso.resolve()}',
   '-device','scsi-cd,drive=cd,bootindex=1','-device','ich9-ahci,id=sata','-drive',f'if=none,id=satacd,format=raw,media=cdrom,readonly=on,file={a.iso.resolve()}','-device','ide-cd,drive=satacd,bus=sata.0','-device','ramfb','-device','qemu-xhci,id=ctl','-device','usb-kbd,id=hid,bus=ctl.0','-device','usb-mouse,id=pointer,bus=ctl.0',
   '-net','none','-display','none','-monitor','none','-serial',f'file:{out}/serial.log','-qmp','stdio']
 if os.getenv('QEMU_DATA_DIR'):cmd[1:1]=['-L',os.environ['QEMU_DATA_DIR']]
 p=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=err,bufsize=0)
 def recv():
  require(select.select([p.stdout],[],[],12)[0],'QMP timeout')
  line=p.stdout.readline();require(line,'QEMU exited');return json.loads(line)
 def rpc(c,args=None):
  p.stdin.write((json.dumps({'execute':c,'arguments':args or {}})+'\n').encode())
  while True:
   r=recv();require('error' not in r,r)
   if 'return' in r:return r['return']
 def serial():
  f=out/'serial.log';return f.read_text(errors='replace') if f.exists() else ''
 def wait(s,count=1,seconds=15):
  end=time.monotonic()+seconds
  while time.monotonic()<end:
   log=serial()
   if log.count(s)>=count:return log
   require(p.poll() is None,'QEMU stopped')
   time.sleep(0.03)
  raise RuntimeError(f'missing marker {s}: {serial()[-2000:]}')
 def key(k,down):
  rpc('input-send-event',{'events':[{'type':'key','data':{'down':down,'key':{'type':'qcode','data':k}}}]})
 def press(k):
  key(k,True);time.sleep(.12);key(k,False);time.sleep(.10)
 def snap(file):
  f=t/'screen.ppm';rpc('screendump',{'filename':str(f)})
  with Image.open(f) as im:img=im.convert('RGB')
  require(img.size==(800,600),'not canonical 800x600 GOP');img.save(out/file);return img
 def pixel(im,x,y):return im.getpixel((80+x*2,60+y*2))
 try:
  require('QMP' in recv(),'greeting');rpc('qmp_capabilities')
  log=wait('M3 DESKTOP READY BITS.EXE',seconds=65)
  for marker in ('M1 POST_EXIT_BOOT_SERVICES','M12 OWN TTBR0 PASS','M3 PERIODIC 20MS TIMER ARMED','M3 DESKTOP START AFTER OWN TTBR0','M3 NATIVE AHCI ATAPI ISO9660 MOUNT PASS AFTER OWN TTBR0','M23 NATIVE XHCI BOOT KEYBOARD READY','M3 SHELL SOURCE EXTERNAL'):
   require(marker in log,marker)
  wait('M3 DESKTOP IDLE IRQ DELTA=')
  time.sleep(1.0);require('M3 LAUNCH' not in serial(),'automatic launch')
  home=snap('01-home.png');require(pixel(home,18,64)==(24,58,133),'initial selection highlight')
  mx=my=0
  def move(x,y):
   global mx,my
   while mx!=x or my!=y:
    dx=max(-60,min(60,x-mx));dy=max(-60,min(60,y-my));es=[]
    if dx:es.append({'type':'rel','data':{'axis':'x','value':dx}})
    if dy:es.append({'type':'rel','data':{'axis':'y','value':dy}})
    rpc('input-send-event',{'events':es});mx+=dx;my+=dy;time.sleep(.12)
  def button(down):
   rpc('input-send-event',{'events':[{'type':'btn','data':{'button':'left','down':down}}]})
   time.sleep(.15)
  def click(x,y):move(x,y);button(True);button(False)
  # Fifth list row (MSGDEMO) is selected by the real QEMU USB mouse.
  click(40,175);wait('M3 SELECT MSGDEMO.EXE')
  selected=snap('02-mouse-highlight.png');require(pixel(selected,18,168)==(24,58,133),'mouse row not selected')
  click(35,32);wait('M3 MSGDEMO REAL PAINT PASS')
  active=snap('03-guest-wait.png');require(pixel(active,176,112)==(51,34,17),'real guest-paint pixel missing')
  move(205,130);wait('M3 POINTER ROUTED TO GUEST');button(True);move(55,150);button(False)
  wait('M3 POINTER ROUTED TO GUEST',4);snap('04-guest-pointer.png')
  require('M3 EXIT MSGDEMO' not in serial(),'pointer should not fabricate guest WM_CHAR')
  press('a');wait('M3 GUEST WM_CHAR HEX 61');wait('M3 RETURN MSGDEMO.EXE resources released');snap('05-return.png')
  click(90,32);log=wait('M3 DESKTOP SHUTDOWN PASS');snap('06-shutdown.png')
  require('M3 SATA PORT QUIESCED PASS' in log and 'M3 PERIODIC IRQ CLEANUP PASS' in log,'safe cleanup')
  print('PASS simultaneous USB pointer + keyboard in complete M3: real mouse selection and Open, real guest pointer dispatch, a -> WM_CHAR 61/exit77, mouse Exit, clean SATA/GIC shutdown')
  rpc('quit');p.wait(timeout=10)
 finally:
  if p.poll() is None:
   try:p.terminate();p.wait(timeout=5)
   except subprocess.TimeoutExpired:p.kill();p.wait()
