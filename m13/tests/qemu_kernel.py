#!/usr/bin/env python3
"""Boot the M1 ISO through an optical drive and verify post-UEFI framebuffer and UART.
Requires qemu-system-aarch64, AAVMF/EDK2 firmware, Pillow; QMP, no desktop/network.
"""
import argparse,json,os,re,shutil,select,subprocess,tempfile,time
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--expect-skip',type=int,choices=[3,5])
ap.add_argument('--expect-timeout',action='store_true')
ap.add_argument('--gic-version',type=int,choices=[2,3],default=2)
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
  cmd=[q,'-machine',f'virt,accel=tcg,gic-version={a.gic_version},secure=off','-cpu','cortex-a72','-m','256','-nodefaults',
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
  desktop=waitfor(lambda im: im.getpixel((20,20))==(244,188,106) and im.getpixel((20,120))==(8,124,115) and any(im.getpixel((x,j)) in ((101,239,155),(245,121,121)) for j in range(388,402) for x in range(322,400)),'M1.3 kernel did not show final tests',90)
  desktop.save(out/'kernel.png')
  deadline=time.monotonic()+3
  while time.monotonic()<deadline:
   serial=(out/'serial.log').read_bytes()
   if b'M13 HALTED (WFE)' in serial:break
   time.sleep(.05)
  for marker in (b'M1 PRE_EXIT_BOOT_SERVICES',b'M1 POST_EXIT_BOOT_SERVICES',b'M1 PAGE_ALLOCATOR PASS',b'M1 EL=1',b'M12 PRE_SWITCH BRK_ERET PASS',b'M12 POST_SWITCH BRK_ERET PASS',b'M12 OWN TTBR0 PASS',b'M12 GUARD VA0 FAULT PASS',b'M12 CODE WRITE FAULT PASS',b'M11 MASKED_TIMER PASS (NO IRQ)',b'M13 FRAMEBUFFER OK',b'M13 HALTED (WFE)'):
   req(marker in serial,'missing serial marker '+repr(marker))
  if a.expect_skip:
   req(('M13 GIC NOT SUPPORTED REASON=%016X'%a.expect_skip).encode() in serial,'unsupported GIC/plausibility config not safely skipped')
   req(b'M13 GICD_PIDR2_ARCH' not in serial and b'M13 IRQ COUNT=' not in serial and b'M13 REAL IRQ PASS' not in serial,'unsupported GIC unexpectedly accessed/programmed')
   print('PASS unsupported ACPI GIC/GTDT configuration skipped before touching GIC; own MMU/BRK and masked timer remain working',flush=True)
  elif a.expect_timeout:
   for mark in (b'M13 IRQ WAIT TIMEOUT (NO DELIVERY)',b'M13 IRQ DISARM STATE PASS',b'M13 IRQ COUNT=0',b'M13 REAL IRQ FAIL'):
    req(mark in serial,'missing bounded timeout/disarm marker '+repr(mark))
   req(b'M13 REAL IRQ PASS' not in serial and b'M13 UNEXPECTED IRQ' not in serial,'timeout incorrectly reported delivery')
   print('PASS masked timer never delivered IRQ; bounded timeout then timer/controller disarmed, normal diagnostic halt',flush=True)
  else:
   req(serial.count(b'M13 IRQ DISARM STATE PASS')==2,'missing controller disarm readback')
   req(b'M13 REAL IRQ PASS COUNT=2' in serial and b'M13 POST_IRQ BRK_ERET PASS' in serial and b'M13 UNEXPECTED IRQ' not in serial and b'M11 UNEXPECTED EXCEPTION' not in serial,'actual IRQ test did not pass')
   gic=re.search(rb'M13 ACPI GIC_VERSION=([0-9A-F]{16}) CPU_COUNT=([0-9A-F]{16}) GICD=([0-9A-F]{16}) GICC=([0-9A-F]{16}) PPI=([0-9A-F]{16}) GTDT_FLAGS=([0-9A-F]{16})',serial)
   req(gic,'ACPI GIC discovery missing')
   version,cpus,d,c,ppi,flags=(int(v,16) for v in gic.groups());req(version==2 and cpus==1 and d!=c and 16<=ppi<=31 and not flags&1,'unexpected ACPI GICv2/PPI')
   irqs=re.findall(rb'M13 IRQ COUNT=(\d+) IAR=([0-9A-F]{16}) EOI_ACTIVE_BEFORE=([0-9A-F]{16}) EOI_ACTIVE_AFTER=([0-9A-F]{16}) CNTV_CTL=([0-9A-F]{16}) TARGET=(\d+) ELAPSED=(\d+)',serial)
   req(len(irqs)==2,'expected two distinct IRQs')
   for i,(count,ack,before,after,ctl,target,elapsed) in enumerate(irqs):
    req(int(count)==i+1 and int(ack,16)&0x3ff==ppi and int(before,16)==1 and int(after,16)==0 and int(ctl,16)&7==5 and int(elapsed)>=int(target),'actual IRQ acknowledgement/deactivation check')
   print(f'PASS ACPI MADT GICv2 D={d:#x} C={c:#x}; GTDT PPI={ppi}; two actual timer IRQs IAR/EOI active->inactive',flush=True)
   print('PASS real IRQ returned via ERET; timer/controller disarmed; BRK after IRQ succeeded',flush=True)
   for y in (192,220,248,276,304,388):
    req(any(desktop.getpixel((x,j))==(101,239,155) for j in range(y,y+14) for x in range(322,400)),f'PASS text absent from row {y}')
  print('PASS own TTBR0/guard/RO, BRK and framebuffer after ExitBootServices',flush=True)
  rpc('quit');proc.wait(timeout=10)
 finally:
  if proc and proc.poll() is None:
   proc.terminate()
   try:proc.wait(timeout=5)
   except subprocess.TimeoutExpired:proc.kill();proc.wait()
if __name__=='__main__':
 with tempfile.TemporaryDirectory(prefix='inh-desk-') as name:run(name)

