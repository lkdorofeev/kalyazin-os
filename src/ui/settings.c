/* Native control panel. Only the active page draws and collects its
 * measurements. The real desktop saves once after a burst of key repeats. */
#include "shell.h"
#include "wifi.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <unistd.h>

static struct {
    int bright,volume,picked,reveal,replace_key,first,scanned,page,back;
    int dimmed,level_dirty,repeat_ok,keyboard_count,pointer_count,devices;
    int64_t save_after;
    char key[65],store[PATH_MAX],info[80];
    Scan results;
    Job task;
    struct {uint64_t size,avail;char name[28];} drive[3];
    int cpu,bus,uptime;
    char kernel[68];
} st={.picked=-1,.volume=-1,.bright=-1,.devices=-1};
static const char *const pane_title[PANE_COUNT]={
    "General","Display","Sound","Keyboard","Mouse","Wi-Fi","Power","Storage","About"
};
static const char *const page_title[PANE_COUNT]={
    "General","Display","Sound","Keyboard","Mouse & trackpad","Wi-Fi","Battery & power","Storage","Kalyazin OS by Ramworks"
};
/* The battery timeout is machine-wide. The existing per-user SPF3 record
 * stays byte-for-byte compatible with the desk apps. */
enum { SLEEP_TIME=PREF_COUNT, SLEEP_PICK=CONTROL_OPTION+PREF_COUNT };
_Static_assert((int)SLEEP_PICK<(int)CONTROL_MUTE,"control range");
static const char *const periods[]={"Never","30 seconds","1 minute","2 minutes","5 minutes","10 minutes","30 minutes"};
static int power_time=-1;
static int64_t next_power;
static char power_seen[80];
int sleep_available(void){
    return ui.preview||(!ui.diagnostic&&!access("/run/kz-sleep.sock",W_OK));
}
static int send_power(char action){
    if(ui.preview)return 0;
    if(ui.diagnostic)return -1;
    int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(fd<0)return -1;
    struct sockaddr_un sa={.sun_family=AF_UNIX,.sun_path="/run/kz-sleep.sock"};
    int ok=sendto(fd,&action,1,MSG_DONTWAIT|MSG_NOSIGNAL,(void*)&sa,sizeof sa)==1;
    close(fd);return ok?0:-1;
}
void sleep_desktop(void){
    if(ui.preview||ui.diagnostic)return;
    if(st.task.pid){notify(ui_copy("Wait for Wi-Fi setup to finish."));return;}
    settings_wake();settings_flush();
    if(send_power('S'))notify(ui_copy("Sleep is unavailable."));
    next_power=0;
}
static void power_poll(void){
    if(ui.preview||ui.diagnostic||ui.now<next_power)return;
    next_power=ui.now+2000;
    int setting=number("/run/kz-time",-1);
    if(setting>=NITEMS(periods)||setting<0)setting=-1;
    if(setting!=power_time){
        power_time=setting;
        if(ui.app==SETTINGS&&st.page==POWER_CONTROL)redraw();
    }
    static int warning;
    int now=!access("/run/kz-warn",F_OK);
    if(now&&!warning){notify(ui_copy("Sleeping soon. Move the pointer to stay awake."));ui.toast_until=ui.now+10000;}
    if(!now&&warning&&ui.toast[0]&&!strcmp(ui.toast,ui_copy("Sleeping soon. Move the pointer to stay awake.")))ui.toast_until=0;
    warning=now;
    char row[80],what[20],why;
    if(read_line("/run/kz-result",row,sizeof row)||!strcmp(row,power_seen))return;
    strcpy(power_seen,row);
    if(sscanf(row,"%*s %19s %c",what,&why)!=2)return;
    if(!strcmp(what,"awake")){ui.last_input=ui.now;settings_wake();sync_status();redraw();return;}
    if(!strcmp(what,"usb"))notify(ui_copy("Disconnect USB storage and other accessories before sleep."));
    else if(!strcmp(what,"internal"))notify(ui_copy("Finish using internal flash before sleep."));
    else if(!strcmp(what,"startup"))notify(ui_copy("Sleep will be ready when startup finishes."));
    else if(strcmp(what,"preparing")&&strcmp(what,"playing")&&strcmp(what,"cancelled"))notify(ui_copy("Could not sleep. Your session is still open."));
}
static void sleep_set(int value){
    if(value<0||value>=NITEMS(periods))return;
    if(send_power((char)('0'+value))){notify(ui_copy("Sleep is unavailable."));return;}
    power_time=value;redraw();
}
static const int minutes[]={0,1,2,5,10,30};
enum {SHEET=216,LEFT=243,RIGHT=771,BAR_X=259,BAR_W=494,BAR_Y=159,TOP=52,STEP=46};
static void changed_settings(void){
    if(ui.app!=SETTINGS)return;
    if(!ui.tasks&&!ui.confirm)ui.nhit=0;
    if(glass_mode){invalidate(glass_window());return;}
    invalidate((Rect){SHEET,39,WIDTH-SHEET,441});
}
void settings_changed(void){
    st.save_after=ui.now+650;
    int quick=glass_mode&&glass_quick_levels();
    if(!quick)invalidate((Rect){322,0,427,glass_mode?GL_LINE:38});
    if(ui.app==ENERGY&&glass_mode)invalidate(glass_window());
    changed_settings();
}
static void exit_join(void){
    if(ui.keyboard&&st.picked>=0)ui.focus=WIFI_ITEM+st.picked-st.first;
    st.reveal=st.replace_key=0;st.picked=-1;wipe(st.key,sizeof st.key);
}
void settings_load(void){
    preferences_init();
    power_time=ui.preview?2:-1;next_power=0;power_poll();
    st.bright=ui.preview?14:-1;st.volume=ui.preview?55:-1;
    st.dimmed=st.level_dirty=st.save_after=0;
    st.page=st.back=GENERAL;st.devices=-1;
    if(pathjoin(st.store,sizeof st.store,ui.home,".volume"))st.store[0]=0;
}
void settings_flush(void){
    if(!st.save_after)return;
    st.save_after=0;
    if(st.level_dirty&&st.volume>=0&&st.store[0]&&(!ui.diagnostic||ui.preview)){
        char b[20];int n=snprintf(b,sizeof b,"%d\n",st.volume);
        if(save_text(st.store,b,(size_t)n,0600))notify("Could not save the volume");
        else st.level_dirty=0;
    }
    preferences_save();
}
static void devices(void){
    st.devices=ui.seat.num;
    st.keyboard_count=st.pointer_count=0;
    for(int i=0;i<ui.seat.num;i++){
        st.keyboard_count+=!!ui.seat.device[i].keyboard;
        st.pointer_count+=!!ui.seat.device[i].pointer;
    }
    if(ui.preview)st.keyboard_count=st.pointer_count=1;
    st.repeat_ok=preferences_repeat(1);
}
void settings_restore(void){
    if(!ui.preview&&!ui.diagnostic){
        st.bright=backlight_level(-1);
        int requested=ui.prefs.v[PREF_LIGHT];
        if(requested&&st.bright>=0&&st.bright!=PANEL_DIM+requested-1)
            st.bright=backlight_level(PANEL_DIM+requested-1);
        int volume=st.store[0]?number(st.store,55):-1;
        st.volume=audio_level(-1);
        if(volume>=0&&volume<=100&&st.volume>=0&&st.volume!=volume)
            st.volume=audio_level(volume);
    }
    devices();
}
void settings_wake(void){
    if(!st.dimmed)return;
    if(!ui.diagnostic&&!ui.preview&&backlight_level(st.bright)<0){
        notify("Could not restore brightness");
    }
    st.dimmed=0;changed_settings();
}
static void idle(void){
    power_poll();
    if(st.save_after&&ui.now>=st.save_after&&!ui.down)settings_flush();
    if(ui.seat.num!=st.devices){
        devices();if(st.page==KEY_CONTROL||st.page==MOUSE_CONTROL)changed_settings();
    }
    int mins=minutes[ui.prefs.v[PREF_DIM]];
    if(!mins||st.bright<=PANEL_DIM||st.dimmed||ui.now-ui.last_input<mins*60000)return;
    if(ui.preview||(!ui.diagnostic&&backlight_level(PANEL_DIM)==PANEL_DIM)){
        st.dimmed=1;changed_settings();
    }
}
static int adjust(int id,int raw){
    int display=id==SLIDER_LIGHT,level=display?bound(raw,PANEL_DIM,PANEL_BRIGHT):bound(raw,0,100);
    int *v=display?&st.bright:&st.volume;
    if(*v<0){notify("This control is unavailable");return -1;}
    int before=*v;
    if(level==before)return *v;
    {
        int actual=ui.preview||ui.diagnostic?level:display?backlight_level(level):audio_level(level);
        if(actual<0){notify("This control is unavailable");return -1;}
        *v=actual;
    }
    int changed=0;
    if(display)changed=preferences_set(PREF_LIGHT,bound(*v-PANEL_DIM+1,1,5));
    else{
        if(*v>0)changed=preferences_set(PREF_LEVEL,*v);
        else if(before>0)changed=preferences_set(PREF_LEVEL,before);
        st.level_dirty=1;
    }
    if(!changed)settings_changed();
    return *v;
}
static int mute(void){
    return adjust(SLIDER_VOLUME,st.volume>0?0:bound(ui.prefs.v[PREF_LEVEL],1,100));
}
int settings_media(unsigned code,int repeat){
    int value=0,light=0;
    switch(code){
        case KEY_MUTE:if(repeat)return 1;value=mute();break;
        case KEY_VOLUMEUP:case KEY_VOLUMEDOWN:
            value=adjust(SLIDER_VOLUME,st.volume+(code==KEY_VOLUMEUP?5:-5));break;
        case KEY_BRIGHTNESSUP:case KEY_BRIGHTNESSDOWN:
            light=1;value=adjust(SLIDER_LIGHT,st.bright+(code==KEY_BRIGHTNESSUP?1:-1));break;
        default:return 0;
    }
    if(value>=0&&(ui.app!=SETTINGS||st.page!=(light?DISPLAY_CONTROL:SOUND_CONTROL))){
        char text[48];
        if(light)snprintf(text,sizeof text,ink_ru?"Яркость   %d из 5":"Brightness   %d of 5",value-PANEL_DIM+1);
        else if(value)snprintf(text,sizeof text,"Volume   %d%%",value);
        else strcpy(text,"Sound muted");
        notify(text);
    }
    return 1;
}
static void disk(int index,const char *path,const char *name){
    struct statvfs v;
    if(statvfs(path,&v)||!v.f_blocks||!v.f_frsize)return;
    st.drive[index].size=(uint64_t)v.f_blocks*v.f_frsize;
    st.drive[index].avail=(uint64_t)v.f_bavail*v.f_frsize;
    snprintf(st.drive[index].name,sizeof st.drive[index].name,"%.27s",name);
}
static void read_drives(void){
    memset(st.drive,0,sizeof st.drive);
    if(ui.preview){
        strcpy(st.drive[0].name,"SD card");st.drive[0].size=29342ull<<20;
        st.drive[0].avail=25200ull<<20;return;
    }
    disk(0,ui.home,home_drive_name(ui.drive));
    FILE *f=fopen("/proc/mounts","r");
    if(!f)return;
    int i=1;
    char row[512],mount[80];
    while(i<3&&fgets(row,sizeof row,f)){
        if(sscanf(row,"%*s %79s",mount)!=1||strncmp(mount,"/media/sd",9)||strchr(mount+7,'/'))continue;
        disk(i++,mount,mount+7);
    }
    fclose(f);
}
static void read_about(void){
    if(ui.preview){
        st.cpu=400;st.bus=200;st.uptime=8475;
        strcpy(st.kernel,"6.12.117-wm8505");return;
    }
    char line[100];int cpu,bus;
    struct utsname host;
    if(!uname(&host))snprintf(st.kernel,sizeof st.kernel,"%.64s",host.release);
    if(!read_line("/proc/uptime",line,sizeof line))sscanf(line,"%d",&st.uptime);
    st.cpu=st.bus=0;
    if(!read_line("/run/smart-clocks",line,sizeof line)&&sscanf(line,"1 %d %d",&cpu,&bus)==2&&
       cpu>0&&cpu<=1000&&bus>0&&bus<=500){st.cpu=cpu;st.bus=bus;}
}
void settings_update(void){
    if(ui.app!=SETTINGS)return;
    if(glass_mode)invalidate(glass_window());
    switch(st.page){
        case ABOUT_CONTROL:read_about();break;
        case STORAGE_CONTROL:read_drives();break;
        case POWER_CONTROL:case WIFI_CONTROL:break;
        case GENERAL:invalidate((Rect){493,52,282,45});return;
        default:return;
    }
    invalidate((Rect){SHEET,39,WIDTH-SHEET,406});
}
static void search(void){
    if(st.task.pid)return;
    exit_join();st.first=0;
    if(ui.preview)return;
    if(!wifi_start(&st.task,ui.status.iface,NULL,NULL)){
        strcpy(st.info,"Looking for nearby networks...");ui.sleep_ms=120;
    }else if(!ui.preview)strcpy(st.info,"Wi-Fi scanning is unavailable");
    changed_settings();
}
static void connect_picked(void){
    if(st.picked<0||st.task.pid)return;
    Network *net=st.results.a+st.picked;
    if(net->locked&&(!net->saved||st.replace_key)&&strlen(st.key)<8){notify("Enter at least 8 characters");return;}
    if(ui.preview){exit_join();changed_settings();return;}
    if(wifi_start(&st.task,ui.status.iface,net,st.key)==0){
        strcpy(st.info,"Joining network...");ui.sleep_ms=120;
    }else notify("Cannot start the connection");
    exit_join();changed_settings();
}

