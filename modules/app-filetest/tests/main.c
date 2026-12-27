#include <stdio.h>
extern int file_probe(void);
extern unsigned probe_checks(void);
int main(void){
    int e=file_probe();
    printf("NE-FILE-APP: %s (%u checks; failure line %d)\n",e?"FAIL":"PASS",probe_checks(),e);
    return !!e;
}
