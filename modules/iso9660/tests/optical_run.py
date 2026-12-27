"""Boot the original test CD via AAVMF SCSI CD-ROM, wait for EFI console marker."""
import os, selectors, shutil, subprocess, sys, tempfile, time
from pathlib import Path
iso,work=map(lambda s:Path(s).resolve(),sys.argv[1:3])
negative=sys.argv[3:]==["--expect-missing"]
fw=Path(os.environ.get("AAVMF","/usr/share/AAVMF"))
q=os.environ.get("QEMU_ARM","qemu-system-aarch64")
with tempfile.TemporaryDirectory(dir=work) as temporary:
    v=Path(temporary)/"vars.fd"
    shutil.copyfile(fw/"AAVMF_VARS.fd",v)
    cmd=[q,"-M","virt,accel=tcg","-cpu","cortex-a72","-m","256","-nodefaults",
         "-drive",f"if=pflash,unit=0,format=raw,readonly=on,file={fw/'AAVMF_CODE.fd'}",
         "-drive",f"if=pflash,unit=1,format=raw,file={v}",
         "-device","virtio-scsi-pci,id=scsi","-drive",f"if=none,id=cd,format=raw,media=cdrom,readonly=on,file={iso}",
         "-device","scsi-cd,drive=cd,bus=scsi.0,bootindex=1",
         "-display","none","-monitor","none","-serial","stdio","-nic","none"]
    p=subprocess.Popen(cmd,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    positive=b"ISO-EFI PASS: CD Block I/O -> APPS/PROBE.EXE -> KERNEL.GetVersion -> exit 0"
    missing=b"ISO-EFI FAIL: original NE was not loaded from the expected optical image"
    expected=missing if negative else positive
    unexpected=positive if negative else missing
    try:
        log=bytearray(); end=time.monotonic()+35
        with selectors.DefaultSelector() as s:
            s.register(p.stdout,selectors.EVENT_READ)
            while time.monotonic()<end:
                if not s.select(.25):
                    if p.poll() is not None:break
                    continue
                chunk=os.read(p.stdout.fileno(),65536)
                if not chunk:break
                log+=chunk
                if expected in log or unexpected in log:break
                if len(log)>4*1024*1024:break
        if expected not in log or unexpected in log:
            print(bytes(log[-1800:]).decode(errors="replace")); raise SystemExit("EFI optical probe: no PASS")
        print("AAVMF Cortex-A72, El Torito SCSI CD-ROM, no embedded EXE, no network:")
        print(expected.decode())
        if negative:print("Negative control PASS: same EFI binary, missing named guest not executed")
    finally:
        if p.poll() is None:p.terminate()
        try:p.wait(2)
        except subprocess.TimeoutExpired:p.kill();p.wait()
