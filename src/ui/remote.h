/* Count authenticated Dropbear workers belonging to this desktop account.
 * A listening daemon and a pre-login root worker are deliberately excluded.
 * Inspect only process names, parent ids and real uids. */
#ifndef SMART_SESSION_STATUS_H
#define SMART_SESSION_STATUS_H
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdint.h>
/* One short read is enough for the name, parent and first uid in status.
 * Discover the service through init's direct children, not a /proc scan. */
static int session_read(const char *path,char *data,size_t capacity){
    int fd=open(path,O_RDONLY|O_CLOEXEC);if(fd<0)return 0;
    ssize_t n=read(fd,data,capacity-1);close(fd);
    if(n<=0)return 0;
    data[n]=0;return 1;
}
static int session_worker(const char *proc,int pid,int parent,unsigned user){
    char path[192],s[384];
    if(pid<2||snprintf(path,sizeof path,"%s/%d/status",proc,pid)>=(int)sizeof path)return 0;
    if(!session_read(path,s,sizeof s)||strncmp(s,"Name:\tdropbear\n",15))return 0;
    const char *p=strstr(s,"\nPPid:"),*u=strstr(s,"\nUid:");
    return p&&u&&atoi(p+6)==parent&&(unsigned)atoi(u+5)==user;
}
static int session_children(const char *proc,int parent,unsigned user,int first){
    char path[192],s[1024];
    if(snprintf(path,sizeof path,"%s/%d/task/%d/children",proc,parent,parent)>=(int)sizeof path)return 0;
    if(!session_read(path,s,sizeof s))return 0;
    int n=0;
    for(char *v=s;*v;){
        char *end;long pid=strtol(v,&end,10);
        if(end==v)break;
        if(pid>1&&pid<=INT_MAX&&session_worker(proc,(int)pid,parent,user)){
            if(first)return (int)pid;
            n++;
        }
        v=end;
    }
    return n;
}
typedef struct {int parent;int64_t next_probe;} SessionWatch;
static int session_count(SessionWatch *watch,const char *proc,unsigned user,int64_t now){
    if(!user)return 0;
    int p=watch->parent;
    if(p&&!session_worker(proc,p,1,0))p=watch->parent=0;
    if(!p){
        if(now<watch->next_probe)return 0;
        watch->next_probe=now+10000;
        p=watch->parent=session_children(proc,1,0,1);
        if(!p)return 0;
    }
    return session_children(proc,p,user,0);
}
#endif
