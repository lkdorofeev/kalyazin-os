/* Private drawing and interaction for the alternate preferences window.
 * It delegates hardware, validation and writes to the same settings code. */
enum {WIN_OVERVIEW=-1,WIN_PAGER=16,WIN_BG=528,WIN_EXIT=529,WIN_FIND_CLEAR=530};
static struct {
    int home,forward,idx,history[WIN_PAGER],position,total;
    int popup,choice,drop_x,drop_y,drop_w;
    char query[34];
} prefwin;
static const int ctrl_art[]={ART_GENERAL,ART_SCREEN,ART_SPEAKER,ART_KEYBOARD,ART_MOUSE,
    ART_WIFI,ART_POWER,ART_DRIVE,ART_LAPTOP};
static const char *const ctrl_name[]={"General","Displays","Sound","Keyboard","Mouse & Pad","Network","Energy Saver","Storage","System"};
static const char *const ctrl_keywords[]={
    "general date clock menu time zone appearance original kalyazin theme motion panel",
    "display brightness desktop wallpaper picture dock size magnification background drives",
    "sound speaker volume mute output audio", "keyboard repeat rate language typing keys shortcuts",
    "mouse pointer trackpad touchpad cursor speed scroll button sensitivity acceleration",
    "network wireless wi-fi internet ip connect scan wifi",
    "battery energy saver switch restart shut down dim sleep power",
    "storage drives files sd internal flash space usb disk","system processor about ram cpu memory uptime monitor kalyazin ramworks"
};
static const Pixel wintext=RGB(0x151619),wingray=RGB(0x55565b),winblue=RGB(0x2065bd);
static int win_page(void){return prefwin.history[prefwin.position];}
int glass_settings_page(void){return win_page();}
int glass_settings_can(int by){
    return prefwin.position+by>=0&&prefwin.position+by<prefwin.total;
}
static int win_x(void){Rect w=glass_window();return w.x+(w.w-600)/2;}
static int win_y(void){Rect w=glass_window();return w.y+60+(w.h-359)/2;}
/* Navigation and edits already invalidate the new pane. On a periodic
 * sample, only wake the rows whose displayed values actually changed. */
