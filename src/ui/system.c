#include "shell.h"
#include "../platform/battery-rail.h"
#include "remote.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int pathjoin(char *dst,size_t n,const char *dir,const char *leaf){
    size_t a=strlen(dir),b=strlen(leaf);
    if(a+b+2>n){errno=ENAMETOOLONG;return -1;}
    memcpy(dst,dir,a);dst[a]='/';memcpy(dst+a+1,leaf,b+1);return 0;
}
int save_text(const char *path,const void *buf,size_t size,int mode){
    char tmp[PATH_MAX];
    if(snprintf(tmp,sizeof tmp,"%s.tmp.XXXXXX",path)>=(int)sizeof tmp)return -1;
    int fd=mkstemp(tmp);if(fd<0)return -1;
    int bad=fchmod(fd,mode);
    const char *p=buf;
    while(size&&!bad){
        ssize_t n=write(fd,p,size);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){bad=1;break;}
        p+=n;size-=n;
    }
    if(fsync(fd))bad=1;
    if(close(fd))bad=1;
    if(bad||rename(tmp,path)){unlink(tmp);return -1;}
    return 0;
}
int run_command(const char *path,char *const argv[],int bg){
    if(ui.preview||ui.diagnostic)return -1;
    pid_t p=fork();if(p<0)return -1;
    if(!p){
        if(bg){
            pid_t c=fork();if(c<0)_exit(1);if(c)_exit(0);setsid();
        }
        int fd=open("/dev/null",O_RDWR);
        if(fd>=0){dup2(fd,0);dup2(fd,1);dup2(fd,2);if(fd>2)close(fd);}
        execv(path,argv);_exit(127);
    }
    int status;
    while(waitpid(p,&status,0)<0)if(errno!=EINTR)return -1;
    return WIFEXITED(status)?WEXITSTATUS(status):-1;
}
static void network(Status *st){
    st->online=0;st->signal=-110;st->iface[0]=st->ip[0]=0;
    char line[320];
    FILE *f=fopen("/proc/net/wireless","r");
    if(f){
        while(fgets(line,sizeof line,f)){
            char name[18];int value;
            if(sscanf(line," %17[^:]: %*s %*s %d",name,&value)==2&&name[0]=='w'){
                snprintf(st->iface,sizeof st->iface,"%s",name);
                st->signal=(value>128?value-256:value);break;
            }
        }
        fclose(f);
    }
    if(!st->iface[0])read_line("/run/wifi-if",st->iface,sizeof st->iface);
    if(!st->iface[0])strcpy(st->iface,"wlan0");
    /* The panel displays one IPv4 address. Avoid walking two netlink
     * dumps when the selected interface already has a primary address. */
#if defined(__linux__) && defined(SIOCGIFADDR)
    struct ifreq req={0};
    size_t len=strlen(st->iface);
    if(len<sizeof req.ifr_name){
        int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
        if(fd>=0){
            memcpy(req.ifr_name,st->iface,len+1);
            if(!ioctl(fd,SIOCGIFADDR,&req)&&req.ifr_addr.sa_family==AF_INET){
                struct sockaddr_in a;
                memcpy(&a,&req.ifr_addr,sizeof a);
                if(inet_ntop(AF_INET,&a.sin_addr,st->ip,sizeof st->ip))st->online=1;
            }
            close(fd);
            if(st->online)return;
        }
    }
#endif
    struct ifaddrs *addrs=NULL;
    if(getifaddrs(&addrs))return;
    for(struct ifaddrs *i=addrs;i;i=i->ifa_next){
        if(!i->ifa_addr||i->ifa_addr->sa_family!=AF_INET||strcmp(i->ifa_name,st->iface))continue;
        if(inet_ntop(AF_INET,&((struct sockaddr_in *)i->ifa_addr)->sin_addr,st->ip,sizeof st->ip))st->online=1;
        break;
    }
    freeifaddrs(addrs);
}
/* The charger drives the sense rail. While plugged in a non-full
 * capacity in sysfs is the previous discharge sample, not a new one. */
/* The kit has a timed input on GPIO4. Read the fitted board's threshold
 * and full point instead of assuming the printed nominal pack voltage. */
