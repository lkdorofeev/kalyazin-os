/* WMT battery fallback for boards with an uncalibrated low-battery edge.
 *
 * The vendor driver owns all three GPIOs, charging state and calibration.
 * Observe only the existing GPIO4 input transition and high readback in
 * a private, filtered trace instance. Neither the sensor nor the alarm
 * anchor is written here. Prefer the kernel percentage as soon as valid.
 *
 * The optional second datum is a witnessed FULL -> discharge transition.
 * Use the board's own voltage table and threshold, never another unit's
 * rise time. A full-reference estimate is identified separately in the UI.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <sys/statvfs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define BAT "/sys/class/power_supply/wm8505-battery/"
#define DT "/sys/firmware/devicetree/base/"
#define FULL "/etc/smart-gauge-full"
#define OUT "/run/smart-gauge"
#define CLOCKS "/run/smart-clocks"
#define TRACE "/run/gauge-trace"
#define FNAME "smart-gauge"
#include "../platform/battery-rail.h"
enum { MAX_RISE=1000000 };
static volatile sig_atomic_t done;
static void stop(int n){(void)n;done=1;}
static int put(const char *p,const char *s){
    int fd=open(p,O_WRONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return -1;
    size_t n=strlen(s);
    int err=write(fd,s,n)!=(ssize_t)n;
    return close(fd)||err?-1:0;
}
static int readbuf(const char *p,void *dest,int cap){
    int fd=open(p,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return -1;
    int n=read(fd,dest,cap);
    close(fd);return n;
}
static int number(const char *p){
    char s[32];int n=readbuf(p,s,sizeof s-1);
    if(n<1)return -1;
    s[n]=0;
    char *end;
    long v=strtol(s,&end,10);
    return end==s||(*end&&*end!='\n')||v<0||v>1500000000?-1:(int)v;
}
static int atomic(const char *name,const char *s,int persist){
    char tmp[80];
    if(snprintf(tmp,sizeof tmp,"%s.XXXXXX",name)>=(int)sizeof tmp)return -1;
    int fd=mkstemp(tmp);if(fd<0)return -1;
    int n=strlen(s);
    int bad=write(fd,s,n)!=n||fchmod(fd,persist?0600:0644)||(persist&&fsync(fd));
    if(close(fd)||bad||rename(tmp,name)){unlink(tmp);return -1;}
    if(persist){
        fd=open("/etc",O_DIRECTORY|O_RDONLY);
        if(fd>=0){fsync(fd);close(fd);}
    }
    return 0;
}
static uint32_t big(const uint8_t *s){
    return (uint32_t)s[0]<<24|(uint32_t)s[1]<<16|(uint32_t)s[2]<<8|s[3];
}
typedef struct {int n,threshold,uv[32],percent[32];} Curve;
static int table(Curve *c){
    uint8_t b[264];
    if(readbuf(DT "battery-monitor/sense-gpios",b,sizeof b)!=12||big(b+4)!=4)return -1;
    if(readbuf(DT "battery-monitor/wm,threshold-microvolt",b,sizeof b)!=4)return -1;
    c->threshold=big(b);
    int n=readbuf(DT "battery/ocv-capacity-table-0",b,sizeof b);
    if(n<16||n>256||(n&7)||c->threshold<1000000||c->threshold>6000000)return -1;
    c->n=n/8;
    for(int j=0;j<c->n;j++){
        c->uv[j]=big(b+8*j);c->percent[j]=big(b+8*j+4);
        if(c->uv[j]<=c->threshold||c->uv[j]>12000000||
           (unsigned)c->percent[j]>100||(j&&(c->uv[j]>=c->uv[j-1]||c->percent[j]>c->percent[j-1])))return -1;
    }
    return c->percent[0]==100&&!c->percent[c->n-1]?0:-1;
}
static int estimate(const Curve *c,int full,int rise){
    int uv=rail_estimate_uv(c->threshold,c->uv[0],full,rise);
    if(uv<0)return -1;
    if(uv>=c->uv[0])return 100;
    for(int i=1;i<c->n;i++)if(uv>=c->uv[i]){
        int gap=c->uv[i-1]-c->uv[i];
        return c->percent[i]+((uv-c->uv[i])*(c->percent[i-1]-c->percent[i])+gap/2)/gap;
    }
    return 0;
}
typedef struct {uint64_t begin,end;int n,us[3],pending;} Sample;
static void edge(Sample *p,const char *line){
    const char *s=strstr(line,": gpio_");
    if(!s)return;
    const char *start=s;
    while(start>line&&((start[-1]>='0'&&start[-1]<='9')||start[-1]=='.'))--start;
    unsigned sec,usec;
    if(sscanf(start,"%u.%6u:",&sec,&usec)!=2||usec>=1000000)return;
    uint64_t us=(uint64_t)sec*1000000+usec;
    if(strstr(s,"gpio_direction: 4  in (0)")){p->begin=us;return;}
    if(!p->begin||!strstr(s,"gpio_value: 4 get 1"))return;
    uint64_t elapsed=us-p->begin;p->begin=0;
    if(elapsed<1000||elapsed>=MAX_RISE){p->n=0;return;}
    if(us-p->end>2500000)p->n=0;
    p->end=us;
    int i=p->n++;
    for(;i&&p->us[i-1]>(int)elapsed;i--)p->us[i]=p->us[i-1];
    p->us[i]=(int)elapsed;
    if(p->n==3){
        int m=p->us[1];p->n=0;
        /* A single delayed poll is harmless. Reject three inconsistent
         * observations rather than persisting a spurious high anchor. */
        if((m-p->us[0])*12<=m||(p->us[2]-m)*12<=m)p->pending=m;
    }
}
typedef struct {
    int full,armed,raw,average,count,pc,charging,last,anchor,source,was_full,low;
    int window[5],settling,recovery;
} Gauge;
enum { FROM_NONE,FROM_FULL,FROM_LAST,FROM_KERNEL,FROM_ALARM };
static int update(Gauge *g,const Curve *c,int full,int discharge,int low,int capacity,int measured){
    int prior=g->full;g->last=g->pc;g->low=low;
    if(full){
        g->armed=1;g->settling=g->recovery=0;g->pc=100;g->source=FROM_KERNEL;
        g->raw=g->count=g->average=0;g->charging=0;g->was_full=1;
        return 0;
    }
    if(!discharge){
        g->charging=1;g->settling=g->recovery=0;
        if(!g->was_full)g->armed=0;
        g->was_full=0;
        if(capacity>=0&&capacity<=100)g->pc=capacity;
        if(g->pc>=0)g->source=FROM_LAST;
        return 0;
    }
    if(g->charging||g->was_full){
        g->raw=g->count=g->average=0;
        g->pc=-1;g->source=FROM_NONE;
    }
    g->charging=g->was_full=0;
    if(measured){
        if(g->armed&&!low&&!g->count&&
            (!g->full||abs(measured-g->full)*8<=g->full)){
            g->full=measured;g->settling=1;
        }
        g->armed=0;g->raw=measured;
        g->window[g->count%5]=measured;g->count++;
        int n=g->count<5?g->count:5,a[5];
        for(int i=0;i<n;i++){
            int j=i,x=g->window[i];
            for(;j>0&&a[j-1]>x;j--)a[j]=a[j-1];
            a[j]=x;
        }
        /* The first reading can catch surface charge or a load transition.
         * Refine only from the first three independent minute samples when
         * at least one confirms the first within the driver's 1/32 band.
         * A single late poll must never raise the reference by itself. */
        if(g->settling&&(low||g->count==3)){
            g->settling=0;
            if(!low){
                int accepted=0,sum=0;
                for(int j=0;j<3;j++)if(abs(g->window[j]-g->full)*32<g->full){
                    sum+=g->window[j];accepted++;
                }
                if(accepted>=2)g->full=(sum+accepted/2)/accepted;
            }
        }
        int rise=(a[n/2]+a[(n-1)/2])/2;
        g->average=g->average?(3*g->average+rise+2)/4:rise;
    }
    if(capacity>=0&&capacity<=100){
        g->pc=capacity;g->source=FROM_KERNEL;
    }else if(g->full&&g->average){
        int pc=estimate(c,g->full,g->average);
        if(pc>=0){
            if(g->source!=FROM_FULL||pc<=g->pc){g->pc=pc;g->recovery=0;}
            else if(measured){
                /* Recover a sustained sag without counting repeated polls
                 * of the same measurement or bouncing on individual reads. */
                if(++g->recovery>=2){g->pc++;g->recovery=0;}
            }
            g->source=FROM_FULL;
        }
    }
    if(low&&g->source!=FROM_KERNEL){
        g->pc=-1;g->source=FROM_ALARM;
    }
    return prior!=g->full;
}
static int check(void){
    Curve c={.n=3,.threshold=4000000,.uv={7975000,7350000,6445000},.percent={100,50,0}};
    Sample p={0};
    edge(&p,"kworker 00] .....  8739.808000: gpio_direction: 4  in (0)");
    edge(&p,"kworker 00] .....  8739.996000: gpio_value: 4 get 1");
    edge(&p,"kworker 00] .....  8740.252000: gpio_direction: 4  in (0)");
    edge(&p,"kworker 00] .....  8740.420000: gpio_value: 4 get 1");
    edge(&p,"kworker 00] .....  8740.704000: gpio_direction: 4  in (0)");
    edge(&p,"kworker 00] .....  8740.896000: gpio_value: 4 get 1");
    if(p.pending!=188000)return 1;
    Gauge g={.pc=-1};
    if(update(&g,&c,0,1,0,-1,p.pending)||g.pc>=0)return 2;
    if(update(&g,&c,0,0,0,-1,0)||g.pc>=0)return 3;
    if(update(&g,&c,1,0,0,100,0)||g.pc!=100)return 4;
    if(!update(&g,&c,0,1,0,-1,160000)||g.source!=FROM_FULL||g.pc!=100)return 5;
    for(int i=0;i<12;i++)update(&g,&c,0,1,0,-1,180000);
    if(g.pc<=20||g.pc>=80)return 6;
    int old=g.pc;
    update(&g,&c,0,1,0,-1,140000);if(g.pc>old)return 7;
    old=g.pc;
    update(&g,&c,0,0,0,-1,0);if(g.source!=FROM_LAST||g.pc!=old)return 8;
    update(&g,&c,0,1,1,-1,0);if(g.source!=FROM_ALARM||g.pc!=-1)return 9;
    update(&g,&c,0,1,1,8,191000);if(g.source!=FROM_KERNEL||g.pc!=8)return 10;
    Curve real={.n=11,.threshold=4000000,
        .uv={7975000,7745000,7635000,7540000,7445000,7350000,7235000,7100000,6955000,6775000,6445000},
        .percent={100,90,80,70,60,50,40,30,20,10,0}};
    int readings[]={142961,146349,155979,153756,146526};
    Gauge state={.pc=-1};
    update(&state,&real,1,0,0,100,0);
    printf("Recorded five-sample replay:");
    for(int i=0;i<5;i++){
        update(&state,&real,0,1,0,-1,readings[i]);
        printf(" %d",state.pc);
    }
    printf(" reference_us=%d\n",state.full);
    if(state.full!=144655||state.pc<95||state.pc>=100)return 11;
    int trough=state.pc;
    for(int i=0;i<30;i++)update(&state,&real,0,1,0,-1,0);
    if(state.pc!=trough)return 12;
    for(int i=0;i<12;i++)update(&state,&real,0,1,0,-1,144655);
    if(state.pc<=trough)return 13;
    update(&state,&real,0,1,1,-1,160000);
    if(state.source!=FROM_ALARM||state.pc!=-1)return 14;
    puts("PASS settling, outlier rejection, genuine recovery and independent low alarm");
    puts("PASS isolated pin filter, medians, missing calibration, full transition, estimated discharge, charging hold, kernel priority");
    return 0;
}
static int inst=-1,mounted=0,instance=0;
static void cleanup(void){
    if(inst>=0){close(inst);inst=-1;}
    if(instance){put("tracing_on","0");chdir("..");rmdir(FNAME);}
    if(mounted){
        chdir("/");
        if(!umount(TRACE))rmdir(TRACE);
    }
}
static int tap(void){
    /* debugfs is mounted read-only after boot. A live service replacement
     * needs the same separate mount that early startup already uses. */
    struct statvfs v;
    if((chdir("/sys/kernel/tracing/instances")&&chdir("/sys/kernel/debug/tracing/instances"))||
       statvfs(".",&v)||(v.f_flag&ST_RDONLY)){
        if(mkdir(TRACE,0700)&&errno!=EEXIST)return -1;
        if(mount("tracefs",TRACE,"tracefs",MS_NOSUID|MS_NODEV|MS_NOEXEC,NULL))return -1;
        mounted=1;
        if(chdir(TRACE "/instances"))return -1;
    }
    if(mkdir(FNAME,0700)){
        /* A prior unclean exit can leave our named instance allocated.
         * The exclusive /run lock has already excluded an active owner. */
        if(errno!=EEXIST||rmdir(FNAME)||mkdir(FNAME,0700))return -1;
    }
    if(chdir(FNAME))return -1;
    instance=1;
    if(put("tracing_on","0")||put("buffer_size_kb","8")||put("trace_clock","mono")||
       put("events/gpio/gpio_direction/filter","gpio == 4 && in == 1 && err == 0")||
       put("events/gpio/gpio_value/filter","gpio == 4 && get == 1 && value == 1")||
       put("events/gpio/gpio_direction/enable","1")||put("events/gpio/gpio_value/enable","1")||
       put("tracing_on","1"))return -1;
    inst=open("trace_pipe",O_NONBLOCK|O_RDONLY|O_CLOEXEC);
    return inst<0?-1:0;
}
/* Publish only the two measured rates. Do not give graphical sessions
 * permission to open debugfs or modify any of the clock controls. */
