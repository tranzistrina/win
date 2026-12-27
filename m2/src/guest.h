#ifndef M2_GUEST_H
#define M2_GUEST_H
#include <stdint.h>
enum { M2_FW=240, M2_FH=135 };
/* One bounded synthetic Win16 NE guest per boot; a successful execution leaves
   its USER.MessageBox rendered in a canonical RGB surface for GOP conversion. */
int m2_guest_run(void);
const uint32_t *m2_guest_pixels(void);
void m2_log(const char *text);
#endif
