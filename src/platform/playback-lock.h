/* Kalyazin. A read-only advisory lock on a root-owned tmpfs inode.
 * A closed, paused or crashed player cannot leave a stale blocker. */
#ifndef KZ_PLAYBACK_LOCK_H
#define KZ_PLAYBACK_LOCK_H
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#ifndef KZ_PLAYBACK_PATH
#define KZ_PLAYBACK_PATH "/run/kz-playback"
#endif
#ifndef KZ_PLAYBACK_OWNER
#define KZ_PLAYBACK_OWNER 0
#endif
static inline int kz_playback_open(int create){
    int fd=open(KZ_PLAYBACK_PATH,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK|(create?O_CREAT:0),0644);
    if(fd<0)return -1;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_nlink!=1||
       st.st_uid!=KZ_PLAYBACK_OWNER||(st.st_mode&022)||(create&&fchmod(fd,0644))){
        close(fd);return -1;
    }
    return fd;
}
static inline void kz_playback_set(int *fd,int playing){
    if(!playing){
        if(*fd>=0){close(*fd);*fd=-1;}
    }else if(*fd<0){
        int f=kz_playback_open(0);
        if(f>=0){
            /* The daemon briefly tests a nonblocking exclusive lock. Don't
             * lose an entire film if we change state during that window. */
            for(int i=0;i<3;i++){
                if(!flock(f,LOCK_SH|LOCK_NB)){*fd=f;return;}
                if(errno!=EINTR&&errno!=EWOULDBLOCK)break;
                usleep(2000);
            }
            close(f);
        }
    }
}
static inline int kz_playback_busy(int fd){
    if(fd<0)return 0;
    if(flock(fd,LOCK_EX|LOCK_NB))return errno==EWOULDBLOCK;
    (void)flock(fd,LOCK_UN);
    return 0;
}
#endif
