#!/usr/bin/env python3
"""Boot the M1 ISO through an optical drive and verify post-UEFI framebuffer and UART.
Requires qemu-system-aarch64, AAVMF/EDK2 firmware, Pillow; QMP, no desktop/network.
"""
import argparse,json,os,re,shutil,select,subprocess,tempfile,time
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--expect-unexpected',action='store_true')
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
  if a.expect_unexpected:
   deadline=time.monotonic()+90
   while time.monotonic()<deadline:
    serial=(out/'serial.log').read_bytes() if (out/'serial.log').exists() else b''
    m=re.search(rb'M11 UNEXPECTED EXCEPTION VECTOR=([0-9A-F]{16}) ESR=([0-9A-F]{16})',serial)
    if m:break
    time.sleep(.20)
   req(m and int(m[1],16)==4 and (int(m[2],16)&0xffff)==0x362 and int(m[2],16)>>26==0x3c,'negative test did not catch unarmed BRK')
   time.sleep(.5);serial=(out/'serial.log').read_bytes()
   req(b'M11 BRK_ERET PASS' not in serial and b'M11 NEGATIVE TEST unexpectedly resumed' not in serial and b'M11 FRAMEBUFFER OK' not in serial,'unexpected BRK was resumed')
   print('PASS unarmed BRK #0x362 caught by own EL1 vector; no ERET or normal kernel success after fatal',flush=True)
   rpc('quit');proc.wait(timeout=10);return
  desktop=waitfor(lambda im: im.getpixel((20,20))==(244,188,106) and im.getpixel((20,120))==(8,124,115) and any(im.getpixel((x,j))==(101,239,155) for j in range(380,394) for x in range(30,350)),'M1.1 kernel did not show all successful tests',90)
  desktop.save(out/'kernel.png')
  print('PASS native framebuffer after successful ExitBootServices',flush=True)
  deadline=time.monotonic()+3
  while time.monotonic()<deadline:
   serial=(out/'serial.log').read_bytes()
   if b'M11 HALTED (WFE)' in serial:break
   time.sleep(.05)
  for marker in (b'M1 PRE_EXIT_BOOT_SERVICES',b'M1 POST_EXIT_BOOT_SERVICES',b'M1 PAGE_ALLOCATOR PASS',b'M1 EL=1',b'M11 BRK_ERET PASS',b'M11 MASKED_TIMER PASS (NO IRQ)',b'M11 FRAMEBUFFER OK',b'M11 HALTED (WFE)'):
   req(marker in serial,'missing serial marker '+repr(marker))
  req(b'M11 UNEXPECTED EXCEPTION' not in serial,'unexpected vector')
  m=re.search(rb'M11 VBAR_EL1=([0-9A-F]{16}) SIZE=2048 SPSEL=1 DAIF=MASKED',serial);req(m and int(m[1],16)%2048==0,'VBAR alignment or register check')
  print('PASS EL1 own 2048-byte vector table, VBAR readback, SPSEL=1, DAIF masked',flush=True)
  m=re.search(rb'M11 BRK_ERET PASS ESR=([0-9A-F]{16}) ELR=([0-9A-F]{16}) SPSR=([0-9A-F]{16})',serial);req(m,'missing trap details')
  esr,elr,spsr=(int(v,16) for v in m.groups())
  req(esr>>26==0x3c and esr&0xffff==0x361 and esr&1<<25 and elr%4==0 and spsr&0xf==5 and spsr&0x3c0==0x3c0,'bad exception state')
  print(f'PASS BRK ESR={esr:#x} ELR={elr:#x} SPSR={spsr:#x}; ERET restored sampled GPRs + NZCV',flush=True)
  m=re.search(rb'M11 CNTFRQ_HZ=(\d+)',serial);req(m,'timer frequency missing');freq=int(m[1])
  spans=[(int(a),int(b)) for a,b in re.findall(rb'M11 TIMER TARGET_TICKS=(\d+) ELAPSED_TICKS=(\d+)',serial)]
  req(len(spans)==2 and spans[0][0]==freq//200 and spans[1][0]==freq//50 and all(t<=v<=freq for t,v in spans),'unexpected masked timer expiration')
  print(f'PASS virtual generic timer masked (NO IRQ), {freq} Hz; ticks {spans}',flush=True)
  for y in (286,320,350,380):
   req(any(desktop.getpixel((x,j))==(101,239,155) for j in range(y,y+14) for x in range(30,550)),f'PASS text absent from row {y}')
  print('PASS allocator, VBAR, BRK/ERET and masked timer on framebuffer + raw UART',flush=True)
  rpc('quit');proc.wait(timeout=10)
 finally:
  if proc and proc.poll() is None:
   proc.terminate()
   try:proc.wait(timeout=5)
   except subprocess.TimeoutExpired:proc.kill();proc.wait()
if __name__=='__main__':
 with tempfile.TemporaryDirectory(prefix='inh-desk-') as name:run(name)

