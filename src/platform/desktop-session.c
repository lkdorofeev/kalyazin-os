/* This is invoked by BusyBox init only. It is not setuid. Limit privileges
 * to the local desktop tree, retaining default scheduling for the shell,
 * controller, DHCP, WPA and SSH. Only the renderer requests SCHED_FIFO. */
#include <sys/resource.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <stdio.h>
#include <string.h>
/* Leave Wi-Fi under the kernel's normal policy. */
static int allow(int id,rlim_t soft,rlim_t hard){
    struct rlimit r={soft,hard};
    return setrlimit(id,&r);
}
int main(int argc,char **argv){
    if(geteuid()!=0||getuid()!=0)return 1;
    if(allow(RLIMIT_RTTIME,180000,250000)||allow(RLIMIT_NICE,40,40)||
       allow(RLIMIT_RTPRIO,99,99))perror("renderer limits");
    if(argc==2&&!strcmp(argv[1],"--verify"))
        execl("/bin/busybox","busybox","setuidgid","guest","/usr/bin/mineclonia","--test-scheduler",(char*)0);
    if(argc!=1)return 2;
    /* A controlling VT is needed for KDSETMODE even with read/write
     * permissions. BusyBox normally acquired it on the tty1 entry. */
    if(isatty(0)&&tcgetsid(0)!=getsid(0)){
        if(getpid()!=getsid(0))setsid();
        if(ioctl(0,TIOCSCTTY,0)<0)perror("acquire console");
    }
    execl("/bin/busybox","busybox","setuidgid","guest","/usr/bin/smartshell",(char*)0);
    return 126;
}
