#!/usr/bin/env python3
"""Boot a synthetic disposable ARM64 UEFI optical VM, verify post-EBS hardware reads.
No real disk or input image is ever opened as a writable disk. No network."""
import argparse, hashlib,json,os,select,shutil,subprocess,tempfile,time
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('iso',type=Path);p.add_argument('out',type=Path)
p.add_argument('--firmware',type=Path,default=Path('/usr/share/AAVMF'))
p.add_argument('--scsi-boot',action='store_true',help='boot same ISO from a separate SCSI CD; AHCI CD still probed')
p.add_argument('--optical-only',action='store_true',help='no SATA HDD attached; require file launch on the SATA CD')
p.add_argument('--screen',action='store_true',help='save the live GOP framebuffer as PNG')
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
def digest(f):return hashlib.sha256(f.read_bytes()).hexdigest()
iso=a.iso.resolve();before=digest(iso)
with tempfile.TemporaryDirectory() as t:
    temp=Path(t);disk=temp/'fixture.raw';var=temp/'vars.fd'
    # offset dependence repeats per 256 sectors, so verify a separate last sector in guest
    disk.write_bytes(b''.join(bytes(((b*13+s*7+0x29)&255) for b in range(512)) for s in range(8192)))
    disk.chmod(0o444);disk_before=digest(disk);shutil.copyfile(a.firmware/'AAVMF_VARS.fd',var)
    cmd=[os.getenv('QEMU','qemu-system-aarch64'),'-machine','virt,accel=tcg','-cpu','cortex-a72','-m','256','-nodefaults',
        '-drive',f'if=pflash,unit=0,format=raw,readonly=on,file={a.firmware}/AAVMF_CODE.fd',
        '-drive',f'if=pflash,unit=1,format=raw,file={var}',
        '-device','ich9-ahci,id=ahci',
        '-drive',f'if=none,id=cd,format=raw,media=cdrom,readonly=on,file={iso}',
        '-device','ide-cd,drive=cd,bus=ahci.0'+('' if a.scsi_boot else ',bootindex=1'),
        '-drive',f'if=none,id=hd,format=raw,snapshot=on,file={disk}',
        '-device','ide-hd,drive=hd,bus=ahci.1',
        '-device','ramfb','-net','none','-display','none','-monitor','none','-serial',f'file:{temp}/serial.log','-qmp','stdio']
    if a.optical_only:
        idx=next(i for i,v in enumerate(cmd) if 'id=hd,format=raw' in v)-1
        del cmd[idx:idx+4]
    if a.scsi_boot:cmd+=['-device','virtio-scsi-pci,id=scsi','-drive',f'if=none,id=boot,format=raw,media=cdrom,readonly=on,file={iso}','-device','scsi-cd,drive=boot,bootindex=1']
    if os.getenv('QEMU_DATA_DIR'):cmd[1:1]=['-L',os.environ['QEMU_DATA_DIR']]
    with open(a.out/'qemu.log','w') as err:
        proc=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=err,bufsize=0)
        def receive():
            if not select.select([proc.stdout],[],[],8)[0]:raise RuntimeError('QMP response timeout')
            x=proc.stdout.readline()
            if not x:raise RuntimeError('QEMU stopped: '+(a.out/'qemu.log').read_text()[-1500:])
            return json.loads(x)
        def rpc(c,arguments=None):
            proc.stdin.write((json.dumps({'execute':c,'arguments':arguments or {}})+'\n').encode())
            while True:
                x=receive()
                if 'error' in x:raise RuntimeError(x)
                if 'return' in x:return x['return']
        try:
            assert 'QMP' in receive();rpc('qmp_capabilities');deadline=time.monotonic()+65;serial=b''
            while time.monotonic()<deadline:
                if proc.poll() is not None:raise RuntimeError('QEMU exited early: '+(a.out/'qemu.log').read_text()[-1500:])
                try:serial=(temp/'serial.log').read_bytes()
                except FileNotFoundError:pass
                if b'AHCI OPTICAL GUEST PASS' in serial or b'AHCI FAIL' in serial:break
                time.sleep(.08)
            (a.out/'serial.log').write_bytes(serial)
            stats={x['device']:{k:x['stats'][k] for k in ('rd_bytes','rd_operations','wr_bytes','wr_operations')} for x in rpc('query-blockstats') if x.get('device') in ('hd','cd')}
            (a.out/'blockstats.json').write_text(json.dumps(stats,indent=2)+'\n')
            if a.screen:
                from PIL import Image
                ppm=temp/'frame.ppm';rpc('screendump',{'filename':str(ppm)})
                with Image.open(ppm) as im:im.convert('RGB').save(a.out/'optical-result.png')
            rpc('quit');proc.wait(timeout=10)
        finally:
            if proc.poll() is None:proc.kill();proc.wait()
    assert digest(iso)==before and digest(disk)==disk_before,'immutable backing checksum changed'
    assert set(stats)==({'cd'} if a.optical_only else {'hd','cd'}) and all(x['wr_operations']==x['wr_bytes']==0 for x in stats.values()),stats
    assert b'AHCI POST EXIT BOOT SERVICES' in serial and b'AHCI OPTICAL GUEST PASS' in serial,repr(serial[-2100:])
    if a.optical_only:
        assert b'SATA CD -> ISO9660 -> /APPS/PROBE.EXE PASS' in serial and b'GetVersion PASS; 6 x86 instructions; exit 0' in serial
    print('PASS ARM64 UEFI '+('SCSI' if a.scsi_boot else 'AHCI')+' optical boot; '+('post-EBS optical-only SATA CD /APPS/PROBE.EXE' if a.optical_only else 'post-EBS AHCI ATA + ATAPI full byte checks'))
    print(('PASS immutable CD unchanged: ' + before) if a.optical_only else f'PASS read-only images unchanged: HD {disk_before}, ISO {before}')
    print(f'PASS zero write requests/bytes on all attached SATA media: {stats}')
