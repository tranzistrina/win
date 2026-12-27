/* ACPI describes all MMIO. No platform-specific physical addresses. */
enum { GIC_OK, GIC_NO_TABLES, GIC_MALFORMED, GIC_UNSUPPORTED_VERSION,
 GIC_CPU_UNSUPPORTED, GIC_BAD_PPI, GIC_BAD_MMIO, GIC_HW_UNSUPPORTED,
 GIC_NO_REDIST, GIC_BAD_REDIST, GIC_AFFINITY, GIC_NO_SRE, GIC_WAKE_TIMEOUT,
 GIC_RWP_TIMEOUT, GIC_CONFIG_REJECT, GIC_TIMER_TIMEOUT };
#define RED_MAX_RANGES 8
#define RED_MAX_FRAMES 512
#define GICR_FRAME_BYTES 0x20000ULL
#define GIC_AFF_MASK 0x000000ff00ffffffULL
typedef struct { u64 base,size; } red_range;
typedef struct {
 u64 gicd,gicc,gicr,mpidr,gicc_red,rd_typer;
 red_range range[RED_MAX_RANGES];
 u32 gic_reason,gic_version,gic_cpu_count,timer_ppi,timer_flags,nr,source;
} gic_desc;
