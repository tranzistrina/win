#include <stdio.h>
extern int launcher_probe(void);
extern unsigned probe_checks(void);
int main(void){int e=launcher_probe();printf("LAUNCHER %s (%u checks; failure line %d)\n",e?"FAIL":"PASS",probe_checks(),e);return !!e;}