static int board_cell(const char *path){
    uint32_t v=0;
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return -1;
    ssize_t n=read(fd,&v,4);close(fd);
    return n==4?(int)ntohl(v):-1;
}
static void rail_readings(Status *st){
    static int threshold,high;
    st->est_uv=st->est_mean_uv=-1;
    if((st->source!=BAT_ESTIMATE&&st->source!=BAT_LAST)||st->low||
       !st->samples||!st->raw_us||!st->avg_us||!st->full_us)return;
    if(!threshold){
        threshold=board_cell("/sys/firmware/devicetree/base/battery-monitor/wm,threshold-microvolt");
        high=board_cell("/sys/firmware/devicetree/base/battery/ocv-capacity-table-0");
    }
    int raw=rail_estimate_uv(threshold,high,st->full_us,st->raw_us);
    int avg=rail_estimate_uv(threshold,high,st->full_us,st->avg_us);
    if(raw<5000000||raw>9000000||avg<5000000||avg>9000000)return;
    st->est_uv=raw;st->est_mean_uv=avg;
}
void status_power(Status *st,int capacity,const char *level,const char *sample){
    int v,pc,src,full,raw,mean,n,low;
    char extra;
    int valid=sscanf(sample,"%d %d %d %d %d %d %d %d %c",&v,&pc,&src,&full,&raw,&mean,&n,&low,&extra)==8&&
        v==1&&pc>=-1&&pc<=100&&(unsigned)src<=4&&(unsigned)full<1000000&&
        (unsigned)raw<1000000&&(unsigned)mean<1000000&&n>=0&&(unsigned)low<=1;
    st->full_us=valid?full:0;st->raw_us=valid?raw:0;
    st->samples=valid?n:0;st->avg_us=valid?mean:0;
    int on_battery=!strcmp(st->power,"Discharging");
    int charging=!strcmp(st->power,"Charging");
    int complete=!strcmp(st->power,"Full");
    if(charging||complete)st->ac=1;
    else if(on_battery)st->ac=0;
    st->battery=-1;st->source=BAT_UNKNOWN;
    st->low=on_battery&&(!strcmp(level,"Low")||!strcmp(level,"Critical")||(valid&&low));
    if(complete){
        st->battery=100;st->source=BAT_KERNEL;
    }else if((unsigned)capacity<=100){
        st->battery=capacity;st->source=st->ac==1?BAT_LAST:BAT_KERNEL;
    }else if(valid&&pc>=0){
        if(on_battery&&src==1&&!st->low&&n>0&&full>=1000&&mean>=1000){
            st->source=BAT_ESTIMATE;st->battery=pc;
        }else if(charging&&src==2){
            st->source=BAT_LAST;st->battery=pc;
        }
    }
    if(st->battery>=0){
        const char *prefix=st->source==BAT_ESTIMATE?"~":st->source==BAT_LAST?"Last ":"";
        snprintf(st->charge,sizeof st->charge,"%s%d%%",prefix,st->battery);
    }else snprintf(st->charge,sizeof st->charge,"%s",st->low?"Low":charging?"Charging":
                   on_battery?"Battery":st->ac==1?"AC power":"Unknown");
    const char *info=st->low?"Low battery. Connect the charger.":
        complete?"Fully charged. Running on AC power.":
        st->source==BAT_LAST?"Last reading before charging began.":
        st->source==BAT_ESTIMATE?"Estimate based on the last full charge.":
        st->source==BAT_KERNEL?"Battery level from the system sensor.":
        !valid?"Waiting for a battery measurement.":
        on_battery&&full?"Measuring the battery after unplugging.":
        charging&&full?"Unplug to read the battery level.":
        charging||on_battery?"Charge to Full, then unplug once to set the gauge.":
        "Battery level is unavailable.";
    rail_readings(st);
    if(st->est_mean_uv>0){
        int dv=(st->est_mean_uv+50000)/100000;
        const char *desc=st->ac==1?(ink_ru?"До зарядки":"Before charging"):(ink_ru?"Оценка по датчику":"Battery estimate");
        snprintf(st->battery_detail,sizeof st->battery_detail,"%s   ~%d.%d V",desc,dv/10,dv%10);
    }else snprintf(st->battery_detail,sizeof st->battery_detail,"%s",info);
}
/* The panel and the monitor use independent sample periods. Sampling
 * one must not reset the other one's interval. Guest time is part of user. */