static void publish_clocks(void){
    static int last_arm,last_ahb;
    int arm=number("/sys/kernel/debug/clk/arm/clk_rate");
    int ahb=number("/sys/kernel/debug/clk/ahb/clk_rate");
    if(arm==last_arm&&ahb==last_ahb)return;
    if(arm<1000000||ahb<1000000){
        unlink(CLOCKS);last_arm=last_ahb=0;return;
    }
    char msg[64];
    snprintf(msg,sizeof msg,"1 %d %d\n",(arm+500000)/1000000,(ahb+500000)/1000000);
    if(!atomic(CLOCKS,msg,0)){last_arm=arm;last_ahb=ahb;}
}
static int tick(Gauge *g,const Curve *c,Sample *s){
    publish_clocks();
    char status[48],level[48];
    int n=readbuf(BAT "status",status,sizeof status-1);
    if(n<=0)return -1;
    status[n]=0;
    int discharge=!strncmp(status,"Discharging",11);
    int full=!strncmp(status,"Full",4);
    n=readbuf(BAT "capacity_level",level,sizeof level-1);
    level[n>0?n:0]=0;
    int low=!strncmp(level,"Low",3)||!strncmp(level,"Critical",8);
    int cap=number(BAT "capacity");
    /* The last GPIO edge can arrive just before the kernel posts the
     * power-supply transition. Hold a pending sample across that race. */
    struct timespec now;clock_gettime(CLOCK_MONOTONIC,&now);
    if(s->pending&&(uint64_t)now.tv_sec*1000000>s->end+8000000)s->pending=0;
    if(update(g,c,full,discharge,low,cap,discharge?s->pending:0)){
        char data[40];snprintf(data,sizeof data,"%d\n",g->full);
        if(atomic(FULL,data,1))perror("saving full reference");
    }
    if(discharge)s->pending=0;
    static char prev[100];
    char row[100];
    snprintf(row,sizeof row,"1 %d %d %d %d %d %d %d\n",g->pc,g->source,g->full,
             g->raw,g->average,g->count,low);
    if(strcmp(row,prev)&&!atomic(OUT,row,0))strcpy(prev,row);
    return 0;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--self-test"))return check();
    int probe=argc==2&&!strcmp(argv[1],"--probe");
    int resume=argc==2&&!strcmp(argv[1],"--resume-charge");
    if(!probe&&!resume&&argc!=1)return 2;
    umask(077);
    Curve c={0};Gauge g={.pc=-1};Sample sample={0};
    if(table(&c))return 3;
    int lock=open("/run/smart-gauge.lock",O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600);
    if(lock<0||flock(lock,LOCK_EX|LOCK_NB))return 4;
    signal(SIGINT,stop);signal(SIGTERM,stop);signal(SIGHUP,SIG_IGN);
    if(tap()){
        perror("reading isolated sense events");cleanup();return 5;
    }
    if(probe){
        printf("PASS GPIO4 only, %d OCV points, %d uV threshold, %d-%d uV range\n",
            c.n,c.threshold,c.uv[c.n-1],c.uv[0]);
        cleanup();return 0;
    }
    g.full=number(FULL);
    if(g.full<1000||g.full>=MAX_RISE)g.full=0;
    if(resume){
        char row[128],tail;
        int version,pc,src,full,raw,avg,n,low;
        if(fgets(row,sizeof row,stdin)&&
           sscanf(row,"%d %d %d %d %d %d %d %d %c",&version,&pc,&src,&full,&raw,&avg,&n,&low,&tail)==8&&
           version==1&&src==FROM_LAST&&(unsigned)pc<=100&&full==g.full&&full>=1000&&
           raw>=1000&&raw<MAX_RISE&&avg>=1000&&avg<MAX_RISE&&n>0&&n<1000000&&!low){
            g.pc=pc;g.source=FROM_LAST;g.raw=raw;g.average=avg;g.count=n;g.charging=1;
        }
    }
    char buf[4096],line[384];size_t pos=0;
    while(!done){
        if(tick(&g,&c,&sample))break;
        struct pollfd fd={inst,POLLIN,0};
        int ready=poll(&fd,1,sample.pending?300:4000);
        if(ready<0&&errno==EINTR)continue;
        if(ready<0||fd.revents&(POLLERR|POLLHUP|POLLNVAL))break;
        if(!ready)continue;
        int n=read(inst,buf,sizeof buf);
        if(n<0&&(errno==EINTR||errno==EAGAIN))continue;
        if(n<=0)break;
        for(int i=0;i<n;i++){
            if(buf[i]=='\n'){line[pos]=0;edge(&sample,line);pos=0;}
            else if(pos+1<sizeof line)line[pos++]=buf[i];
        }
    }
    cleanup();unlink(OUT);unlink(CLOCKS);
    return done?0:6;
}