/* Leave the desktop's menu bar in place. The left rail never scrolls at
 * 800 x 480, and its numbers are also direct keyboard shortcuts. */
static void small_icon(int page,int x,int y,Pixel c,Pixel bg){
    switch(page){
        case GENERAL:
            for(int i=-1;i<=1;i++){
                fill(x-9,y+i*7-1,18,2,c);disc(x+4*i,y+i*7,3,c);disc(x+4*i,y+i*7,1,bg);
            }break;
        case DISPLAY_CONTROL:
            roundbox(x-11,y-9,22,16,3,c);roundbox(x-9,y-7,18,12,1,bg);
            fill(x-1,y+6,2,4,c);fill(x-6,y+9,12,2,c);break;
        case SOUND_CONTROL:
            fill(x-10,y-4,6,9,c);
            for(int i=0;i<6;i++)fill(x-6+i,y-4-i,1,9+i*2,c);
            for(int i=-7;i<=7;i++){
                int a=abs(i);if(a<=4)fill(x+4-a*a/6,y+i,2,1,c);
                fill(x+9-a*a/12,y+i,2,1,c);
            }break;
        case KEY_CONTROL:
            roundbox(x-11,y-8,23,17,3,c);roundbox(x-9,y-6,19,13,1,bg);
            for(int i=-7;i<=7;i+=4){fill(x+i,y-4,3,2,c);fill(x+i,y,3,2,c);}
            fill(x-5,y+4,11,2,c);break;
        case MOUSE_CONTROL:
            roundbox(x-7,y-11,15,23,7,c);roundbox(x-5,y-9,11,19,5,bg);
            roundbox(x-1,y-7,3,6,1,c);break;
        case WIFI_CONTROL:icon(x,y,I_WIFI,c);break;
        case POWER_CONTROL:icon(x,y,I_POWER,c);break;
        case STORAGE_CONTROL:
            roundbox(x-10,y-9,21,18,3,c);roundbox(x-8,y-7,17,14,1,bg);
            fill(x-9,y,19,2,c);disc(x+5,y+4,1,c);break;
        case ABOUT_CONTROL:
            disc(x,y,10,c);disc(x,y,8,bg);disc(x,y-4,1,c);
            fill(x-1,y-1,3,7,c);break;
    }
}
static void rail(void){
    fill(0,39,SHEET,441,LIGHT);fill(SHEET-1,39,1,441,FAINT);
    for(int i=0;i<PANE_COUNT;i++){
        int y=TOP+i*STEP,id=CONTROL_PANE+i,active=st.page==i,hot=over(id);
        Pixel bg=active?SEA:hot?MIST:LIGHT;
        if(st.picked<0)add(id,(Rect){10,y,196,42});
        if(active||hot)roundbox(10,y,196,42,5,bg);
        if(hot&&ui.keyboard)fill(13,y+6,3,30,active?AQUA:SEA);
        small_icon(i,36,y+21,active?WHITE:SEA,bg);
        label(59,y+21,active?BOLD:REG,active?WHITE:INK,pane_title[i]);
        char n[2]={(char)('1'+i),0};right(190,y+21,SM,active?WHITE:SLATE,n);
    }
}
static void rule(int y){fill(LEFT,y,RIGHT-LEFT,1,FAINT);}
static void explain(int y,const char *text){elide(LEFT,y,SM,SLATE,RIGHT-LEFT,text);}
static void pair(int y,const char *labeltext,const char *value){
    label(LEFT,y,REG,INK,labeltext);right(RIGHT,y,SB,SLATE,value);
}
static void opt(int y,unsigned which,const char *title,const char *value,int flag,int enabled){
    int id=CONTROL_OPTION+(int)which,hot=enabled&&over(id);
    if(enabled)add(id,(Rect){LEFT-10,y-22,RIGHT-LEFT+20,44});
    if(hot){
        roundbox(LEFT-10,y-22,RIGHT-LEFT+20,44,5,LIGHT);
        if(ui.keyboard)fill(LEFT-10,y-18,3,36,SEA);
    }
    label(LEFT,y,REG,enabled?INK:SLATE,title);
    if(!enabled){right(RIGHT,y,SM,SLATE,ui_copy("Unavailable"));return;}
    if(flag){
        int on=ui.prefs.v[which];
        right(RIGHT-64,y,SB,on?SEA:SLATE,on?ui_copy("On"):ui_copy("Off"));
        roundbox(RIGHT-50,y-13,50,26,13,on?SEA:SLATE);
        disc(RIGHT-(on?13:37),y,10,WHITE);
    }else{
        int x=RIGHT-209;
        roundbox(x,y-16,209,32,4,hot?POND:MIST);
        icon(x+17,y,I_LEFT,SEA);icon(RIGHT-16,y,I_RIGHT,SEA);
        center(x+104,y,SB,INK,value);
    }
}
static void field(int y,unsigned which,const char *title,const char *value){
    opt(y,which,title,value,0,1);
}
static void toggle(int y,unsigned which,const char *title){opt(y,which,title,NULL,1,1);}
static void slider(int id,const char *title,int v){
    int lit=id==SLIDER_LIGHT;
    char text[44];
    label(LEFT,122,REG,INK,title);
    if(v<0)strcpy(text,"Unavailable");
    else if(lit)snprintf(text,sizeof text,ink_ru?"Уровень %d из 5":"Level %d of 5",v-PANEL_DIM+1);
    else if(v==0)strcpy(text,"Muted");
    else snprintf(text,sizeof text,"%d%%",v);
    right(RIGHT,122,SB,SLATE,text);
    int len=lit?(bound(v,PANEL_DIM,PANEL_BRIGHT)-PANEL_DIM)*BAR_W/(PANEL_BRIGHT-PANEL_DIM):bound(v,0,100)*BAR_W/100;
    if(v>=0)add(id,(Rect){BAR_X-17,BAR_Y-21,BAR_W+34,44});
    roundbox(BAR_X,BAR_Y-4,BAR_W,8,4,FAINT);
    if(len)roundbox(BAR_X,BAR_Y-4,len,8,4,SEA);
    if(lit)for(int i=1;i<4;i++)disc(BAR_X+i*BAR_W/4,BAR_Y,2,i*BAR_W/4<len?WHITE:SLATE);
    if(v>=0){
        int k=BAR_X+len;
        disc(k,BAR_Y+1,over(id)?15:13,over(id)?SEA:SLATE);
        disc(k,BAR_Y,10,WHITE);
    }
}
static void general(void){
    static const char *const meters[]={"Minimal","Memory & FPS","Date","Automatic"};
    char v[88];
    snprintf(v,sizeof v,"%s     %s",ui.status.day,ui.status.clock);
    right(RIGHT,74,REG,SLATE,v);
    field(130,PREF_24H,"Time format",ui.prefs.v[PREF_24H]?ui_copy("24-hour"):ui_copy("12-hour"));
    rule(156);
    field(183,PREF_ZONE,ui_copy("Time zone"),preferences_zone());
    explain(222,"The desktop and newly opened apps use this local time.");
    rule(250);field(278,PREF_METERS,"Menu bar",meters[ui.prefs.v[PREF_METERS]]);
    rule(304);toggle(332,PREF_REDUCE,ui_copy("Reduce motion"));
    rule(358);
    field(397,PREF_STYLE,ui_copy("Appearance"),glass_mode?ui_copy("Kalyazin"):ui_copy("Original"));
}
static void idle_control(int y){
    static const char *const idle_name[]={"Never","1 minute","2 minutes","5 minutes","10 minutes","30 minutes"};
    field(y,PREF_DIM,ui_copy("Dim desktop after"),idle_name[ui.prefs.v[PREF_DIM]]);
}
static void display_page(void){
    right(RIGHT,74,SM,SLATE,"800 x 480     RGB565");
    slider(SLIDER_LIGHT,"Screen brightness",st.bright);
    rule(193);idle_control(222);
    if(ui.display.bpp==32)button(COLOR_MODE,RIGHT-266,248,266,33,
        panel_steady(&ui.display)?KL("Steady colors on","Стабильные цвета вкл."):KL("Steady colors off","Стабильные цвета выкл."),-1,0);
    else explain(263,"Dimming keeps the screen visible. A key or mouse movement wakes it.");
    rule(290);
    if(ui.back&&clip.y<426&&clip.y+clip.h>304){
        fill(LEFT,306,202,122,SLATE);
        for(int j=0;j<120;j++)for(int i=0;i<200;i++)
            dot(LEFT+1+i,307+j,ui.back[(j*4+2)*WIDTH+i*4+2]);
    }
    label(469,324,BOLD,INK,ui_copy("Kalyazin RT-64"));
    label(469,353,SM,SLATE,artwork_revision()==3?ui_copy("Reflected light   /   Rev 3"):ui_copy("Winter light   /   Rev 2"));
    button(WALL_EDIT,469,379,232,41,"Change wallpaper",I_RIGHT,0);
}
static void sound_page(void){
    slider(SLIDER_VOLUME,ui_copy("Output volume"),st.volume);
    rule(199);
    button(st.volume<0?0:CONTROL_MUTE,LEFT,219,158,43,st.volume?ui_copy("Mute"):"Unmute",-1,st.volume?0:1);
    char value[66];
    if(st.volume>0)strcpy(value,"Sound is on");
    else if(!st.volume)snprintf(value,sizeof value,"Unmute returns to %u%%",ui.prefs.v[PREF_LEVEL]);
    else strcpy(value,"Mixer unavailable");
    right(RIGHT,241,SM,SLATE,value);
    rule(286);pair(318,"Output","Built-in audio");
    pair(365,"Volume keys","Change by 5%");
    explain(411,"Volume applies to desktop audio, music, games and video.");
}
static void keyboard_page(void){
    static const char *const start[]={"250 ms","500 ms","750 ms","1 second"};
    static const char *const rate[]={"10 per second","15 per second","20 per second","30 per second","40 per second"};
    char s[60];snprintf(s,sizeof s,"%d keyboard%s connected",st.keyboard_count,st.keyboard_count==1?"":"s");
    right(RIGHT,74,SM,SLATE,s);
    opt(130,PREF_DELAY,"Repeat delay",start[ui.prefs.v[PREF_DELAY]],0,st.repeat_ok);
    rule(156);opt(183,PREF_RATE,"Repeat speed",rate[ui.prefs.v[PREF_RATE]],0,st.repeat_ok);
    explain(224,"Hold an arrow key to try the new speed.");
    rule(251);field(281,PREF_LANGUAGE,ui_copy("System language"),ui.prefs.v[PREF_LANGUAGE]?"Русский":"English");
    explain(323,"Press Ctrl+Space in Notes to switch languages while typing.");
    rule(357);button(CONTROL_HELP,LEFT,379,212,42,"Keyboard guide",I_KEYS,0);
}
static void mouse_page(void){
    static const char *const speed[]={"50%","75%","100%","125%","150%","175%","200%"};
    static const char *const cursor[]={"White","Dark","Yellow","Automatic"};
    char s[60];snprintf(s,sizeof s,"%d pointing device%s",st.pointer_count,st.pointer_count==1?"":"s");
    right(RIGHT,74,SM,SLATE,s);
    field(128,PREF_SPEED,"Pointer speed",speed[ui.prefs.v[PREF_SPEED]]);
    rule(155);toggle(182,PREF_ACCEL,"Pointer acceleration");
    rule(209);field(236,PREF_BUTTON,ui_copy("Primary button"),ui.prefs.v[PREF_BUTTON]?ui_copy("Right"):ui_copy("Left"));
    rule(263);toggle(290,PREF_WHEEL,"Reverse scrolling");
    rule(317);field(344,PREF_CURSOR,"Desktop pointer",cursor[ui.prefs.v[PREF_CURSOR]]);
    rule(371);explain(407,"Pointer speed and acceleration apply to the trackpad and USB mice.");
}
static void power_page(void){
    Status *s=&ui.status;
    Pixel color=s->low?ROSE:SEA;
    right(RIGHT,74,SB,color,s->ac==1?"Plugged in":s->ac==0?ui_copy("On battery"):"Power source unknown");
    label(LEFT,127,BOLD,INK,ui_copy("Battery"));
    right(RIGHT,127,BOLD,color,s->charge);
    roundbox(LEFT,151,RIGHT-LEFT,9,4,FAINT);
    if(s->battery>=0){if(s->battery)roundbox(LEFT,151,bound(s->battery*(RIGHT-LEFT)/100,4,RIGHT-LEFT),9,4,color);}
    else for(int j=0;j<RIGHT-LEFT-5;j+=13)roundbox(LEFT+j,151,6,9,3,color);
    explain(186,s->battery_detail);
    button(BATTERY_VIEW,LEFT,208,209,41,"Battery details",I_RIGHT,0);
    right(RIGHT,227,SM,SLATE,"F10");
    rule(258);idle_control(278);
    if(power_time>=0)field(323,SLEEP_TIME,ui_copy("Sleep on battery"),ui_copy(periods[power_time]));
    if(sleep_available())button(CONTROL_SLEEP,LEFT+198,373,112,45,ui_copy("Sleep"),-1,0);
    rule(348);
    button(CONFIRM_RESTART,LEFT,373,191,45,ui_copy("Restart"),-1,0);
    button(CONFIRM_OFF,RIGHT-204,373,204,45,ui_copy("Shut down"),I_POWER,2);
}
static void space_value(char *s,size_t cap,uint64_t bytes){
    uint64_t value=(bytes*10+(1ull<<29))>>30;
    if(value>=10)snprintf(s,cap,"%llu.%u GiB",(unsigned long long)(value/10),(unsigned)(value%10));
    else snprintf(s,cap,"%llu MiB",(unsigned long long)(bytes>>20));
}
static void storage_page(void){
    for(int j=0;j<3;j++){
        int y=129+j*72;
        uint64_t total=st.drive[j].size,avail=st.drive[j].avail;
        if(!total){
            if(j>=2)continue;
            pair(y,j?"USB drives":home_drive_name(ui.drive),j?"No drive mounted":"Unavailable");continue;
        }
        if(avail>total)avail=total;
        char a[28],b[28],usage[84];
        space_value(a,sizeof a,avail);space_value(b,sizeof b,total);
        snprintf(usage,sizeof usage,"%s free of %s",a,b);
        pair(y,st.drive[j].name,usage);
        int w=(int)((total-avail)*(RIGHT-LEFT)/total);
        roundbox(LEFT,y+23,RIGHT-LEFT,8,4,FAINT);
        if(w)roundbox(LEFT,y+23,bound(w,4,RIGHT-LEFT),8,4,avail<total/10?ROSE:SEA);
    }
    rule(320);
    explain(346,"Open Disks for free space. Eject USB drives in Files.");
    button(CONTROL_FILES,LEFT,379,199,42,ui_copy("File manager"),I_FOLDER,0);
    button(CONTROL_DISKS,RIGHT-198,379,198,42,ui_copy("Disks"),I_RIGHT,0);
}
static void about_page(void){
    char s[80];
    pair(126,"Computer","Sylvania Smartbook");
    rule(150);
    if(st.cpu)snprintf(s,sizeof s,"ARM926EJ-S   %d MHz    /    AHB %d MHz",st.cpu,st.bus);
    else strcpy(s,"ARM926EJ-S");
    pair(175,"WM8505",s);
    rule(200);
    snprintf(s,sizeof s,"%d MiB available of %d MiB",ui.status.free_kb/1024,ui.status.total_kb/1024);
    pair(224,"Memory",s);rule(248);
    label(LEFT,273,REG,INK,"Linux");elide(426,273,SB,SLATE,345,st.kernel);
    rule(297);
    snprintf(s,sizeof s,"%d h   %d min",st.uptime/3600,st.uptime/60%60);
    pair(322,"Time since startup",s);rule(347);
    button(CONTROL_MONITOR,LEFT,379,230,42,ui_copy("System monitor"),I_RISE,0);
    right(RIGHT,400,SM,SLATE,"F9");
}