int status_cpu(CpuSample *prior,const char *line){
    unsigned long long user=0,nice=0,system=0,idle=0,wait=0,irq=0,soft=0,steal=0;
    int load=-1;
    if(line&&sscanf(line,"cpu %llu %llu %llu %llu %llu %llu %llu %llu",
       &user,&nice,&system,&idle,&wait,&irq,&soft,&steal)>=4){
        uint64_t all=user+nice+system+idle+wait+irq+soft+steal,rest=idle+wait;
        if(prior->ticks&&all>prior->ticks&&rest>=prior->idle){
            uint64_t d=all-prior->ticks,r=rest-prior->idle;
            load=r>d?0:100-(int)((100*r+d/2)/d);
        }
        prior->ticks=all;prior->idle=rest;
    }
    return load;
}
static int read_cpu(void){
    static CpuSample prior;
    char line[256];
    if(ui.preview)return 7;
    if(read_line("/proc/stat",line,sizeof line))return -1;
    return status_cpu(&prior,line);
}
enum { SESSIONS=1,CELL=2,LINK=4,USAGE=8,SAMPLE_ALL=15 };
static void status_update(const Status *old,unsigned mask){
    Status *st=&ui.status;
    if(glass_mode){
        if(st->ssh!=old->ssh)glass_session_update();
        if(mask&USAGE)glass_status_update();
        glass_mark_status(old);
        if(mask&(CELL|LINK))glass_quick_update();
    }else invalidate((Rect){281,0,519,39});
    if(ui.app==ENERGY&&(mask&CELL)&&
       (st->ac!=old->ac||st->battery!=old->battery||st->source!=old->source||
        st->low!=old->low||st->uv!=old->uv||st->ocv!=old->ocv||st->calibrated!=old->calibrated||
        st->full_us!=old->full_us||st->raw_us!=old->raw_us||st->avg_us!=old->avg_us||
        st->samples!=old->samples||st->est_uv!=old->est_uv||st->est_mean_uv!=old->est_mean_uv||
        strcmp(st->power,old->power)||strcmp(st->charge,old->charge)||
        strcmp(st->battery_detail,old->battery_detail)))
        invalidate(glass_mode?glass_window():(Rect){26,62,750,389});
    if(ui.app==SETTINGS){
        int page=glass_mode?glass_settings_page():-1;
        if(mask&(page==POWER_CONTROL?CELL:page==WIFI_CONTROL?LINK:USAGE))
            settings_status(old);
    }
}
static void memory_clock(Status *st){
    FILE *f=fopen("/proc/meminfo","r");
    if(f){
        char b[120];
        while(fgets(b,sizeof b,f)){
            if(sscanf(b,"MemTotal: %d",&st->total_kb)==1)continue;
            if(sscanf(b,"MemAvailable: %d",&st->free_kb)==1)break;
        }
        fclose(f);
    }
    settings_clock();
}
static void battery_state(Status *st){
    char gauge[108],level[32];
    int pc=number("/sys/class/power_supply/wm8505-battery/capacity",-1);
    read_line("/sys/class/power_supply/wm8505-battery/capacity_level",level,sizeof level);
    read_line("/run/smart-gauge",gauge,sizeof gauge);
    st->ac=number("/sys/class/power_supply/charger/online",-1);
    read_line("/sys/class/power_supply/wm8505-battery/status",st->power,sizeof st->power);
    status_power(st,pc,level,gauge);
    st->calibrated=number("/sys/class/power_supply/wm8505-battery/calibrate",0)>0;
    st->uv=st->ocv=-1;
    if(st->ac==0){
        st->uv=number("/sys/class/power_supply/wm8505-battery/voltage_now",-1);
        st->ocv=number("/sys/class/power_supply/wm8505-battery/voltage_ocv",-1);
        if(st->uv<0){
            int mv=number("/sys/class/power_supply/wm8505-battery/hwmon1/in0_input",-1);
            if(mv>0&&mv<15000)st->uv=mv*1000;
        }
    }
}
static void sample_status(unsigned mask){
    Status *st=&ui.status;
    static SessionWatch remote;
    Status old=*st;
    if(mask&USAGE)st->cpu_pct=read_cpu();
    if(mask&SESSIONS)st->ssh=ui.diagnostic||ui.preview?0:session_count(&remote,"/proc",getuid(),ui.now);
    if(mask&USAGE)memory_clock(st);
    if(mask&CELL)battery_state(st);
    if(mask&LINK)network(st);
    if(ui.preview){
        st->ac=1;st->calibrated=0;st->uv=st->ocv=-1;st->signal=-53;st->online=1;
        st->total_kb=115788;st->free_kb=96256;
        strcpy(st->power,"Charging");strcpy(st->ip,"192.0.2.4");strcpy(st->iface,"wlan0");
        status_power(st,-1,"Unknown","1 -1 0 0 0 0 0 0");
    }
    status_update(&old,mask);
}
static unsigned phase;
void sync_status(void){
    sample_status(SAMPLE_ALL);
    phase=0;ui.last_clock=ui.now;
}
/* Four short reads per two seconds, with no new wakeups. Keep the
 * original deadline so timer jitter cannot make the clock drift.
 * Returning from another app and explicit syncs refresh everything. */
void poll_status(void){
    int64_t delta=ui.now-ui.last_clock;
    if(delta<500)return;
    if(!glass_mode||delta>=2000){
        if(delta<2000)return;
        tasks_sweep();sync_status();return;
    }
    unsigned mask=0;
    do{
        mask|=1u<<phase;
        phase=(phase+1)&3;
        ui.last_clock+=500;
    }while(ui.now-ui.last_clock>=500);
    if(mask&USAGE)tasks_sweep();
    sample_status(mask);
}
