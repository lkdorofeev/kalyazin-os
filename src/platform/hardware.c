#include "panel.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <termios.h>
#include <sound/asound.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int mixer(int fd,const char *name,int v){
    struct snd_ctl_elem_info info={0};
    info.id.iface=SNDRV_CTL_ELEM_IFACE_MIXER;
    snprintf((char*)info.id.name,sizeof info.id.name,"%s",name);
    if(ioctl(fd,SNDRV_CTL_IOCTL_ELEM_INFO,&info)<0||info.count>32||
      (info.type!=SNDRV_CTL_ELEM_TYPE_INTEGER&&info.type!=SNDRV_CTL_ELEM_TYPE_BOOLEAN))return -1;
    struct snd_ctl_elem_value value={0};value.id=info.id;
    if(ioctl(fd,SNDRV_CTL_IOCTL_ELEM_READ,&value)<0)return -1;
    long min=info.value.integer.min,diff=info.value.integer.max-min;
    if(diff<=0)return -1;
    if(v>=0){
        long raw=min+(bound(v,0,100)*diff+50)/100;
        for(unsigned i=0;i<info.count;i++)value.value.integer.value[i]=raw;
        if(ioctl(fd,SNDRV_CTL_IOCTL_ELEM_WRITE,&value)<0)return -1;
    }
    return (int)(((value.value.integer.value[0]-min)*100+diff/2)/diff);
}
int audio_pcm(int which,int v){
    if(which!=PCM_FADER&&which!=PCM_ENABLE)return -1;
    int fd=open("/dev/snd/controlC0",(v<0?O_RDONLY:O_RDWR)|O_CLOEXEC);
    if(fd<0)return -1;
    int result=mixer(fd,which==PCM_FADER?"PCM Playback Volume":"PCM Playback Switch",v);
    close(fd);return result;
}
int audio_level(int v){
    int fd=open("/dev/snd/controlC0",(v<0?O_RDONLY:O_RDWR)|O_CLOEXEC);if(fd<0)return -1;
    int percent=mixer(fd,"PCM Playback Volume",v);
    if(v>=0&&percent>=0){
        mixer(fd,"PCM Playback Switch",v?100:0);
        if(v){
            if(mixer(fd,"Master Playback Volume",-1)==0)mixer(fd,"Master Playback Volume",55);
            mixer(fd,"Master Playback Switch",100);
            if(mixer(fd,"Headphone Playback Volume",-1)==0)mixer(fd,"Headphone Playback Volume",45);
            mixer(fd,"Headphone Playback Switch",100);
        }
    }
    if(mixer(fd,"PCM Playback Switch",-1)==0)percent=0;
    close(fd);return percent;
}
int backlight_level(int value){
    const char *path="/sys/class/backlight/backlight/brightness";
    int max=number("/sys/class/backlight/backlight/max_brightness",0);
    if(max!=PANEL_BRIGHT)return -1;
    if(value>=0&&write_number(path,bound(value,PANEL_DIM,max)))return -1;
    return number(path,-1);
}
#define BIT_ON(bits,n) (((bits)[(n)/8]>>((n)%8))&1)
#ifndef INPUT_DIR
#define INPUT_DIR "/dev/input"
#endif
static int watch_inputs(void){
    int fd=inotify_init1(IN_NONBLOCK|IN_CLOEXEC);
    if(fd>=0&&inotify_add_watch(fd,INPUT_DIR,IN_CREATE|IN_ATTRIB|IN_MOVED_TO|
            IN_DELETE|IN_MOVED_FROM|IN_DELETE_SELF|IN_MOVE_SELF)<0){
        close(fd);fd=-1;
    }
    return fd;
}
/* The chassis pad enumerates as a wheel mouse. Do not key on the event
 * number or a mouse's marketing name: both change after a hotplug. */
