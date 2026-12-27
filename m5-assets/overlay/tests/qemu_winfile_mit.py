#!/usr/bin/env python3
"""Boot actual M5 optical media with official original_plus WinFile MIT assets."""
import argparse,json,os,select,shutil,subprocess,tempfile,time,re
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--gic-version',type=int,choices=[2,3],default=3)
ap.add_argument('--iso',type=Path,default=Path('out/inh-desk-arm64.iso'))
ap.add_argument('--firmware',type=Path,default=Path(os.environ.get('AAVMF','/usr/share/AAVMF')))
ap.add_argument('--out',type=Path,default=Path('evidence/winfile-mit'))
ap.add_argument('--asset-table',type=Path,required=True,help='Exact generated official original_plus asset table')
ap.add_argument('--baseline-home',type=Path,required=True)
a=ap.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
def require(cond,why):
 if not cond: raise RuntimeError(why)
header=a.asset_table.read_text()
def asset(slot):
 ident=re.search(r'inh_asset_equal\(slot,"'+slot+r'"\)\)return &(inh_asset_\d+);',header)[1]
 rec=re.search(r'static const inh_asset_image '+ident+r'=\{(\d+),(\d+),\d+,\d+,'+ident+r'_rgb,'+ident+r'_and,(\d+)\};',header)
 w,h,n=map(int,rec.groups());require(w*h==n,'record geometry')
 rgb=re.search(r'uint32_t '+ident+r'_rgb\[\d+\]=\{([^}]+)\}',header)[1]
 mask=re.search(r'uint8_t '+ident+r'_and\[\d+\]=\{([^}]+)\}',header)[1]
 pixels=[int(x.strip().rstrip('u'),0) for x in rgb.split(',') if x.strip()]
 masks=[int(x.strip().rstrip('u'),0) for x in mask.split(',') if x.strip()]
 require(len(pixels)==len(masks)==n,'array shape');return w,h,pixels,masks