static void draw_join(void){
    Network *n=st.results.a+st.picked;
    label(LEFT,136,REG,SLATE,"Connect to");
    elide(LEFT+108,136,BOLD,INK,410,n->name);
    if(n->saved&&!st.replace_key){
        label(LEFT,191,SB,SLATE,ui_copy("Use saved password"));
        button(WIFI_REVEAL,LEFT,222,261,40,ui_copy("Change Password..."),-1,0);
    }else if(n->locked){
        label(LEFT,191,SB,SLATE,"Network password");
        add(WIFI_KEY,(Rect){LEFT,212,528,50});
        roundbox(LEFT,212,528,50,5,ui.keyboard&&!over(WIFI_KEY)?FAINT:SEA);
        roundbox(LEFT+2,214,524,46,4,WHITE);
        char mask[66];int k=(int)strlen(st.key);
        if(st.reveal)strcpy(mask,st.key);
        else{memset(mask,'*',k);mask[k]=0;}
        const char *s=mask;while(width(REG,s)>491)s++;
        label(LEFT+12,237,REG,INK,s);
        if(!ui.keyboard||over(WIFI_KEY))fill(LEFT+13+width(REG,s),226,2,22,SEA);
        wipe(mask,sizeof mask);
        button(WIFI_REVEAL,LEFT,282,216,40,st.reveal?"Hide password":ui_copy("Show password"),-1,0);
    }else label(LEFT,218,REG,SLATE,"Open network. No password required.");
    rule(349);
    button(WIFI_EXIT,LEFT,373,215,45,ui_copy("Cancel"),-1,0);
    button(WIFI_CONNECT,RIGHT-215,373,215,45,ui_copy("Join"),-1,1);
}
static void wifi_page(void){
    if(st.picked>=0){draw_join();return;}
    button(st.task.pid?0:WIFI_SCAN,RIGHT-121,54,121,39,st.task.pid?ui_copy("Busy"):ui_copy("Scan"),I_WIFI,1);
    Status *s=&ui.status;
    disc(LEFT+5,128,5,s->online?SEA:ROSE);
    label(LEFT+21,128,BOLD,s->online?SEA:SLATE,s->online?ui_copy("Connected"):ui_copy("Offline"));
    char text[90];
    if(s->online&&s->signal>-110)snprintf(text,sizeof text,"%s    %s    %d dBm",s->iface,s->ip,s->signal);
    else snprintf(text,sizeof text,"%s   %s",s->iface,s->ip);
    right(RIGHT,128,SM,SLATE,text);
    rule(151);
    if(st.task.pid||!st.results.n){
        center(506,257,BOLD,INK,st.task.pid?(st.task.join?"Joining network":"Scanning for Wi-Fi"):"Nearby networks");
        center(506,297,REG,SLATE,st.task.pid?ui_copy("Please wait..."):"Select Scan or press S to find Wi-Fi.");
    }else{
        for(int j=0;j<4&&j+st.first<st.results.n;j++){
            int y=162+48*j,id=WIFI_ITEM+j;
            Network *a=&st.results.a[j+st.first];
            add(id,(Rect){LEFT-10,y,548,45});
            if(over(id))roundbox(LEFT-10,y,548,45,4,POND);
            int current=s->online&&st.results.connected==j+st.first+1;
            if(current){
                line(LEFT,y+22,LEFT+4,y+26,SEA);
                line(LEFT+4,y+26,LEFT+12,y+16,SEA);
            }
            elide(LEFT+19,y+22,SB,INK,271,a->name);
            right(645,y+22,SM,SLATE,a->unsupported?ui_copy("Unsupported"):a->saved?ui_copy("Saved"):a->locked?ui_copy("Secured"):ui_copy("Open"));
            snprintf(text,sizeof text,"%d dBm",a->db);
            right(RIGHT-24,y+22,SM,SLATE,text);icon(RIGHT-5,y+22,I_RIGHT,SEA);
        }
        if(st.results.n>4){
            button(st.first?WIFI_PREV:0,LEFT,359,151,37,ui_copy("Previous"),I_UP,0);
            button(st.first+4<st.results.n?WIFI_NEXT:0,RIGHT-151,359,151,37,"More",I_DOWN,0);
            snprintf(text,sizeof text,"%d - %d  of  %d",st.first+1,bound(st.first+4,0,st.results.n),st.results.n);
            center(506,378,SM,SLATE,text);
        }
    }
    if(st.info[0])explain(419,st.info);
}
static void draw_settings(void){
    rail();
    label(LEFT,74,TITLE,INK,page_title[st.page]);rule(100);
    switch(st.page){
        case GENERAL:general();break;
        case DISPLAY_CONTROL:display_page();break;
        case SOUND_CONTROL:sound_page();break;
        case KEY_CONTROL:keyboard_page();break;
        case MOUSE_CONTROL:mouse_page();break;
        case WIFI_CONTROL:wifi_page();break;
        case POWER_CONTROL:power_page();break;
        case STORAGE_CONTROL:storage_page();break;
        case ABOUT_CONTROL:about_page();break;
    }
    rule(443);
    if(st.picked>=0)explain(462,"Enter   Join          Esc   Cancel");
    else explain(462,"1-9   Sections          Arrows   Select or adjust          Esc   Back");
}