static int built_in_pointer(int fd){
    struct input_id id={0};
    char phys[64]={0};
    if(ioctl(fd,EVIOCGID,&id)<0||id.bustype!=BUS_I8042||id.vendor!=2)return 0;
    if(ioctl(fd,EVIOCGPHYS(sizeof phys-1),phys)<0)return 0;
    return !strncmp(phys,"wm8505/serio1/input",sizeof("wm8505/serio1/input")-1);
}
static int scan(Seat *s,int probe){
    uint32_t present=0;
    for(int i=0;i<s->num;i++)present|=1u<<s->device[i].index;
    s->retry=0;
    for(int k=0;k<32&&s->num<MAX_INPUTS;k++){
        if(present&(1u<<k))continue;
        char path[96];snprintf(path,sizeof path,INPUT_DIR "/event%d",k);
        int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
        if(fd<0){
            /* devtmpfs creates the node before mdev assigns its group. */
            if(errno==EACCES)s->retry=msec()+1000;
            continue;
        }
        unsigned char keys[(KEY_CNT+7)/8]={0},rel[(REL_CNT+7)/8]={0};
        ioctl(fd,EVIOCGBIT(EV_KEY,sizeof keys),keys);
        ioctl(fd,EVIOCGBIT(EV_REL,sizeof rel),rel);
        int kb=BIT_ON(keys,KEY_A)&&BIT_ON(keys,KEY_ENTER);
        int ptr=BIT_ON(rel,REL_X)&&BIT_ON(rel,REL_Y);
        if(!kb&&!ptr){close(fd);continue;}
        int builtin=ptr&&built_in_pointer(fd);
        if(probe==1){
            char name[96]={0};
            ioctl(fd,EVIOCGNAME(sizeof name-1),name);
            printf("input %s %s %s\n",path,kb?"keyboard":builtin?"trackpad":"pointer",name);
        }else if(!probe&&ioctl(fd,EVIOCGRAB,1)){
            if(errno==EBUSY||errno==EINTR)s->retry=msec()+1000;
            close(fd);continue;
        }
        s->has_pointer|=ptr;s->has_keys|=kb;
        s->device[s->num]=(InputDevice){.index=k,.pointer=ptr,.keyboard=kb,.trackpad=builtin};
        s->fds[s->num++]=(struct pollfd){.fd=fd,.events=POLLIN};
    }
    if(probe!=1&&s->watch<0)s->retry=msec()+1000;
    return (s->has_pointer||s->has_keys)?0:-1;
}
int device_probe(void){
    Panel d;if(panel_open(&d,0))return 2;
    printf("display %d x %d %d bpp stride %d mapped %d\n",WIDTH,HEIGHT,d.bpp,d.pitch,d.memlen);
    panel_close(&d);
    Seat s={.tty=-1};scan(&s,1);
    for(int i=0;i<s.num;i++)close(s.fds[i].fd);
    printf("brightness %d / %d volume %d\n",backlight_level(-1),PANEL_BRIGHT,audio_level(-1));
    return s.has_keys&&s.has_pointer?0:3;
}
static int grab(Seat *s){
    struct vt_stat st;
    if(ioctl(s->tty,VT_GETSTATE,&st)<0||st.v_active!=s->id){errno=EBUSY;return -1;}
    if(ioctl(s->tty,KDGETMODE,&s->kd_mode)||ioctl(s->tty,KDGKBMODE,&s->keyboard_mode))return -1;
    /* Watch before enumerating so an insertion cannot fall into a gap. */
    s->watch=watch_inputs();
    if(scan(s,0)<0)return -1;
    if(ioctl(s->tty,KDSETMODE,KD_GRAPHICS))return -1;
    s->active=1;
    /* Exclusive evdev grabs suppress the console too, even with drivers
     * whose foreground tty disallows K_OFF for non-root sessions. */
    ioctl(s->tty,KDSKBMODE,K_OFF);
    memset(s->down,0,sizeof s->down);
    return 0;
}
int seat_open(Seat *s,int vt){
    memset(s,0,sizeof *s);s->id=vt;s->watch=-1;
    char path[48];snprintf(path,sizeof path,"/dev/tty%d",vt);
    s->tty=open(path,O_RDWR|O_NOCTTY|O_CLOEXEC);
    if(s->tty<0||grab(s)){
        perror("active VT and evdev");seat_close(s);return -1;
    }
    return 0;
}
static void release(Seat *s){
    if(s->watch>=0&&s->tty>=0)close(s->watch);
    s->watch=-1;s->retry=0;
    if(s->active){
        ioctl(s->tty,KDSKBMODE,s->keyboard_mode);
        ioctl(s->tty,KDSETMODE,s->kd_mode);
        s->active=0;
    }
    for(int i=0;i<s->num;i++)close(s->fds[i].fd);
    s->num=0;s->has_keys=s->has_pointer=0;
}
/* Keep the virtual terminal in graphics mode across a child handoff.
 * Dropping the grab must not cause fbcon to paint over the desktop. */
