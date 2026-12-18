/* Small shared settings record for the framebuffer desktop and its tools.
 * Byte fields have explicit limits. A short, corrupt or future record never
 * turns into an unchecked index in the input path. */
#ifndef SB_DESKTOP_PREFS_H
#define SB_DESKTOP_PREFS_H
#include "panel.h"
#include <errno.h>
#include <limits.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
enum DesktopOption {
    PREF_24H, PREF_ZONE, PREF_METERS, PREF_REDUCE, PREF_DIM, PREF_LIGHT,
    PREF_DELAY, PREF_RATE, PREF_LANGUAGE, PREF_SPEED, PREF_ACCEL,
    PREF_BUTTON, PREF_WHEEL, PREF_CURSOR, PREF_LEVEL,
    PREF_STYLE, PREF_MAGNIFY, PREF_DRIVES, PREF_DOCK_SIZE,
    PREF_COUNT
};
typedef struct DesktopProfile { uint8_t v[PREF_COUNT]; } DesktopProfile;
/* PREF_LIGHT=0 means the panel is managed by the boot service until the
 * owner makes an explicit choice. Values 1 to 5 select PWM levels 12 to 16. */
static inline DesktopProfile desktop_defaults(void){
    return (DesktopProfile){{[PREF_METERS]=3,[PREF_RATE]=3,[PREF_SPEED]=2,
                             [PREF_ACCEL]=0,[PREF_LEVEL]=55,[PREF_CURSOR]=3,
                             [PREF_MAGNIFY]=1,[PREF_DRIVES]=1,[PREF_DOCK_SIZE]=1}};
}
static inline unsigned desktop_max(unsigned key){
    static const uint8_t limit[PREF_COUNT]={
        1,9,3,1,5,5,3,4,1,6,1,1,1,3,100,1,1,1,2
    };
    return key<PREF_COUNT?limit[key]:0;
}
/* SPF3 retains one retired trailing byte for cross-version compatibility.
 * Older shells use value 2 for the original unfiltered relative path. */
enum { DESKTOP_RECORD=4+PREF_COUNT+1+4 };
static inline uint32_t desktop_checksum(const uint8_t *p,size_t n){
    uint32_t hash=2166136261u;
    for(size_t j=0;j<n;j++)hash=(hash^p[j])*16777619u;
    return hash;
}
static inline void desktop_encode(uint8_t *out,const DesktopProfile *p){
    memcpy(out,"SPF3",4);memcpy(out+4,p->v,PREF_COUNT);
    out[4+PREF_COUNT]=2;
    uint32_t h=desktop_checksum(out,DESKTOP_RECORD-4);
    for(int i=0;i<4;i++)out[DESKTOP_RECORD-4+i]=(uint8_t)(h>>(8*i));
}
static inline int desktop_file(char *path,const char *home){
    if(!home||home[0]!='/')return -1;
    int n=snprintf(path,PATH_MAX,"%s/.smart-settings",home);
    return n<0||n>=PATH_MAX?-1:0;
}
static inline int desktop_load(DesktopProfile *p,const char *home){
    char file[PATH_MAX];
    uint8_t bytes[DESKTOP_RECORD+1];
    *p=desktop_defaults();
    if(desktop_file(file,home))return -1;
    int fd=open(file,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return errno==ENOENT?0:-1;
    struct stat st;
    int regular=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&(st.st_size==DESKTOP_RECORD||st.st_size==DESKTOP_RECORD-1);
    ssize_t n=0;
    if(regular)do{n=read(fd,bytes,sizeof bytes);}while(n<0&&errno==EINTR);
    close(fd);
    if(!regular||n!=st.st_size)return -1;
    int old=n==DESKTOP_RECORD-1;
    if(memcmp(bytes,old?"SPF2":"SPF3",4))return -1;
    int count=PREF_COUNT+1-old;
    if(!old&&bytes[4+PREF_COUNT]>2)return -1;
    uint32_t hash=desktop_checksum(bytes,(size_t)count+4);
    for(int i=0;i<4;i++)if(bytes[4+count+i]!=(uint8_t)(hash>>(8*i)))return -1;
    for(int i=0;i<PREF_COUNT;i++)if(bytes[4+i]>desktop_max(i))return -1;
    memcpy(p->v,bytes+4,PREF_COUNT);return 1;
}
/* Only the foreground client owns the seat. The shell flushes preferences
 * before handing it over. Re-read on the explicit shortcut, never on the
 * typing path. Preserve all other fields and the existing SPF3 format. */
static inline int desktop_flip_language(DesktopProfile *p,const char *home){
    DesktopProfile got;
    char path[PATH_MAX],tmp[PATH_MAX];
    if(desktop_file(path,home)||desktop_load(&got,home)<0)return -1;
    int k=snprintf(tmp,sizeof tmp,"%s.XXXXXX",path);
    if(k<0||k>=(int)sizeof tmp)return -1;
    got.v[PREF_LANGUAGE]^=1;
    uint8_t bytes[DESKTOP_RECORD];desktop_encode(bytes,&got);
    int fd=mkstemp(tmp);
    if(fd<0)return -1;
    int fail=fchmod(fd,0600);
    size_t i=0;
    while(!fail&&i<sizeof bytes){
        ssize_t n=write(fd,bytes+i,sizeof bytes-i);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)fail=1;else i+=(size_t)n;
    }
    if(close(fd)||fail||rename(tmp,path)){unlink(tmp);return -1;}
    *p=got;
    return got.v[PREF_LANGUAGE];
}
enum { STYLE_MAVERICKS, STYLE_ORIGINAL };
static inline int desktop_glass(const DesktopProfile *p){return p->v[PREF_STYLE]==STYLE_MAVERICKS;}
static inline int desktop_meters(const DesktopProfile *p){
    int mode=p->v[PREF_METERS];
    return mode==3?(desktop_glass(p)?2:1):mode;
}
static inline int desktop_cursor(const DesktopProfile *p){
    int pointer=p->v[PREF_CURSOR];
    return pointer==3?desktop_glass(p):pointer;
}
/* Keep fractional motion on each axis so the lowest speed still moves
 * one pixel after two single-count events. Leave game camera motion raw. */
typedef struct { int32_t sub[2]; } DesktopMotion;
static inline int desktop_delta(const DesktopProfile *p,DesktopMotion *m,unsigned axis,int raw){
    if(axis==REL_WHEEL)return bound(raw,-120,120)*(p->v[PREF_WHEEL]?-1:1);
    if(axis!=REL_X&&axis!=REL_Y)return raw;
    static const int32_t scale[]={32768,49152,65536,81920,98304,114688,131072};
    int v=bound(raw,-1600,1600);
    if(p->v[PREF_ACCEL]&&(v>5||v< -5))v+=v/2;
    int32_t step=v*scale[p->v[PREF_SPEED]]+m->sub[axis==REL_Y];
    int delta=step/65536;
    m->sub[axis==REL_Y]=step-delta*65536;
    return delta;
}
static inline unsigned desktop_button(const DesktopProfile *p,unsigned key){
    if(p->v[PREF_BUTTON]){
        if(key==BTN_LEFT)return BTN_RIGHT;
        if(key==BTN_RIGHT)return BTN_LEFT;
    }
    return key;
}
#endif