static int initial_control(void){
    for(int i=0;i<ui.nhit;i++){
        Hit h=ui.hit[i];
        if(h.r.y>=39&&h.r.x>=SHEET)return h.id;
    }
    return CONTROL_PANE+st.page;
}
void settings_page(int page){
    if(ui.app!=SETTINGS||page<0||page>=PANE_COUNT)return;
    exit_join();st.page=page;
    ui.focus=CONTROL_PANE+page;ui.keyboard=1;
    ui.hover=ui.down=ui.nhit=0;
    settings_update();invalidate((Rect){0,39,800,441});
}
static void focus_control(int id){
    mark(ui.focus);ui.focus=id;ui.keyboard=1;mark(id);
    invalidate((Rect){LEFT,444,540,36});
}
static void edit_option(int id,int delta){
    unsigned k=(unsigned)(id-CONTROL_OPTION);
    if(k>=PREF_COUNT)return;
    if(k==PREF_STYLE){preferences_set(PREF_STYLE,!ui.prefs.v[PREF_STYLE]);go(SETTINGS);return;}
    int n=(int)desktop_max(k)+1;
    int x=ui.prefs.v[k]+delta;
    if(k==PREF_RATE||k==PREF_DELAY||k==PREF_SPEED||k==PREF_DIM)x=bound(x,0,n-1);
    else x=(x+n)%n;
    preferences_set(k,x);
}
static void scroll_wifi(int delta){
    if(st.task.pid||st.results.n<=0||st.picked>=0)return;
    st.first=bound(st.first+delta,0,st.results.n>4?st.results.n-4:0);
    if(ui.keyboard)ui.focus=WIFI_ITEM;
    changed_settings();
}
static int key_arrow(int key){
    if(st.picked>=0)return 0;
    int id=ui.focus;
    if(id>=CONTROL_PANE&&id<CONTROL_PANE+PANE_COUNT){
        int page=id-CONTROL_PANE;
        if(key==KEY_UP||key==KEY_DOWN){
            settings_page((page+(key==KEY_UP?-1:1)+PANE_COUNT)%PANE_COUNT);
        }else if(key==KEY_RIGHT){
            if(page!=st.page)settings_page(page);
            else focus_control(initial_control());
        }
        return 1;
    }
    if(id==SLEEP_PICK&&power_time>=0&&(key==KEY_LEFT||key==KEY_RIGHT)){
        sleep_set(bound(power_time+(key==KEY_LEFT?-1:1),0,NITEMS(periods)-1));return 1;
    }
    if(id>=CONTROL_OPTION&&id<CONTROL_OPTION+PREF_COUNT&&(key==KEY_LEFT||key==KEY_RIGHT)){
        edit_option(id,key==KEY_LEFT?-1:1);return 1;
    }
    if(id>=WIFI_ITEM&&id<WIFI_ITEM+4){
        if(key==KEY_UP&&st.first>0&&id==WIFI_ITEM){
            st.first--;changed_settings();return 1;
        }
        if(key==KEY_DOWN&&st.first+4<st.results.n&&id==WIFI_ITEM+3){
            st.first++;changed_settings();return 1;
        }
    }
    if((key==KEY_UP&&id==initial_control())||
       (key==KEY_LEFT&&id!=CONFIRM_OFF&&id!=CONTROL_DISKS&&id!=WIFI_NEXT)){
        focus_control(CONTROL_PANE+st.page);return 1;
    }
    if(key==KEY_UP||key==KEY_DOWN){
        int k=-1;
        for(int i=0;i<ui.nhit;i++)if(ui.hit[i].id==id)k=i;
        if(k<0)return 0;
        for(int i=k+(key==KEY_UP?-1:1);i>=0&&i<ui.nhit;i+=key==KEY_UP?-1:1){
            Hit h=ui.hit[i];if(h.r.y<39||h.r.x<SHEET)continue;
            int y=h.r.y-ui.hit[k].r.y;
            if(y<=-20||y>=20){focus_control(h.id);break;}
        }
        return 1;
    }
    return 0;
}
static void color_mode(void){
    int steady=!panel_steady(&ui.display);char name[PATH_MAX];
    if(panel_color_file(name,sizeof name,ui.home)||panel_colors(&ui.display,steady)){
        notify(KL("Requires 32-bit display output","Требуется 32-битный видеовыход"));return;
    }
    if((!ui.diagnostic||ui.preview)&&save_text(name,steady?"stable6\n":"normal8\n",8,0600)){
        panel_colors(&ui.display,!steady);
        notify(KL("Cannot save display settings","Не удалось сохранить настройки экрана"));
    }
    motion_stop();motion_release();redraw();
}
static void press(int id){
    if(st.picked<0&&id==CONTROL_SLEEP){sleep_desktop();return;}
    if(st.picked<0&&id==SLEEP_PICK&&power_time>=0){
        sleep_set((power_time+NITEMS(periods)+(!ui.keyboard&&ui.mx<RIGHT-156?-1:1))%NITEMS(periods));return;
    }
    if(st.picked>=0&&id!=WIFI_CONNECT&&id!=WIFI_KEY&&id!=WIFI_EXIT&&id!=WIFI_REVEAL)return;
    if(id>=CONTROL_PANE&&id<CONTROL_PANE+PANE_COUNT){
        if(ui.keyboard&&id==CONTROL_PANE+st.page)focus_control(initial_control());
        else{
            int key=ui.keyboard;settings_page(id-CONTROL_PANE);ui.keyboard=key;
        }
        return;
    }
    if(id>=CONTROL_OPTION&&id<CONTROL_OPTION+PREF_COUNT){
        int step=1;
        if(!ui.keyboard&&ui.mx>=RIGHT-209&&ui.mx<RIGHT-209+53)step=-1;
        if(step==1&&(unsigned)ui.prefs.v[id-CONTROL_OPTION]==desktop_max(id-CONTROL_OPTION)&&
           (ui.keyboard||ui.mx<RIGHT-53)){
            preferences_set(id-CONTROL_OPTION,0);return;
        }
        edit_option(id,step);return;
    }
    switch(id){
        case SLIDER_LIGHT:case SLIDER_VOLUME:break;
        case COLOR_MODE:color_mode();break;
        case CONTROL_MUTE:mute();break;
        case CONTROL_FILES:open_files();break;
        case CONTROL_DISKS:catalog_open(5);break;
        case CONTROL_MONITOR:go(MONITOR);break;
        case CONTROL_HELP:go(GUIDE);break;
        case WALL_EDIT:st.back=DISPLAY_CONTROL;go(WALL);break;
        case WIFI_KEY:ui.focus=WIFI_KEY;break;
        case WIFI_SCAN:search();break;
        case WIFI_EXIT:exit_join();changed_settings();break;
        case WIFI_CONNECT:connect_picked();break;
        case WIFI_REVEAL:
            if(st.picked>=0&&st.results.a[st.picked].saved&&!st.replace_key){
                st.replace_key=1;ui.focus=WIFI_KEY;
            }else st.reveal=!st.reveal;
            changed_settings();break;
        case WIFI_PREV:case WIFI_NEXT:scroll_wifi(id==WIFI_PREV?-4:4);break;
        case CONFIRM_OFF:question(OFF,"Your work will be saved before shutdown.");break;
        case CONFIRM_RESTART:question(REBOOT,restart_message(ui.drive));break;
        default:
            if(id>=WIFI_ITEM&&id<WIFI_ITEM+4&&st.first+id-WIFI_ITEM<st.results.n&&!st.task.pid){
                int k=st.first+id-WIFI_ITEM;
                if(ui.status.online&&st.results.connected==k+1)return;
                if(st.results.a[k].unsupported)notify("This network needs a different authentication method");
                else{st.picked=k;ui.focus=st.results.a[k].saved?WIFI_CONNECT:st.results.a[k].locked?WIFI_KEY:WIFI_EXIT;changed_settings();}
            }
    }
}
/* Reuse the settings worker. Opening the tray alone never starts a
 * scan. A selection still needs explicit confirmation in the join sheet. */
