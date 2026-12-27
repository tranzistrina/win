/* Local build-time admission only; never executes the selected file. */
#define _POSIX_C_SOURCE 200809L
#include "ne.h"
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#define MAX_FILE 65536u
static uint8_t bytes[MAX_FILE];
static ne_image image;
static int exact_read(int fd,uint8_t*p,size_t n){
    while(n){ssize_t k=read(fd,p,n);if(k<0&&errno==EINTR)continue;if(k<=0)return 0;p+=k;n-=(size_t)k;}
    return 1;
}
static int exact_write(int fd,const uint8_t*p,size_t n){
    while(n){ssize_t k=write(fd,p,n);if(k<0&&errno==EINTR)continue;if(k<=0)return 0;p+=k;n-=(size_t)k;}
    return 1;
}
int main(int argc,char**argv){
    if(argc!=3){fputs("usage: validate_external_ne input.exe new-output.exe\n",stderr);return 2;}
    int fd=open(argv[1],O_RDONLY|O_NONBLOCK|O_NOFOLLOW);
    struct stat s;
    if(fd<0||fstat(fd,&s)||!S_ISREG(s.st_mode)||s.st_size<128||s.st_size>MAX_FILE){
        fputs("External NE refused: regular, non-symlink file of 128..65536 bytes required\n",stderr);
        if(fd>=0)(void)close(fd);
        return 2;
    }
    size_t n=(size_t)s.st_size;
    uint8_t extra;
    if(!exact_read(fd,bytes,n)||read(fd,&extra,1)!=0){(void)close(fd);fputs("External NE refused: size changed/read failure\n",stderr);return 2;}
    if(close(fd))return 2;
    ne_error error;
    if(ne_parse(&image,bytes,n,&error)!=NE_OK){
        fprintf(stderr,"External NE refused: parse error %d at file offset %zu\n",error.code,error.file_off);return 2;
    }
    if(!image.cs||!image.ss||!image.auto_data||(image.flags&0x8000u)||
       image.segment_count>63u||image.bytes_needed>65536u){
        fputs("External NE refused: not a bounded standalone application\n",stderr);return 2;
    }
    fd=open(argv[2],O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0644);
    if(fd<0){fputs("External NE refused: output already exists or unavailable\n",stderr);return 2;}
    int ok=exact_write(fd,bytes,n);
    if(close(fd))ok=0;
    if(!ok)return 2;
    printf("Accepted explicitly supplied local NE (format checked, %zu bytes; not a compatibility guarantee)\n",n);
    return 0;
}