void seat_park(Seat *s){
    int active=s->active;
    s->active=0;release(s);s->active=active;
}
int seat_resume(Seat *s){
    int display=s->kd_mode,keyboard=s->keyboard_mode;
    int rc=grab(s);
    s->kd_mode=display;s->keyboard_mode=keyboard;
    s->entered=0;
    if(rc<0)release(s);
    return rc;
}
void seat_close(Seat *s){
    release(s);
    if(s->tty>=0){close(s->tty);s->tty=-1;}
}
#include "loginput.h"
/* Keep the keyboard in normal console mode for Alt+F1. A separate
 * reader only handles the work log keys, and never grabs tty9 during
 * a benchmark. No resident dashboard process or spare frame buffer. */
int seat_worklog(Seat *s,int (*present_log)(int)){
    if(!s->active||s->id!=1)return -1;
    release(s);
    int fd=open("/dev/tty8",O_RDWR|O_CLOEXEC|O_NONBLOCK|O_NOCTTY);
    if(fd<0)return grab(s);
    struct termios was,t;
    int restore=0;
    if(!tcgetattr(fd,&was)){
        t=was;t.c_lflag&=~(ICANON|ECHO);t.c_cc[VMIN]=1;t.c_cc[VTIME]=0;
        restore=!tcsetattr(fd,TCSAFLUSH,&t);
    }
    if(ioctl(s->tty,VT_ACTIVATE,8)==0&&ioctl(s->tty,VT_WAITACTIVE,8)==0){
        static const char mode[]="\033[9;0]\033[?25l\033[2J\033[H";
        (void)write(fd,mode,sizeof mode-1);
        int home=log_loop(s,fd,present_log);
        if(home){
            struct vt_stat vt;
            /* Give a queued kernel console switch a chance to settle.
             * Never redirect an unrelated switch, e.g. a test on tty9. */
            if(home==4)poll(NULL,0,20);
            if(ioctl(s->tty,VT_GETSTATE,&vt)==0&&log_can_return(home,vt.v_active)&&
               ioctl(s->tty,VT_ACTIVATE,s->id)==0)
                (void)ioctl(s->tty,VT_WAITACTIVE,s->id);
        }
    }
    if(restore)tcsetattr(fd,TCSAFLUSH,&was);
    close(fd);
    return grab(s);
}
/* A lost button is a cancellation, never a click on whatever is under
 * the pointer. Keep other devices grabbed and preserve their key state. */
