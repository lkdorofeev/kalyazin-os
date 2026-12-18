/* Activity is a view in SmartShell's own canvas. No process or display
 * surface is allocated for the log. The desktop and Original presentations
 * share the same filtered input. No log text is ever sent to the tty. */
#include "shell.h"
#include "material.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>

#define NIGHT RGB(0x0c1e28)
#define SHADE RGB(0x122b36)
#define RULE RGB(0x27424e)
#define FOG RGB(0xa7c1cb)
#define CYAN RGB(0x6be6ce)
#define CHART RGB(0x1f5055)
enum { RECENT=12, HISTORY=42, GRAPH=48 };
typedef struct {char *when,*tag,*title,*explain;} Update;
typedef struct {char *when,*where,*text;} Entry;
typedef struct {
    char text[16384],pulse[32],time[16];
    char *stage,*title,*detail,*doing;
    char *progress_name,*progress_unit;
    unsigned progress_done,progress_total;
    Update notes[RECENT];Entry commands[HISTORY];
    int note_count,command_count,mode,cursor,valid,connected,fresh;
    unsigned previous,rest,usage[GRAPH],count;
    int64_t seen,check,sample;
    struct timespec stamp;
} Activity;
static Activity a;
static const Rect display={0,0,800,480},aerial={501,83,82,84},light={547,6,33,31};

static char *word(char **src){
    char *p=strsep(src,"\t");
    return p?p:"";
}
static void clear_progress(void){
    a.progress_name=a.progress_unit="";a.progress_done=a.progress_total=0;
}
static int amount(const char *s,unsigned *value){
    unsigned n=0;
    if(!*s)return -1;
    do{
        if(*s<'0'||*s>'9'||n>99999)return -1;
        n=n*10+(unsigned)(*s++-'0');
    }while(*s);
    *value=n;return 0;
}
static void empty(void){
    clear_progress();
    a.stage="SMARTBOOK";a.title="Waiting for the build computer";
    a.detail="This screen will update as soon as the next message arrives.";
    a.doing="Waiting";a.note_count=a.command_count=a.valid=0;
}
static int parse(const char *file){
    char path[PATH_MAX];
    snprintf(path,sizeof path,"%s",file);
    if(read_line(path,a.text,sizeof a.text))return -1;
    char *p=a.text;
    if(strcmp(word(&p),"LOG2")){empty();return -1;}
    a.stage=word(&p);a.title=word(&p);a.detail=word(&p);a.doing=word(&p);
    a.note_count=bound(atoi(word(&p)),0,RECENT);
    a.command_count=bound(atoi(word(&p)),0,HISTORY);
    for(int i=0;i<a.note_count;i++){
        Update *u=a.notes+i;u->when=word(&p);u->tag=word(&p);
        u->title=word(&p);u->explain=word(&p);
    }
    for(int i=0;i<a.command_count;i++){
        Entry *c=a.commands+i;
        c->when=word(&p);c->where=word(&p);c->text=word(&p);
    }
    clear_progress();
    if(p&&!strcmp(word(&p),"PROGRESS")){
        char *name=word(&p),*d=word(&p),*t=word(&p),*unit=word(&p);
        unsigned done,total;
        if(*name&&*unit&&strlen(name)<=32&&strlen(unit)<=10&&
           !amount(d,&done)&&!amount(t,&total)&&total&&done<=total){
            a.progress_name=name;a.progress_unit=unit;
            a.progress_done=done;a.progress_total=total;
        }
    }
    a.valid=1;return 0;
}
static const char *wrap(const char *s,int x,int y,int f,Pixel color,int w,int dy,int lines){
    while(lines-->0&&*s){
        if(!lines){elide(x,y,f,color,w,s);return s+strlen(s);}
        int fit=0,space=0,t=0;
        while(s[fit]&&fit<254){
            int d=advance(f,(unsigned char)s[fit]);
            if(t+d>w)break;
            t+=d;if(s[fit]==' ')space=fit;fit++;
        }
        if(s[fit]&&space>0)fit=space;
        char b[256];memcpy(b,s,fit);b[fit]=0;label(x,y,f,color,b);
        s+=fit;while(*s==' ')s++;
        y+=dy;
    }
    return s;
}
static void top(void){
    fill(0,0,800,44,NIGHT);
    for(int j=0;j<3;j++)for(int i=0;i<4;i++)fill(22+j*7+i*2,29-i*4,5,4,j==0?AQUA:j==1?SNOW:AMBER);
    label(60,22,SB,WHITE,ui_copy("Kalyazin OS"));
    fill(164,13,1,18,RULE);label(184,22,REG,COOL,"Live activity");
    label(580,22,SB,a.connected?CYAN:AMBER,a.connected?"SSH connected":"Link paused");
    fill(703,13,1,18,RULE);right(778,22,MONO,WHITE,a.time);
}
static void pulse(int64_t now){
    fill(light.x,light.y,light.w,light.h,NIGHT);
    int dt=now-a.seen>=1200?1200:(int)(now-a.seen);
    if(a.connected){
        int q=dt*11/1200;
        disc(564,22,6+q,blend(NIGHT,CYAN,13-q));
        disc(564,22,5,dt>=1200?FOG:CYAN);
    }else{
        disc(564,22,6,AMBER);disc(564,22,3,NIGHT);
    }
}
/* Miniature of the owner's RT-64 winter painting, using the exact desktop
 * pixels. The aerial waves move only when new heartbeats reach the board. */