void settings_status(const Status *old){
    if(!glass_mode){settings_update();return;}
    int x=win_x(),y=win_y();
    const Status *s=&ui.status;
    switch(win_page()){
    case GENERAL:
        if(strcmp(s->clock,old->clock)||strcmp(s->day,old->day))
            invalidate((Rect){x+216,y+208,384,28});
        break;
    case POWER_CONTROL:
        if(s->ac!=old->ac||s->battery!=old->battery||s->low!=old->low||
           strcmp(s->charge,old->charge)||strcmp(s->battery_detail,old->battery_detail))
            invalidate((Rect){x+215,y+12,385,113});
        break;
    case WIFI_CONTROL:
        if(st.picked<0){
            if(s->online!=old->online)invalidate((Rect){x,y,600,219});
            else if(s->signal!=old->signal||strcmp(s->iface,old->iface)||strcmp(s->ip,old->ip))
                invalidate((Rect){x+149,y+10,320,28});
        }
        break;
    case ABOUT_CONTROL:{
        int cpu=st.cpu,bus=st.bus,prior_minutes=st.uptime/60;
        char kernel[sizeof st.kernel];memcpy(kernel,st.kernel,sizeof kernel);
        read_about();
        if(strcmp(st.kernel,kernel))invalidate((Rect){x+169,y+72,416,30});
        if(cpu!=st.cpu||bus!=st.bus||prior_minutes!=st.uptime/60||
           old->free_kb/1024!=s->free_kb/1024||old->total_kb/1024!=s->total_kb/1024)
            invalidate((Rect){x+216,y+126,384,90});
        break;
    }
    case STORAGE_CONTROL:{
        unsigned char prev[sizeof st.drive];memcpy(prev,st.drive,sizeof prev);
        read_drives();
        if(memcmp(prev,st.drive,sizeof prev))invalidate((Rect){x,y,600,214});
        break;
    }
    default:break;
    }
}
static void win_refresh(void){ui.nhit=0;invalidate(glass_window());}
void glass_settings_cancel(void){prefwin.popup=0;}
int glass_settings_modal(void){return prefwin.popup;}
static const char *win_title(int p){
    return p<0?"Control Panel":p==ABOUT_CONTROL?"System Information":p==MOUSE_CONTROL?"Mouse & Trackpad":ctrl_name[p];
}
const char *glass_preferences_title(void){return ui_copy(win_title(win_page()));}
static int win_matches(int k){
    const char *q=prefwin.query;
    return !*q||strcasestr(ctrl_name[k],q)||strcasestr(ctrl_keywords[k],q)||
           ((k==ABOUT_CONTROL||k==MOUSE_CONTROL)&&strcasestr(win_title(k),q));
}
static int win_start(int p){
    static const int first[]={
        CONTROL_OPTION+PREF_STYLE,SLIDER_LIGHT,SLIDER_VOLUME,CONTROL_OPTION+PREF_DELAY,
        CONTROL_OPTION+PREF_SPEED,WIFI_SCAN,BATTERY_VIEW,CONTROL_FILES,GL_ALL
    };
    if(p==KEY_CONTROL&&!st.repeat_ok)return CONTROL_OPTION+PREF_LANGUAGE;
    if(p==DISPLAY_CONTROL&&st.bright<0)return WALL_EDIT;
    if(p==SOUND_CONTROL&&st.volume<0)return GL_ALL;
    return p<0?GL_SECTION+prefwin.idx:first[p];
}
static void win_load(int page,int push,int keyboard){
    if(push&&win_page()!=page){
        if(prefwin.position==WIN_PAGER-1){
            memmove(prefwin.history,prefwin.history+1,sizeof(int)*(WIN_PAGER-1));prefwin.position--;
        }
        prefwin.history[++prefwin.position]=page;
        prefwin.total=prefwin.position+1;
    }
    prefwin.popup=0;prefwin.query[0]=0;
    exit_join();
    if(page>=0){
        prefwin.idx=st.page=page;
        settings_update();
    }
    ui.focus=win_start(page);ui.keyboard=keyboard;
    ui.down=ui.hover=0;win_refresh();
}
void glass_settings_enter(void){
    if(glass_restoring(SETTINGS)&&prefwin.total){
        char saved[sizeof prefwin.query];memcpy(saved,prefwin.query,sizeof saved);
        int page=win_page();win_load(page,0,1);
        if(page<0&&saved[0]){memcpy(prefwin.query,saved,sizeof saved);ui.focus=GL_SEARCH;}
        return;
    }
    memset(&prefwin,0,sizeof prefwin);prefwin.history[0]=WIN_OVERVIEW;prefwin.total=1;
    win_load(WIN_OVERVIEW,0,1);
}
void glass_see_all(void){win_load(WIN_OVERVIEW,1,1);}
void glass_settings_at(int page){
    if(ui.app!=SETTINGS)go(SETTINGS);
    if(ui.app!=SETTINGS)return;
    if(glass_mode)win_load(page,1,1);else settings_page(page);
}
static void win_move(int by){
    if(!glass_settings_can(by))return;
    prefwin.position+=by;win_load(win_page(),0,1);
}
static const char *base_value(int k,int value){
    static const char *const formats[]={"12-hour","24-hour"};
    static const char *const meter[]={"Minimal","CPU, RAM & FPS","Date","CPU, RAM & date"};
    static const char *const cursors[]={"White","Black","Yellow","Automatic"};
    static const char *const delay[]={"250 ms","500 ms","750 ms","1 second"};
    static const char *const rates[]={"10 / sec","15 / sec","20 / sec","30 / sec","40 / sec"};
    static const char *const speeds[]={"50%","75%","100%","125%","150%","175%","200%"};
    static const char *const idle_labels[]={"Never","1 minute","2 minutes","5 minutes","10 minutes","30 minutes"};
    static const char *const sizes[]={"Small","Medium","Large"};
    switch(k){
        case PREF_24H:return formats[value];
        case PREF_ZONE:return zone_name(value);
        case PREF_METERS:return meter[value];
        case PREF_STYLE:return value?"Original":"Kalyazin";
        case PREF_SPEED:return speeds[value];
        case PREF_CURSOR:return cursors[value];
        case PREF_DIM:return idle_labels[value];
        case PREF_DOCK_SIZE:return sizes[value];
        case PREF_LANGUAGE:return value?"Русский":"English";
        case PREF_DELAY:return delay[value];
        case PREF_RATE:return rates[value];
        case PREF_BUTTON:return value?"Right":"Left";
    }
    return value?"On":"Off";
}
static const char *win_value(int k,int value){return ui_copy(k==SLEEP_TIME?periods[value]:base_value(k,value));}
static int choice_count(int k){return k==SLEEP_TIME?NITEMS(periods):(int)desktop_max(k)+1;}
static int chosen_value(int k){return k==SLEEP_TIME?bound(power_time,0,NITEMS(periods)-1):ui.prefs.v[k];}
static void win_option(int x,int y,int k,int value){
    int id=CONTROL_OPTION+k;
    add(id,(Rect){x-3,y-15,210,30});
    glass_bevel((Rect){x,y-11,201,22},0,ui.down==id,1,over(id)&&ui.keyboard);
    glass_bevel((Rect){x+179,y-11,22,22},1,ui.down==id,1,0);
    for(int i=0;i<4;i++){
        fill(x+190-i,y-6+i,2*i+1,1,wintext);
        fill(x+190-i,y+5-i,2*i+1,1,wintext);
    }
    label(x+10,y,SM,wintext,win_value(k,value));
}
static void wpick(int row,int key,const char *name){
    int x=win_x(),y=win_y()+row;
    right(x+211,y,SM,wintext,ui_copy(name));
    win_option(x+222,y,key,ui.prefs.v[key]);
}
static void wcheck(int row,int k,const char *name){
    int x=win_x()+219,y=win_y()+row,id=CONTROL_OPTION+k;
    name=ui_copy(name);
    add(id,(Rect){x-4,y-13,bound(width(SM,name)+35,155,376),26});
    glass_check(x+9,y,ui.prefs.v[k],over(id)&&ui.keyboard,0);
    label(x+24,y,SM,wintext,ui_copy(name));
}
static void wcaption(int row,const char *name){
    center(win_x()+300,win_y()+row,UI12,wingray,ui_copy(name));
}
static void wsep(int row){
    int x=win_x(),y=win_y()+row;
    fill(x+5,y,590,1,RGB(0xbec0c3));fill(x+5,y+1,590,1,WHITE);
}
static void wfield(int row,const char *name,const char *value){
    int x=win_x(),y=win_y()+row;
    right(x+210,y,SM,wintext,ui_copy(name));
    elide(x+222,y,SB,wintext,372,value);
}
static void wtrack(int row,int id,int value,int steps,const char *name,const char *level,
                   const char *lo,const char *hi){
    int x=win_x(),y=win_y()+row;
    right(x+211,y,SM,wintext,ui_copy(name));
    if(value<0){label(x+231,y,SM,wingray,ui_copy("Unavailable"));return;}
    add(id,(Rect){x+220,y-17,257,37});
    glass_track(x+232,y,232,steps,value,over(id));
    label(x+490,y,UI12,wingray,ui_copy(level));
    label(x+222,y+25,MICRO,wingray,ui_copy(lo));
    right(x+473,y+25,MICRO,wingray,ui_copy(hi));
}
static void win_toolbar(void){
    Rect f=glass_window();int x=f.x+12,y=f.y+23,r=f.x+f.w-1;
    glass_ramp(f.x+1,y,f.w-2,36,0,RGB(0xeff1f4),RGB(0xc8d1d7));
    fill(f.x+1,y+35,f.w-2,1,RGB(0x777777));
    int enabled[2]={prefwin.position>0,prefwin.position+1<prefwin.total};
    for(int j=0;j<2;j++){
        int id=GL_BACK+j*2,a=x+27*j,ok=enabled[j];
        if(ok)add(id,(Rect){a,y+5,27,25});
        glass_bevel((Rect){a,y+6,28,23},0,ui.down==id,ok,over(id)&&ui.keyboard);
        for(int k=0;k<=5;k++)fill(a+(j?16-k:11+k),y+17-k,1,k*2+1,ok?wintext:RGB(0x9b9b9b));
    }
    button(GL_ALL,x+67,y+5,86,25,ui_copy("All settings"),-1,0);
    int start=r-198;
    if(over(GL_SEARCH))roundbox(start-2,y+4,190,27,13,RGB(0x539cfc));
    roundbox(start,y+6,186,23,11,RGB(0x85878a));roundbox(start+1,y+7,184,21,10,WHITE);
    disc(start+13,y+16,5,wingray);disc(start+13,y+16,4,WHITE);
    line(start+16,y+19,start+20,y+23,wingray);line(start+17,y+19,start+21,y+23,wingray);
    add(GL_SEARCH,(Rect){start,y+5,186,25});
    if(prefwin.query[0]){
        elide(start+26,y+17,SM,wintext,135,prefwin.query);
        add(WIN_FIND_CLEAR,(Rect){start+163,y+6,23,23});
        disc(start+174,y+17,7,wingray);line(start+171,y+14,start+177,y+20,WHITE);line(start+171,y+20,start+177,y+14,WHITE);
    }else if(!over(GL_SEARCH))label(start+26,y+17,SM,RGB(0x838383),ui_copy("Search"));
    if(over(GL_SEARCH)&&ui.keyboard)fill(start+26+bound(width(SM,prefwin.query),0,132),y+10,1,15,wintext);
}
static void pref_grid(void){
    int x=win_x(),y=win_y();
    static const char *const groups[]={"Personal & Hardware","Internet & System"};
    for(int j=0;j<2;j++){
        int a=y+18+j*123;
        if(j)wsep(120);
        glass_label(x+6,a,UI12_B,groups[j]);
        for(int col=0;col<5;col++){
            int k=col+5*j;if(k==PANE_COUNT)break;
            int id=GL_SECTION+k,cx=x+58+col*121,cy=a+42;
            int yes=win_matches(k),hot=over(id);
            if(yes)add(id,(Rect){cx-53,cy-29,106,83});
            if(hot&&yes){
                if(ui.keyboard)roundbox(cx-33,cy-30,66,62,9,RGB(0x78b5fa));
                roundbox(cx-31,cy-28,62,58,7,ui.down==id?RGB(0xa9b3c4):RGB(0xd1ddea));
            }
            glass_fade(ctrl_art[k],cx,cy,54,yes?32:8,0);
            center(cx,cy+39,SM,yes?wintext:RGB(0xa3a5a8),ui_copy(ctrl_name[k]));
        }
    }
    wsep(248);
    if(prefwin.query[0]){
        int matches=0;for(int i=0;i<PANE_COUNT;i++)matches+=win_matches(i);
        wcaption(272,matches?ui_copy("Press Enter to open the first matching pane."):ui_copy("No matching preferences."));
    }else{
        label(x+6,y+272,UI12,wingray,ui_copy("1-9   Select pane"));
        right(x+593,y+272,UI12,wingray,ui_copy("Arrow keys   Move       Enter   Open"));
    }
}
static void pref_general(void){
    int x=win_x(),y=win_y();
    wpick(28,PREF_STYLE,"Appearance");
    wpick(62,PREF_METERS,"Top panel");
    wcheck(99,PREF_REDUCE,"Reduce motion");
    wsep(126);
    wpick(155,PREF_24H,"Clock");
    wpick(190,PREF_ZONE,"Time zone");
    char b[100];
    snprintf(b,sizeof b,"%s    %s",ui.status.day,ui.status.clock);wfield(222,ui_copy("Local time"),b);
    wsep(246);
    button(CONTROL_HELP,x+5,y+257,127,27,ui_copy("Keyboard Help"),-1,0);
    right(x+594,y+270,UI12,wingray,ui_copy("Ctrl+Alt+T   Switch appearance"));
}
static void pref_display(void){
    int x=win_x(),y=win_y();
    char b[25];snprintf(b,sizeof b,ink_ru?"%d из 5":"%d of 5",st.bright-PANEL_DIM+1);
    wtrack(24,SLIDER_LIGHT,st.bright-PANEL_DIM,5,"Brightness",b,"Dim","Bright");
    wsep(67);
    if(ui.back){
        int l=x+25,top=y+84;
        fill(l-2,top-2,164,100,RGB(0x878888));
        for(int j=0;j<96;j++)for(int i=0;i<160;i++)dot(l+i,top+j,ui.back[(5*j+2)*800+5*i+2]);
    }
    label(x+222,y+96,SB,wintext,ui_copy("Kalyazin RT-64"));
    label(x+222,y+120,SM,wingray,artwork_revision()==3?ui_copy("Reflected light   /   Rev 3"):ui_copy("Winter light   /   Rev 2"));
    button(WALL_EDIT,x+221,y+143,204,29,ui_copy("Change Background..."),-1,0);
    wsep(194);wpick(218,PREF_DOCK_SIZE,"Dock size");
    if(ui.display.bpp==32||ui.preview){
        add(COLOR_MODE,(Rect){x+17,y+235,192,28});
        glass_check(x+29,y+249,panel_steady(&ui.display),over(COLOR_MODE)&&ui.keyboard,0);
        label(x+44,y+249,SM,wintext,KL("Steady colors","Стабильные цвета"));
    }
    wcheck(246,PREF_MAGNIFY,"Magnify icons in the Dock");
    wcheck(274,PREF_DRIVES,ui.drive==DRIVE_SD?"Show drives on the desktop":"Show internal storage on the desktop");
}
static void pref_sound(void){
    char b[25];snprintf(b,sizeof b,"%d%%",st.volume);
    int x=win_x(),y=win_y();
    glass_art(ART_SPEAKER,x+301,y+48,68);
    center(x+300,y+97,SB,wintext,ui_copy("Built-in Audio"));
    wsep(127);wtrack(160,SLIDER_VOLUME,st.volume,101,"Output volume",b,"Low","High");
    if(st.volume>=0)add(CONTROL_MUTE,(Rect){x+216,y+193,110,28});
    glass_check(x+228,y+207,st.volume==0,over(CONTROL_MUTE),0);label(x+243,y+207,SM,wintext,ui_copy("Mute"));
    wsep(230);wcaption(260,ui_copy("Use the volume keys to adjust sound while working on the desktop."));
}
static void pref_keyboard(void){
    int x=win_x(),y=win_y();
    wtrack(33,CONTROL_OPTION+PREF_DELAY,st.repeat_ok?ui.prefs.v[PREF_DELAY]:-1,4,"Delay until repeat",
       win_value(PREF_DELAY,ui.prefs.v[PREF_DELAY]),"Short","Long");
    wtrack(103,CONTROL_OPTION+PREF_RATE,st.repeat_ok?ui.prefs.v[PREF_RATE]:-1,5,"Key repeat",
       win_value(PREF_RATE,ui.prefs.v[PREF_RATE]),"Slow","Fast");
    wsep(155);wpick(184,PREF_LANGUAGE,"System language");
    wcaption(217,ui_copy("Ctrl+Alt+Space   System language     Ctrl+Space   Typing layout"));
    wsep(240);
    button(CONTROL_HELP,x+387,y+251,209,31,ui_copy("Keyboard Shortcuts..."),-1,0);
}
static void pref_mouse(void){
    int x=win_x(),y=win_y();
    wtrack(29,CONTROL_OPTION+PREF_SPEED,ui.prefs.v[PREF_SPEED],7,"Tracking speed",
       win_value(PREF_SPEED,ui.prefs.v[PREF_SPEED]),"Slow","Fast");
    wcheck(85,PREF_ACCEL,"Accelerate the pointer");
    wcheck(116,PREF_WHEEL,"Reverse scroll direction");
    wsep(141);
    int id=CONTROL_OPTION+PREF_BUTTON;
    right(x+211,y+169,SM,wintext,ui_copy("Primary button"));
    add(id,(Rect){x+218,y+155,209,28});
    for(int j=0;j<2;j++){
        int a=x+229+j*97,v=ui.prefs.v[PREF_BUTTON]==j;
        glass_check(a,y+169,v,over(id)&&v,1);
        label(a+15,y+169,SM,wintext,j?ui_copy("Right"):ui_copy("Left"));
    }
    wpick(204,PREF_CURSOR,"Pointer color");
    wsep(235);
    wcaption(259,ui_copy("Speed and acceleration apply to the trackpad and USB mice."));
}
static void pref_energy(void){
    Status *s=&ui.status;
    int x=win_x(),y=win_y();
    glass_art(ART_POWER,x+70,y+64,72);
    wfield(28,ui_copy("Power source"),s->ac==1?ui_copy("Power adapter"):s->ac==0?ui_copy("Battery"):ui_copy("Unknown"));
    char state[60];
    if(s->battery<0&&!s->low)
        snprintf(state,sizeof state,"%s   /   Level unknown",s->ac==0?"On battery":s->charge);
    else snprintf(state,sizeof state,"%s",s->charge);
    wfield(59,ui_copy("Battery"),state);
    int l=x+222,w=334;
    roundbox(l,y+80,w,11,5,RGB(0x8d9095));glass_ramp(l+1,y+81,w-2,9,4,RGB(0xb0b3b7),WHITE);
    if(s->battery>0)glass_ramp(l+1,y+81,bound(s->battery*(w-2)/100,4,w-2),9,4,
        s->low?RGB(0xeb5951):RGB(0x2678ce),s->low?RGB(0xffc6a5):RGB(0x87daff));
    if(s->battery<0)for(int i=7;i<w-3;i+=12)line(l+i,y+82,l+i-4,y+88,RGB(0x838889));
    elide(x+222,y+110,UI12,wingray,376,s->battery_detail);
    button(BATTERY_VIEW,x+222,y+128,168,27,ui_copy("Battery Details..."),-1,0);
    wsep(164);wpick(185,PREF_DIM,"Dim desktop after");
    if(power_time>=0){
        right(x+211,y+218,SM,wintext,ui_copy("Sleep on battery"));
        win_option(x+222,y+218,SLEEP_TIME,power_time);
    }else wcaption(222,ui_copy("Dimming uses the lowest visible level. Press a key to restore brightness."));
    if(sleep_available())button(CONTROL_SLEEP,x+167,y+252,120,28,ui_copy("Sleep"),-1,0);
    wsep(241);
    button(CONFIRM_RESTART,x+299,y+252,135,28,ui_copy("Restart..."),-1,0);
    button(CONFIRM_OFF,x+452,y+252,144,28,ui_copy("Shut Down..."),-1,0);
}
static void pref_storage(void){
    int x=win_x(),y=win_y();
    for(int i=0;i<3;i++){
        int yy=y+38+i*69;
        uint64_t size=st.drive[i].size,avail=st.drive[i].avail;
        if(!size){
            if(i<2){label(x+22,yy,SB,wintext,i?ui_copy("USB drives"):home_drive_name(ui.drive));label(x+174,yy,SM,wingray,i?ui_copy("No drives mounted"):ui_copy("Unavailable"));}
            continue;
        }
        if(avail>size)avail=size;
        glass_art(ART_DRIVE,x+37,yy,51);
        label(x+76,yy-10,SB,wintext,st.drive[i].name);
        char a[32],b[32],s[88];space_value(a,sizeof a,avail);space_value(b,sizeof b,size);
        snprintf(s,sizeof s,"%s available of %s",a,b);
        right(x+560,yy-10,SM,wingray,s);
        roundbox(x+76,yy+6,484,13,3,RGB(0x868b8f));
        glass_ramp(x+77,yy+7,482,11,2,RGB(0xd4d4d4),RGB(0xf9f9f9));
        if(avail!=size)glass_ramp(x+77,yy+7,bound((int)((size-avail)*482/size),2,482),11,2,RGB(0x3884e4),RGB(0x8acdfe));
    }
    wsep(216);
    button(CONTROL_FILES,x+267,y+241,158,30,ui_copy("Show Files"),-1,0);
    button(CONTROL_DISKS,x+437,y+241,148,30,ui_copy("Open Disks..."),-1,0);
}
static void pref_about(void){
    char t[84];int x=win_x(),y=win_y();
    glass_art(ART_LAPTOP,x+77,y+67,88);
    label(x+175,y+32,TITLE,wintext,ui_copy("Kalyazin OS"));
    label(x+184+width(TITLE,ui_copy("Kalyazin OS")),y+34,SM,wingray,ui_copy("by Ramworks"));
    label(x+175,y+63,SM,wingray,"Sylvania Smartbook    WM8505");
    snprintf(t,sizeof t,"Linux %.62s",st.kernel);
    elide(x+175,y+87,UI12,wingray,394,t);
    wsep(114);
    if(st.cpu)snprintf(t,sizeof t,"%d MHz ARM926EJ-S    /    %d MHz bus",st.cpu,st.bus);else strcpy(t,"ARM926EJ-S");
    wfield(141,ui_copy("Processor"),t);
    snprintf(t,sizeof t,"%d MiB available of %d MiB",ui.status.free_kb/1024,ui.status.total_kb/1024);
    wfield(171,ui_copy("Memory"),t);
    snprintf(t,sizeof t,"%d h  %d min",st.uptime/3600,st.uptime/60%60);wfield(201,ui_copy("Time since startup"),t);
    wfield(231,ui_copy("Display"),"800 x 480");
}
static void pref_wireless(void){
    int x=win_x(),y=win_y();
    char b[80];Status *s=&ui.status;
    if(st.picked>=0){
        Network *n=st.results.a+st.picked;
        glass_art(ART_WIFI,x+61,y+53,60);
        label(x+112,y+38,BOLD,wintext,ui_copy("Join a Wi-Fi network"));
        elide(x+112,y+69,SM,wingray,451,n->name);
        if(n->saved&&!st.replace_key){
            label(x+112,y+126,SM,wintext,ui_copy("Use saved password"));
            button(WIFI_REVEAL,x+112,y+151,214,28,ui_copy("Change Password..."),-1,0);
        }else if(n->locked){
            right(x+175,y+129,SM,wintext,ui_copy("Password"));
            int on=over(WIFI_KEY)||!ui.keyboard;
            if(on)roundbox(x+188,y+115,326,29,4,RGB(0x73b5f6));
            fill(x+190,y+117,322,25,RGB(0x898989));fill(x+191,y+118,320,23,WHITE);
            add(WIFI_KEY,(Rect){x+190,y+117,322,25});
            int len=(int)strlen(st.key);
            if(st.reveal)strcpy(b,st.key);else{memset(b,'*',len);b[len]=0;}
            const char *visible=b;while(width(SM,visible)>300)visible++;
            label(x+197,y+129,SM,wintext,visible);
            if(on)fill(x+198+width(SM,visible),y+121,1,16,BLACK);
            wipe(b,sizeof b);
            add(WIFI_REVEAL,(Rect){x+187,y+154,176,28});
            glass_check(x+198,y+168,st.reveal,over(WIFI_REVEAL),0);label(x+214,y+168,SM,wintext,ui_copy("Show password"));
        }else wcaption(132,ui_copy("This network is open and does not require a password."));
        wsep(219);
        button(WIFI_EXIT,x+342,y+239,113,28,ui_copy("Cancel"),-1,0);
        button(WIFI_CONNECT,x+469,y+239,112,28,ui_copy("Join"),-1,1);return;
    }
    disc(x+15,y+24,5,s->online?RGB(0x4ab12e):RGB(0xd69327));
    label(x+28,y+24,SB,wintext,s->online?ui_copy("Connected"):ui_copy("Offline"));
    if(s->online&&s->signal>-110)snprintf(b,sizeof b,"%s    %s    %d dBm",s->iface,s->ip,s->signal);
    else snprintf(b,sizeof b,"%s    %s",s->iface,s->ip);
    elide(x+153,y+24,SM,wingray,310,b);
    button(st.task.pid?0:WIFI_SCAN,x+480,y+9,113,29,st.task.pid?ui_copy("Busy"):ui_copy("Scan"),-1,1);
    fill(x+7,y+55,586,154,RGB(0x888c90));fill(x+8,y+56,584,152,WHITE);
    glass_ramp(x+8,y+56,584,23,0,WHITE,RGB(0xdedede));
    label(x+20,y+67,UI12,wintext,ui_copy("Network"));
    label(x+366,y+67,UI12,wintext,ui_copy("Security"));label(x+505,y+67,UI12,wintext,ui_copy("Signal"));
    for(int j=0;j<4&&!st.task.pid&&j+st.first<st.results.n;j++){
        int yy=y+80+32*j,id=WIFI_ITEM+j;
        Network *n=st.results.a+j+st.first;
        add(id,(Rect){x+8,yy,584,32});
        if(over(id))glass_ramp(x+8,yy,584,32,0,RGB(0x629cf3),RGB(0x2b6fd0));
        else if(j&1)fill(x+8,yy,584,32,RGB(0xf1f6fb));
        Pixel c=over(id)?WHITE:wintext;
        int current=s->online&&st.results.connected==j+st.first+1;
        if(current){
            Pixel ink=over(id)?WHITE:RGB(0x146747);
            for(int k=0;k<2;k++){
                line(x+16,yy+16+k,x+20,yy+20+k,ink);
                line(x+20,yy+20+k,x+28,yy+11+k,ink);
            }
        }
        elide(x+35,yy+16,current?SB:SM,c,318,n->name);
        label(x+366,yy+16,SM,c,n->unsupported?ui_copy("Unsupported"):n->saved?ui_copy("Saved"):n->locked?ui_copy("Secured"):ui_copy("Open"));
        snprintf(b,sizeof b,"%d dBm",n->db);label(x+505,yy+16,SM,c,b);
    }
    if(!st.results.n||st.task.pid)center(x+300,y+142,SM,wingray,st.task.pid?ui_copy("Please wait..."):ui_copy("Press S or click Scan to find nearby networks."));
    if(st.results.n>4&&!st.task.pid){
        button(st.first?WIFI_PREV:0,x+7,y+219,104,28,ui_copy("Previous"),-1,0);
        button(st.first+4<st.results.n?WIFI_NEXT:0,x+119,y+219,104,28,ui_copy("Next"),-1,0);
    }
    if(st.info[0])elide(x+9,y+268,UI12,wingray,580,st.info);
}
static void win_pop_close(void){
    prefwin.popup=0;ui.keyboard=1;ui.nhit=0;redraw();
}
static void win_pop_apply(int k,int value){
    win_pop_close();
    if(k==SLEEP_TIME){sleep_set(value);return;}
    if(preferences_set(k,value)>0&&k==PREF_STYLE)go(SETTINGS);
}
static void win_pop_open(int id){
    int k=id-CONTROL_OPTION;
    for(int i=0;i<ui.nhit;i++)if(ui.hit[i].id==id){
        Rect t=ui.hit[i].r;
        int v=chosen_value(k),count=choice_count(k);
        prefwin.popup=id;prefwin.choice=v;
        prefwin.drop_x=t.x-8;prefwin.drop_w=t.w+8;
        prefwin.drop_y=bound(t.y+1-v*21,31,HEIGHT-19-21*count);
        ui.nhit=0;redraw();return;
    }
}
void glass_settings_popup(void){
    int id=prefwin.popup;
    if(!id)return;
    int k=id-CONTROL_OPTION,n=choice_count(k);
    int x=prefwin.drop_x,y=prefwin.drop_y,w=prefwin.drop_w,h=8+21*n;
    ui.nhit=0;add(WIN_BG,(Rect){0,0,800,480});
    shadow(x,y+3,w,h,5,4);
    roundbox(x-1,y-1,w+2,h+2,5,RGB(0x898b91));roundbox(x,y,w,h,5,WHITE);
    for(int i=0;i<n;i++){
        int yy=y+4+i*21,hot=ui.keyboard?prefwin.choice==i:ui.hover==GL_POPUP+i;
        add(GL_POPUP+i,(Rect){x,yy,w,21});
        Pixel c=hot?WHITE:wintext;
        if(hot)glass_ramp(x,yy,w,21,0,RGB(0x519cff),RGB(0x1760c8));
        if(chosen_value(k)==i){line(x+8,yy+10,x+11,yy+13,c);line(x+11,yy+13,x+17,yy+5,c);}
        label(x+23,yy+10,SM,c,win_value(k,i));
    }
}
void glass_settings_draw(void){
    win_toolbar();
    switch(win_page()){
        case WIN_OVERVIEW:pref_grid();break;
        case GENERAL:pref_general();break;
        case DISPLAY_CONTROL:pref_display();break;
        case SOUND_CONTROL:pref_sound();break;
        case KEY_CONTROL:pref_keyboard();break;
        case MOUSE_CONTROL:pref_mouse();break;
        case WIFI_CONTROL:pref_wireless();break;
        case POWER_CONTROL:pref_energy();break;
        case STORAGE_CONTROL:pref_storage();break;
        case ABOUT_CONTROL:pref_about();break;
    }
}

