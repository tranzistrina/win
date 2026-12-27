/* Probe read recoveries apply to exactly one load, or three ICC_SRE sites.
 * No general-purpose skip-fault exception recovery is installed. */
.text
.p2align 2
.globl guarded_read32,gprobe_read32
guarded_read32:
gprobe_read32:
    ldr w2,[x0]
    str x2,[x1]
    mov w0,#1
    ret
.globl guarded_read64,gprobe_read64
guarded_read64:
gprobe_read64:
    ldr x2,[x0]
    str x2,[x1]
    mov w0,#1
    ret
.globl probe_sre,gprobe_sre_read,gprobe_sre_write,gprobe_sre_check
probe_sre:
gprobe_sre_read:
    mrs x2,icc_sre_el1
    tbnz x2,#0,1f
    orr x2,x2,#1
gprobe_sre_write:
    msr icc_sre_el1,x2
    isb
1:
gprobe_sre_check:
    mrs x2,icc_sre_el1
    and w0,w2,#1
    ret
.globl gprobe_failed
gprobe_failed:
    mov w0,#0
    ret
