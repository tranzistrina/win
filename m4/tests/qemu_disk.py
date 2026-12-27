#!/usr/bin/env python3
"""Cold boot a disposable GPT disk only, test real desktop and original apps."""
import argparse,json,os,select,shutil,subprocess,tempfile,time,hashlib
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--gic-version',type=int,choices=[2,3],default=3)
ap.add_argument('--disk',type=Path,default=Path('out-disk/inh-desk-arm64.raw'))
ap.add_argument('--disk-format',choices=['raw','vmdk'],default='raw')
ap.add_argument('--transport',choices=['virtio','sata'],default='virtio')
ap.add_argument('--expected-failure',choices=['prefetch','mount'])
ap.add_argument('--boot-timeout',type=int,default=120)
ap.add_argument('--firmware',type=Path,default=Path(os.environ.get('AAVMF','/usr/share/AAVMF')))
ap.add_argument('--out',type=Path,default=Path('evidence/desktop'))
a=ap.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
original=hashlib.sha256(a.disk.read_bytes()).hexdigest()
def require(cond,why):
 if not cond: raise RuntimeError(why)
with tempfile.TemporaryDirectory(prefix='inh-m3-') as name, open(out/'qemu.log','w') as err:
 t=Path(name);var=t/'vars.fd';shutil.copyfile(a.firmware/'AAVMF_VARS.fd',var)
 cmd=[os.getenv('QEMU','qemu-system-aarch64'),'-machine',f'virt,accel=tcg,gic-version={a.gic_version},secure=off','-cpu','cortex-a72','-m','256','-nodefaults',
   '-drive',f'if=pflash,unit=0,format=raw,readonly=on,file={a.firmware/"AAVMF_CODE.fd"}',
   '-drive',f'if=pflash,unit=1,format=raw,file={var}',
   '-drive',f'if=none,id=bootdisk,format={a.disk_format},file={a.disk.resolve()},snapshot=on',
   '-device','ramfb','-device','qemu-xhci,id=ctl','-device','usb-kbd,id=hid,bus=ctl.0',
   '-net','none','-display','none','-monitor','none','-serial',f'file:{out}/serial.log','-qmp','stdio']
 if a.transport=='sata':cmd+=['-device','ich9-ahci,id=sata','-device','ide-hd,drive=bootdisk,bus=sata.0,bootindex=1']
 else:cmd+=['-device','virtio-blk-pci,drive=bootdisk,bootindex=1']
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
   if 'EFI Internal Shell' in log and 'No mapping found' in log:raise RuntimeError('Firmware has no boot disk mapping (kernel not entered)')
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
  if a.expected_failure:
   mark='M4 BOOT DISK PREFETCH REFUSED BEFORE EBS' if a.expected_failure=='prefetch' else 'M3 DESKTOP ENDED WITH ERROR'
   log=wait(mark,seconds=a.boot_timeout)
   if a.expected_failure=='prefetch':require('M1 POST_EXIT_BOOT_SERVICES' not in log,'bad bundle exited boot services')
   else:
    require('M1 POST_EXIT_BOOT_SERVICES' in log,'did not exercise post-EBS mount')
    require('M4 BOOT ESP APPS PREFETCH READONLY FAT12 MOUNT PASS' not in log,'bad bundle mounted')
    require('M3 PERIODIC IRQ CLEANUP PASS' in log,'timer not disarmed')
   require('M3 DESKTOP READY' not in log and 'M3 LAUNCH' not in log,'bad bundle caused guest work')
   snap('refused.png');print('PASS bad/missing boot bundle rejected; no guest app')
   stat=[i['stats'] for i in rpc('query-blockstats') if i.get('device')=='bootdisk']
   require(len(stat)==1 and stat[0]['rd_operations']>0 and stat[0]['wr_operations']==0 and stat[0]['wr_bytes']==0,'disk not strictly observed read-only')
   rpc('quit');p.wait(timeout=10)
   require(hashlib.sha256(a.disk.read_bytes()).hexdigest()==original,'base disk changed')
   print('PASS zero block writes; whole raw disk byte-for-byte unchanged')
   exit(0)
  log=wait('M3 DESKTOP READY BITS.EXE',seconds=a.boot_timeout)
  for marker in ('M1 POST_EXIT_BOOT_SERVICES','M12 OWN TTBR0 PASS','M3 PERIODIC 20MS TIMER ARMED','M3 DESKTOP START AFTER OWN TTBR0','M4 BOOT DISK PREFETCH EXACT READ COMPLETE','M4 BOOT ESP APPS PREFETCH READONLY FAT12 MOUNT PASS AFTER OWN TTBR0','M23 NATIVE XHCI BOOT KEYBOARD READY','M3 SHELL SOURCE EXTERNAL'):
   require(marker in log,marker)
  wait('M3 DESKTOP IDLE IRQ DELTA=')
  time.sleep(1.0);require('M3 LAUNCH' not in serial(),'automatic launch')
  home=snap('01-home.png');require(pixel(home,18,64)==(24,58,133),'initial selection highlight')
  press('ret');wait('M3 RETURN BITS.EXE resources released');wait('M3 DESKTOP READY BITS.EXE',2)
  require('M3 EXIT BITS.EXE Exit 73' in serial(),'BITS exit');snap('02-bits.png')
  press('down');wait('M3 SELECT DECI.EXE');selected=snap('03-highlight.png')
  require(pixel(selected,18,90)==(24,58,133),'second highlight did not move')
  press('ret');wait('M3 RETURN DECI.EXE resources released');require('M3 EXIT DECI.EXE Exit 74' in serial(),'DECI exit')
  press('down');wait('M3 SELECT FILEPROB.EXE');press('ret');wait('M3 RETURN FILEPROB.EXE resources released')
  require('M3 EXIT FILEPROB.EXE Exit 42' in serial() and 'M3 FILEPROB RAM LOG VERIFIED' in serial(),'FILEPROB result')
  snap('04-file-return.png')
  press('down');wait('M3 SELECT GDITEST.EXE');press('ret');wait('M3 RETURN GDITEST.EXE resources released')
  require('M3 EXIT GDITEST.EXE Exit 37' in serial(),'GDITEST result');snap('05-gdi-return.png')
  press('down');wait('M3 SELECT MSGDEMO.EXE');press('ret');wait('M3 MSGDEMO REAL PAINT PASS')
  active=snap('06-guest-wait.png');require(pixel(active,176,112)==(51,34,17),'real guest-paint pixel missing')
  wait('M3 WHILE GETMESSAGE BLOCKED IRQ DELTA=')
  time.sleep(.5);require('M3 EXIT MSGDEMO' not in serial(),'guest exited without key')
  key('shift',True);wait('M3 KEY ROUTED TO GUEST');require('M3 EXIT MSGDEMO' not in serial(),'shift produced exit or char')
  press('a');key('shift',False);wait('M3 GUEST WM_CHAR HEX 41');wait('M3 RETURN MSGDEMO.EXE resources released')
  wait('M3 DESKTOP READY MSGDEMO.EXE');snap('07-message-return.png')
  press('ret');wait('M3 MSGDEMO REAL PAINT PASS',2);snap('08-reopened.png')
  press('esc');log=wait('M3 RETURN MSGDEMO.EXE resources released',2)
  wait('M3 DESKTOP READY MSGDEMO.EXE',2);snap('09-stopped-return.png')
  require(log.count('M3 LAUNCH ')==6 and log.count('M3 EXIT MSGDEMO.EXE Exit 77')==1,'reopen/stop lifetime mismatch')
  require('M3 ERROR' not in log and 'M3 DESKTOP INPUT ENDED' not in log,'unexpected failure')
  press('f10');log=wait('M3 DESKTOP SHUTDOWN PASS');snap('10-shutdown.png')
  require('M4 BOOT DISK SOURCE CLOSED (READONLY)' in log and 'M3 PERIODIC IRQ CLEANUP PASS' in log,'shutdown device cleanup')
  stat=[i['stats'] for i in rpc('query-blockstats') if i.get('device')=='bootdisk']
  require(len(stat)==1 and stat[0]['rd_operations']>0 and stat[0]['wr_operations']==0 and stat[0]['wr_bytes']==0,'disk reads and zero writes')
  (out/'diskstats.json').write_text(json.dumps({k:stat[0][k] for k in ('rd_operations','rd_bytes','wr_operations','wr_bytes')},indent=2))
  print(f'PASS cold GPT {a.transport} boot (no CD), EFI ESP prefetch: {stat[0]["rd_operations"]} guest read operations, zero writes')
  print(f'PASS GICv{a.gic_version}: periodic timer during idle desktop and blocked guest; safe F10 shutdown')
  print('PASS 5 original NE apps selected by real keys, 6 launches, 5 normal exits, reopen + Escape, 6 cleanup/returns')
  print('PASS actual QMP keyboard -> xHCI -> selection/launch vs guest Win16 callbacks; checked GOP selection highlight and original WM_PAINT pixel')
  rpc('quit');p.wait(timeout=10)
  require(hashlib.sha256(a.disk.read_bytes()).hexdigest()==original,'base disk changed')
  print('PASS whole virtual disk byte-for-byte unchanged after clean desktop shutdown')
 finally:
  if p.poll() is None:
   try:p.terminate();p.wait(timeout=5)
   except subprocess.TimeoutExpired:p.kill();p.wait()
