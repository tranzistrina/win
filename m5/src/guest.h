#ifndef M2_GUEST_H
#define M2_GUEST_H
#include <stdint.h>
enum { M2_FW=240, M2_FH=135 };
/* Two bounded original Win16 NE guests per boot; successful execution leaves
   the GDI compositor rendered in a canonical RGB surface for GOP conversion. */
int m2_guest_run(void);
const uint32_t *m2_guest_pixels(void);
void m2_log(const char *text);
#endif
