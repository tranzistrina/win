#include <stdio.h>
extern int file_probe(void);
extern unsigned file_test_checks(void);
int main(void){
    int e=file_probe();
    printf("W16-FILE: %s (%u checks; failure line %d)\n",e?"FAIL":"PASS",file_test_checks(),e);
    return !!e;
}
