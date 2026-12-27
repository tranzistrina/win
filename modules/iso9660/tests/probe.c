#include "probe.h"
#include "app.h"
static app_process process;
static uint8_t arena[4096], heap[65536], image[2048];
static iso_fs volume;
int iso_ne_probe(iso_sector_reader reader, void *ctx, uint32_t blocks) {
    iso_node f;
    size_t nr = 0;
    if (iso_mount(&volume, reader, ctx, blocks) != ISO_OK) return 1;
    if (iso_lookup(&volume, "\\aPpS\\probe.exe;1", &f) != ISO_OK ||
        f.directory || !f.size || f.size > sizeof image) return 2;
    if (iso_read(&volume, &f, 0, image, sizeof image, &nr) != ISO_OK || nr != f.size) return 3;
    if (app_init(&process,arena,sizeof arena,heap,sizeof heap)!=APP_OK) return 4;
    if (app_load(&process,image,nr,"PROBE",0)!=APP_OK) return 5;
    app_status s = APP_BUDGET;
    for (unsigned q=0; q<16 && s==APP_BUDGET; ++q) s=app_run(&process,2,0);
    if (s!=APP_STOP || process.state!=APP_EXITED || process.exit_code ||
        process.api_calls!=1 || process.instructions!=6 || process.cpu.r[X86_SP]!=160) return 6;
    const uint8_t *dg=process.maps[1].bytes;
    uint32_t version=(uint32_t)dg[0]|((uint32_t)dg[1]<<8)|((uint32_t)dg[2]<<16)|((uint32_t)dg[3]<<24);
    if (version!=w16_version(&process.vm)) return 7;
    return app_unload(&process)==APP_OK ? 0 : 8;
}