const Scan *settings_nearby(int start){
    if(st.picked>=0)return NULL;
    if(start&&!st.task.pid){
        if(ui.preview){
            st.results=(Scan){.n=3,.ok=1,.connected=1,.a={{"Observatory",-38,1,0,1},{"North wing",-61,1,0,0},{"Guest",-69,0,0,0}}};
            st.scanned=1;st.first=0;
        }else{
            int prior=ui.sleep_ms;
            st.results.n=0;st.scanned=0;search();
            if(ui.app!=SETTINGS)ui.sleep_ms=prior;
        }
    }
    return st.task.pid?NULL:&st.results;
}
const char *settings_scan_status(void){
    if(st.picked>=0)return "Finish joining in Network settings";
    if(st.task.pid)return st.task.join?"Connecting...":"Scanning...";
    if(!st.scanned||!st.results.ok)return "Scan unavailable";
    return "No networks found";
}
void settings_choose(int row){
    if(st.task.pid||st.picked>=0||row<0||row>=3||row>=st.results.n||
       (ui.status.online&&st.results.connected==row+1))return;
    glass_settings_at(WIFI_CONTROL);
    if(ui.app!=SETTINGS||st.task.pid||row>=st.results.n)return;
    st.first=0;press(WIFI_ITEM+row);
}
static int press_key(int key){
    if(st.picked>=0){
        if(key==KEY_ESC){exit_join();changed_settings();return 1;}
        if(key==KEY_ENTER||key==KEY_KPENTER){
            if(ui.keyboard&&(ui.focus==WIFI_REVEAL||ui.focus==WIFI_EXIT))press(ui.focus);
            else connect_picked();
            return 1;
        }
        if(st.results.a[st.picked].saved&&!st.replace_key)return 1;
        if(!st.results.a[st.picked].locked)return 1;
        if(ui.keyboard&&ui.focus!=WIFI_KEY&&(key==KEY_BACKSPACE||key_ascii(key,0))){
            ui.focus=WIFI_KEY;changed_settings();
        }
        size_t n=strlen(st.key);
        if(key==KEY_BACKSPACE){if(n)st.key[n-1]=0;}
        else if(n<63){
            int c=key_ascii(key,ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT]);
            if(c)st.key[n]=(char)c;
        }
        if(glass_mode)invalidate(glass_window());else invalidate((Rect){LEFT-1,208,530,58});return 1;
    }
    if(key==KEY_ESC||key==KEY_BACKSPACE){
        if(ui.keyboard&&ui.focus>=CONTROL_PANE&&ui.focus<CONTROL_PANE+PANE_COUNT)return 0;
        if(!ui.keyboard)return 0;
        focus_control(CONTROL_PANE+st.page);return 1;
    }
    if(key>=KEY_1&&key<=KEY_9){settings_page(key-KEY_1);return 1;}
    if((key==KEY_PAGEUP||key==KEY_PAGEDOWN)&&st.page==WIFI_CONTROL){
        scroll_wifi(key==KEY_PAGEUP?-4:4);return 1;
    }
    if(key==KEY_W){st.back=DISPLAY_CONTROL;go(WALL);return 1;}
    if(key==KEY_B){go(ENERGY);return 1;}
    if(key==KEY_S){settings_page(WIFI_CONTROL);ui.focus=WIFI_SCAN;search();return 1;}
    if((key==KEY_LEFT||key==KEY_RIGHT)&&(ui.focus==SLIDER_LIGHT||ui.focus==SLIDER_VOLUME)){
        int step=ui.focus==SLIDER_LIGHT?1:5;
        adjust(ui.focus,(ui.focus==SLIDER_LIGHT?st.bright:st.volume)+(key==KEY_LEFT?-step:step));
        return 1;
    }
    return 0;
}
int ui_settings(int e,int arg){
    if(e==BEGIN){
        if(!ui.preview&&!ui.diagnostic){
            st.bright=backlight_level(-1);st.volume=audio_level(-1);
        }
        if(st.task.pid)ui.sleep_ms=120;
        devices();settings_page(st.back);st.back=GENERAL;
        if(glass_mode)glass_settings_enter();
    }
    if(e==DRAW){if(glass_mode)glass_settings_draw();else draw_settings();}
    if(e==LEAVE){exit_join();settings_flush();ui.sleep_ms=0;}
    if(e==DISPOSE){exit_join();return 0;}
    if(e==CLICK)press(arg);
    if(e==DRAG){
        int pct=bound(((ui.mx-BAR_X)*100+BAR_W/2)/BAR_W,0,100);
        adjust(arg,arg==SLIDER_LIGHT?panel_step(pct):pct);
    }
    if(e==ARROW)return glass_mode?glass_settings_arrow(arg):key_arrow(arg);
    if(e==KEY)return press_key(arg);
    if(e==WHEEL&&st.page==WIFI_CONTROL)scroll_wifi(-arg);
    if(e==TICK)idle();
    if(e==TICK&&st.task.pid){
        int r=wifi_poll(&st.task);
        if(r){
            if(ui.app==SETTINGS)ui.sleep_ms=0;
            if(st.task.join){
                strcpy(st.info,r>0?"Connected. Network saved.":"Join failed. Returning to saved Wi-Fi.");
                sync_status();
                if(r>0&&!ui.diagnostic&&!ui.preview){
                    char *cmd[]={"sudo","-n","/usr/sbin/smart-renew",NULL};
                    run_command("/usr/bin/sudo",cmd,1);
                }
            }else{
                st.results=st.task.data;st.scanned=1;
                if(ui.keyboard&&ui.focus==WIFI_SCAN&&r>0&&st.results.n)ui.focus=WIFI_ITEM;
                if(r<0)strcpy(st.info,"Scan failed. Please try again.");
                else if(!st.results.n)strcpy(st.info,"No networks found.");
                else snprintf(st.info,sizeof st.info,"%d nearby network%s",st.results.n,st.results.n==1?"":"s");
            }
            if(glass_mode)glass_quick_update();
            changed_settings();
        }
    }
    return 0;
}

