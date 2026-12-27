#!/usr/bin/env python3
"""Boot the M1 ISO through an optical drive and verify post-UEFI framebuffer and UART.
Requires qemu-system-aarch64, AAVMF/EDK2 firmware, Pillow; QMP, no desktop/network.
"""
import argparse,json,os,re,shutil,select,subprocess,tempfile,time
from pathlib import Path
from PIL import Image,ImageChops
ap=argparse.ArgumentParser()
ap.add_argument('--expect-ne-reject',action='store_true')
ap.add_argument('--expect-platform-reject',action='store_true',help='expected unsupported firmware linear framebuffer')
ap.add_argument('--input',choices=['shift','plain','unplug','missing'],default='shift')
ap.add_argument('--gpu',default='ramfb',choices=['virtio-gpu-pci','ramfb'])
ap.add_argument('--iso',type=Path,default=Path('out/inh-desk-arm64.iso'))
ap.add_argument('--out',type=Path,default=Path('evidence'))
ap.add_argument('--firmware',type=Path,default=Path(os.environ.get('AAVMF','/usr/share/AAVMF')))
ap.add_argument('--reference',type=Path,default=Path(__file__).resolve().with_name('guest-reference.ppm'),help='independently rendered 240x135 RGB surface')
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
   '-net','none','-display','none','-monitor','none',
   '-serial',f'file:{out}/serial.log','-qmp','stdio']
  if a.input!='missing':cmd+=['-device','qemu-xhci,id=ctl','-device','usb-kbd,id=hid,bus=ctl.0']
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
  # Require that the complete guest rendering or rejection is present, not merely
  # an early kernel splash. Wait for the final serial marker, then capture GOP.
  injected=False
  def key(name,down=True):
   rpc('input-send-event',{'events':[{'type':'key','data':{'down':down,'key':{'type':'qcode','data':name}}}]})
  deadline=time.monotonic()+45
  while time.monotonic()<deadline:
   serial=(out/'serial.log').read_bytes() if (out/'serial.log').exists() else b''
   if b'M1 requires a mapped linear framebuffer; no ExitBootServices performed.' in serial:
    if a.expect_platform_reject:
     req(b'M1 POST_EXIT_BOOT_SERVICES' not in serial and b'M2 GUEST START' not in serial,'unsupported GOP committed EBS or started guest')
     snap().save(out/'platform-reject.png')
     print('PASS unsupported linear framebuffer safely rejected before ExitBootServices; no guest started',flush=True)
     rpc('quit');proc.wait(timeout=10);return
    raise RuntimeError('unsupported firmware linear framebuffer; use ramfb or --expect-platform-reject')
   if b'M23 INPUT PLATFORM UNSUPPORTED BEFORE EBS' in serial:
    req(a.input=='missing' and b'M1 POST_EXIT_BOOT_SERVICES' not in serial,'unexpected platform rejection')
    print('PASS absent dedicated controller rejected before EBS / no DMA / no guest',flush=True)
    rpc('quit');proc.wait(timeout=10);return
   if not injected and b'M23 MSGDEMO GETMESSAGE WAITING FOR EXTERNAL USB KEY' in serial:
    req(b'M23 NATIVE XHCI BOOT KEYBOARD READY AFTER OWN TTBR0' in serial,'keyboard not armed')
    req(b'M23 GUEST WM_CHAR' not in serial and b'M2 HALTED' not in serial,'guest completed without input')
    preview=snap();preview.save(out/'waiting.png')
    with Image.open(a.reference) as ref:
     for y in range(12):
      for x in range(18):
       ink=ref.getpixel((181+3*x,45+3*y))
       for v in range(7):
        for u in range(7):req(preview.getpixel((250+7*x+u,340+7*y+v))==ink,'in-guest GDI preview pixel')
    print('PASS MSGDEMO visibly painted all 10584 scaled client pixels before any injected key; blocked in GetMessage',flush=True)
    if a.input=='unplug':rpc('device_del',{'id':'hid'})
    else:
     if a.input=='shift':
      key('shift');end=time.monotonic()+5
      s=(out/'serial.log').read_bytes()
      while b'M23 USB D E1 VK 10 MOD 02' not in s and time.monotonic()<end:
       time.sleep(.025);s=(out/'serial.log').read_bytes()
      req(b'M23 USB D E1 VK 10 MOD 02' in s and b'M23 GUEST WM_CHAR' not in s,'Shift alone produced text, or did not reach guest')
     key('a')
    injected=True
   if b'M2 HALTED (WFE)' in serial:break
   if proc.poll() is not None:raise RuntimeError('QEMU stopped before M2 completion')
   time.sleep(.10)
  if a.input=='unplug':
   req(b'M23 USB KEYBOARD DISCONNECTED' in serial and b'M2 GUEST CLEAN FAILURE' in serial and b'M23 GUEST WM_CHAR' not in serial,'unexpected character or fabricated success after detach')
   print('PASS unplug while waiting: no fake WM_CHAR/exit, guest cleaned up / kernel remained alive',flush=True)
   rpc('quit');proc.wait(timeout=10);return
  req(not a.expect_platform_reject,'expected unsupported framebuffer, but rejection not observed')
  desktop=snap();desktop.save(out/'kernel.png')
  req(desktop.size==(800,600),'unexpected GOP resolution')
  for marker in (b'M1 PRE_EXIT_BOOT_SERVICES',b'M1 POST_EXIT_BOOT_SERVICES',
   b'M1 PAGE_ALLOCATOR PASS',b'M1 EL=1',b'M12 PRE_SWITCH BRK_ERET PASS',
   b'M12 POST_SWITCH BRK_ERET PASS',b'M11 MASKED_TIMER PASS (NO IRQ)',
   b'M12 PRECOMMIT CRITICAL LEAF CHECK PASS',b'M12 COMMIT TTBR0 BEGIN',
   b'M12 TRANSLATION PASS',b'M12 GUARD VA0 FAULT PASS',b'M12 CODE WRITE FAULT PASS',
   b'M12 POST_SWITCH MEMORY PASS',b'M12 OWN TTBR0 PASS',b'M2 GUEST START AFTER OWN TTBR0',
   b'M2 FRAMEBUFFER OK',b'M2 HALTED (WFE)'):
   req(marker in serial,'missing serial marker '+repr(marker))
  before=re.search(rb'M12 OLD TCR=[0-9A-F]{16} MAIR=[0-9A-F]{16} TTBR0=([0-9A-F]{16}) SCTLR=[0-9A-F]{16}',serial)
  after=re.search(rb'M12 TTBR0 READBACK=([0-9A-F]{16})',serial)
  req(before and after and before[1]!=after[1],'TTBR0 did not change')
  req(serial.index(b'M12 OWN TTBR0 PASS')<serial.index(b'M2 GUEST START AFTER OWN TTBR0'),'guest began before MMU check')
  for y in (170,192,214,236):
   req(any(desktop.getpixel((x,j))==(101,239,155) for j in range(y,y+14) for x in range(30,550)),f'PASS text absent from row {y}')
  print(f'PASS active TTBR0 changed {before[1].decode()} -> {after[1].decode()}; own translation, guard, read-only and memory checks',flush=True)
  if a.expect_ne_reject:
   req(b'M21 APP LOAD REJECT: NE error / signature' in serial and b'M21 APP ROLLBACK PASS (NO EXECUTION)' in serial and b'M2 GUEST CLEAN FAILURE' in serial,'corrupt NE not rejected')
   req(b'M21 APP EXIT' not in serial and b'M21 APP LOAD PASS' not in serial and b'M2 GOP FRAMEBUFFER READBACK PASS' not in serial,'corrupt NE unexpectedly loaded')
   req(desktop.getpixel((245,375))==(17,42,50),'invalid NE displayed guest surface')
   req(any(desktop.getpixel((x,y))==(245,121,121) for y in range(266,280) for x in range(30,390)),'missing red failure text')
   print('PASS corrupt NE rejected before API calls, guest execution or window display; VM reset',flush=True)
  else:
   for marker in (b'M23 FAT LAUNCHER: MSGDEMO.EXE OPEN, ZERO PREBOUND WINDOWS/HWND PASS',
       b'USERMSG GUEST CREATED WINDOW, PAINTED PIXEL 332211, BLOCKED GETMESSAGE PASS',
       b'M23 NATIVE XHCI BOOT KEYBOARD READY AFTER OWN TTBR0',
       b'M23 MSGDEMO GETMESSAGE WAITING FOR EXTERNAL USB KEY',
       (b'M23 USB D 04 VK 41 MOD 02' if a.input=='shift' else b'M23 USB D 04 VK 41 MOD 00'),
       (b'M23 GUEST WM_CHAR HEX 41 EXIT 77 PASS' if a.input=='shift' else b'M23 GUEST WM_CHAR HEX 61 EXIT 77 PASS'),
       b'M23 XHCI -> WIN16 MESSAGE LOOP -> GUEST WM_CHAR, DESTROY, QUIT PASS',
       b'M23 FAT LAUNCHER: CLOSE, GUEST RESOURCES RELEASED PASS',b'M21 RAM FAT12 MOUNT AND FILES PASS (VOLATILE)',
       b'M21 APP EXIT 42 INSTRUCTIONS 71 SLICES 24 API CALLS 10',
       b'M21 FILE API RAM FAT LOG.TXT=ABCDWXYZIJKLMN PASS',
       b'M21 APP LOAD PASS: RAM FAT NE -> app runtime',
       b'M21 APP EXIT 37 INSTRUCTIONS 109 SLICES 37 API CALLS 18',
       b'M21 KERNEL VERSION AND RCDATA FIND/LOAD/LOCK/FREE PASS',
       b'M21 USER/GDI CALLS AND COMPOSITOR PIXELS PASS',
       b'M21 APP UNLOAD PASS',b'M2 GOP FRAMEBUFFER READBACK PASS'):
    req(marker in serial,'missing guest marker '+repr(marker))
   req(b'M2 CHECK FAIL' not in serial and b'M2 GUEST CLEAN FAILURE' not in serial,'guest failure marker')
   req(injected and b'TEST INPUT: SYNTHETIC' not in serial,'no genuine keyboard path')
   actual=desktop.crop((160,315,640,585))
   with Image.open(a.reference) as im:
    req(im.size==(240,135),'reference surface size')
    expected=im.convert('RGB').resize((480,270),Image.Resampling.NEAREST)
   req(ImageChops.difference(actual,expected).getbbox() is None,'embedded GOP guest pixels differ from independently executed host reference')
   print('PASS all 129600 scaled GOP pixels exactly match host runtime render (native USER/GDI calls)',flush=True)
   actual.save(out/'guest.png')
   req(desktop.getpixel((160+2*(181+3),315+2*(45+6)))==(0x33,0x22,0x11),'guest SetPixel missing from GOP snapshot')
   req(desktop.getpixel((160+2*(181+6),315+2*(45+3)))==(0,0,0),'guest rectangle border missing')
   req(desktop.getpixel((160+2*(181+9),315+2*(45+6)))==(255,255,255),'guest rectangle fill missing')
   print('PASS external QMP USB HID -> guest xHCI interrupt -> guest TranslateMessage -> WM_CHAR -> guest destroyed window and exited 77',flush=True)
  print('PASS native framebuffer after successful ExitBootServices + native MMU switch',flush=True)
  rpc('quit');proc.wait(timeout=10)
 finally:
  if proc and proc.poll() is None:
   proc.terminate()
   try:proc.wait(timeout=5)
   except subprocess.TimeoutExpired:proc.kill();proc.wait()
if __name__=='__main__':
 with tempfile.TemporaryDirectory(prefix='inh-desk-') as name:run(name)