static int win_slider(int id){
    return id==SLIDER_LIGHT||id==SLIDER_VOLUME||id==CONTROL_OPTION+PREF_DELAY||
        id==CONTROL_OPTION+PREF_RATE||id==CONTROL_OPTION+PREF_SPEED;
}
static int win_checkbox(int k){
    return k==PREF_REDUCE||k==PREF_MAGNIFY||k==PREF_DRIVES||k==PREF_ACCEL||
           k==PREF_WHEEL||k==PREF_BUTTON;
}
int glass_settings_drag(int id){
    if(!win_slider(id)||prefwin.popup)return 0;
    int d=bound(ui.mx-win_x()-232,0,232);
    if(id==SLIDER_LIGHT)adjust(id,PANEL_DIM+(d*4+116)/232);
    else if(id==SLIDER_VOLUME)adjust(id,(d*100+116)/232);
    else{int key=id-CONTROL_OPTION;preferences_set(key,(d*(int)desktop_max(key)+116)/232);}
    return 1;
}
static void win_choose(int page){
    if(page<0||page>=PANE_COUNT)return;
    win_load(page,1,ui.keyboard);
}
int glass_settings_press(int id){
    if(prefwin.popup){
        int k=prefwin.popup-CONTROL_OPTION;
        if(id>=GL_POPUP&&id<GL_POPUP+choice_count(k))win_pop_apply(k,id-GL_POPUP);
        else win_pop_close();
        return 1;
    }
    if(st.picked>=0){
        if(id==GL_ALL||id==GL_BACK){exit_join();win_refresh();return 1;}
        return 0;
    }
    if(id>=GL_SECTION&&id<GL_SECTION+PANE_COUNT){win_choose(id-GL_SECTION);return 1;}
    if(id==SLEEP_PICK&&power_time>=0){win_pop_open(id);return 1;}
    if(win_slider(id))return 1;
    if(id>=CONTROL_OPTION&&id<CONTROL_OPTION+PREF_COUNT){
        int k=id-CONTROL_OPTION;
        if(k==PREF_BUTTON&&!ui.keyboard)preferences_set(k,ui.mx>=win_x()+306);
        else if(win_checkbox(k))preferences_set(k,!ui.prefs.v[k]);
        else win_pop_open(id);
        return 1;
    }
    if(id==GL_SEARCH||id==WIN_FIND_CLEAR){
        if(id==WIN_FIND_CLEAR||win_page()>=0)win_load(WIN_OVERVIEW,1,1);
        if(id==GL_SEARCH)focus_control(GL_SEARCH);
        return 1;
    }
    if(id==GL_ALL){glass_see_all();return 1;}
    if(id==GL_BACK||id==GL_FORWARD){win_move(id==GL_BACK?-1:1);return 1;}
    return 0;
}
static int win_first_match(void){
    for(int k=0;k<PANE_COUNT;k++)if(win_matches(k))return k;
    return -1;
}
int glass_settings_key(int key){
    if(prefwin.popup){
        int k=prefwin.popup-CONTROL_OPTION,n=choice_count(k);
        if(key==KEY_ESC||key==KEY_TAB)win_pop_close();
        else if(key==KEY_ENTER||key==KEY_KPENTER||key==KEY_SPACE)win_pop_apply(k,prefwin.choice);
        else if(key==KEY_UP||key==KEY_DOWN||key==KEY_LEFT||key==KEY_RIGHT){
            int step=key==KEY_DOWN||key==KEY_RIGHT?1:-1;
            ui.keyboard=1;prefwin.choice=(prefwin.choice+n+step)%n;
            invalidate((Rect){prefwin.drop_x,prefwin.drop_y,prefwin.drop_w,n*21+8});
        }
        return 1;
    }
    if(st.picked>=0)return 0;
    int page=win_page();
    int ctrl=ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL];
    if(ui.keyboard&&ui.focus==GL_SEARCH&&!ctrl){
        int shift=ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT];
        int c=key_ascii(key,shift),len=strlen(prefwin.query),match=win_first_match();
        if(key==KEY_ESC){glass_see_all();return 1;}
        if(key==KEY_ENTER||key==KEY_KPENTER){if(match>=0)win_choose(match);return 1;}
        if(key==KEY_DOWN){
            if(match>=0){prefwin.idx=match;focus_control(GL_SECTION+match);}
            return 1;
        }
        if(key==KEY_BACKSPACE||c){
            if(key==KEY_BACKSPACE){if(len)prefwin.query[len-1]=0;}
            else if(len+1<(int)sizeof prefwin.query){prefwin.query[len]=(char)c;prefwin.query[len+1]=0;}
            win_refresh();return 1;
        }
    }
    if((ui.seat.down[KEY_LEFTALT]||ui.seat.down[KEY_RIGHTALT])&&(key==KEY_LEFT||key==KEY_RIGHT)){
        win_move(key==KEY_LEFT?-1:1);return 1;
    }
    if(key==KEY_ESC||key==KEY_BACKSPACE){
        if(page>=0||prefwin.query[0])glass_see_all();else glass_close(0);
        return 1;
    }
    if(key==KEY_F&& (ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL])){
        glass_see_all();focus_control(GL_SEARCH);return 1;
    }
    if(key>=KEY_1&&key<=KEY_9){win_load(key-KEY_1,1,1);return 1;}
    /* Type to search on the overview. Keep the pane shortcuts for scan,
     * battery and wallpaper out of the way of Sound, Battery and Wi-Fi. */
    if(page<0&&key_ascii(key,0)>32&&!ctrl){
        focus_control(GL_SEARCH);return glass_settings_key(key);
    }
    if(key==KEY_S){win_load(WIFI_CONTROL,1,1);search();return 1;}
    if(key==KEY_B){go(ENERGY);return 1;}
    if(key==KEY_W){st.back=DISPLAY_CONTROL;go(WALL);return 1;}
    if(!ui.keyboard&&(key==KEY_UP||key==KEY_DOWN||key==KEY_LEFT||key==KEY_RIGHT)){
        focus_control(win_start(page));return 1;
    }
    return 0;
}
int glass_settings_arrow(int key){
    if(st.picked>=0)return 0;
    int id=ui.focus;
    if(id>=GL_SECTION&&id<GL_SECTION+PANE_COUNT){
        int prev=id-GL_SECTION,i=prev;
        for(int t=0;t<PANE_COUNT;t++){
            i=(i+(key==KEY_RIGHT?1:key==KEY_LEFT?-1:key==KEY_UP?-5:5)+PANE_COUNT)%PANE_COUNT;
            if(win_matches(i))break;
        }
        if(key==KEY_UP&&prev<5){focus_control(GL_ALL);return 1;}
        if(key==KEY_DOWN&&prev>=5&&win_matches(prev-5))i=prev-5;
        prefwin.idx=i;focus_control(GL_SECTION+i);return 1;
    }
    if(id==GL_BACK||id==GL_ALL||id==GL_FORWARD||id==GL_SEARCH){
        if(key==KEY_DOWN){focus_control(win_start(win_page()));return 1;}
        return 0;
    }
    if(id==SLEEP_PICK&&power_time>=0&&(key==KEY_LEFT||key==KEY_RIGHT)){
        sleep_set(bound(power_time+(key==KEY_LEFT?-1:1),0,NITEMS(periods)-1));return 1;
    }
    if(id>=CONTROL_OPTION&&id<CONTROL_OPTION+PREF_COUNT&&(key==KEY_LEFT||key==KEY_RIGHT)){
        int k=id-CONTROL_OPTION;
        if(k==PREF_STYLE){win_pop_open(id);return 1;}
        if(win_checkbox(k))preferences_set(k,key==KEY_RIGHT);
        else edit_option(id,key==KEY_RIGHT?1:-1);
        return 1;
    }
    if(id==win_start(win_page())&&key==KEY_UP){focus_control(GL_ALL);return 1;}
    if(id>=WIFI_ITEM&&id<WIFI_ITEM+4&&((id==WIFI_ITEM&&key==KEY_UP&&st.first)||
       (id==WIFI_ITEM+3&&key==KEY_DOWN&&st.first+4<st.results.n)))return key_arrow(key);
    return 0;
}
