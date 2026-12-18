/* One-second samples only while this view is visible. The OS owns the
 * counters. Memory used excludes the memory the kernel can reclaim. */
#include "shell.h"
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <sys/sysinfo.h>
enum { HISTORY=72 };
static struct {
    CpuSample processor;
    uint64_t rx,tx;
    int64_t last;
    int busy[HISTORY],ram[HISTORY],at,n,seconds,cpu,ahb,receive,send;
    int storage,available;
    char kernel[64];
} m;
static int rate(uint64_t count,uint64_t previous,int64_t delta){
    if(!delta||count<previous)return 0;
    uint64_t r=((count-previous)*1000/1024)/delta;
    return r>999999?999999:(int)r;
}
static void sample(void){
    char line[320];
    int64_t dt=m.last?ui.now-m.last:0;
    m.last=ui.now;
    int load=read_line("/proc/stat",line,sizeof line)?-1:status_cpu(&m.processor,line);
    struct sysinfo s;
    if(!sysinfo(&s))m.seconds=s.uptime;
    struct statvfs st;
    m.storage=m.available=0;
    if(!statvfs(ui.home,&st)&&st.f_blocks&&st.f_frsize){
        m.storage=(uint64_t)st.f_blocks*st.f_frsize>>20;
        m.available=(uint64_t)st.f_bavail*st.f_frsize>>20;
    }
    char iface[32];unsigned long long in=0,out=0;
    FILE *f=fopen("/proc/net/dev","r");
    if(f){
        while(fgets(line,sizeof line,f)){
            if(sscanf(line," %31[^:]: %llu %*s %*s %*s %*s %*s %*s %*s %llu",iface,&in,&out)==3&&
               !strcmp(iface,ui.status.iface)){
                m.receive=rate(in,m.rx,dt);m.send=rate(out,m.tx,dt);m.rx=in;m.tx=out;break;
            }
        }
        fclose(f);
    }
    m.cpu=m.ahb=0;
    int cpu,ahb;
    if(!read_line("/run/smart-clocks",line,sizeof line)&&sscanf(line,"1 %d %d",&cpu,&ahb)==2&&
       cpu>0&&cpu<=1000&&ahb>0&&ahb<=500){
        m.cpu=cpu;m.ahb=ahb;
    }
    if(ui.preview){
        m.seconds=8475;m.cpu=400;m.ahb=200;m.storage=29342;m.available=25200;
        m.receive=38;m.send=7;load=7;
    }
    int total=ui.status.total_kb;
    if(load>=0){
        m.busy[m.at]=load;m.ram[m.at]=total?bound(100-100*ui.status.free_kb/total,0,100):0;
        if(m.n<HISTORY)m.n++;
        m.at=(m.at+1)%HISTORY;
    }
    if(glass_mode){
        Rect window=glass_window();
        invalidate((Rect){window.x+1,window.y+24,window.w-2,window.h-25});
    }else invalidate((Rect){28,62,743,386});
}
/* Both traces share a single smoked-glass instrument. Each horizontal
 * interval spans twelve samples. Empty history stays empty. */
