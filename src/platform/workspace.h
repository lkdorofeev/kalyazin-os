#ifndef SMART_WORKSPACE_H
#define SMART_WORKSPACE_H
/* Cooperative foreground ownership, one Unix seqpacket per handoff.
 * The compositor and each client close their input seats before sending.
 * A private, immediately unlinked, session file holds plain text only. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define WORKSPACE_CLIP_MAX (128u*1024u)
#define WORKSPACE_CHANNEL "SMART_TASK_FD"
#define WORKSPACE_CLIP "SMART_CLIP_FD"
typedef struct {char option[32],path[PATH_MAX];} TaskRequest;
static inline int workspace_descriptor(const char *name){
    const char *s=getenv(name);
    if(!s||!*s)return -1;
    char *p;
    long n=strtol(s,&p,10);
    return *p||n<3||n>INT_MAX?-1:(int)n;
}
static inline int workspace_channel(void){
    int d=workspace_descriptor(WORKSPACE_CHANNEL),type=0;
    socklen_t len=sizeof type;
    if(d<0||getsockopt(d,SOL_SOCKET,SO_TYPE,&type,&len)||type!=SOCK_SEQPACKET)return -1;
    return d;
}
static inline int workspace_file(struct stat *sb){
    int d=workspace_descriptor(WORKSPACE_CLIP);
    if(d<0||fstat(d,sb)||!S_ISREG(sb->st_mode)||sb->st_uid!=getuid()||
       sb->st_nlink||sb->st_size<0||sb->st_size>(off_t)WORKSPACE_CLIP_MAX)return -1;
    return d;
}
static inline int workspace_init(void){
    struct stat st;
    int c=workspace_file(&st);
    if(c>=0&&fcntl(c,F_SETFD,FD_CLOEXEC)<0)return 0;
    int d=workspace_channel();
    return d>=0&&fcntl(d,F_SETFD,FD_CLOEXEC)==0;
}
static inline void workspace_detach(void){
    struct stat st;
    int d=workspace_channel(),c=workspace_file(&st);
    if(d>=0)close(d);
    if(c>=0)close(c);
    unsetenv(WORKSPACE_CHANNEL);unsetenv(WORKSPACE_CLIP);
}
static inline int workspace_copy(const char *data,size_t n){
    struct stat st;
    int d=workspace_file(&st);
    if(d<0||!data||n>WORKSPACE_CLIP_MAX||memchr(data,0,n)||ftruncate(d,0))return -1;
    size_t i=0;
    while(i<n){
        ssize_t b=pwrite(d,data+i,n-i,(off_t)i);
        if(b<0&&errno==EINTR)continue;
        if(b<=0){(void)ftruncate(d,0);return -1;}
        i+=(size_t)b;
    }
    return 0;
}
static inline int workspace_paste(char *data,size_t capacity){
    struct stat st;
    int d=workspace_file(&st);
    if(d<0||!data||!capacity||(size_t)st.st_size>=capacity||st.st_size==0)return -1;
    size_t n=(size_t)st.st_size,i=0;
    while(i<n){
        ssize_t b=pread(d,data+i,n-i,(off_t)i);
        if(b<0&&errno==EINTR)continue;
        if(b<=0){data[0]=0;return -1;}
        i+=(size_t)b;
    }
    data[n]=0;
    if(memchr(data,0,n)){data[0]=0;return -1;}
    return (int)n;
}
/* Local clients block between these two calls. A network client can
 * service its sockets and poll workspace_channel() while in the background.
 * Send just once, after releasing the seat, sound and display resources. */
static inline int workspace_begin(const char *tab){
    int d=workspace_channel();
    if(d<0||!tab||!*tab||strlen(tab)>=32)return -1;
    size_t len=strlen(tab)+1;
    ssize_t n;
    do n=send(d,tab,len,MSG_NOSIGNAL);while(n<0&&errno==EINTR);
    return n==(ssize_t)len?0:-1;
}
static inline int workspace_receive(char *option,size_t capacity,char *path,size_t space){
    int d=workspace_channel();
    if(d<0||!option||!capacity||(!path&&space))return -1;
    *option=0;
    if(path&&space)*path=0;
    TaskRequest req;
    ssize_t n;
    do n=recv(d,&req,sizeof req,MSG_TRUNC);while(n<0&&errno==EINTR);
    if(n!=(ssize_t)sizeof req||!memchr(req.option,0,sizeof req.option)||
       !memchr(req.path,0,sizeof req.path)||strlen(req.option)>=capacity||
       (*req.path&&(*req.path!='/'||strlen(req.path)>=space)))return -1;
    strcpy(option,req.option);
    if(path&&space)strcpy(path,req.path);
    return 0;
}
static inline int workspace_pause(const char *tab,char *option,size_t capacity,char *path,size_t space){
    if(!option||!capacity||(!path&&space)||workspace_begin(tab))return -1;
    return workspace_receive(option,capacity,path,space);
}
#endif
