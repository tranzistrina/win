#!/usr/bin/env python3
"""Actual 2 boots and negatives; only private newly provisioned regular files."""
from pathlib import Path
import tempfile,hashlib,subprocess,os,time,socket,json,shutil
R=Path(__file__).resolve().parents[1]
OUT=R/'evidence';OUT.mkdir(exist_ok=True)
Q=os.environ.get('QEMU','qemu-system-aarch64')
UUID="39332438-2dc0-4e49-8727-df53123eabc1"
SERIAL="INHPST393324382DC04E"
def sha(b):return hashlib.sha256(b).hexdigest()
def need(x,msg):
    if not x:raise RuntimeError(msg)
def run(t,mode,disk,name,serial=SERIAL):
    disk=disk.resolve();need(disk.parent==t and disk.is_file() and not disk.is_symlink(),'only fixture file authorized')
    before=disk.read_bytes();backing=str(disk)
    if mode==7:
        conf=t/'inject.conf'
        conf.write_text('[inject-error]\nevent = "write_aio"\nerrno = "5"\nimmediately = "on"\nonce = "on"\n')
        backing=f'blkdebug:{conf}:{disk}'

    log=OUT/(name+'.log')
    cmd=[Q,'-M','virt,highmem=off','-cpu','cortex-a57','-m','128M','-nodefaults','-display','none','-monitor','none','-serial','none','-net','none',
         '-device','ich9-ahci,id=ahci,addr=2',
         '-drive',f'if=none,id=disk,file={backing},format=raw,cache=writeback',
         '-device',f'ide-hd,drive=disk,bus=ahci.0,model=INH-DESK-PERSIST,serial={serial},werror=report',
         '-qmp','stdio','-semihosting-config','enable=on,target=native','-kernel',str(R/'build/guest'/f'boot{mode}.elf')]
    if os.getenv('QEMU_DATA_DIR'):cmd[1:1]=['-L',os.environ['QEMU_DATA_DIR']]
    with log.open('wb') as l:
        proc=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=l,bufsize=0)
        try:
            end=time.monotonic()+35
            while time.monotonic()<end:
                text=log.read_text(errors='replace')
                if 'RESULT EXIT ' in text:break
                need(proc.poll() is None,text)
                time.sleep(.05)
            need('RESULT EXIT 0\n' in text,name+' failure '+text)
            def recv():
                import select
                need(select.select([proc.stdout],[],[],5)[0],"QMP timeout")
                return json.loads(proc.stdout.readline())
            need('QMP' in recv(),'greeting')
            def rpc(c):
                proc.stdin.write((json.dumps({'execute':c})+'\n').encode())
                while True:
                    x=recv()
                    if 'error'in x:raise RuntimeError(x)
                    if 'return' in x:return x['return']
            rpc('qmp_capabilities');c=[s['stats'] for s in rpc('query-blockstats') if s.get('device')=='disk']
            need(len(c)==1,'missing disk stats');stat={k:c[0][k] for k in ('rd_operations','rd_bytes','wr_operations','wr_bytes','flush_operations')}
            (OUT/(name+'.json')).write_text(json.dumps(stat,indent=2)+'\n')
            rpc('quit');proc.wait(timeout=5)
        finally:
            if proc.poll() is None:proc.kill();proc.wait()
    after=disk.read_bytes()
    if mode==0:
        need(stat['wr_operations']==258 and stat['wr_bytes']==132096 and stat['flush_operations']>=3,stat)
        changed=[i for i in range(2048) if before[i*512:(i+1)*512]!=after[i*512:(i+1)*512]]
        need(changed and all(258<=i<=514 for i in changed),changed)
        need(before[:258*512]==after[:258*512] and before[515*512:]==after[515*512:],'outside inactive bank changed')
        (OUT/'changed-sectors.json').write_text(json.dumps(changed)+'\n')
    elif mode==7:
        need(before==after and 'INJECTED WRITE IO FAILURE BLOCKED HANDLE PASS' in text,stat)
    else:
        need(stat['wr_operations']==stat['wr_bytes']==0 and before==after,stat)
    print(f'PASS {name}: {stat}; sha256 {sha(before)} -> {sha(after)}',flush=True)
with tempfile.TemporaryDirectory(prefix='inh-sata-disposable-') as tmp:
    t=Path(tmp).resolve()
    def create(path,uuid=UUID):subprocess.run(['python3',str(R/'make_disk.py'),str(path),'--uuid',uuid],check=True)
    disk=t/'only-synthetic.img';create(disk)
    run(t,0,disk,'first-boot');run(t,1,disk,'second-boot')
    ro=t/'policy-read-only.img';create(ro);run(t,2,ro,'ro-policy')
    wrong=t/'wrong-marker.img';create(wrong,"7dfc59e3-be69-48ff-9e09-9daec0ed6256");run(t,3,wrong,'wrong-marker')
    w=t/'wrong-identify.img';create(w);run(t,4,w,'wrong-serial',"NOT-THE-EXPECTED-ID")
    for mode,name in [(5,"lba-zero"),(6,"lba-tail"),(7,"write-io-error")]:
        d=t/(name+'.img');create(d);run(t,mode,d,name)
