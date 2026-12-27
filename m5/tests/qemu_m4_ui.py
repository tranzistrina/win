#!/usr/bin/env python3
"""Boot M3 optical media, test with actual QEMU xHCI keyboard input."""
import argparse,json,os,select,shutil,subprocess,tempfile,time
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--gic-version',type=int,choices=[2,3],default=3)
ap.add_argument('--iso',type=Path,default=Path('out/inh-desk-arm64.iso'))
ap.add_argument('--firmware',type=Path,default=Path(os.environ.get('AAVMF','/usr/share/AAVMF')))
ap.add_argument('--out',type=Path,default=Path('evidence/desktop'))
a=ap.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
def require(cond,why):
 if not cond: raise RuntimeError(why)
with tempfile.TemporaryDirectory(prefix='inh-m3-') as name, open(out/'qemu.log','w') as err:
 t=Path(name);var=t/'vars.fd';shutil.copyfile(a.firmware/'AAVMF_VARS.fd',var)
 cmd=[os.getenv('QEMU','qemu-system-aarch64'),'-machine',f'virt,accel=tcg,gic-version={a.gic_version},secure=off','-cpu','cortex-a72','-m','256','-nodefaults',
   '-drive',f'if=pflash,unit=0,format=raw,readonly=on,file={a.firmware/"AAVMF_CODE.fd"}',
   '-drive',f'if=pflash,unit=1,format=raw,file={var}',
   '-device','virtio-scsi-pci,id=scsi','-drive',f'if=none,id=cd,format=raw,media=cdrom,readonly=on,file={a.iso.resolve()}',
   '-device','scsi-cd,drive=cd,bootindex=1','-device','ich9-ahci,id=sata','-drive',f'if=none,id=satacd,format=raw,media=cdrom,readonly=on,file={a.iso.resolve()}','-device','ide-cd,drive=satacd,bus=sata.0','-device','ramfb','-device','qemu-xhci,id=ctl','-device','usb-kbd,id=hid,bus=ctl.0',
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
  wait('M3 DESKTOP IDLE IRQ DELTA=')
  require('M3 LAUNCH' not in serial(),'auto launch')
  snap('01-catalog.png')
  press('end');wait('M3 SELECT WIN16APP.EXE')
  press('ret');wait('M3 GUEST WAIT WIN16APP.EXE');snap('02-upstream-window.png')
  press('f2');snap('03-upstream-menu.png');press('down');press('ret')
  wait('M4 DIALOG ACTIVE About');im=snap('04-about.png')
  # Actual distinct title-bar, icon and text from resource dialog.
  require(pixel(im,37,44)==(16,46,111),'dialog native title bar')
  colors={pixel(im,x,y) for x in range(53,85) for y in range(72,104)}
  require(len(colors)>=3,'resource icon not rendered')
  press('ret');wait('M4 DIALOG CLOSED');snap('05-about-closed.png')
  key('alt',True);press('a');key('alt',False)
  wait('M4 DIALOG ACTIVE About',2);snap('06-accelerator-about.png')
  press('esc');wait('M4 DIALOG CLOSED',2)
  press('f2');press('ret')
  wait('M3 EXIT WIN16APP.EXE Exit 0');wait('M3 RETURN WIN16APP.EXE resources released')
  press('up');wait('M3 SELECT NOTES.EXE');press('ret');wait('M3 GUEST WAIT NOTES.EXE')
  press('a');press('b');press('backspace');press('c');snap('07-notes-edit.png')
  press('f2');snap('08-notes-menu.png');press('ret')
  press('f2');press('down');press('ret');wait('M4 NOTES SAVED HEX 6163')
  wait('M3 RETURN NOTES.EXE resources released');snap('09-notes-return.png')
  press('f10');log=wait('M3 DESKTOP SHUTDOWN PASS');snap('10-shutdown.png')
  require(log.count('M4 DIALOG ACTIVE About')==2 and log.count('M4 DIALOG CLOSED')==2,'modal lifetime')
  require('M3 ERROR' not in log and 'M3 SATA PORT QUIESCED PASS' in log and 'M3 PERIODIC IRQ CLEANUP PASS' in log,'device shutdown')
  stat=[i['stats'] for i in rpc('query-blockstats') if i.get('device')=='satacd']
  require(len(stat)==1 and stat[0]['rd_operations']>0 and stat[0]['wr_operations']==0,'SATA reads and zero writes')
  print('PASS unchanged external compiled Win16App: actual window, resource menu, About dialog icon/text/buttons, Alt+A, modal dismissal, exit')
  print('PASS original Notes editor: typed ab, Backspace,c; resource-menu Save wrote ac, clean exit.')
  print('PASS ARM64 optical boot with native AHCI, GIC, xHCI. F10 device shutdown.')
  rpc('quit');p.wait(timeout=10)
 finally:
  if p.poll() is None:
   try:p.terminate();p.wait(timeout=5)
   except subprocess.TimeoutExpired:p.kill();p.wait()