static Pixel background[84][82];
static void landscape(int64_t now){
    Rect r=cut(clip,(Rect){364,44,436,144});
    if(clip.x==aerial.x){
        for(int j=0;j<84;j++)memcpy(canvas+(j+83)*800+501,background[j],164);
        goto waves;
    }
    for(int x=r.x;x<r.x+r.w;x++){
        int q=bound(((x-422)*512)/210,0,496),sx=bound(2*(x-397),0,799);
        for(int y=r.y;y<r.y+r.h;y++){
            Pixel sky=ui.back[(2*(y-44)+17)*800+sx];
            int alpha=(q+((x*7+y*13)&15))>>4;
            if(y>160)sky=blend(sky,NIGHT,(y-160)*12/28);
            Pixel dusk=blend(SHADE,sky,alpha);
            canvas[y*800+x]=dusk;
        }
    }
    for(int j=0;j<84;j++)memcpy(background[j],canvas+(j+83)*800+501,164);
waves:
    if(a.connected&&now-a.seen<1900){
        unsigned phase=(unsigned)(now%1450)*65536/1450;
        for(int j=0;j<3;j++){
            unsigned f=(phase+j*21845)&65535;
            int radius=9+((f*53)>>16);
            Pixel c=blend(RGB(0x254456),CYAN,31-(f>>12));
            int q=radius*3/5;
            for(int y=-q;y<=q;y++){
                int x=574-radius+(y*y)/(2*radius);
                dot(x-1,125+y,RGB(0x1a4d58));dot(x,125+y,c);dot(x+1,125+y,c);
            }
        }
        disc(574,125,3,AMBER);
    }
}
static void feature(int64_t now){
    fill(0,44,800,144,SHADE);landscape(now);
    roundbox(24,62,6,12,3,AMBER);
    elide(39,68,SB,AMBER,425,a.stage);
    int f=width(HEAD,a.title)>470?TITLE:HEAD;
    elide(23,101,f,WHITE,472,a.title);
    wrap(a.detail,24,134,REG,MIST,439,21,2);
    fill(0,188,800,1,RULE);
}
static void timeline(void){
    label(24,213,BOLD,SNOW,"Recent updates");
    if(!a.note_count)label(25,258,REG,COOL,"New updates will appear here.");
    int count=bound(a.note_count-a.cursor,0,4);
    if(count>=2)fill(31,248,2,49*(count-1),RULE);
    for(int i=0;i<count;i++){
        const Update *u=&a.notes[a.cursor+i];
        int y=248+i*49;
        int pass=!strcmp(u->tag,"PASS"),attention=!strcmp(u->tag,"WARN");
        Pixel c=pass?CYAN:attention?AMBER:!strcmp(u->tag,"FIX")?AMBER:RGB(0x93c6e9);
        disc(32,y,11,NIGHT);disc(32,y,8,c);
        if(pass){
            for(int k=0;k<2;k++){line(28,y+k,31,y+2+k,NIGHT);line(31,y+2+k,36,y-3+k,NIGHT);}
        }else if(attention)center(32,y,SB,NIGHT,"!");
        else{disc(32,y,6,NIGHT);disc(32,y,3,c);}
        elide(53,y,BOLD,i==0?WHITE:MIST,365,u->title);
        right(518,y,MONO,FOG,u->when);
        elide(53,y+19,SM,FOG,465,u->explain);
    }
}
static void stats(void){
    label(560,213,BOLD,SNOW,"On this device");
    unsigned busy=a.usage[(a.count+GRAPH-1)%GRAPH];
    char b[56];snprintf(b,sizeof b,"%u%%",busy);
    label(560,245,SM,FOG,ui_copy("CPU load"));
    right(776,245,BOLD,WHITE,a.count?b:"...");
    for(int y=265;y<=319;y+=18)fill(560,y,216,1,RULE);
    int n=a.count>GRAPH?GRAPH:(int)a.count,x0=0,y0=0;
    for(int i=0;i<n;i++){
        unsigned k=(a.count-n+i)%GRAPH;
        int x=560+((GRAPH-n+i)*214)/(GRAPH-1);
        int y=318-(int)a.usage[k]*52/100;
        if(i){
            for(int j=x0+1;j<=x;j++){
                int top=y0+(j-x0)*(y-y0)/(x-x0);
                fill(j,top,1,319-top,CHART);
            }
            line(x0,y0,x,y,CYAN);line(x0,y0+1,x,y+1,CYAN);
        }
        x0=x;y0=y;
    }
    if(n)disc(x0,y0,3,CYAN);
    snprintf(b,sizeof b,"%d MiB",ui.status.free_kb/1024);
    label(560,348,SM,FOG,"RAM available");right(776,348,BOLD,WHITE,b);
    roundbox(560,364,216,6,3,RULE);
    if(ui.status.total_kb>0)roundbox(560,364,216*bound(ui.status.free_kb,0,ui.status.total_kb)/ui.status.total_kb,6,3,CYAN);
    label(560,404,SM,FOG,"Wi-Fi");
    if(ui.status.signal> -110&&ui.status.online)snprintf(b,sizeof b,"%d dBm",ui.status.signal);
    else snprintf(b,sizeof b,"%s",ui.status.online?"Online":"Offline");
    right(776,404,SB,ui.status.online?MIST:AMBER,b);
}
static void command_view(void){
    label(24,74,BOLD,WHITE,"Command history");
    right(775,74,SM,FOG,"Private settings are hidden");
    fill(24,95,752,1,RULE);
    for(int i=0;i<7&&i+a.cursor<a.command_count;i++){
        Entry *e=&a.commands[i+a.cursor];
        int y=118+46*i;
        label(24,y,MONO,FOG,e->when);
        label(102,y,SB,!strcmp(e->where,"Device")?AMBER:CYAN,e->where);
        wrap(e->text,179,y,MONO,WHITE,596,17,2);
    }
}
static void footer(void){
    fill(0,434,800,46,SHADE);
    roundbox(22,445,60,23,5,RULE);center(52,456,SB,SNOW,"Space");
    label(91,456,SM,MIST,a.mode?"Updates":"Commands");
    roundbox(191,445,54,23,5,RULE);
    icon(207,456,I_UP,COOL);icon(229,456,I_DOWN,COOL);
    label(255,456,SM,MIST,ui_copy("Scroll"));
    roundbox(327,445,68,23,5,RULE);center(361,456,SB,SNOW,"Alt + F1");
    label(405,456,SM,MIST,"Desktop");
    right(776,456,SB,a.connected?CYAN:AMBER,a.connected?a.doing:"Waiting for SSH");
}
#include "activity-window.h"
static void screen(int64_t now){
    if(glass_mode){work_screen(now);return;}
    clip=display;fill(0,0,800,480,NIGHT);
    top();pulse(now);
    if(a.mode)command_view();
    else{
        feature(now);timeline();fill(538,207,1,205,RULE);stats();
    }
    footer();
}
static void sample_cpu(void){
    char b[256];
    unsigned u,n,k,i,wait,irq,soft;
    if(!read_line("/proc/stat",b,sizeof b)&&sscanf(b,"cpu %u %u %u %u %u %u %u",&u,&n,&k,&i,&wait,&irq,&soft)==7){
        unsigned t=u+n+k+i+wait+irq+soft,dt=t-a.previous,idle=i+wait-a.rest;
        if(a.previous&&dt&&idle<=dt)a.usage[a.count++%GRAPH]=100-idle*100/dt;
        a.previous=t;a.rest=i+wait;
    }
    sync_status();
    time_t t=time(NULL);struct tm tm;localtime_r(&t,&tm);
    strftime(a.time,sizeof a.time,"%H:%M:%S",&tm);
}
int activity_frame(int key){
    if(key==27||key=='q'||key=='Q'||key==0x108)return -1;
    int64_t now=msec();int full=key!=0,second=0;
    if(key==-1){
        memset(&a,0,sizeof a);empty();
        a.seen=now-10000;
        if(glass_mode)work_reset(now);
    }
    if((key&0x70000)==0x10000){
        if(!glass_mode)return 200;
        int kind=(key>>12)&7;
        if(kind!=5)return work_pointer(kind,((key&4095)^2048)-2048);
        full=0;
    }else if(glass_mode){
        if(key>0)work_key(key);
        full=key==-1;
    }else{
        if(key==' '||key=='\t'){a.mode^=1;a.cursor=0;}
        if(key=='A'||key=='k')a.cursor++;
        if(key=='B'||key=='j')a.cursor--;
        if(key=='H'||key=='g'||key==0x104)a.cursor=0;
    }
    if(now>=a.check){
        struct stat st;
        if(!stat("/run/smart/activity",&st)&&(!a.valid||a.stamp.tv_sec!=st.st_mtim.tv_sec||
            a.stamp.tv_nsec!=st.st_mtim.tv_nsec)){
            if(!parse("/run/smart/activity")){
                a.stamp=st.st_mtim;
                if(glass_mode)work_received();else full=1;
            }
        }
        char tick[32];
        if(!read_line("/run/smart/heartbeat",tick,sizeof tick)&&*tick&&strcmp(a.pulse,tick)){
            if(*a.pulse)a.seen=now;
            strcpy(a.pulse,tick);
        }
        int ok=a.valid&&now-a.seen<4550&&!access("/run/smart/live",F_OK);
        if(a.connected!=ok){a.connected=ok;if(glass_mode)work_link();else full=1;}
        a.check=now+180;
    }
    if(now>=a.sample){sample_cpu();second=1;a.sample=now+1000;}
    if(glass_mode)return work_present(now,full,second);
    int last=a.mode?a.command_count-7:a.note_count-4;
    a.cursor=bound(a.cursor,0,last>0?last:0);
    if(full){
        screen(now);panel_rect(&ui.display,canvas,display);
    }else{
        if(second){
            top();pulse(now);panel_rect(&ui.display,canvas,(Rect){544,0,256,44});
            if(!a.mode){
                Rect r={546,192,254,239};fill(r.x,r.y,r.w,r.h,NIGHT);
                stats();panel_rect(&ui.display,canvas,r);
            }
        }else if(a.connected){
            pulse(now);panel_rect(&ui.display,canvas,light);
        }
        if(a.connected&&!a.mode){
            clip=aerial;landscape(now);panel_rect(&ui.display,canvas,aerial);clip=display;
        }
    }
    return a.connected?33:200;
}
int activity_preview(const char *file,const char *prefix){
    memset(&a,0,sizeof a);if(parse(file))return 1;
    a.connected=1;a.seen=12340;a.count=48;strcpy(a.time,"08:25:31");
    for(unsigned i=0;i<GRAPH;i++)a.usage[i]=i<4?5:((i*73u+(i/3)*21u)%87u)+4;
    int64_t now=13123;
    if(glass_mode){work_reset(0);work_received();}
    for(int i=0;i<3;i++){
        a.mode=i==1;a.connected=i!=2;
        char file2[PATH_MAX];snprintf(file2,sizeof file2,"%s%d.raw",prefix,i);
        screen(now);
        if(dump_bytes(file2,canvas,800*480*2))return 1;
    }
    return 0;
}
