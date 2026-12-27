#!/usr/bin/env python3
"""Boot the released ISO via emulated optical drive, no -kernel/-bios payload shortcut.
Requires qemu-system-aarch64, AAVMF/EDK2 firmware, Pillow; QMP, no desktop/network.
"""
import argparse,json,os,shutil,select,subprocess,tempfile,time
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--gpu',default='virtio-gpu-pci',choices=['virtio-gpu-pci','ramfb'])
ap.add_argument('--iso',type=Path,default=Path('out/inh-desk-arm64.iso'))
ap.add_argument('--out',type=Path,default=Path('evidence'))
ap.add_argument('--firmware',type=Path,default=Path(os.environ.get('AAVMF','/usr/share/AAVMF')))
a=ap.parse_args();out=a.out.resolve();out.mkdir(exist_ok=True,parents=True)
q=os.getenv('QEMU','qemu-system-aarch64')
def req(v,m):
 if not v:raise RuntimeError(m)
def run(t):
 proc=None
 try:
  temp=Path(t); code=a.firmware/'AAVMF_CODE.fd'; var=temp/'vars.fd'
  shutil.copyfile(a.firmware/'AAVMF_VARS.fd',var)
  cmd=[q,'-machine','virt,accel=tcg','-cpu','cortex-a72','-m','256','-nodefaults',
   '-drive',f'if=pflash,unit=0,format=raw,readonly=on,file={code}',
   '-drive',f'if=pflash,unit=1,format=raw,file={var}',
   '-device','virtio-scsi-pci,id=scsi','-drive',f'if=none,id=cd,format=raw,media=cdrom,readonly=on,file={a.iso.resolve()}',
   '-device','scsi-cd,drive=cd,bootindex=1','-device',a.gpu,
   '-device','qemu-xhci','-device','usb-kbd','-net','none','-display','none','-monitor','none',
   '-serial',f'file:{out}/serial.log','-qmp','stdio']
  if os.getenv('QEMU_DATA_DIR'):cmd[1:1]=['-L',os.environ['QEMU_DATA_DIR']]
  with open(out/'qemu.log','w') as err:
   proc=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=err,bufsize=0)
  def receive():
   if not select.select([proc.stdout],[],[],12)[0]:raise RuntimeError('QMP response timed out')
   line=proc.stdout.readline()
   if not line:raise RuntimeError('QEMU stopped: '+(out/'qemu.log').read_text()[-1200:])
   return json.loads(line)
  req('QMP' in receive(),'QMP greeting')
  def rpc(command,args=None):
   proc.stdin.write((json.dumps({'execute':command,'arguments':args or {}})+'\n').encode())
   while True:
    resp=receive()
    if 'error' in resp:raise RuntimeError(resp['error'])
    if 'return' in resp:return resp['return']
  rpc('qmp_capabilities')
  def snap():
   path=temp/'screen.ppm';rpc('screendump',{'filename':str(path)})
   with Image.open(path) as im:return im.convert('RGB')
  def pulse(*keys):
   for name in keys:
    rpc('send-key',{'keys':[{'type':'qcode','data':name}],'hold-time':75});time.sleep(.26)
  def waitfor(fn,message,seconds=6):
   until=time.monotonic()+seconds
   while time.monotonic()<until:
    image=snap()
    if image.size==(800,600) and fn(image):return image
    time.sleep(.20)
   image.save(out/'failed.png');raise RuntimeError(message)
  teal=(8,124,115);ink=(21,46,53);gold=(244,188,106)
  def focus(i):return lambda im: im.getpixel((32,227+i*45))==teal
  def menu(im):return im.getpixel((251,201))==teal
  def confirm(im):return im.getpixel((238,325))==teal
  def diff(a,b,region):
   return ImageChops.difference(a.crop(region),b.crop(region)).getbbox() is not None
  sys=waitfor(lambda im: focus(0)(im) and im.getpixel((25,12))==gold and im.getpixel((300,570))==ink,'ISO boot did not reach the native desktop',90)
  sys.save(out/'desktop.png');print('PASS optical boot -> 800x600 graphical desktop / System info',flush=True)
  pulse('tab');blank=waitfor(focus(1),'Tab did not focus Notes');pulse('a','b','c')
  typed=waitfor(lambda im: diff(blank,im,(249,313,302,340)),'Notes did not render text')
  pulse('backspace','backspace','backspace');clear=waitfor(lambda im: not diff(blank,im,(249,313,302,340)),'Backspace did not restore blank note')
  print('PASS Tab -> Notes; 3 ASCII keys changed glyph area, 3 Backspaces restored it',flush=True)
  pulse('tab');zero=waitfor(focus(2),'Tab did not focus Tally');pulse('up');one=waitfor(lambda im: diff(zero,im,(249,328,420,394)),'Up did not increment')
  pulse('down');waitfor(lambda im:not diff(zero,im,(249,328,420,394)),'Down did not decrement')
  pulse('up','up','0');waitfor(lambda im:not diff(zero,im,(249,328,420,394)),'0 did not reset')
  print('PASS Tally Up/Down and reset restored the counter',flush=True)
  pulse('esc');opened=waitfor(lambda im: im.getpixel((250,266))==teal,'Esc did not open menu at current window');opened.save(out/'menu.png')
  pulse('up','ret');waitfor(focus(1),'menu arrows/Enter did not switch to Notes')
  pulse('esc','4');ask=waitfor(confirm,'firmware return did not request confirmation')
  pulse('esc');waitfor(lambda im:focus(1)(im) and not confirm(im),'cancel did not return to Notes')
  pulse('esc','5');waitfor(confirm,'restart did not request confirmation');pulse('esc')
  print('PASS menu arrows/Enter, confirmation and cancel on return/restart',flush=True)
  # A confirmed return is also observable through EFI console text on the serial port.
  pulse('esc','4','ret')
  end=time.monotonic()+8
  while time.monotonic()<end:
   if b'inh Desk: returned to firmware.' in (out/'serial.log').read_bytes():break
   time.sleep(.2)
  else:raise RuntimeError('confirmed return was not logged by the firmware console')
  print('PASS confirmed exit -> firmware; observed serial marker',flush=True)
  rpc('quit');proc.wait(timeout=10)
 finally:
  if proc and proc.poll() is None:
   proc.terminate()
   try:proc.wait(timeout=5)
   except subprocess.TimeoutExpired:proc.kill();proc.wait()
if __name__=='__main__':
 with tempfile.TemporaryDirectory(prefix='inh-desk-') as name:run(name)

