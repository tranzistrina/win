"""Use new copies of only the generated 1 MiB test disk. Verify no side writes."""
from pathlib import Path
import os,subprocess,hashlib, tempfile
p=Path("build/guest")
base=Path("build/base.img").read_bytes()
assert len(base)==1024*1024 and base[:8]==b"INHPST01"
q=os.environ.get("QEMU_ARM","qemu-system-aarch64")
def run(path,boot,read_only,expect,marker):
    cmd=[q]
    if os.environ.get("QEMU_DATA"):cmd+=["-L",os.environ["QEMU_DATA"]]
    cmd+=["-M","virt","-cpu","cortex-a57","-m","128M","-nodefaults","-display","none","-serial","none","-monitor","none",
        "-semihosting-config","enable=on,target=native","-global","virtio-mmio.force-legacy=false",
        "-drive",f"if=none,file={path},format=raw,cache=writeback,readonly={'on' if read_only else 'off'},id=dedicated",
        "-device","virtio-blk-device,drive=dedicated","-kernel",str(p/f"boot{boot}.elf")]
    result=subprocess.run(cmd,capture_output=True,timeout=35)
    log=result.stdout+result.stderr
    print(log.decode(errors="replace").strip())
    assert result.returncode==expect and marker in log,(result.returncode,expect)
with tempfile.TemporaryDirectory(dir=p) as temp:
    root=Path(temp)
    img=root/"dedicated.img";img.write_bytes(base)
    run(img,0,False,0,b"FIRST BOOT PASS")
    committed=img.read_bytes()
    assert committed!=base
    assert committed[:258*512]==base[:258*512] and committed[515*512:]==base[515*512:]
    # A NEW process with only the persistent image and a verification ELF.
    run(img,1,False,0,b"REBOOT PASS")
    assert img.read_bytes()==committed
    # Retain exactly the clean-room test image for inspecting output.
    (p/"committed-test.img").write_bytes(committed)
    wrong=root/"wrong-marker.img";wrong.write_bytes(b"X"+base[1:]);before=wrong.read_bytes()
    run(wrong,0,False,4,b"wrong marker before write");assert wrong.read_bytes()==before
    ro=root/"read-only.img";ro.write_bytes(base)
    run(ro,0,True,3,b"read-only media before write");assert ro.read_bytes()==base
    assert Path("build/base.img").read_bytes()==base
    print("QEMU: two independent boots and two refused disks; boot2/negative images unchanged byte-for-byte")
    print("committed-test.img sha256",hashlib.sha256(committed).hexdigest())
