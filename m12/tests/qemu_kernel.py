#!/usr/bin/env python3
"""Boot the M1 ISO through an optical drive and verify post-UEFI framebuffer and UART.
Requires qemu-system-aarch64, AAVMF/EDK2 firmware, Pillow; QMP, no desktop/network.
"""
import argparse,json,os,re,shutil,select,subprocess,tempfile,time
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--expect-reject',type=int,choices=[5,10])
ap.add_argument('--gpu',default='ramfb',choices=['virtio-gpu-pci','ramfb'])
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
  desktop=waitfor(lambda im: im.getpixel((20,20))==(244,188,106) and im.getpixel((20,120))==(8,124,115) and any(im.getpixel((x,j)) in ((101,239,155),(245,121,121)) for j in range(379,393) for x in range(30,350)),'M1.2 kernel did not show final tests',90)
  desktop.save(out/'kernel.png')
  deadline=time.monotonic()+3
  while time.monotonic()<deadline:
   serial=(out/'serial.log').read_bytes()
   if b'M12 HALTED (WFE)' in serial:break
   time.sleep(.05)
  for marker in (b'M1 PRE_EXIT_BOOT_SERVICES',b'M1 POST_EXIT_BOOT_SERVICES',b'M1 PAGE_ALLOCATOR PASS',b'M1 EL=1',b'M12 PRE_SWITCH BRK_ERET PASS',b'M12 POST_SWITCH BRK_ERET PASS',b'M11 MASKED_TIMER PASS (NO IRQ)',b'M12 FRAMEBUFFER OK',b'M12 HALTED (WFE)'):
   req(marker in serial,'missing serial marker '+repr(marker))
  if a.expect_reject:
   req(('M12 PREPARE REJECT REASON=%016X'%a.expect_reject).encode() in serial and b'M12 TTBR0 UNCHANGED' in serial,'invalid table proposal not safely rejected')
   req(b'M12 COMMIT TTBR0 BEGIN' not in serial and b'M12 OWN TTBR0 PASS' not in serial,'negative test unexpectedly installed TTBR0')
   print('PASS invalid proposal rejected before TTBR0 commit; TTBR unchanged; BRK and timer remain working',flush=True)
  else:
   for marker in (b'M12 PRECOMMIT CRITICAL LEAF CHECK PASS',b'M12 COMMIT TTBR0 BEGIN',b'M12 TRANSLATION PASS',b'M12 GUARD VA0 FAULT PASS',b'M12 CODE WRITE FAULT PASS',b'M12 POST_SWITCH MEMORY PASS',b'M12 OWN TTBR0 PASS'):
    req(marker in serial,'missing serial marker '+repr(marker))
   before=re.search(rb'M12 OLD TCR=[0-9A-F]{16} MAIR=[0-9A-F]{16} TTBR0=([0-9A-F]{16}) SCTLR=[0-9A-F]{16}',serial)
   after=re.search(rb'M12 TTBR0 READBACK=([0-9A-F]{16})',serial)
   req(before and after and before[1]!=after[1],'TTBR0 did not change')
   print(f'PASS active TTBR0 changed {before[1].decode()} -> {after[1].decode()}; own translation, guard, read-only and memory checks',flush=True)
   for y in (267,295,323,351,379):
    req(any(desktop.getpixel((x,j))==(101,239,155) for j in range(y,y+14) for x in range(30,550)),f'PASS text absent from row {y}')
   print('PASS allocator, pre/post BRK, masked timer, own MMU on real framebuffer + independent UART',flush=True)
  print('PASS native framebuffer after successful ExitBootServices',flush=True)
  rpc('quit');proc.wait(timeout=10)
 finally:
  if proc and proc.poll() is None:
   proc.terminate()
   try:proc.wait(timeout=5)
   except subprocess.TimeoutExpired:proc.kill();proc.wait()
if __name__=='__main__':
 with tempfile.TemporaryDirectory(prefix='inh-desk-') as name:run(name)

