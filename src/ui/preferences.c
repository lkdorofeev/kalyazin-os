/* Persistent desktop behaviour. The system clock and bootloader never
 * change here. The chosen TZ belongs to SmartShell and new child apps. */
#include "shell.h"
#include <sys/ioctl.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static int dirty;
static const char *const names[]={
    "System","Pacific","Mountain","Central","Eastern","UTC",
    "London","Berlin","Moscow","Tokyo"
};
static const char *const zones[]={
    NULL,"PST8PDT,M3.2.0,M11.1.0","MST7MDT,M3.2.0,M11.1.0",
    "CST6CDT,M3.2.0,M11.1.0","EST5EDT,M3.2.0,M11.1.0","UTC0",
    "GMT0BST,M3.5.0/1,M10.5.0/2","CET-1CEST,M3.5.0,M10.5.0/3",
    "MSK-3","JST-9"
};
static const unsigned delay[]={250,500,750,1000};
static const unsigned period[]={100,67,50,33,25};
const char *zone_name(int value){return names[bound(value,0,NITEMS(names)-1)];}
const char *preferences_zone(void){return names[ui.prefs.v[PREF_ZONE]];}
static void local_zone(void){
    const char *zone=zones[ui.prefs.v[PREF_ZONE]];
    if(zone)setenv("TZ",zone,1);else unsetenv("TZ");
    tzset();
}
static void ru_day(Status *st,int day,int month,int number){
    static const char *const days[]={"Вс","Пн","Вт","Ср","Чт","Пт","Сб"};
    static const char *const months[]={"янв","фев","мар","апр","мая","июн","июл","авг","сен","окт","ноя","дек"};
    snprintf(st->day,sizeof st->day,"%s %d %s",days[day],number,months[month]);
}
void settings_clock(void){
    Status *st=&ui.status;
    if(ui.preview){
        strcpy(st->clock,ui.prefs.v[PREF_24H]?"15:30":"3:30 PM");
        if(ink_ru)ru_day(st,0,11,13);else strcpy(st->day,"Sun Dec 13");
    }else{
        time_t now=time(NULL);struct tm local;
        if(!localtime_r(&now,&local))return;
        if(ui.prefs.v[PREF_24H])strftime(st->clock,sizeof st->clock,"%H:%M",&local);
        else{
            strftime(st->clock,sizeof st->clock,"%I:%M %p",&local);
            if(st->clock[0]=='0')memmove(st->clock,st->clock+1,strlen(st->clock));
        }
        if(ink_ru)ru_day(st,local.tm_wday,local.tm_mon,local.tm_mday);
        else strftime(st->day,sizeof st->day,"%a %b %d",&local);
    }
}
static int store(const DesktopProfile *p){
    char file[PATH_MAX];uint8_t bytes[DESKTOP_RECORD];
    if(desktop_file(file,ui.home))return -1;
    desktop_encode(bytes,p);
    return save_text(file,bytes,sizeof bytes,0600);
}
void preferences_init(void){
    int found=desktop_load(&ui.prefs,ui.home);
    dirty=0;ink_ru=ui.prefs.v[PREF_LANGUAGE];
    if(found<0&&!ui.diagnostic)notify("Unreadable settings. Using defaults.");
    ink_theme(desktop_glass(&ui.prefs));cursor_style(desktop_cursor(&ui.prefs));
    if(!ui.diagnostic)local_zone();
}
/* Clients can change the language with Ctrl+Alt+Space. Read only this
 * field on return. No polling and no writes when it has not changed. */
void preferences_resume(void){
    DesktopProfile disk;
    if(dirty||desktop_load(&disk,ui.home)!=1||disk.v[PREF_LANGUAGE]==ink_ru)return;
    ink_ru=ui.prefs.v[PREF_LANGUAGE]=disk.v[PREF_LANGUAGE];
    ui_notes(RESUME,NOTE_LANG);
    settings_clock();glass_menu_clear();ui.nhit=0;
}
void preferences_save(void){
    if(!dirty)return;
    if((!ui.diagnostic||ui.preview)&&store(&ui.prefs)){
        notify("Could not save desktop settings");return;
    }
    dirty=0;
}
/* A driver may reject EVIOCSREP or snap to another period. Never claim
 * success until all keyboards accepted and reported the requested pair. */
