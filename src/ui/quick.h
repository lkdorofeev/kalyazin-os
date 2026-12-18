/* System tray. Keep rows in the normal menu's focus ring. Only input
 * events talk to settings.c, drawing never opens hardware or files. */
enum { Q_LIGHT,Q_VOLUME,Q_MUTE,Q_WIFI,Q_FIRST,Q_SECOND,Q_THIRD,Q_MORE,
       Q_POWER,Q_COUNT,
       Q_LEFT=54,Q_SPAN=228,Q_WIDTH=308,Q_HEIGHT=216,Q_ROW=23 };
static int expanded,seen_light,seen_volume;
static int quick_open(void){return nav.open&&nav.index==QUICK_MENU;}
static Rect quick_item(int i){
    static const Rect area[Q_COUNT]={
        [Q_LIGHT]={40,51,261,32},[Q_VOLUME]={40,110,261,31},
        [Q_MUTE]={8,95,32,33},[Q_WIFI]={1,146,306,33},
        [Q_POWER]={1,179,306,33}
    };
    if((unsigned)i>=Q_COUNT)return (Rect){0};
    Rect r=area[i];
    if(i>=Q_FIRST&&i<=Q_MORE){
        if(!expanded)return (Rect){0};
        r=(Rect){1,179+Q_ROW*(i-Q_FIRST),306,Q_ROW};
    }else if(i>=Q_POWER&&expanded)r.y+=4*Q_ROW;
    r.x+=nav.l;r.y+=nav.top;return r;
}
static void quick_network_rows(void){
    const Scan *s=expanded?settings_nearby(0):NULL;
    for(int i=0;i<3;i++){
        nav.items[Q_FIRST+i].action=s&&i<s->n&&!s->a[i].unsupported&&
            !(ui.status.online&&s->connected==i+1)?DO_NET+i:0;
    }
    nav.items[Q_MORE].action=expanded?OPEN_CONTROL+WIFI_CONTROL:0;
    nav.high=Q_HEIGHT+(expanded?4*Q_ROW:0);
}
static void quick_toggle(void){
    invalidate((Rect){nav.l-10,nav.top-5,nav.wide+20,Q_HEIGHT+4*Q_ROW+18});
    expanded=!expanded;
    if(expanded)settings_nearby(1);
    nav.active=Q_WIFI;quick_network_rows();ui.nhit=0;
}
static void quick_entries(void){
    seen_light=settings_light();seen_volume=settings_volume();
    int audio=seen_volume>=0;
    entry(settings_light()<0?0:OPEN_CONTROL+DISPLAY_CONTROL,"Brightness",NULL);
    entry(audio?DO_MUTE:0,"Volume",NULL);
    entry(audio?DO_MUTE:0,"Mute",NULL);
    entry(DO_WIFI,"Wi-Fi",NULL);
    expanded=0;
    for(int i=Q_FIRST;i<=Q_MORE;i++)entry(0,"",NULL);
    entry(OPEN_APP+ENERGY,"Battery",NULL);
    nav.l=WIDTH-Q_WIDTH-7;nav.wide=Q_WIDTH;nav.top=GL_LINE;nav.high=Q_HEIGHT;
}
static void quick_damage(int i){
    if((unsigned)i>=Q_COUNT)return;
    Rect r=quick_item(i);
    if(!r.w)return;
    Rect bounds={nav.l+1,nav.top+4,Q_WIDTH-2,nav.high-8};
    invalidate(cut(bounds,(Rect){r.x-4,r.y-4,r.w+8,r.h+8}));
}
int glass_quick_levels(void){
    if(!quick_open())return 0;
    int changed=0;
    if(settings_light()!=seen_light){
        changed=1;
        seen_light=settings_light();invalidate((Rect){nav.l+1,nav.top+28,Q_WIDTH-2,57});
    }
    if(settings_volume()!=seen_volume){
        changed=1;
        if((seen_volume>0)!=(settings_volume()>0)){
            Rect t=nav.headings[QUICK_MENU];invalidate((Rect){t.x+29,0,26,GL_LINE});
        }
        seen_volume=settings_volume();invalidate((Rect){nav.l+1,nav.top+87,Q_WIDTH-2,57});
    }
    return changed;
}
void glass_quick_update(void){
    if(!quick_open())return;
    quick_network_rows();
    glass_quick_levels();
    invalidate((Rect){nav.l+1,nav.top+146,Q_WIDTH-2,nav.high-146-4});
}
void glass_quick_open(void){
    ui.keyboard=1;glass_menu_open(QUICK_MENU);
}
static int quick_slider(int i){return i==Q_LIGHT||i==Q_VOLUME;}
static int quick_change(int i,int by,int edge){
    if(!quick_open()||!quick_slider(i)||!nav.items[i].action)return 0;
    if(i==Q_LIGHT)settings_quick(SLIDER_LIGHT,edge?(edge<0?PANEL_DIM:PANEL_BRIGHT):settings_light()+by);
    else settings_quick(SLIDER_VOLUME,edge?(edge<0?0:100):settings_volume()+by*5);
    return 1;
}
int glass_quick_press(int id){
    int i=id-GL_ITEM;
    if(!quick_open()||!quick_slider(i)||!nav.items[i].action)return 0;
    int d=bound(ui.mx-nav.l-Q_LEFT,0,Q_SPAN);
    int value=(d*100+Q_SPAN/2)/Q_SPAN;
    if(i==Q_LIGHT)settings_quick(SLIDER_LIGHT,panel_step(value));
    else settings_quick(SLIDER_VOLUME,value);
    return 1;
}
static int quick_key(int code){
    if(!quick_open())return 0;
    int i=nav.active;
    if((i==Q_WIFI&&code==KEY_RIGHT&&!expanded)||
       (expanded&&(code==KEY_ESC||(code==KEY_LEFT&&i>=Q_WIFI&&i<=Q_MORE)))){
        quick_toggle();return 1;
    }
    if((i==Q_MUTE||i==Q_VOLUME)&&code==KEY_M){
        settings_quick(CONTROL_MUTE,0);return 1;
    }
    if(quick_slider(i)){
        if(code==KEY_LEFT||code==KEY_RIGHT)return quick_change(i,code==KEY_LEFT?-1:1,0);
        if(code==KEY_HOME||code==KEY_END)return quick_change(i,0,code==KEY_HOME?-1:1);
    }
    return 0;
}
static void quick_rule(int x,int y,int w){
    fill(x,y,w,1,RGB(0xb4bfc6));fill(x,y+1,w,1,WHITE);
}
static void quick_network_draw(void){
    const Scan *s=settings_nearby(0);
    for(int i=Q_FIRST;i<=Q_MORE;i++){
        Rect r=quick_item(i);
        if(r.y>=clip.y+clip.h||r.y+r.h<=clip.y)continue;
        int hot=i==nav.active&&nav.items[i].action;
        int mid=r.y+r.h/2;
        fill(r.x,r.y,r.w,r.h,(i&1)?RGB(0xf7fbfd):RGB(0xedf3f7));
        if(hot)glass_ramp(r.x,r.y,r.w,r.h,0,RGB(0x518daf),RGB(0x236082));
        if(i==Q_MORE){
            if(!hot)fill(r.x,r.y,r.w,1,RGB(0xbccbd4));
            label(r.x+49,mid,UI12_B,hot?WHITE:RGB(0x205778),ui_copy("Network settings..."));
        }else if(s&&i-Q_FIRST<s->n){
            const Network *n=&s->a[i-Q_FIRST];
            Pixel ink=hot?WHITE:n->unsupported?SLATE:INK;
            signal_meter(r.x+27,mid,n->db,1,hot);
            int current=ui.status.online&&s->connected==i-Q_FIRST+1;
            if(current){
                Pixel mark=hot?WHITE:RGB(0x147155);
                for(int k=0;k<2;k++){
                    line(r.x+4,mid+k,r.x+7,mid+3+k,mark);
                    line(r.x+7,mid+3+k,r.x+13,mid-4+k,mark);
                }
            }
            elide(r.x+49,mid,current?UI12_B:UI12,ink,165,n->name);
            right(r.x+r.w-16,mid,UI12,hot?WHITE:SLATE,n->unsupported?ui_copy("Unsupported"):n->locked?ui_copy("Secured"):ui_copy("Open"));
        }else if(i==Q_SECOND&&(!s||!s->n))center(r.x+r.w/2,mid,UI12,SLATE,settings_scan_status());
    }
}
static void quick_draw(void){
    int x=nav.l,y=nav.top,w=Q_WIDTH,h=nav.high;
    add(GL_ITEM+18,(Rect){x,y,w,h});
    for(int i=0;i<Q_COUNT;i++)if(quick_item(i).w)add(GL_ITEM+i,quick_item(i));
    if(!cut(clip,(Rect){x-10,y-6,w+20,h+19}).w||clip.y>y+h+12||clip.y+clip.h<y-6)return;
    shadow(x,y,w,h,6,4);
    roundbox(x-1,y-1,w+2,h+2,6,RGB(0x415663));
    glass_ramp(x,y,w,h,5,RGB(0xfafcfd),RGB(0xe0e6eb));
    glass_ramp(x,y,w,26,0,RGB(0x416979),RGB(0x1a4056));
    cut_nickel(x+1,y+28,w-2,115,0);
    polished_window(x+2,y+1,w-4,24);
    fill(x,y,w,1,RGB(0x85a1b2));fill(x,y+25,w,1,RGB(0x102f40));
    pane(x+1,y+1,w-2,10,0,WHITE,3);
    label(x+13,y+14,SB,RGB(0x0b2b39),ui_copy("Quick controls"));
    label(x+13,y+13,SB,WHITE,ui_copy("Quick controls"));
    right(x+w-14,y+13,UI12,RGB(0xdeedf5),"Alt + Down");
    int light=settings_light(),level=settings_volume();
    char b[64];
    glass_art(ART_SCREEN,x+24,y+54,28);
    label(x+50,y+42,UI12_B,INK,ui_copy("Display brightness"));
    if(light<0)strcpy(b,"Unavailable");else snprintf(b,sizeof b,ink_ru?"%d из 5":"%d of 5",light-PANEL_DIM+1);
    right(x+w-18,y+42,UI12,SLATE,b);
    glass_track(x+Q_LEFT,y+63,Q_SPAN,5,light-PANEL_DIM,nav.active==Q_LIGHT&&light>=0);
    quick_rule(x+11,y+85,w-22);
    int muted=level==0;
    glass_bevel(quick_item(Q_MUTE),muted,ui.down==GL_ITEM+Q_MUTE,level>=0,nav.active==Q_MUTE);
    glass_art(level>0?ART_AUDIO:ART_QUIET,x+24,y+111,24);
    label(x+50,y+100,UI12_B,INK,ui_copy("Volume"));
    if(level<0)strcpy(b,"Unavailable");
    else if(muted)strcpy(b,"Muted");
    else snprintf(b,sizeof b,"%d%%",level);
    right(x+w-18,y+100,UI12,SLATE,b);
    glass_track(x+Q_LEFT,y+123,Q_SPAN,101,level,nav.active==Q_VOLUME&&level>=0);
    quick_rule(x+1,y+144,w-2);
    if(expanded)quick_network_draw();
    for(int i=Q_WIFI;i<=Q_POWER;i+=Q_POWER-Q_WIFI){
        Rect r=quick_item(i);
        int hot=nav.active==i,cy=r.y+r.h/2;
        if(hot)glass_ramp(r.x,r.y,r.w,r.h,0,RGB(0x518daf),RGB(0x236082));
        if(i==Q_WIFI){
            signal_meter(x+24,cy,ui.status.signal,ui.status.online,hot);
            if(ui.status.online&&ui.status.signal>-110)
                snprintf(b,sizeof b,"Connected   %d dBm",ui.status.signal);
            else strcpy(b,ui.status.online?"Connected":"Choose a network...");
        }else{
            battery(x+12,cy);
            if(ui.status.battery>=0)snprintf(b,sizeof b,"%.24s   %.18s",ui.status.power,ui.status.charge);
            else snprintf(b,sizeof b,"%.34s",ui.status.charge);
        }
        label(x+50,cy,UI12_B,hot?WHITE:INK,nav.items[i].name);
        right(x+w-34,cy,UI12,hot?WHITE:SLATE,b);
        Pixel color=hot?WHITE:SLATE;
        if(i==Q_WIFI&&expanded){arrow_mark(x+w-18,cy,color);continue;}
        for(int j=0;j<2;j++){
            line(x+w-21+j,cy-4,x+w-17+j,cy,color);
            line(x+w-17+j,cy,x+w-21+j,cy+4,color);
        }
    }
    fill(x+5,y+h-2,w-10,1,WHITE);
}
