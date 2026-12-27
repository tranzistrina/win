#!/usr/bin/env python3
"""Boot M3 optical media, test with actual QEMU xHCI keyboard input."""
import argparse,json,os,select,shutil,subprocess,tempfile,time,hashlib
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--gic-version',type=int,choices=[2,3],default=3)
ap.add_argument('--iso',type=Path,default=Path('out-optical/inh-desk-arm64.iso'))
ap.add_argument('--firmware',type=Path,default=Path(os.environ.get('AAVMF','/usr/share/AAVMF')))
ap.add_argument('--out',type=Path,default=Path('evidence/final-optical'))
ap.add_argument('--boot-disk',action='store_true');ap.add_argument('--transport',choices=('virtio','sata'),default='virtio');ap.add_argument('--disk-format',choices=('raw','vmdk'),default='vmdk')
a=ap.parse_args();media=a.iso.resolve();before=hashlib.sha256(media.read_bytes()).digest();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
def require(cond,why):
 if not cond: raise RuntimeError(why)
with tempfile.TemporaryDirectory(prefix='inh-m3-') as name, open(out/'qemu.log','w') as err:
 t=Path(name);var=t/'vars.fd';shutil.copyfile(a.firmware/'AAVMF_VARS.fd',var)
 cmd=[os.getenv('QEMU','qemu-system-aarch64'),'-machine',f'virt,accel=tcg,gic-version={a.gic_version},secure=off','-cpu','cortex-a72','-m','256','-nodefaults',
   '-drive',f'if=pflash,unit=0,format=raw,readonly=on,file={a.firmware/"AAVMF_CODE.fd"}',
   '-drive',f'if=pflash,unit=1,format=raw,file={var}',
   '-device','ramfb','-device','qemu-xhci,id=ctl','-device','usb-kbd,id=hid,bus=ctl.0','-device','usb-tablet,id=pointer,bus=ctl.0',
   '-net','none','-display','none','-monitor','none','-serial',f'file:{out}/serial.log','-qmp','stdio']
 if a.boot_disk:
  cmd+=['-drive',f'if=none,id=bootdisk,format={a.disk_format},file={media},snapshot=on']
  if a.transport=='sata':cmd+=['-device','ich9-ahci,id=sata','-device','ide-hd,drive=bootdisk,bus=sata.0,bootindex=1']
  else:cmd+=['-device','virtio-blk-pci,drive=bootdisk,bootindex=1']
 else:
  cmd+=['-device','virtio-scsi-pci,id=scsi','-drive',f'if=none,id=cd,format=raw,media=cdrom,readonly=on,file={media}',
   '-device','scsi-cd,drive=cd,bootindex=1','-device','ich9-ahci,id=sata','-drive',f'if=none,id=satacd,format=raw,media=cdrom,readonly=on,file={media}',
   '-device','ide-cd,drive=satacd,bus=sata.0']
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
  log=wait('M3 DESKTOP READY BITS.EXE',seconds=120)
  for marker in ('M1 POST_EXIT_BOOT_SERVICES','M12 OWN TTBR0 PASS','M3 PERIODIC 20MS TIMER ARMED',
    'M3 DESKTOP START AFTER OWN TTBR0','M23 NATIVE XHCI BOOT KEYBOARD READY','M3 SHELL SOURCE EXTERNAL','M4 SCRATCH MODE RAM ONLY'):
   require(marker in log,marker)
  mode='M4 BOOT ESP APPS PREFETCH READONLY FAT12 MOUNT PASS AFTER OWN TTBR0' if a.boot_disk else 'M3 NATIVE AHCI ATAPI ISO9660 MOUNT PASS AFTER OWN TTBR0'
  require(mode in log,'wrong media path')
  require('M3 LAUNCH' not in log,'automatic launch')
  home=snap('01-home.png');require(pixel(home,18,64)==(24,58,133),'initial selection highlight')
  def move(x,y):
   # Absolute tablet raw coordinates correspond to full GOP x/y, not just
   # the centered 320x240 logical desktop. m3_present scales 2x at (80,60).
   dx=((80+2*x)*32767+798)//799;dy=((60+2*y)*32767+598)//599
   rpc('input-send-event',{'events':[{'type':'abs','data':{'axis':'x','value':dx}},{'type':'abs','data':{'axis':'y','value':dy}}]})
   time.sleep(.20)
  def button(down):
   rpc('input-send-event',{'events':[{'type':'btn','data':{'button':'left','down':down}}]})
   time.sleep(.18)
  def click(x,y):move(x,y);button(True);button(False)
  # Fifth visible row initially MSGDEMO.
  click(40,175);wait('M3 SELECT MSGDEMO.EXE')
  selected=snap('02-msg-selected.png');require(pixel(selected,18,168)==(24,58,133),'mouse row not selected')
  click(35,32);wait('M3 MSGDEMO REAL PAINT PASS')
  active=snap('03-guest-wait.png');require(pixel(active,176,112)==(51,34,17),'real guest-paint pixel missing')
  move(205,130);wait('M3 POINTER ROUTED TO GUEST');button(True);move(55,150);button(False)
  wait('M3 POINTER ROUTED TO GUEST',4);snap('04-guest-pointer.png')
  require('M3 EXIT MSGDEMO' not in serial(),'pointer should not fabricate guest WM_CHAR')
  key('shift',True);press('a');key('shift',False);wait('M3 GUEST WM_CHAR HEX 41');wait('M3 RETURN MSGDEMO.EXE resources released')
  # Scroll to sixth visible program with actual keyboard End, then demonstrate
  # selecting Notes by mouse rather than relying on keyboard selection.
  press('end');wait('M3 SELECT NOTES.EXE')
  click(40,149);wait('M3 SELECT MSGDEMO.EXE',2)
  click(40,175);wait('M3 SELECT NOTES.EXE',2)
  selected=snap('05-notes-selected.png');require(pixel(selected,18,168)==(24,58,133),'Notes mouse row')
  click(35,32);wait('M3 GUEST WAIT NOTES.EXE');snap('06-notes-open.png')
  press('a');press('b');press('backspace');press('c');snap('07-notes-edit.png')
  # Original NE resource menu commands Save and Exit via actual pointer.
  click(146,32);snap('08-notes-menu.png');click(90,66)
  click(146,32);click(90,79)
  log=wait('M3 RETURN NOTES.EXE resources released')
  require('M4 NOTES SAVED HEX 6163' in log,'exact saved Notes bytes')
  require('M4 SNAPSHOT COMMIT PASS' not in log,'default attempted persistent commit')
  require('WIN16APP.EXE' not in log,'unexpected external executable')
  snap('09-notes-return.png');click(94,32);log=wait('M3 DESKTOP SHUTDOWN PASS');snap('10-shutdown.png')
  require('M3 PERIODIC IRQ CLEANUP PASS' in log,'IRQ cleanup')
  if not a.boot_disk:require('M3 SATA PORT QUIESCED PASS' in log,'SATA cleanup')
  stats=rpc('query-blockstats');(out/'blockstats.json').write_text(json.dumps(stats,indent=2))
  target='bootdisk' if a.boot_disk else 'satacd'
  d=[x['stats'] for x in stats if x.get('device')==target]
  require(len(d)==1 and d[0]['rd_operations']>0 and d[0]['wr_operations']==0 and d[0]['wr_bytes']==0,'default media zero writes')
  print(f'PASS {target}: {d[0]["rd_operations"]} guest read operations, zero writes')
  print('PASS actual USB tablet + keyboard: selected MSGDEMO via mouse, guest pointer dispatch, Shift+A WM_CHAR 41/77; selected NOTES via mouse, edited ac, clicked Save and Exit menu, exact RAM file ac, clicked desktop Exit; no disk commit')
  rpc('quit');p.wait(timeout=10)
 finally:
  if p.poll() is None:
   try:p.terminate();p.wait(timeout=5)
   except subprocess.TimeoutExpired:p.kill();p.wait()

assert hashlib.sha256(media.read_bytes()).digest()==before, "original boot media changed"
print("PASS original media SHA-256 unchanged")