int settings_test(const char *dir){
    if(!ui.preview||ui.app!=DESK)return -1;
    DesktopProfile p=ui.prefs;
    if(!p.v[PREF_ZONE]||p.v[PREF_LIGHT]!=4)return -2;
    if(number(st.store,-1)!=55)return -3;
    memset(&ui.prefs,0,sizeof ui.prefs);settings_load();settings_restore();
    if(memcmp(&p,&ui.prefs,sizeof p))return -4;
    int old=st.bright;
    ui.now=ui.last_input+59999;idle();if(st.dimmed)return -5;
    ui.now++;idle();if(!st.dimmed)return -6;
    input(NULL,EV_KEY,KEY_LEFTSHIFT,1);input(NULL,EV_KEY,KEY_LEFTSHIFT,0);
    if(st.dimmed||st.bright!=old)return -7;
    settings_media(KEY_MUTE,0);if(st.volume)return -8;
    settings_media(KEY_MUTE,1);if(st.volume)return -9;
    settings_media(KEY_MUTE,0);if(st.volume!=55)return -10;
    for(int i=0;i<8;i++)settings_media(KEY_BRIGHTNESSDOWN,0);
    if(st.bright!=PANEL_DIM)return -11;
    for(int i=0;i<8;i++)settings_media(KEY_BRIGHTNESSUP,0);
    if(st.bright!=PANEL_BRIGHT)return -12;
    if(desktop_button(&ui.prefs,BTN_RIGHT)!=BTN_LEFT)return -13;
    DesktopProfile defaults=desktop_defaults();defaults.v[PREF_STYLE]=STYLE_ORIGINAL;
    for(int i=0;i<PREF_COUNT;i++)if(preferences_set(i,defaults.v[i])<0)return -14;
    settings_flush();settings_load();settings_restore();
    if(memcmp(&defaults,&ui.prefs,sizeof defaults))return -15;
    settings_clock();ui.toast[0]=0;redraw();present();
    puts("PASS nine Settings pages, keyboard, profile cold load, dim/wake, brightness limits, mute restore, pointer and clock");
    return 0;
}