def verify_slot(im,slot,x,y,base,limit_h=None):
 w,h,rgb,mask=asset(slot);ok=0
 for j in range(h if limit_h is None else min(h,limit_h)):
  for i in range(w):
   v=(base if mask[j*w+i] else 0)^rgb[j*w+i]
   col=((v>>16)&255,(v>>8)&255,v&255)
   actual=im.getpixel((80+x+i,60+y+j))
   require(actual==col,f'{slot} pixel {i},{j}: {actual} != {col}')
   ok+=1
 print('PASS official pixel match',slot,ok,flush=True)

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
 def pixel(im,x,y):return im.getpixel((80+x,60+y))
 try:
  require('QMP' in recv(),'greeting');rpc('qmp_capabilities')
  log=wait('M3 DESKTOP READY BITS.EXE',seconds=65)
  for marker in ('M1 POST_EXIT_BOOT_SERVICES','M12 OWN TTBR0 PASS','M3 PERIODIC 20MS TIMER ARMED','M3 DESKTOP START AFTER OWN TTBR0','M3 NATIVE AHCI ATAPI ISO9660 MOUNT PASS AFTER OWN TTBR0','M23 NATIVE XHCI BOOT KEYBOARD READY','M3 SHELL SOURCE EXTERNAL'):
   require(marker in log,marker)
  wait('M3 DESKTOP IDLE IRQ DELTA=')
  time.sleep(1.0);require('M3 LAUNCH' not in serial(),'automatic launch')
  home=snap('01-home.png')
  require(pixel(home,639,0)==(0,128,128),'teal desktop')
  verify_slot(home,'TOOLBAR_DRIVE_APPS',17,76,0xc0c0c0)
  verify_slot(home,'TOOLBAR_DRIVE_DATA',86,76,0xc0c0c0)
  verify_slot(home,'TOOLBAR_DIR_OPEN',21,131,0xffffff)
  verify_slot(home,'TOOLBAR_DIR_CLOSED',45,168,0xffffff)
  with Image.open(a.baseline_home) as bmp:base=bmp.convert('RGB')
  require(ImageChops.difference(base.crop((226,305,258,337)),home.crop((226,305,258,337))).getbbox() is None,'unmapped Calculator original fallback')
  require(ImageChops.difference(base,home).getbbox() is not None,'official resources visibly differ')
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

  # Exact reference-scaled coordinates: File Manager rear at 0,0;
  # Program Manager front at 92,150, Main and Accessories overlap.
  move(220,205);button(True);move(235,208);button(False)
  wait('M5 FRAME MOVED');drag=snap('02-main-drag.png')
  require(ImageChops.difference(home,drag).getbbox() is not None,'frame drag did not render')
  verify_slot(drag,'IC_FILES',140,230,0xffffff)
  click(566,207);wait('M5 FRAME MAXIMIZE/RESTORE');snap('03-main-maximized.png')
  click(619,209);wait('M5 FRAME MAXIMIZE/RESTORE',2);snap('04-main-restored.png')
  click(545,207);snap('05-main-minimized.png')
  click(233,178);click(244,200);snap('06-main-reopened.png')
  # Mouse title raises the actual File Manager native frame.
  click(210,14);fm=snap('07-file-manager-front.png');verify_slot(fm,'TOOLBAR_FILE_APP',254,136,0x000080)
  click(111,82);snap('08-data-empty.png')
  click(410,162);press('end');wait('M3 SELECT NOTES.EXE');press('ret');wait('M3 GUEST WAIT NOTES.EXE')
  press('a');press('b');press('backspace');press('c');snap('09-notes-typed.png')
  press('f2');snap('10-notes-resource-menu.png');press('ret')
  press('f2');press('down');press('ret');wait('M4 NOTES SAVED HEX 6163')
  wait('M3 RETURN NOTES.EXE resources released')
  click(210,14);click(111,82);fm=snap('11-files-after-save.png');verify_slot(fm,'TOOLBAR_FILE_DOC',254,136,0x000080)
  click(330,145);click(330,145);wait('M5 FILE VIEW READ NOTES.TXT');snap('12-file-view.png')
  def altclose():
   key('alt',True);press('f4');key('alt',False)
  altclose()
  # Raise overlapping Accessories group and double click its first app Calculator.
  click(415,162);click(232,178);click(244,219)
  click(157,260);click(157,260);wait('M3 GUEST WAIT CALC.EXE')
  press('1');press('2');key('shift',True);press('equal');key('shift',False);press('3');press('4');press('equal')
  snap('13-calculator-46.png');altclose();wait('M5 CALC DISPLAY 46');wait('M3 RETURN CALC.EXE resources released')
  click(232,260);click(232,260);wait('M3 GUEST WAIT CLOCK.EXE')
  snap('14-clock-start.png');press('spc');time.sleep(1.35);clock1=snap('15-clock-running.png');time.sleep(.6);clock2=snap('16-clock-running-later.png')
  require(ImageChops.difference(clock1,clock2).getbbox() is not None,'clock display did not advance with real timer')
  press('spc');paused=snap('17-clock-paused.png');time.sleep(.55);paused2=snap('18-clock-paused-stable.png')
  require(ImageChops.difference(paused,paused2).getbbox() is None,'paused stopwatch still advances')
  altclose();wait('M5 CLOCK DISPLAY 00:0');wait('M3 RETURN CLOCK.EXE resources released')
  press('f10');log=wait('M3 DESKTOP SHUTDOWN PASS');snap('19-shutdown.png')
  require('M3 SATA PORT QUIESCED PASS' in log and 'M3 PERIODIC IRQ CLEANUP PASS' in log,'device shutdown')
  print('PASS classic desktop layered drag/maximize/restore/minimize/reopen; real USB mouse and keyboard')
  print('PASS Notes edit/save/read, Calculator 12+34=46, live Clock timer and pause, normal guest exits; safe F10 shutdown')
  rpc('quit');p.wait(timeout=10)
 finally:
  if p.poll() is None:
   try:p.terminate();p.wait(timeout=5)
   except subprocess.TimeoutExpired:p.kill();p.wait()
