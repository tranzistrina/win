#!/usr/bin/env python3
"""Boot M4 Notes + upstream Win16 desktop with a fresh dedicated test HBA/disk.
Actual QMP->xHCI keyboard, native optical NE loading and native SATA writes.
Never accept a supplied disk path; all data disks here are temporary files."""
from pathlib import Path
import tempfile,hashlib,subprocess,os,time,select,json,shutil,argparse
p=argparse.ArgumentParser()
p.add_argument('iso',type=Path);p.add_argument('evidence',type=Path)
p.add_argument('--boot-disk',action='store_true');p.add_argument('--safe',action='store_true');p.add_argument('--external',action='store_true');p.add_argument('--safe-with-disk',action='store_true',help='safe public image must ignore even fresh matching synthetic disk')
a=p.parse_args();ROOT=Path(__file__).resolve().parents[1]
OUT=a.evidence.resolve();OUT.mkdir(exist_ok=True,parents=True)
Q=os.environ.get('QEMU','qemu-system-aarch64');FW=Path(os.environ['AAVMF'])
UUID='39332438-2dc0-4e49-8727-df53123eabc1';SERIAL='INHPST393324382DC04E'
def need(x,msg):
    if not x:raise RuntimeError(msg)
def run(t,mode,disk,name,iso):
    if disk:
        disk=disk.resolve();need(disk.parent==t and disk.is_file() and not disk.is_symlink(),'fixture only')
    before=disk.read_bytes() if disk else None
    var=t/(name+'.vars.fd');shutil.copyfile(FW/'AAVMF_VARS.fd',var)
    iso=iso.resolve();iso_hash=hashlib.sha256(iso.read_bytes()).digest()
    lpath=OUT/(name+'.serial.log');lpath.write_bytes(b'')
    cmd=[Q,'-M','virt,accel=tcg,gic-version=3,secure=off','-cpu','cortex-a72','-m','256','-nodefaults','-display','none','-monitor','none','-net','none',
         '-drive',f'if=pflash,unit=0,format=raw,readonly=on,file={FW}/AAVMF_CODE.fd',
         '-drive',f'if=pflash,unit=1,format=raw,file={var}',
         ]
    if a.boot_disk:
        cmd+=['-drive',f'if=none,id=osboot,file={iso},format=raw,readonly=on','-device','virtio-blk-pci,id=osctrl,drive=osboot,addr=2,bootindex=1']
    else:
        cmd+=['-device','virtio-scsi-pci,id=scsi,addr=2',
              '-drive',f'if=none,id=cd,format=raw,media=cdrom,readonly=on,file={iso}','-device','scsi-cd,drive=cd,bootindex=1',
              '-device','ich9-ahci,id=sata,addr=3',
              '-drive',f'if=none,id=satacd,format=raw,media=cdrom,readonly=on,file={iso}','-device','ide-cd,drive=satacd,bus=sata.0']
    cmd+=['-device','qemu-xhci,id=ctl,addr=4','-device','usb-kbd,id=hid,bus=ctl.0','-device','ramfb']
    if disk:cmd+=['-device','ich9-ahci,id=persist,addr=6','-drive',f'if=none,id=disk,file={disk},format=raw,cache=writeback',
                  '-device',f'ide-hd,drive=disk,bus=persist.0,model=INH-DESK-PERSIST,serial={SERIAL},werror=report']
    cmd+=['-serial',f'file:{lpath}','-qmp','stdio']
    if os.getenv('QEMU_DATA_DIR'):cmd[1:1]=['-L',os.environ['QEMU_DATA_DIR']]
    with (OUT/(name+'.qemu.log')).open('wb') as l:
        proc=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=l,bufsize=0)
        def recv():
            need(select.select([proc.stdout],[],[],12)[0],"QMP timeout")
            line=proc.stdout.readline();need(line,"QEMU exited");return json.loads(line)
        def rpc(c,args=None):
            proc.stdin.write((json.dumps({'execute':c,'arguments':args or {}})+'\n').encode())
            while True:
                x=recv();need('error' not in x,x)
                if 'return' in x:return x['return']
        def serial():return lpath.read_text(errors='replace')
        def wait(s,count=1,seconds=25):
            end=time.monotonic()+seconds
            while time.monotonic()<end:
                log=serial()
                if log.count(s)>=count:return log
                need(proc.poll() is None,"QEMU stopped");time.sleep(.03)
            raise RuntimeError(f"{name}: missing {s!r}: {serial()[-2400:]}")
        def key(k,down):
            rpc('input-send-event',{'events':[{'type':'key','data':{'down':down,'key':{'type':'qcode','data':k}}}]})
        def press(k):
            key(k,True);time.sleep(.12);key(k,False);time.sleep(.1)
        def snap(tag):
            rpc('screendump',{'filename':str(OUT/(name+'-'+tag+'.ppm'))})
        try:
            need('QMP' in recv(),'greeting');rpc('qmp_capabilities')
            if mode=='safe-ignore':
                log=wait('M3 SATA PLATFORM UNSUPPORTED BEFORE EBS',seconds=120)
                need('M1 POST_EXIT_BOOT_SERVICES' not in log and 'M3 LAUNCH' not in log,'safe build incorrectly took ownership')
                snap('pre-ebs-refused');stats=rpc('query-blockstats')
                (OUT/(name+'.blockstats.json')).write_text(json.dumps(stats,indent=2))
                v=[x['stats'] for x in stats if x.get('device')=='disk'];need(len(v)==1,'fixture stats')
                need(v[0]['rd_operations']==0 and v[0]['wr_operations']==0 and v[0]['flush_operations']==0,'default touched additional storage')
                print('PASS default extra controller rejected pre-EBS; synthetic matched disk 0 reads, 0 writes, 0 flushes')
            else:
                log=wait('M3 DESKTOP READY BITS.EXE',seconds=65)
                if mode in ('save','restore','rollback'):need('M4 SCRATCH MODE STORE ON' in log,'marked storage not mounted')
                else:need('M4 SCRATCH MODE RAM ONLY' in log,'fallback not visible')
                if mode in ('restore','rollback'):
                    need('M4 COLD NOTES.TXT EXACT HEX 6163' in log,'cold NOTES.TXT restore missing')
                    need('M3 LAUNCH ' not in log,'unwanted automatic launch')
                    snap('cold')
                else:
                    need('M4 COLD NOTES.TXT EXACT' not in log,'unexpected preseeded data')
                if mode!='restore':
                    press('end');wait('M3 SELECT WIN16APP.EXE' if a.external else 'M3 SELECT NOTES.EXE')
                    if a.external and mode in ('save','missing'):
                        press('ret');wait('M3 GUEST WAIT WIN16APP.EXE');snap('upstream-window')
                        press('f2');snap('upstream-menu');press('down');press('ret')
                        wait('M4 DIALOG ACTIVE About');snap('about')
                        from PIL import Image
                        with Image.open(OUT/(name+'-about.ppm')) as im:
                            need(im.getpixel((80+37*2,60+44*2))==(16,46,111),'native dialog title bar')
                            colors={im.getpixel((80+x*2,60+y*2)) for x in range(53,85) for y in range(72,104)}
                            need(len(colors)>=3,'resource icon not rendered')
                        press('ret');wait('M4 DIALOG CLOSED')
                        key('alt',True);press('a');key('alt',False)
                        wait('M4 DIALOG ACTIVE About',2);snap('accelerator-about')
                        press('esc');wait('M4 DIALOG CLOSED',2)
                        press('f2');press('ret')
                        log=wait('M3 RETURN WIN16APP.EXE resources released')
                        need('M3 EXIT WIN16APP.EXE Exit 0' in log and 'M4 SNAPSHOT COMMIT PASS' not in log,'upstream clean exit/storage no-op')
                    if a.external:press('up');wait('M3 SELECT NOTES.EXE')
                    press('ret');wait('M3 GUEST WAIT NOTES.EXE')
                    if mode=='rollback':press('x')
                    else:
                        press('a');press('b');press('backspace');press('c')
                    snap('notes-edit');press('f2');snap('notes-menu');press('ret')
                    if mode=='rollback':
                        # Saved new text into RAM, then terminate abnormally. The
                        # preceding cold snapshot must not be superseded on disk.
                        press('esc');log=wait('M3 RETURN NOTES.EXE resources released')
                        need('M4 GUEST CHANGES ROLLED BACK - NO DISK WRITE' in log,'forced stop not rolled back')
                        need('M4 SNAPSHOT COMMIT PASS' not in log,'unexpected commit after Escape')
                    else:
                        press('f2');press('down');press('ret')
                        log=wait('M3 RETURN NOTES.EXE resources released')
                        need('M4 NOTES SAVED HEX 6163' in log,'guest exact note save absent')
                        if mode=='save':need('M4 SNAPSHOT COMMIT PASS' in log,'save not confirmed')
                        else:need('M4 SNAPSHOT COMMIT PASS' not in log,'unexpected persistent write')
                    snap('return')
                press('f10');log=wait('M3 DESKTOP SHUTDOWN PASS')
                snap('shutdown');stats=rpc('query-blockstats')
                (OUT/(name+'.blockstats.json')).write_text(json.dumps(stats,indent=2))
                cd=[x['stats'] for x in stats if x.get('device')==('osboot' if a.boot_disk else 'satacd')];need(len(cd)==1 and cd[0]['rd_operations']>0 and cd[0]['wr_operations']==0,'OS media read-only invariant')
                if disk:
                    v=[x['stats'] for x in stats if x.get('device')=='disk'];need(len(v)==1,'dedicated disk stats')
                    count=v[0]['wr_operations'];flush=v[0]['flush_operations'];read=v[0]['rd_operations']
                    if mode=='save':need(count==258 and flush==3,'expected 258 writes and 3 flushes')
                    else:need(count==0 and flush==0,'unexpected write or flush')
                    print(f"{name}: SATA dedicated {read} reads / {count} writes / {flush} flushes")
            rpc('quit');proc.wait(timeout=10)
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:proc.wait(4)
                except subprocess.TimeoutExpired:proc.kill();proc.wait()
    need(hashlib.sha256(iso.read_bytes()).digest()==iso_hash,'original ISO was modified')
    if disk:
        after=disk.read_bytes()
        if mode=='save':
            need(after!=before and after[:258*512]==before[:258*512] and after[515*512:]==before[515*512:],'bank or guard changed')
        else:need(after==before,'unrequested data changes')
    print(name+' PASS')
with tempfile.TemporaryDirectory(prefix='m4-shell-store-') as name:
    t=Path(name).resolve();disk=t/'only-synthetic.img'
    def create(path,uuid):subprocess.run(['python3',str(ROOT/'modules/persist/make_disk.py'),str(path),'--uuid',uuid],check=True)
    if a.safe_with_disk:
        need(a.safe and not a.external,'safe public mode only')
        create(disk,UUID)
        run(t,'safe-ignore',disk,'default-matching-disk-ignored',a.iso)
    elif not a.safe:
        create(disk,UUID)
        run(t,'save',disk,'first-shell-boot',a.iso)
        run(t,'restore',disk,'cold-shell-boot',a.iso)
        run(t,'rollback',disk,'forced-stop-shell',a.iso)
        bad=t/'wrong.img';create(bad,'7dfc59e3-be69-48ff-9e09-9daec0ed6256')
        run(t,'wrong',bad,'wrong-uuid-shell',a.iso)
    if not a.safe_with_disk:run(t,'missing',None,'no-disk-shell',a.iso)