/* A local fixture only. Never hand a test credential to a live join. */
int settings_keys(const char *dir){
    if(!ui.preview||ui.app!=SETTINGS||st.task.pid||st.picked>=0)return -1;
    settings_page(WIFI_CONTROL);
    Scan before=st.results;
    int scanned=st.scanned,first=st.first;
    st.scanned=1;st.results.n=6;st.first=0;
    for(int j=0;j<6;j++)st.results.a[j]=(Network){"Network",-55,1,0,0};
    ui.focus=WIFI_SCAN;ui.keyboard=1;redraw();present();
    int expect[]={WIFI_ITEM,WIFI_ITEM+1,WIFI_ITEM+2,WIFI_ITEM+3,WIFI_ITEM+3,WIFI_ITEM+3};
    for(int i=0;i<NITEMS(expect);i++){
        input(NULL,EV_KEY,KEY_DOWN,1);input(NULL,EV_KEY,KEY_DOWN,0);present();
        if(ui.focus!=expect[i])return -2;
    }
    if(st.first!=2)return -3;
    int seq[]={KEY_ENTER,KEY_A,KEY_SPACE,KEY_B,KEY_DOWN,KEY_ENTER,KEY_ENTER,KEY_DOWN};
    for(int i=0;i<NITEMS(seq);i++){
        input(NULL,EV_KEY,seq[i],1);input(NULL,EV_KEY,seq[i],0);present();
        if(!i&&(ui.focus!=WIFI_KEY||st.picked!=5))return -4;
        if(i==4&&ui.focus!=WIFI_REVEAL)return -5;
        if(i==5&&(!st.reveal||strcmp(st.key,"a b")))return -6;
    }
    char path[PATH_MAX];
    if(st.reveal||pathjoin(path,sizeof path,dir,"JoinKeys.raw")||dump_panel(&ui.display,path))return -7;
    input(NULL,EV_KEY,KEY_ESC,1);input(NULL,EV_KEY,KEY_ESC,0);present();
    if(st.picked!=-1||st.key[0]||st.task.pid||ui.focus!=WIFI_ITEM+3)return -8;
    st.results.a[5].saved=1;
    press(WIFI_ITEM+3);present();
    if(ui.focus!=WIFI_CONNECT||st.picked!=5||st.key[0]||st.replace_key)return -9;
    press(WIFI_REVEAL);present();
    if(ui.focus!=WIFI_KEY||!st.replace_key||st.reveal)return -10;
    exit_join();
    if(st.replace_key||st.task.pid||!st.results.a[5].saved)return -11;
    st.results=before;st.scanned=scanned;st.first=first;
    ui.focus=WIFI_SCAN;redraw();present();return 0;
}


int settings_volume(void){return st.volume;}
int settings_light(void){return st.bright;}
/* One source of truth for media keys, the settings window and panel.
 * Quantize before calling the driver or scheduling a preferences write. */
void settings_quick(int id,int n){
    if(id==CONTROL_MUTE){mute();return;}
    if(id==SLIDER_LIGHT){
        int value=bound(n,PANEL_DIM,PANEL_BRIGHT);
        if(st.bright!=value)adjust(id,value);
    }else if(id==SLIDER_VOLUME){
        int value=bound(n,0,100);
        if(st.volume!=value)adjust(id,value);
    }
}
#include "preference-window.h"