int preferences_repeat(int apply){
    if(ui.preview)return 1;
    if(ui.diagnostic)return 0;
    unsigned want[2]={delay[ui.prefs.v[PREF_DELAY]],period[ui.prefs.v[PREF_RATE]]};
    unsigned old[MAX_INPUTS][2],active=0;
    int seen=0;
    for(int i=0;i<ui.seat.num;i++){
        if(!ui.seat.device[i].keyboard)continue;
        int fd=ui.seat.fds[i].fd;
        if(ioctl(fd,EVIOCGREP,old[i]))continue;
        seen++;
        if(!apply||!memcmp(old[i],want,sizeof want))continue;
        unsigned check[2];
        active|=1u<<i;
        if(ioctl(fd,EVIOCSREP,want)||ioctl(fd,EVIOCGREP,check)||memcmp(check,want,sizeof want)){
            for(int j=0;j<=i;j++)if(active&(1u<<j))ioctl(ui.seat.fds[j].fd,EVIOCSREP,old[j]);
            return 0;
        }
    }
    return seen>0;
}
int preferences_set(unsigned which,int value){
    if(which>=PREF_COUNT||(unsigned)value>desktop_max(which))return -1;
    int previous=ui.prefs.v[which];
    if(value==previous)return 0;
    ui.prefs.v[which]=(uint8_t)value;
    if((which==PREF_DELAY||which==PREF_RATE)&&!preferences_repeat(1)){
        ui.prefs.v[which]=(uint8_t)previous;
        notify("This keyboard could not apply the repeat speed");return -1;
    }
    if(which==PREF_LANGUAGE){
        /* Persist before another client can take the seat. A failed write
         * leaves desktop and clients speaking the same language. */
        if((!ui.diagnostic||ui.preview)&&store(&ui.prefs)){
            ui.prefs.v[which]=(uint8_t)previous;
            notify(KL("Cannot save the language","Не удалось сохранить язык"));return -1;
        }
        dirty=0;ink_ru=value;
        ui_notes(RESUME,NOTE_LANG);settings_clock();
        motion_stop();motion_release();glass_menu_clear();
        ui.hover=ui.down=ui.nhit=0;settings_changed();redraw();return 1;
    }
    if(which==PREF_ZONE&&!ui.diagnostic)local_zone();
    if(which==PREF_24H||which==PREF_ZONE)settings_clock();
    if(which==PREF_STYLE){
        ink_theme(desktop_glass(&ui.prefs));
        /* Only the Original theme needs these icons. The following full
         * paint replaces the small scratch rectangle before scanout. */
        if(!glass_mode)dock_art();
        glass_reset();redraw();
    }
    if(which==PREF_CURSOR||which==PREF_STYLE){cursor_style(desktop_cursor(&ui.prefs));ui.need_cursor=1;}
    if(which==PREF_DRIVES||which==PREF_MAGNIFY||which==PREF_DOCK_SIZE)redraw();
    if(which==PREF_ACCEL||which==PREF_SPEED)memset(&ui.mouse,0,sizeof ui.mouse);
    dirty=1;settings_changed();return 1;
}
/* All file tests run in a private temporary HOME, never on the user's
 * settings. Exercise atomic replacement, validation and motion residue. */
int preferences_test(void){
    if(!ui.preview||strncmp(ui.home,"/tmp/smart-ui-",14))return -1;
    DesktopProfile saved=ui.prefs,p=desktop_defaults(),got;
    DesktopMotion motion={0};
    char file[PATH_MAX];struct stat info;
    if(desktop_file(file,ui.home))return -2;
    if(desktop_max(PREF_ZONE)+1!=NITEMS(zones)||NITEMS(zones)!=NITEMS(names))return -3;
    for(unsigned i=0;i<PREF_COUNT;i++)p.v[i]=(uint8_t)desktop_max(i);
    if(store(&p)||desktop_load(&got,ui.home)!=1||memcmp(&p,&got,sizeof p)||
       stat(file,&info)||(info.st_mode&0777)!=0600)return -4;
    uint8_t record[DESKTOP_RECORD+1]={0};
    desktop_encode(record,&p);
    for(int n=0;n<=DESKTOP_RECORD+1;n++)if(n!=DESKTOP_RECORD){
        if(save_text(file,record,(size_t)n,0600)||desktop_load(&got,ui.home)!=-1)return -5;
    }
    /* Older profiles are read with their original checksum length.
     * Ignore the retired byte in each valid later record as well. */
    for(unsigned j=0;j<3;j++){
        record[PREF_COUNT+4]=(uint8_t)j;
        uint32_t check=desktop_checksum(record,DESKTOP_RECORD-4);
        for(int b=0;b<4;b++)record[DESKTOP_RECORD-4+b]=(uint8_t)(check>>(b*8));
        if(save_text(file,record,DESKTOP_RECORD,0600)||desktop_load(&got,ui.home)!=1||
           memcmp(&p,&got,sizeof p))return -14;
    }
    uint8_t earlier[DESKTOP_RECORD-1];
    memcpy(earlier,"SPF2",4);memcpy(earlier+4,p.v,PREF_COUNT);
    uint32_t hash=desktop_checksum(earlier,sizeof earlier-4);
    for(int j=0;j<4;j++)earlier[sizeof earlier-4+j]=(uint8_t)(hash>>(8*j));
    if(save_text(file,earlier,sizeof earlier,0600)||desktop_load(&got,ui.home)!=1||
       memcmp(&p,&got,sizeof p))return -12;
    earlier[6]^=32;
    if(save_text(file,earlier,sizeof earlier,0600)||desktop_load(&got,ui.home)!=-1)return -13;
    record[7]^=1;
    if(save_text(file,record,DESKTOP_RECORD,0600)||desktop_load(&got,ui.home)!=-1)return -6;
    p.v[PREF_ZONE]=255;
    if(store(&p)||desktop_load(&got,ui.home)!=-1||got.v[PREF_ZONE])return -7;
    if(unlink(file)||symlink("/dev/null",file)||desktop_load(&got,ui.home)!=-1||unlink(file))return -8;
    p=desktop_defaults();p.v[PREF_SPEED]=0;p.v[PREF_WHEEL]=1;p.v[PREF_BUTTON]=1;
    if(desktop_delta(&p,&motion,REL_X,1)||desktop_delta(&p,&motion,REL_Y,-1)||
       desktop_delta(&p,&motion,REL_X,1)!=1||desktop_delta(&p,&motion,REL_Y,-1)!=-1||
       desktop_delta(&p,&motion,REL_WHEEL,1)!=-1||desktop_button(&p,BTN_LEFT)!=BTN_RIGHT||
       desktop_button(&p,BTN_RIGHT)!=BTN_LEFT)return -9;
    if(store(&saved))return -10;
    preferences_init();return memcmp(&saved,&ui.prefs,sizeof saved)?-11:0;
}