static void trace(int x,int y,int w,int h,const int *v,Pixel beam,Pixel area){
    int bottom=y+h-1;
    for(int j=0;j<7;j++){
        int px=x+j*(w-1)/6;
        fill(px,y,1,h,RGB(0x28454b));
    }
    for(int j=0;j<=4;j++){
        int py=y+j*(h-1)/4;
        fill(x,py,w,1,RGB(0x2a454c));
        fill(x,py,3,1,RGB(0x738e91));fill(x+w-3,py,3,1,RGB(0x738e91));
    }
    int px=0,py=0;
    for(int j=0;j<m.n;j++){
        int k=(m.at+HISTORY-m.n+j)%HISTORY;
        int cx=x+(HISTORY-m.n+j)*(w-1)/(HISTORY-1);
        int cy=bottom-(h-1)*v[k]/100;
        if(j){
            for(int i=px;i<cx;i++){
                int t=py+(cy-py)*(i-px)/(cx-px);
                pane(i,t,1,bottom-t,0,area,14);
            }
            line(px,py+1,cx,cy+1,area);
            line(px,py,cx,cy,beam);
        }
        px=cx;py=cy;
    }
    if(m.n){
        disc(px,py,3,area);disc(px,py,2,beam);dot(px,py-1,WHITE);
    }else center(x+w/2,y+h/2,UI12,RGB(0x9db7bc),"Sampling...");
}
static void scope(int x,int y,int w,int h){
    Rect v=cut(clip,(Rect){x-1,y-1,w+2,h+4});
    if(!v.w||!v.h)return;
    roundbox(x,y+2,w,h,6,WHITE);
    roundbox(x,y,w,h,6,RGB(0x465660));
    glass_ramp(x+1,y+1,w-2,h-2,5,RGB(0x061014),RGB(0xacb8be));
    roundbox(x+3,y+3,w-6,h-6,4,RGB(0x10191f));
    glass_ramp(x+4,y+4,w-8,h-8,3,RGB(0x09181e),RGB(0x142a2c));
    int mid=x+w/2;
    fill(mid-1,y+9,1,h-18,RGB(0x050e13));fill(mid,y+9,1,h-18,RGB(0x36474b));
    int t=ui.status.total_kb/1024,u=(ui.status.total_kb-ui.status.free_kb)/1024;
    Pixel cpu=RGB(0xaef682),ram=RGB(0x82dafe);
    char s[56];
    trace(x+14,y+33,w/2-29,h-47,m.busy,cpu,RGB(0x4baf60));
    trace(mid+14,y+33,w/2-29,h-47,m.ram,ram,RGB(0x2b8fb9));
    /* Reflections run across the central brace. The face is still dark
     * enough to preserve contrast at the lowest backlight setting. */
    for(int j=0;j<(h-8)/3;j++){
        int a=x+66+(h-8)/3-j;
        pane(a,y+4+j,24,1,0,WHITE,1);
        pane(a+29,y+4+j,7,1,0,WHITE,1);
        pane(a+w/2,y+4+j,43,1,0,WHITE,1);
    }
    pane(x+5,y+4,w-10,22,2,WHITE,2);
    fill(x+8,y+4,w-16,1,RGB(0x384b51));
    fill(x+9,y+h-5,w-18,1,RGB(0x2a4748));
    label(x+14,y+16,UI12_B,WHITE,"CPU");
    if(m.n)snprintf(s,sizeof s,"%d%%",m.busy[(m.at+HISTORY-1)%HISTORY]);
    else strcpy(s,"--");
    right(mid-14,y+16,SB,cpu,s);
    label(mid+14,y+16,UI12_B,WHITE,ui_copy("Memory"));
    if(t)snprintf(s,sizeof s,"%d of %d MiB used",u,t);
    else strcpy(s,"Unavailable");
    right(x+w-14,y+16,UI12_B,ram,s);
}
static void free_space(char *s,size_t cap){
    if(!m.storage)snprintf(s,cap,"Unavailable");
    else if(ui.drive!=DRIVE_SD)snprintf(s,cap,"%d of %d MiB free",m.available,m.storage);
    else snprintf(s,cap,"%d.%d of %d.%d GiB free",m.available/1024,m.available*10/1024%10,
                  m.storage/1024,m.storage*10/1024%10);
}
static void glass_monitor(void){
    Rect r=glass_window();
    int x=r.x+1,y=r.y+24,w=r.w-2,h=r.h-25;
    int tx=x+12,tw=w-24,ty=y+32;
    int sh=h-130;
    char s[112];
    glass_ramp(x,y,w,30,0,RGB(0xf9fafb),RGB(0xededed));
    fill(x,y,w,1,WHITE);
    label(tx+1,y+16,UI12_B,INK,"ARM926EJ-S");
    if(m.cpu)snprintf(s,sizeof s,"%d MHz     AHB  %d MHz",m.cpu,m.ahb);
    else strcpy(s,"WM8505");
    label(tx+104,y+16,UI12,SLATE,s);
    snprintf(s,sizeof s,"Uptime   %d h %02d min",m.seconds/3600,m.seconds/60%60);
    right(tx+tw-2,y+16,UI12,SLATE,s);
    scope(tx,ty,tw,sh);
    ty+=sh+10;
    fill(tx-1,ty-1,tw+2,80,WHITE);
    fill(tx-1,ty-1,tw+2,79,RGB(0xa2aeb6));
    fill(tx,ty,tw,77,WHITE);fill(tx,ty+26,tw,25,RGB(0xedf3f7));
    fill(tx,ty+25,tw,1,RGB(0xdde6eb));fill(tx,ty+51,tw,1,RGB(0xdde6eb));
    int col=tx+110,end=tx+tw-10;
    glass_art(ART_DRIVE,tx+15,ty+12,20);
    label(tx+32,ty+12,UI12_B,INK,ui.drive==DRIVE_SD?"SD card":ui_copy("Internal"));
    free_space(s,sizeof s);
    if(m.storage>0){
        int track=tw-307,len=bound((m.storage-m.available)*(int64_t)track/m.storage,0,track);
        roundbox(col,ty+8,track+2,10,4,RGB(0x82939f));
        glass_ramp(col+1,ty+9,track,8,3,RGB(0xb5bdc7),RGB(0xf4f8fb));
        if(len>0)glass_ramp(col+1,ty+9,len,8,3,RGB(0x4da3d2),RGB(0x14638e));
        pane(col+2,ty+9,track-2,3,2,WHITE,11);
    }
    right(end,ty+12,UI12,INK,s);
    glass_art(ART_POWER,tx+15,ty+38,20);
    label(tx+32,ty+38,UI12_B,INK,ui_copy("Battery"));
    label(col,ty+38,UI12,ui.status.low?ROSE:INK,ui.status.charge);
    int from=col+width(UI12,ui.status.charge)+20;
    elide(from,ty+38,UI12,SLATE,end-from,ui.status.battery_detail);
    glass_art(ART_WIFI,tx+15,ty+64,20);
    label(tx+32,ty+64,UI12_B,INK,"Wi-Fi");
    if(ui.status.online){
        if(ui.status.signal>-110)snprintf(s,sizeof s,"%s   %d dBm",ui.status.ip,ui.status.signal);
        else snprintf(s,sizeof s,"%s",ui.status.ip);
        label(col,ty+64,UI12,INK,s);
        snprintf(s,sizeof s,"%d KiB/s down    %d KiB/s up",m.receive,m.send);
        right(end,ty+64,UI12,SLATE,s);
    }else label(col,ty+64,UI12,SLATE,ui_copy("Offline"));
}
static void graph(int x,int y,const char *what,const char *value,int *v,Pixel ink,Pixel area){
    label(x,y,BOLD,INK,what);right(x+332,y,SB,ink,value);
    y+=21;
    roundbox(x,y,332,115,6,LIGHT);
    for(int i=1;i<4;i++)fill(x+1,y+114*i/4,330,1,FAINT);
    int last=0;
    for(int j=0;j<m.n;j++){
        int p=(m.at+HISTORY-m.n+j)%HISTORY;
        int now=y+109-103*v[p]/100;
        int lx=x+5+(HISTORY-1-m.n+1+j)*321/(HISTORY-1);
        if(j){
            int a=x+5+(HISTORY-1-m.n+j)*321/(HISTORY-1);
            for(int col=a;col<lx;col++){
                int top=last+(now-last)*(col-a)/(lx-a);
                fill(col,top,1,y+110-top,area);
                fill(col,top,1,2,ink);
            }
            line(a,last,lx,now,ink);line(a,last+1,lx,now+1,ink);
        }
        if(j==m.n-1)disc(lx,now,3,ink);
        last=now;
    }
    if(!m.n)center(x+166,y+58,SM,SLATE,"Sampling activity");
}
static void draw(void){
    char s[100];
    label(43,82,TITLE,INK,"Sylvania Smartbook");
    if(m.cpu)snprintf(s,sizeof s,"ARM926EJ-S   %d MHz     /     AHB   %d MHz",m.cpu,m.ahb);
    else snprintf(s,sizeof s,"WM8505    /    ARM926EJ-S");
    right(753,83,SB,SEA,s);
    snprintf(s,sizeof s,"Linux %s",m.kernel);
    elide(44,109,SM,SLATE,454,s);
    snprintf(s,sizeof s,"Uptime   %d h %02d min",m.seconds/3600,m.seconds/60%60);
    right(753,109,SM,SLATE,s);
    if(m.n)snprintf(s,sizeof s,"%d%%",m.busy[(m.at+HISTORY-1)%HISTORY]);else strcpy(s," ");
    graph(44,149,"CPU",s,m.busy,SEA,POND);
    int t=ui.status.total_kb/1024,u=(ui.status.total_kb-ui.status.free_kb)/1024;
    snprintf(s,sizeof s,"%d of %d MiB used",u,t);
    graph(421,149,"Memory",s,m.ram,RGB(0x3c6291),RGB(0xdce9f4));
    label(44,311,SB,INK,home_drive_name(ui.drive));
    free_space(s,sizeof s);
    right(376,311,SM,SLATE,s);
    roundbox(44,330,332,6,3,MIST);
    if(m.storage>0)roundbox(44,330,bound(332-332*m.available/m.storage,3,332),6,3,SEA);
    label(421,311,SB,INK,ui_copy("Battery"));right(753,311,SB,ui.status.low?ROSE:SEA,ui.status.charge);
    elide(421,333,SM,SLATE,332,ui.status.battery_detail);
    label(44,366,SB,INK,"Wi-Fi");
    if(ui.status.online)snprintf(s,sizeof s,"%s     %d dBm",ui.preview?"192.0.2.7":ui.status.ip,ui.status.signal);
    else strcpy(s,"Offline");
    right(376,366,SM,SLATE,s);
    snprintf(s,sizeof s,"%d KiB/s down    %d KiB/s up",m.receive,m.send);
    right(753,366,SM,SLATE,ui.status.online?s:"");
    fill(44,387,710,1,FAINT);
    label(44,420,SM,SLATE,"Recent activity   /   1 second per sample");
    button(PANEL_SETTINGS,431,401,142,38,ui_copy("Settings"),I_SYS,0);
    button(PANEL_LOG,584,401,170,38,"Work log",I_RISE,1);
}
int ui_monitor(int event,int arg){
    (void)arg;
    if(event==BEGIN){
        memset(&m,0,sizeof m);
        struct utsname host;
        if(ui.preview)strcpy(m.kernel,"6.12.117-wm8505");
        else if(!uname(&host))snprintf(m.kernel,sizeof m.kernel,"%.63s",host.release);
        if(ui.preview){
            m.at=0;m.n=HISTORY;
            for(int j=0;j<HISTORY;j++){
                m.busy[j]=4+(j*7%5)+(j>15&&j<28?(j*13%47)+15:0)+(j>45&&j<53?j*7%23:0);
                m.ram[j]=17+(j>18&&j<31?11:0)+(j>45&&j<52?4:0);
            }
        }
        sample();
    }else if(event==TICK&&ui.now-m.last>=1000)sample();
    else if(event==DRAW){if(glass_mode)glass_monitor();else draw();}
    return 0;
}