static void cancel_device(Seat *s,int i,InputHandler fn,void *arg){
    unsigned char *held=s->device[i].held;
    int lost=0;
    for(int k=0;k<KEY_CNT;k++)if(BIT_ON(held,k)){
        int other=0;
        for(int j=0;j<s->num;j++)if(i!=j&&BIT_ON(s->device[j].held,k)){other=1;break;}
        if(!other){s->down[k]=0;lost=1;}
    }
    memset(held,0,sizeof s->device[i].held);
    if(lost)fn(arg,EV_SYN,SYN_DROPPED,0);
}
static void detach(Seat *s,int i,InputHandler fn,void *arg){
    cancel_device(s,i,fn,arg);
    close(s->fds[i].fd);
    --s->num;
    if(i!=s->num){
        s->fds[i]=s->fds[s->num];
        s->device[i]=s->device[s->num];
    }
    s->has_pointer=s->has_keys=0;
    for(int j=0;j<s->num;j++){
        s->has_pointer|=s->device[j].pointer;
        s->has_keys|=s->device[j].keyboard;
    }
}
static void drain_watch(Seat *s){
    union { struct inotify_event aligned; char data[512]; } buffer;
    for(;;){
        ssize_t n=read(s->watch,buffer.data,sizeof buffer.data);
        if(n<0&&errno==EINTR)continue;
        if(n<0&&errno==EAGAIN)return;
        if(n<=0)break;
        for(size_t at=0;at<(size_t)n;){
            struct inotify_event *e=(void*)(buffer.data+at);
            if(e->mask&(IN_IGNORED|IN_DELETE_SELF|IN_MOVE_SELF))goto gone;
            at+=sizeof *e+e->len;
        }
    }
gone:
    close(s->watch);s->watch=-1;
}
static int seat_timeout(Seat *s,int ms){
    if(s->retry){
        int64_t left=s->retry-msec();
        if(ms<0||left<ms)ms=left>0?(int)left:0;
    }
    s->fds[s->num]=(struct pollfd){.fd=s->watch,.events=POLLIN};
    return ms;
}
int seat_pump(Seat *s,int ms,InputHandler fn,void *arg){
    if(!s->active)return -1;
    ms=seat_timeout(s,ms);
    int r=poll(s->fds,s->num+1,ms);
    if(r<0&&errno!=EINTR)return -1;
    if(r<0)return 0;
    return seat_collect(s,r,fn,arg,0);
}
int seat_wait(Seat *s,int ms,InputHandler fn,void *arg,const struct pollfd *peers,int count){
    if(!count)return seat_pump(s,ms,fn,arg);
    if(!s->active||!peers||(unsigned)count>SEAT_PEERS||(unsigned)s->num>MAX_INPUTS)return -1;
    ms=seat_timeout(s,ms);
    struct pollfd batch[MAX_INPUTS+1+SEAT_PEERS];
    int n=s->num+1;
    memcpy(batch,s->fds,n*sizeof(*batch));
    memcpy(batch+n,peers,count*sizeof(*batch));
    int r=poll(batch,n+count,ms);
    if(r<0)return errno==EINTR?0:-1;
    /* Do not hold references to peers across input dispatch. A key
     * handler can close a tab, cancel a worker or start another one. */
    for(int i=0;i<n;i++)s->fds[i].revents=batch[i].revents;
    return seat_collect(s,r,fn,arg,0);
}
static int seat_collect(Seat *s,int r,InputHandler fn,void *arg,int mode){
    int changed=s->fds[s->num].revents!=0,received=0;
    if(changed)drain_watch(s);
    struct input_event e[32];
    for(int i=0;r>0&&i<s->num;){
        if(s->fds[i].revents&(POLLERR|POLLHUP|POLLNVAL)){
            detach(s,i,fn,arg);changed=1;continue;
        }
        if(!(s->fds[i].revents&POLLIN)){i++;continue;}
        ssize_t n=read(s->fds[i].fd,e,sizeof e);
        if(n<0&&(errno==EINTR||errno==EAGAIN)){i++;continue;}
        if(n<=0){detach(s,i,fn,arg);changed=1;continue;}
        received++;
        for(int j=0;j<(int)(n/(int)sizeof e[0]);j++){
            if(e[j].type==EV_SYN&&e[j].code==SYN_DROPPED){
                /* Ignore the rest of this incomplete input report.
                 * A lost motion must never be added to the next stroke. */
                s->device[i].desync=1;
                for(int k=0;k<s->num;k++)memset(s->device[k].held,0,sizeof s->device[k].held);
                memset(s->down,0,sizeof s->down);
                fn(arg,EV_SYN,SYN_DROPPED,0);continue;
            }
            if(s->device[i].desync){
                if(e[j].type==EV_SYN&&e[j].code==SYN_REPORT)s->device[i].desync=0;
                continue;
            }
            /* The log has a normal console keyboard. Only observe chords
             * handled by the kernel before they reach that console. */
            if(mode==2&&e[j].type==EV_KEY){
                unsigned code=e[j].code;
                if(code!=BTN_LEFT&&code!=BTN_RIGHT&&code!=KEY_LEFTALT&&
                   code!=KEY_RIGHTALT&&code!=KEY_F4&&code!=KEY_TAB)continue;
            }
            if(e[j].type==EV_KEY&&e[j].code<KEY_CNT){
                unsigned key=e[j].code,mask=1u<<(key%8);
                unsigned char *held=&s->device[i].held[key/8];
                if(e[j].value){
                    *held|=mask;
                    if(e[j].value==1&&s->down[key])continue;
                }else{
                    *held&=~mask;
                    int other=0;
                    for(int k=0;k<s->num;k++)if(BIT_ON(s->device[k].held,key)){other=1;break;}
                    if(other)continue;
                }
                s->down[key]=e[j].value!=0;
            }
            fn(arg,e[j].type,e[j].code,e[j].value);
        }
        i++;
    }
    if(changed||(s->retry&&msec()>=s->retry)){
        if(s->watch<0)s->watch=watch_inputs();
        scan(s,mode);
    }
    return received;
}
int key_ascii(unsigned key,int shift){
    static const char letters[][2][15]={{"1234567890-=","!@#$%^&*()_+"},{"qwertyuiop[]","QWERTYUIOP{}"},
        {"asdfghjkl;'\x60","ASDFGHJKL:\"\x7e"},{"zxcvbnm,./","ZXCVBNM<>?"}};
    static const int k[]={KEY_1,KEY_Q,KEY_A,KEY_Z},end[]={KEY_EQUAL,KEY_RIGHTBRACE,KEY_GRAVE,KEY_SLASH};
    if(key==KEY_SPACE)return ' ';
    if(key==KEY_BACKSLASH)return shift?'|':'\\';
    for(int i=0;i<4;i++)if((int)key>=k[i]&&(int)key<=end[i])return letters[i][!!shift][key-k[i]];
    return 0;
}
