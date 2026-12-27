#!/usr/bin/env python3
"""Read-only identification and two independent UEFI native persistence boots.
Only freshly generated disposable regular files, never any supplied disk path."""
from pathlib import Path
import tempfile,hashlib,subprocess,os,time,select,json,shutil
import argparse
p=argparse.ArgumentParser()
p.add_argument('--vmdk',action='store_true',help='test read-only probe using a synthetic flat VMDK descriptor');p.add_argument('probe',type=Path);p.add_argument('write_test',type=Path);p.add_argument('evidence',type=Path)
a=p.parse_args();ROOT=Path(__file__).resolve().parents[1]
OUT=a.evidence.resolve();OUT.mkdir(exist_ok=True,parents=True)
Q=os.environ.get('QEMU','qemu-system-aarch64');FW=Path(os.environ['AAVMF'])
UUID='39332438-2dc0-4e49-8727-df53123eabc1';SERIAL='INHPST393324382DC04E'
def sha(b):return hashlib.sha256(b).hexdigest()
def need(x,msg):
    if not x:raise RuntimeError(msg)
def run(t,mode,disk,name,iso,serial=SERIAL):
    disk=disk.resolve();need(disk.parent==t and disk.is_file() and not disk.is_symlink(),'fixture only')
    before=disk.read_bytes();backing=disk;fmt='raw'
    if a.vmdk and mode=='probe':
        backing=t/'marked.vmdk';fmt='vmdk'
        backing.write_text(f'# Disk DescriptorFile\nversion=1\nCID=fffffffe\nparentCID=ffffffff\ncreateType="monolithicFlat"\n\nRW 2048 FLAT "{disk.name}" 0\n\nddb.adapterType = "ide"\nddb.geometry.cylinders = "2"\nddb.geometry.heads = "32"\nddb.geometry.sectors = "32"\n')
    var=t/(name+'.vars.fd');shutil.copyfile(FW/'AAVMF_VARS.fd',var)
    iso=iso.resolve();iso_hash=sha(iso.read_bytes())
    lpath=OUT/(name+'.serial.log');lpath.write_bytes(b'')
    cmd=[Q,'-M','virt,accel=tcg,gic-version=3,secure=off','-cpu','cortex-a72','-m','256','-nodefaults','-display','none','-monitor','none','-net','none',
         '-drive',f'if=pflash,unit=0,format=raw,readonly=on,file={FW}/AAVMF_CODE.fd',
         '-drive',f'if=pflash,unit=1,format=raw,file={var}',
         '-device','virtio-scsi-pci,id=scsi,addr=2',
         '-drive',f'if=none,id=cd,format=raw,media=cdrom,readonly=on,file={iso}','-device','scsi-cd,drive=cd,bootindex=1',
         '-device','ich9-ahci,id=sata,addr=3',
         '-drive',f'if=none,id=satacd,format=raw,media=cdrom,readonly=on,file={iso}','-device','ide-cd,drive=satacd,bus=sata.0',
         '-device','qemu-xhci,id=ctl,addr=4','-device','usb-kbd,id=hid,bus=ctl.0','-device','ramfb']
    if mode!='probe':cmd+=['-device','ich9-ahci,id=persist,addr=6']
    bus='sata.1' if mode=='probe' else 'persist.0'
    snapshot=',snapshot=on' if fmt=='vmdk' else ''
    cmd+=['-drive',f'if=none,id=disk,file={backing},format={fmt},cache=writeback{snapshot}',
          '-device',f'ide-hd,drive=disk,bus={bus},model=INH-DESK-PERSIST,serial={serial},werror=report',
          '-serial',f'file:{lpath}','-qmp','stdio']
    if os.getenv('QEMU_DATA_DIR'):cmd[1:1]=['-L',os.environ['QEMU_DATA_DIR']]
    with (OUT/(name+'.qemu.log')).open('wb') as l:
        proc=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=l,bufsize=0)
        def recv():
            need(select.select([proc.stdout],[],[],8)[0],"QMP timeout")
            return json.loads(proc.stdout.readline())
        def rpc(c,args=None):
            proc.stdin.write((json.dumps({'execute':c,'arguments':args or {}})+'\n').encode())
            while True:
                x=recv()
                if 'error'in x:raise RuntimeError(x)
                if 'return' in x:return x['return']
        try:
            need('QMP' in recv(),'greeting');rpc('qmp_capabilities')
            end=time.monotonic()+70
            while time.monotonic()<end:
                text=lpath.read_text(errors='replace')
                if 'M4 READ ONLY PROBE COMPLETE' in text or 'M4 PERSIST TEST COMPLETE' in text or 'M4 PERSIST TEST FAILED' in text:break
                need(proc.poll() is None,text);time.sleep(.15)
            need('M12 OWN TTBR0 PASS' in text,text)
            marker={'probe':'M4 SATA READ ONLY MARKER PROBE PASS; NO WRITES',
                    'first':'M4 PERSIST FIRST BOOT FILEPROB EXIT42 COMMIT PASS',
                    'second':'M4 PERSIST SECOND BOOT LOG.TXT MATCH PASS',
                    'wrong':'M4 PERSIST GUARDED OPEN REFUSED'}[mode]
            need(marker in text,name+' failure '+text)
            if mode=='probe':
                need('MODEL: INH-DESK-PERSIST' in text and 'SERIAL: '+SERIAL in text,'missing IDENTIFY')
                from PIL import Image
                ppm=t/'screen.ppm';rpc('screendump',{'filename':str(ppm)})
                with Image.open(ppm) as im:im.convert('RGB').save(OUT/(name+'.png'))
            c=[s['stats'] for s in rpc('query-blockstats') if s.get('device')=='disk'];need(len(c)==1,'missing disk stats')
            stat={k:c[0][k] for k in ('rd_operations','rd_bytes','wr_operations','wr_bytes','flush_operations')}
            (OUT/(name+'.json')).write_text(json.dumps(stat,indent=2)+'\n')
            rpc('quit');proc.wait(timeout=10)
        finally:
            if proc.poll() is None:proc.kill();proc.wait()
    after=disk.read_bytes();need(iso_hash==sha(iso.read_bytes()),'ISO changed')
    if mode=='first':
        need(stat['wr_operations']==258 and stat['wr_bytes']==132096 and stat['flush_operations']==3,stat)
        changed=[i for i in range(2048) if before[i*512:(i+1)*512]!=after[i*512:(i+1)*512]]
        need(changed and all(258<=i<=514 for i in changed),changed)
        (OUT/'changed-sectors.json').write_text(json.dumps(changed)+'\n')
    else:need(stat['wr_operations']==stat['wr_bytes']==0 and before==after,stat)
    print(f'PASS {name}: {stat}; sha256 {sha(before)} -> {sha(after)}',flush=True)
with tempfile.TemporaryDirectory(prefix='inh-m4-sata-disposable-') as tmp:
    t=Path(tmp).resolve()
    def create(path,uuid=UUID):subprocess.run(['python3',str(ROOT/'modules/persist/make_disk.py'),str(path),'--uuid',uuid],check=True)
    disk=t/'only-synthetic.img';create(disk)
    run(t,'probe',disk,'ident-only-vmdk' if a.vmdk else 'ident-only',a.probe)
    if a.vmdk:raise SystemExit(0)
    run(t,'first',disk,'first-boot',a.write_test);run(t,'second',disk,'second-boot',a.write_test)
    wrong=t/'bad-uuid.img';create(wrong,'7dfc59e3-be69-48ff-9e09-9daec0ed6256')
    run(t,'wrong',wrong,'wrong-uuid',a.write_test)
