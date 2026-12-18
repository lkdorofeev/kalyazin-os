/* Calibrated kernel readings and full-reference estimates stay distinct. */
#include "shell.h"
#include <stdio.h>
#include <string.h>

static void field(int x,int y,const char *title,const char *value,Pixel ink){
    label(x,y,SM,SLATE,title);
    right(x+318,y,SB,ink,value);
}
static void voltage(char *s,size_t len,int uv){
    if(uv>0&&uv<=15000000){
        int mv=(uv+500)/1000;
        snprintf(s,len,"%d.%03d V",mv/1000,mv%1000);
    }else snprintf(s,len,"Unavailable");
}
static void estimated(char *s,size_t len,int uv){
    int dv=(uv+50000)/100000;
    snprintf(s,len,"~%d.%d V",dv/10,dv%10);
}
static void time_label(char *s,size_t len,int us){
    if(us>0)snprintf(s,len,"%d.%03d ms",us/1000,us%1000);
    else snprintf(s,len,"No sample");
}
/* A curved cell behind glass. The fill ends at the measured level. A
 * missing reading has a neutral, unlit tube and never implies zero. */
static void cell(int x,int y,int w,int h,const Status *b){
    int pc=b->battery,cy=y+h/2;
    if(!cut(clip,(Rect){x-3,y-3,w+15,h+9}).w||clip.y>y+h+5||clip.y+clip.h<y-2)return;
    pane(x+2,y+5,w-2,h-2,9,BLACK,5);
    roundbox(x+w-5,cy-10,13,20,4,RGB(0x273a46));
    glass_ramp(x+w-3,cy-9,10,9,2,RGB(0x78858a),WHITE);
    glass_ramp(x+w-3,cy,10,9,2,RGB(0x7b8990),RGB(0xb2bfc5));
    fill(x+w+4,cy-8,1,16,RGB(0xf6fbff));
    roundbox(x,y,w,h,8,RGB(0x36434b));
    glass_ramp(x+1,y+1,w-2,h-2,7,WHITE,RGB(0x607380));
    glass_ramp(x+2,y+2,w-4,h-4,6,RGB(0x8d9aa1),RGB(0xf1f8fc));
    roundbox(x+4,y+3,w-8,h-6,5,RGB(0x101d22));
    x+=6;y+=5;w-=12;h-=10;
    glass_ramp(x,y,w,h,3,RGB(0x1b2c32),RGB(0x52616a));
    int n=bound((w*pc+50)/100,0,w);
    int low=b->low||pc<12,amber=pc<25&&!low;
    Pixel dark=low?RGB(0x881a15):amber?RGB(0xa95e0d):RGB(0x347608);
    Pixel bright=low?RGB(0xff7857):amber?RGB(0xffce45):RGB(0xb7ea48);
    if(n){
        Rect saved=clip;clip=cut(clip,(Rect){x,y,n,h});
        glass_ramp(x,y,w,h,3,dark,bright);
        pane(x,y+h*3/4,w,h/4,2,BLACK,4);
        pane(x+1,y+h-4,w-2,3,1,BLACK,6);
        pane(x+1,y+h-2,w-2,1,0,WHITE,15);
        clip=saved;
        if(n<w){pane(x+n-1,y+2,1,h-4,0,WHITE,14);pane(x+n,y+2,1,h-4,0,BLACK,15);}
    }else if(pc<0){
        int mid=x+w/2;
        if(b->ac==1){
            /* The amber bolt indicates the adapter. A fill would imply a
             * charge measurement, which the board may not have yet. */
            for(int k=0;k<2;k++){
                Pixel ink=k?RGB(0xffdc73):RGB(0x1f313b);
                for(int j=0;j<10;j++){
                    int dx=mid+2-j*7/10;
                    fill(dx,cy-10+j+1-k,3+j/2,1,ink);
                    fill(2*mid-dx-2-j/2,cy+9-j+1-k,3+j/2,1,ink);
                }
            }
        }else if(b->low){
            roundbox(mid-2,cy-9,4,12,1,RGB(0xffb189));
            disc(mid,cy+7,2,RGB(0xffb189));
        }else fill(mid-6,cy,12,2,RGB(0xb8c9d4));
    }
    /* Fine etched divisions and two highlights reflected in the curved
     * face. Keep the hatching in cell coordinates through a window drag. */
    if(pc>=0)for(int i=1;i<10;i++){
        int k=x+w*i/10,l=i==5?9:5;
        pane(k,y+h-l-1,1,l,0,BLACK,18);pane(k+1,y+h-l-1,1,l,0,WHITE,9);
    }
    for(int j=0;j<h/2;j++){
        int d=j-1;
        pane(x+1,y+j,w-2,1,0,WHITE,13-j*8/(h/2));
        pane(x+w/4-d,y+j,11,1,0,WHITE,5);
        pane(x+w/4+15-d,y+j,3,1,0,WHITE,6);
    }
    pane(x+5,y+2,w-10,1,0,WHITE,16);
    pane(x+2,y+4,1,h-8,0,WHITE,9);
}
static void reading(int x,int y,int w,const char *key,const char *value,int dim){
    label(x+10,y,UI12,RGB(0x475866),key);
    right(x+w-10,y,UI12_B,dim?RGB(0x687681):INK,value);
}
static void glass_energy(void){
    Rect frame=glass_window();
    int x=frame.x+1,y=frame.y+24,w=frame.w-2,h=frame.h-25;
    int header=70+(h-225)/4,footer=y+h-42;
    const Status *b=&ui.status;
    int full=!strcmp(b->power,"Full"),ac=b->ac==1;
    char s[64];
    /* A brushed zinc plate, with horizontal grain that follows the light
     * across the battery recess. */
    glass_ramp(x,y,w,header,0,RGB(0xf5f7f8),RGB(0xbac5cb));
    for(int j=1;j<header-1;j++){
        if(y+j<clip.y||y+j>=clip.y+clip.h)continue;
        unsigned seed=0x493ad55bu*(unsigned)j;
        for(int k=0;k<w;){
            seed=seed*1664525u+1013904223u;
            int n=bound(8+(int)(seed>>27),1,w-k);
            if((seed>>16&3)==0)pane(x+k,y+j,n,1,0,(seed>>15&1)?WHITE:BLACK,(seed>>15&1)?6:1);
            k+=n;
        }
    }
    fill(x,y,w,1,WHITE);fill(x,y+header-1,w,1,RGB(0x84929b));fill(x,y+header,w,1,WHITE);
    int cw=w/4,ch=header/2+4;
    cell(x+17,y+(header-ch)/2,cw,ch,b);
    int left=x+cw+41,cy=y+header/2;
    const char *status=full?"100%   Fully charged":
        b->low&&b->battery<0?"Low battery":b->charge;
    const char *subtitle=b->low?"Connect the power adapter.":full?(!b->full_us&&!b->calibrated?
        "Unplug once to calibrate the battery gauge.":"The adapter is supplying power."):
        ac&&b->battery<0?"Battery level unavailable while plugged in.":b->battery_detail;
    label(left,cy-10,TITLE,WHITE,status);
    label(left,cy-11,TITLE,b->low?ROSE:RGB(0x142e42),status);
    elide(left,cy+14,UI12,INK,x+w-left-12,subtitle);
    int tx=x+12,ty=y+header+10,tw=w-24,th=footer-ty-10,half=tw/2;
    int measured=b->raw_us>0&&b->avg_us>0&&b->samples>0;
    int rows=measured?4:2,rh=(th-23)/rows;
    fill(tx-1,ty-1,tw+2,th+3,WHITE);
    fill(tx-1,ty-1,tw+2,th+2,RGB(0x939fa8));
    fill(tx,ty,tw,th,WHITE);
    glass_ramp(tx,ty,tw,22,0,RGB(0xf9fbfc),RGB(0xc8d2d9));
    fill(tx,ty+22,tw,1,RGB(0xa2afb9));
    for(int i=1;i<rows;i+=2)fill(tx,ty+23+i*rh,tw,i+1==rows?th-23-i*rh:rh,RGB(0xedf3f7));
    fill(tx+half,ty,1,th,RGB(0xc6d0d6));fill(tx+half+1,ty,1,22,WHITE);
    label(tx+10,ty+11,UI12_B,INK,"Power supply");
    int has_voltage=b->uv>0||b->ocv>0;
    label(tx+half+10,ty+11,UI12_B,INK,measured?"Battery sensor":has_voltage?"Voltage":ui_copy("Display"));
    int row=ty+23+rh/2;
    reading(tx,row,half,"Source",ac?"AC adapter":b->ac==0?"Battery":"Unknown",b->ac<0);
    const char *basis=full?"Charger":b->source==BAT_ESTIMATE?"Estimated":
        b->source==BAT_LAST?"Previous level":b->source==BAT_KERNEL?"System":
        b->low?"Warning switch":ac?"On battery only":"No reading";
    reading(tx,row+rh,half,"Gauge",basis,b->battery<0&&!b->low);
    int bx=measured?tx:tx+half,by=measured?row+2*rh:row;
    if(has_voltage){
        voltage(s,sizeof s,b->uv);reading(bx,by,half,"Terminal",s,b->uv<=0);
        voltage(s,sizeof s,b->ocv);reading(bx,by+rh,half,"Open circuit",s,b->ocv<=0);
    }else if(b->est_uv>0&&b->est_mean_uv>0){
        estimated(s,sizeof s,b->est_uv);
        reading(bx,by,half,ac?(ink_ru?"До зарядки":"Before charging"):(ink_ru?"Оценка":"Voltage estimate"),s,0);
        estimated(s,sizeof s,b->est_mean_uv);
        reading(bx,by+rh,half,ink_ru?"Среднее":"Filtered estimate",s,0);
    }else{
        int bright=settings_light();
        if(bright>=PANEL_DIM)snprintf(s,sizeof s,ink_ru?"%d из 5":"%d of 5",bright-PANEL_DIM+1);else strcpy(s,"Unavailable");
        reading(bx,by,half,"Brightness",s,bright<PANEL_DIM);
        if(bright>=PANEL_DIM){
            int gx=bx+half-124;
            for(int i=0;i<5;i++){
                int lamp=gx+i*13;
                roundbox(lamp,by-4,11,9,2,RGB(0x7a8d99));
                int on=i<=bright-PANEL_DIM;
                glass_ramp(lamp+1,by-3,9,7,1,on?RGB(0x9edfff):RGB(0xbecbd3),on?RGB(0x24749b):RGB(0xe6ebed));
                fill(lamp+2,by-3,7,1,WHITE);
            }
        }
        static const char *const idle[]={"Never","1 minute","2 minutes","5 minutes","10 minutes","30 minutes"};
        reading(bx,by+rh,half,"Dim after",idle[ui.prefs.v[PREF_DIM]],0);
    }
    if(measured){
        tx+=half;
        time_label(s,sizeof s,b->raw_us);reading(tx,row,half,ac?"Last rise time":"Rise time",s,0);
        time_label(s,sizeof s,b->avg_us);reading(tx,row+rh,half,"Filtered time",s,0);
        snprintf(s,sizeof s,"%d",b->samples);reading(tx,row+2*rh,half,"Samples",s,0);
        reading(tx,row+3*rh,half,"Calibration",b->calibrated?"System":b->full_us?"Full reference":"Uncalibrated",!b->calibrated&&!b->full_us);
    }
    fill(x,footer,w,1,RGB(0xb8c3cb));fill(x,footer+1,w,1,WHITE);
    glass_ramp(x,footer+2,w,37,0,RGB(0xecf0f3),RGB(0xd2dbe1));
    const char *note=b->low?"Save any open documents now.":
        ac&&!full&&!b->calibrated&&!b->full_us?"Unplug at full charge to set the gauge.":
        ac?"Readings update while running on battery.":
        !b->calibrated?"Voltage requires a calibrated sensor.":"Readings update about once a minute.";
    elide(x+12,footer+21,UI12,RGB(0x334959),w-166,note);
    button(PANEL_SETTINGS,x+w-142,footer+9,130,24,ui_copy("Power Settings..."),-1,0);
}
static void draw(void){
    const Status *b=&ui.status;
    int on_ac=b->ac==1;
    int full=!strcmp(b->power,"Full");
    Pixel ink=b->low?ROSE:SEA;
    char s[64];
    label(44,86,TITLE,INK,"Battery status");
    right(753,86,TITLE,ink,b->charge);
    label(44,115,REG,SLATE,b->battery_detail);
    roundbox(44,137,710,9,4,MIST);
    if(b->battery>=0){
        if(b->battery>0)roundbox(44,137,bound(710*b->battery/100,4,710),9,4,ink);
    }else for(int j=0;j<70;j++)fill(49+j*10,140,4,3,SLATE);
    label(44,172,BOLD,INK,"Power");
    label(431,172,BOLD,INK,"Sensor");
    fill(398,164,1,139,FAINT);
    field(44,202,"Source",on_ac?"AC adapter":b->ac==0?ui_copy("Battery"):ui_copy("Unknown"),INK);
    field(44,231,"Charge state",b->power[0]?b->power:ui_copy("Unknown"),INK);
    if(b->uv<=0&&b->ocv<=0&&b->est_uv>0&&b->est_mean_uv>0){
        estimated(s,sizeof s,b->est_uv);field(44,260,on_ac?"Before charging":"Voltage estimate",s,SEA);
        estimated(s,sizeof s,b->est_mean_uv);field(44,289,"Filtered estimate",s,SEA);
    }else{
        voltage(s,sizeof s,b->uv);field(44,260,"Battery voltage",s,b->uv>0?SEA:SLATE);
        voltage(s,sizeof s,b->ocv);field(44,289,"Average voltage",s,b->ocv>0?SEA:SLATE);
    }
    time_label(s,sizeof s,b->raw_us);
    field(431,202,on_ac?"Last rise time":"Rise time",s,b->raw_us?INK:SLATE);
    time_label(s,sizeof s,b->avg_us);field(431,231,"Filtered time",s,b->avg_us?INK:SLATE);
    snprintf(s,sizeof s,"%d",b->samples);field(431,260,"Samples",s,INK);
    field(431,289,"Calibration",b->calibrated?ui_copy("System"):b->full_us?"Full reference":
          full?"Ready to learn":"Pending",b->calibrated||b->full_us?SEA:SLATE);
    roundbox(31,311,738,78,10,LIGHT);
    const char *line1,*line2;
    if(b->low){
        line1="The low-battery signal is active.";
        line2="Connect power and save your work.";
    }else if(full){
        line1="The charger confirmed a full battery.";
        line2=b->calibrated?"Disconnect power to measure the battery voltage.":
               "Unplug power to record the full-charge reference automatically.";
    }else if(on_ac){
        line1="While charging, the battery sensor cannot measure voltage.";
        line2=b->calibrated||b->full_us?"The level will update when the Smartbook runs on battery.":
               "Wait for Full, then unplug power once to start the gauge.";
    }else if(b->source==BAT_ESTIMATE){
        line1="A tilde (~) marks a percentage estimated from the full-charge reference.";
        line2="Voltage appears only when the system has calibrated the sensor.";
    }else if(b->calibrated){
        line1="The system estimates charge from the battery voltage.";
        line2="The sensor normally takes a fresh sample each minute.";
    }else{
        line1="The sensor measures a time interval. It needs a reference to report charge.";
        line2=b->full_us?"Waiting for the first sample after disconnecting power.":
               "Charge until the status says Full, then disconnect the adapter.";
    }
    elide(48,336,SM,INK,695,line1);elide(48,363,SM,SLATE,695,line2);
    label(45,421,SM,SLATE,"WM8505 battery monitor");
    button(PANEL_SETTINGS,579,401,174,39,ui_copy("Settings"),I_LEFT,1);
}
int ui_energy(int event,int arg){
    if(event==DRAW){if(glass_mode)glass_energy();else draw();}
    if(event==KEY&&(arg==KEY_ESC||arg==KEY_BACKSPACE)){glass_settings_at(POWER_CONTROL);return 1;}
    return 0;
}
