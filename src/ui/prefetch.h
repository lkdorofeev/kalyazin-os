/* Some SD cards block in WILLNEED for tens of milliseconds. Keep that
 * wait off the input path and issue at most one hint at a time. */
#ifndef KZ_PREFETCH_H
#define KZ_PREFETCH_H
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
static pid_t prefetch_app(const char *path){
    pid_t worker=fork();
    if(worker)return worker;
    (void)prctl(PR_SET_NAME,"kz-prefetch",0L,0L,0L);
    (void)setpriority(PRIO_PROCESS,0,15);
    /* The reader must never hold an input grab or an app's pipe open
     * across a switch. Older kernels may lack close_range. */
#ifdef SYS_close_range
    if(syscall(SYS_close_range,0u,~0u,0u)<0)
#endif
        for(int i=0;i<256;i++)close(i);
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    struct stat st;
    if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_uid||
       (st.st_mode&022)||st.st_size<1)_exit(1);
    int rc;
    if(st.st_size<=1536*1024){
        rc=posix_fadvise(fd,0,st.st_size,POSIX_FADV_WILLNEED);
    }else{
        /* smart-net keeps the optional page fonts after the code, UI
         * strings and menu glyphs. Fetch only the common front and the
         * loader's data at the end. Never exceed the 1.5 MiB budget. */
        if(strcmp(path,"/usr/bin/smart-net")||st.st_size>6*1024*1024)_exit(1);
        rc=posix_fadvise(fd,0,1280*1024,POSIX_FADV_WILLNEED);
        if(!rc)rc=posix_fadvise(fd,st.st_size-64*1024,64*1024,POSIX_FADV_WILLNEED);
    }
    close(fd);
    _exit(!!rc);
}
static void prefetch_collect(pid_t *worker){
    if(*worker<=0)return;
    int status;
    pid_t result=waitpid(*worker,&status,WNOHANG);
    if(result>0||(result<0&&errno==ECHILD))*worker=0;
}
#endif
