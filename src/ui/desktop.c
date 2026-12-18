#include "shell.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

Shell ui;
const char *const titles[]={"Kalyazin OS","Files","Notes","Mineclonia","Calculator","Settings","Apps","Quick guide","Search","System monitor","Battery","Wallpaper"};
static const Rect bounds={0,0,WIDTH,HEIGHT};
static const int baseX=112,baseY=395,dockSize=74;
static int app_event(int event,int value){
    switch(ui.app){
        case FILES:return ui_files(event,value);
        case NOTES:return ui_notes(event,value);
        case CALC:return ui_calc(event,value);
        case SETTINGS:return ui_settings(event,value);
        case PROGRAMS:return ui_programs(event,value);
        case GUIDE:return ui_guide(event,value);
        case FINDER:return ui_finder(event,value);
        case MONITOR:return ui_monitor(event,value);
        case ENERGY:return ui_energy(event,value);
        case WALL:return ui_wall(event,value);
        default:return 0;
    }
}
void invalidate(Rect a){
    if(ui.full)return;
    a=cut(a,bounds);if(!a.w||!a.h)return;
    for(int i=0;i<ui.count;i++){
        Rect r=ui.dirty[i];
        if(a.x>r.x+r.w+2||r.x>a.x+a.w+2||a.y>r.y+r.h+2||r.y>a.y+a.h+2)continue;
        int x=a.x<r.x?a.x:r.x,y=a.y<r.y?a.y:r.y;
        int w=(a.x+a.w>r.x+r.w?a.x+a.w:r.x+r.w)-x;
        int h=(a.y+a.h>r.y+r.h?a.y+a.h:r.y+r.h)-y;
        if(w*h<2*(r.w*r.h+a.w*a.h)){ui.dirty[i]=(Rect){x,y,w,h};return;}
    }
    if(ui.count>=NITEMS(ui.dirty)){ui.full=1;return;}
    ui.dirty[ui.count++]=a;
}
void redraw(void){ui.full=1;}
static int status_notice(void){return !glass_mode&&!ui.tasks&&(ui.app==NOTES||ui.app==CALC);}
static Rect notice_area(void){
    if(ui.tasks)return (Rect){110,353,580,70};
    if(glass_mode)return (Rect){105,313,590,107};
    if(ui.app==NOTES)return (Rect){207,450,593,30};
    if(ui.app==CALC)return (Rect){0,446,800,34};
    return (Rect){110,317,580,101};
}
void notify(const char *text){
    snprintf(ui.toast,sizeof ui.toast,"%s",text);
    ui.toast_until=ui.now+2200;
    invalidate(notice_area());
}
static int pending_work(void){
    if(!task_count())return 0;
    ui.confirm=NONE;
    if(!ui.tasks)tasks_open(0);
    notify("Close open apps before shutting down");
    redraw();return 1;
}
void question(enum Confirm task,const char *detail){
    if((task==OFF||task==REBOOT)&&pending_work())return;
    ui.before_confirm=ui.keyboard?ui.focus:0;
    ui.confirm=task;
    snprintf(ui.prompt,sizeof ui.prompt,"%s",detail);
    ui.hover=ui.down=ui.nhit=0;ui.focus=CANCEL;ui.keyboard=1;
    ui.toast[0]=0;
    redraw();
}
/* Mouse motion alone changes neither the paper nor the generic glass
 * buttons. Keep press, release, keyboard focus and drag damage separate. */
static unsigned char no_hover[NITEMS(ui.hit)];
void add(int id,Rect r){
    if(ui.nhit<NITEMS(ui.hit)){
        no_hover[ui.nhit]=id==NOTE_TEXT;
        ui.hit[ui.nhit++]=(Hit){r,id};
    }
}
static Hit *find(int id){
    for(int i=ui.nhit-1;i>=0;i--)if(ui.hit[i].id==id)return ui.hit+i;
    return NULL;
}
static int hit_at(int x,int y){
    for(int i=ui.nhit-1;i>=0;i--)if(contains(ui.hit[i].r,x,y))return ui.hit[i].id;
    return 0;
}
void mark(int id){
    if(!id)return;
    if(glass_mode){
        /* Background hit targets have no hover visuals. Invalidating them
         * made a five-pixel gap between app icons damage the whole screen. */
        if(id==GL_OUTSIDE||id==GL_STAGE||id==GL_TITLE||id==GL_ITEM+19||glass_menu_mark(id))return;
        glass_mark(id);
        if(id>=GL_DOCK&&id<GL_DOCK+GL_APPS)return;
    }
    Hit *p=find(id);if(!p)return;
    Rect r=p->r;
    invalidate((Rect){r.x-4,r.y-4,r.w+8,r.h+8});
}
int over(int id){return id&&(ui.keyboard?ui.focus:ui.hover)==id;}
void button(int id,int x,int y,int w,int h,const char *name,int glyph,int style){
    int hot=over(id),pressed=ui.down==id&&hot&&id;
    if(glass_mode){
        if(id&&ui.nhit<NITEMS(ui.hit)){
            add(id,(Rect){x,y,w,h});
            no_hover[ui.nhit-1]=1;
        }
        int bh=h<25?h:25,cy=y+h/2;
        glass_bevel((Rect){x,cy-bh/2,w,bh},style==1||style==3,pressed,!!id,hot&&ui.keyboard);
        int room=w-12-(glyph>=0&&*name?25:0);
        int face=width(SM,name)>room?UI12:SM;
        int left=x+(w-width(face,name)-(glyph>=0&&*name?25:0))/2;
        Pixel c=id?style==2?RGB(0x78252a):RGB(0x12151a):RGB(0x808187);
        if(glyph>=0)icon(*name?left+11:x+w/2,cy,glyph,c);
        if(name[0])label(left+(glyph>=0?25:0),cy,face,c,name);
        return;
    }
    Pixel bg=style==1?SEA:style==2?BLUSH:style==3?DARKAQUA:style==4?WHITE:MIST;
    Pixel fg=style==1||style==3?WHITE:style==2?ROSE:INK;
    if(!id){fg=RGB(0x82929a);bg=RGB(0xe7edee);}
    if(id)add(id,(Rect){x,y,w,h});
    if(hot)bg=blend(bg,style==1||style==3?AQUA:SEA,pressed?12:5);
    if(hot&&ui.keyboard)roundbox(x-2,y-2,w+4,h+4,6,ui.app==DESK?AQUA:SEA);
    roundbox(x,y,w,h,4,bg);
    if(hot&&ui.keyboard&&(style==1||style==3)){
        roundbox(x+1,y+1,w-2,h-2,4,WHITE);
        roundbox(x+2,y+2,w-4,h-4,3,bg);
    }
    int mid=y+h/2+(pressed?1:0),tw=width(SB,name),left=x+(w-tw-(glyph>=0&&*name?29:0))/2;
    if(glyph>=0)icon(*name?left+12:x+w/2,mid,glyph,fg);
    if(*name)label(left+(glyph>=0?29:0),mid,SB,fg,name);
}
static void signal_icon(int x,int y,int v){
    for(int i=0;i<4;i++){
        int h=4+i*4;roundbox(x+i*5,y+8-h,4,h,2,i<v?AQUA:SLATE);
    }
}
static void battery_icon(int x,int y,int v,int ac){
    roundbox(x,y-7,25,14,4,COOL);roundbox(x+2,y-5,21,10,2,NAVY);
    roundbox(x+26,y-3,3,6,2,COOL);
    if(v>=0)roundbox(x+3,y-4,bound(v*19/100,1,19),8,2,v<15&&!ac?AMBER:AQUA);
    if(v<0&&ac!=1){
        for(int i=7;i<=17;i+=5)disc(x+i,y,1,ui.status.low?AMBER:COOL);
    }
    if(ac==1){
        Pixel bolt=v>=65?NAVY:AQUA;
        for(int k=0;k<=1;k++){
            line(x+14+k,y-5,x+10+k,y,bolt);line(x+10+k,y,x+15+k,y,bolt);line(x+15+k,y,x+11+k,y+5,bolt);
        }
    }
}
static void brand(int x,int y){
    for(int j=0;j<3;j++)for(int i=0;i<4;i++)fill(x+j*7+i*2,y+7-i*4,5,4,j==0?AQUA:j==1?SNOW:AMBER);
}
static void topbar(void){
    fill(0,0,800,38,NAVY);fill(0,38,800,1,SLATE);
    if(ui.app==DESK){
        brand(15,18);label(48,19,SB,WHITE,titles[0]);
        add(HOME,(Rect){4,1,139,36});
        add(APP_LIST,(Rect){145,2,72,34});
        if(over(APP_LIST))roundbox(145,4,72,30,7,DARKAQUA);
        for(int i=0;i<4;i++)roundbox(153+(i&1)*8,12+(i>>1)*8,6,6,2,i==3?AMBER:AQUA);
        label(175,19,SB,over(APP_LIST)?WHITE:COOL,ui_copy("Apps"));
        add(SEARCH,(Rect){220,2,37,34});
        if(over(SEARCH))roundbox(220,4,37,30,7,DARKAQUA);
        disc(236,17,7,SNOW);disc(236,17,5,over(SEARCH)?DARKAQUA:NAVY);
        for(int i=0;i<3;i++)line(240+i,22,245+i,27,SNOW);
        if(!task_count()){
            add(WORKLOG,(Rect){260,2,65,34});
            if(over(WORKLOG))roundbox(260,4,65,30,7,DARKAQUA);
            icon(275,19,I_RISE,AQUA);label(291,19,SB,COOL,ui_copy("Log"));
        }
    }else{
        add(HOME,(Rect){7,2,95,34});
        roundbox(7,3,95,32,5,over(HOME)?SEA:DARKAQUA);
        icon(25,19,I_HOME,WHITE);label(45,19,SB,WHITE,ui_copy("Home"));
        elide(119,19,BOLD,WHITE,task_count()?137:203,ui_copy(titles[ui.app]));
    }
    char str[48];
    if(task_count()){
        add(TASK_LIST,(Rect){258,2,67,34});
        roundbox(258,4,67,30,6,over(TASK_LIST)?SEA:DARKAQUA);
        snprintf(str,sizeof str,"Tasks %d",task_count());
        center(291,19,SB,WHITE,str);
    }
    add(SHELL_LANGUAGE,(Rect){449,2,43,34});
    roundbox(451,5,39,28,6,over(SHELL_LANGUAGE)?SEA:DARKAQUA);
    center(470,19,SB,WHITE,KL("EN","RU"));
    if(desktop_meters(&ui.prefs)){
        add(RESOURCES,(Rect){327,2,121,34});
        if(over(RESOURCES))roundbox(327,4,121,30,7,DARKAQUA);
        if(desktop_meters(&ui.prefs)==2)center(387,19,SB,COOL,ui.status.day);
        else{
            snprintf(str,sizeof str,"%d MiB",ui.status.free_kb/1024);right(386,19,SM,COOL,str);
            if(ui.status.fps10>0)snprintf(str,sizeof str,"%d fps",(ui.status.fps10+5)/10);
            else strcpy(str,KL("Idle","Покой"));
            right(443,19,SM,AQUA,str);
        }
        fill(494,11,1,16,SLATE);
    }
    if(over(STATUS))roundbox(504,3,243,32,8,DARKAQUA);
    signal_icon(510,19,ui.status.online?bound((ui.status.signal+101)/13,1,4):0);
    battery_icon(542,19,ui.status.battery,ui.status.ac);
    label(577,19,SB,ui.status.low?AMBER:COOL,ui.status.charge);
    right(746,19,SB,WHITE,ui.status.clock);
    add(STATUS,(Rect){500,1,250,37});
    add(POWER,(Rect){757,0,43,38});
    if(over(POWER))roundbox(758,3,38,32,9,DARKAQUA);
    icon(777,19,I_POWER,over(POWER)?AMBER:WHITE);
}
static const char *const dock_title[DOCK_COUNT]={"Files","Web","Notes","Write","Sheet","Calc","Mineclonia","Settings"};
void open_files(void){
    if(ui.preview||!access("/usr/bin/smartdesk",X_OK))catalog_open(4);
    else go(FILES);
}
void open_place(int which){
    if(glass_mode&&which==FILE_TRASH){open_trash();return;}
    if(which==FILE_INTERNAL){
        if(ui.drive!=DRIVE_SD)return;
        catalog_open(4);
        if(ui.program==5){
            /* The privileged mount is on demand, inside Files. Never
             * pass an old document path or a private mount point. */
            ui.document[0]=0;
            ui.program=OPEN_INTERNAL;
        }
        return;
    }
    if(which!=FILE_SD&&which!=FILE_USB&&which!=FILE_TRASH)return;
    if(ui.preview||!access("/usr/bin/smartdesk",X_OK)){
        catalog_open(4);
        if(ui.program!=5)return;
        if(which==FILE_TRASH){
            if(pathjoin(ui.document,sizeof ui.document,ui.home,".Trash")){
                ui.program=0;ui.document[0]=0;notify("Home folder path is too long");
            }
        }else strcpy(ui.document,which==FILE_USB?ui.media:ui.home);
        return;
    }
    go(FILES);
    if(ui.app!=FILES)return;
    ui_files(CLICK,which==FILE_USB?FILE_USB:FILE_SD);
    if(which==FILE_TRASH)ui_files(CLICK,FILE_TRASH);
}
static void dock_open(int i){
    switch(i){
        case 0:open_files();break;
        case 1:catalog_open(9);break;
        case 2:go(NOTES);break;
        case 3:catalog_open(2);break;
        case 4:catalog_open(3);break;
        case 5:go(CALC);break;
        case 6:go(GAME);break;
        case 7:go(SETTINGS);break;
    }
}
static void dock(void){
    int x=baseX-6,y=baseY,w=DOCK_COUNT*dockSize+12,h=73;
    shadow(x,y,w,h,15,2);
    roundbox(x,y,w,h,15,RGB(0x486776));
    gradient(x+1,y+1,w-2,h-2,14,RGB(0x203d4a),RGB(0x0b202b));
    for(int j=0;j<DOCK_COUNT;j++){
        int lx=baseX+dockSize*j,cx=lx+dockSize/2;
        int id=LAUNCH+1+j,dy=(ui.lift[j]+32768)>>16;
        add(id,(Rect){lx,baseY-5,dockSize,78});
        if(over(id)){
            roundbox(lx+2,y+3,dockSize-4,h-6,10,RGB(0x325360));
            roundbox(cx-11,y+h-4,22,2,1,AQUA);
        }
        dock_image(cx-22,y+6-dy,j);
        const int entries[]={4,9,-1,2,3,-1,-1,-1};
        if(entries[j]>=0&&task_current(entries[j]))roundbox(cx-9,y+h-4,18,2,1,AQUA);
        center(cx,y+58,SM,over(id)?AQUA:WHITE,dock_title[j]);
    }
}
void spring(void){
    if(glass_mode){glass_spring();return;}
    if(ui.app!=DESK||ui.confirm)return;
    for(int i=0;i<DOCK_COUNT;i++){
        int id=LAUNCH+1+i;
        int32_t goal=(over(id)?(ui.down==id?0:7):0)<<16;
        int32_t prev=ui.lift[i];
        if(prev==goal&&!ui.speed[i])continue;
        /* 16.16 damped spring sampled once per display interval. */
        if(ui.prefs.v[PREF_REDUCE]){ui.lift[i]=goal;ui.speed[i]=0;}
        else ui.speed[i]+=((goal-prev)>>2)-(ui.speed[i]>>1);
        ui.lift[i]+=ui.speed[i];
        if(abs(goal-ui.lift[i])<4096&&abs(ui.speed[i])<4096){ui.lift[i]=goal;ui.speed[i]=0;}
        if(((prev+32768)>>16)!=((ui.lift[i]+32768)>>16))
            invalidate((Rect){baseX+i*dockSize,baseY-13,dockSize,98});
    }
}
static void modal(void){
    static const char *const ask[]={"","Shut down?","Restart Smartbook?","Move to Trash?","Delete permanently?","Eject drive?"};
    static const char *const action[]={"","Shut down","Restart","Move to Trash","Delete","Eject"};
    ui.nhit=0;
    if(glass_mode){
        int power=ui.confirm==OFF||ui.confirm==REBOOT;
        int art=power?ART_POWER:ui.confirm==EJECT?ART_DRIVE:ART_TRASH;
        /* File and drive names must bypass the translation catalogue. */
        const char *detail=ui.prompt;
        if(ui.confirm==OFF)
            detail=KL("Save your work before shutting down.","Сохраните работу перед выключением.");
        if(ui.confirm==REBOOT&&ink_ru)
            detail=ui.drive==DRIVE_TRIAL?"Пробный режим будет завершён.":
                   ui.drive==DRIVE_NAND?"Сохраните работу перед перезагрузкой.":
                   "Компьютер загрузится с SD-карты.";
        pane(0,0,WIDTH,HEIGHT,0,RGB(0x122432),9);
        glass_sheet((Rect){184,168,432,144},1);
        glass_art(ART_DISH,200,180,20);
        glass_label(215,180,SB,power?ui_copy("Kalyazin OS"):ui_copy("Files"));
        glass_art(art,222,229,46);
        label(257,216,BOLD,RGB(0x17232c),ui_copy(ask[ui.confirm]));
        elide(257,239,SM,RGB(0x37424b),344,detail);
        fill(196,260,408,1,RGB(0xbdc5cc));fill(196,261,408,1,WHITE);
        button(CANCEL,375,274,90,25,ui_copy("Cancel"),-1,0);
        button(ACCEPT,475,274,127,25,ui_copy(action[ui.confirm]),-1,
               ui.confirm==REBOOT||ui.confirm==EJECT?1:2);
        return;
    }
    pane(0,0,WIDTH,HEIGHT,0,DEEP,14);shadow(184,146,432,188,24,3);
    roundbox(184,146,432,188,24,WHITE);
    center(400,184,HEAD,INK,ask[ui.confirm]);
    int x=(400-width(REG,ui.prompt)/2);
    elide(x<207?207:x,224,REG,SLATE,386,ui.prompt);
    button(CANCEL,210,264,178,46,ui_copy("Cancel"),-1,0);
    button(ACCEPT,401,264,187,46,action[ui.confirm],-1,
           ui.confirm==OFF||ui.confirm==ERASE||ui.confirm==TRASH?2:1);
}
/* Spatial navigation uses the same rectangles that handle the pointer.
 * Rebuild a row after a focus change, never paint into user documents. */
static void focus_on(int id){
    mark(ui.hover);mark(ui.focus);
    ui.keyboard=1;ui.focus=id;mark(id);
}
static int anchored(int id){
    Hit *h=find(id);
    return h&&(glass_mode?(id>=GL_TOP&&id<GL_ITEM):h->r.y<39);
}
static int allowed(int id){
    if(ui.app==SETTINGS&&find(WIFI_EXIT)){
        return id==WIFI_KEY||id==WIFI_REVEAL||id==WIFI_CONNECT||id==WIFI_EXIT;
    }
    if(glass_mode&&(id==GL_STAGE||id==GL_TITLE||id==GL_OUTSIDE))return 0;
    return id!=TASK_DISMISS;
}
static void focus_move(int direction){
    int n=ui.nhit;
    if(!n)return;
    int idx=-1;
    if(ui.keyboard)for(int i=0;i<n;i++)if(ui.hit[i].id==ui.focus)idx=i;
    if(idx<0&&direction<0)idx=0;
    for(int i=0;i<n;i++){
        idx=(idx+direction+n)%n;
        if(allowed(ui.hit[idx].id)){focus_on(ui.hit[idx].id);return;}
    }
}
static int first_control(void){
    if(glass_mode&&ui.app==DESK)return GL_DOCK;
    switch(ui.app){
        case DESK:return LAUNCH+1;
        case CALC:return CALC_KEY+4;
        case NOTES:return NOTE_TEXT;
        case PROGRAMS:
            for(int i=0;i<ui.nhit;i++){
                int id=ui.hit[i].id;
                if((id>=PROGRAM_ENTRY&&id<PROGRAM_ENTRY+CAT_COUNT)||(id>=GL_DIRECT&&id<GL_FILTER))return id;
            }
            return GL_FILTER;
        case GUIDE:return GUIDE_ITEM;
        case SETTINGS:
            if(find(WIFI_EXIT))return find(WIFI_KEY)?WIFI_KEY:WIFI_EXIT;
            if(ui.focus>=CONTROL_PANE&&ui.focus<CONTROL_PANE+PANE_COUNT)return ui.focus;
            break;
        default:break;
    }
    for(int i=0;i<ui.nhit;i++)if(ui.hit[i].r.y>=39&&allowed(ui.hit[i].id))return ui.hit[i].id;
    return HOME;
}
static void menu_bar(void){
    if(ui.confirm||ui.tasks||!allowed(HOME))return;
    if(glass_mode){ui.keyboard=1;glass_menu_open(0);return;}
    if(ui.keyboard&&anchored(ui.focus)){
        focus_on(find(ui.return_focus)?ui.return_focus:first_control());
    }else{
        ui.return_focus=ui.keyboard?ui.focus:0;
        focus_on(ui.app==DESK?APP_LIST:HOME);
    }
}
static int directional(int code,int alt){
    int horiz=code==KEY_LEFT||code==KEY_RIGHT;
    if(!horiz&&code!=KEY_UP&&code!=KEY_DOWN)return 0;
    int rev=code==KEY_UP||code==KEY_LEFT;
    if(alt&&code==KEY_UP){menu_bar();return 1;}
    if(ui.app==WALL&&(!ui.keyboard||!ui.focus))return 0;
    if(ui.app==NOTES&&alt&&horiz){
        focus_on(rev?(find(NOTE_ITEM)?NOTE_ITEM:NOTE_NEW):NOTE_TEXT);return 1;
    }
    Hit *from=ui.keyboard?find(ui.focus):NULL;
    if(glass_mode){
        if(from&&anchored(from->id)){glass_menu_open(from->id-GL_TOP);return 1;}
        if(from&&from->id>=GL_DOCK&&from->id<GL_DOCK+GL_APPS&&horiz)
            return glass_dock_focus(rev?-1:1);
    }
    if(!glass_mode&&from&&from->r.y<39){
        if(horiz){
            int i=(int)(from-ui.hit),n=ui.nhit;
            for(int j=1;j<n;j++){
                Hit *h=ui.hit+(i+(rev?-j:j)+n)%n;
                if(h->r.y<39){focus_on(h->id);break;}
            }
        }else menu_bar();
        return 1;
    }
    if(ui.app==DESK){
        if(glass_mode)return glass_dock_focus(rev?-1:1);
        int i=ui.focus-LAUNCH-1;
        focus_on(LAUNCH+1+(i<0||i>=DOCK_COUNT?(rev?DOCK_COUNT-1:0):
                    (i+(rev?-1:1)+DOCK_COUNT)%DOCK_COUNT));
        return 1;
    }
    if(ui.app==FINDER||ui.app==PROGRAMS||ui.app==GUIDE)return 0;
    if(ui.app==NOTES&&(!from||from->id==NOTE_TEXT))return 0;
    if(ui.app==FILES&&(!from||(from->id>=FILE_ITEM&&from->id<NOTE_NEW)))return 0;
    if(!from||!allowed(from->id)){focus_on(first_control());return 1;}
    if(ui.app==SETTINGS&&horiz&&(from->id==SLIDER_LIGHT||from->id==SLIDER_VOLUME))return 0;
    if(app_event(ARROW,code))return 1;
    Rect r=from->r;
    int best=INT_MAX,id=0;
    for(int i=0;i<ui.nhit;i++){
        Hit *next=ui.hit+i;Rect t=next->r;
        if(t.y<39||!allowed(next->id)||next->id==from->id)continue;
        int dx=2*(t.x-r.x)+t.w-r.w,dy=2*(t.y-r.y)+t.h-r.h;
        int along=(horiz?dx:dy)*(rev?-1:1);
        int cross=abs(horiz?dy:dx);
        int a=horiz?r.w+t.w:r.h+t.h,b=horiz?r.h+t.h:r.w+t.w;
        /* Disallow diagonal drift between adjacent rows in one list.
         * Prefer rectangles that overlap the current row or column. */
        if(along<a-4)continue;
        int gap=cross>b?cross-b:0;
        int score=(along-a)*2+cross+gap*6+(gap?160:0);
        if(score<best){id=next->id;best=score;}
    }
    if(id)focus_on(id);
    else if(code==KEY_UP&&allowed(HOME))menu_bar();
    return 1;
}
static void focus_border(Rect r,Pixel c){
    fill(r.x,r.y,r.w,2,c);fill(r.x,r.y+r.h-2,r.w,2,c);
    fill(r.x,r.y+2,2,r.h-4,c);fill(r.x+r.w-2,r.y+2,2,r.h-4,c);
}
static void keyboard_outline(void){
    if(!ui.keyboard||ui.tasks||!ui.focus)return;
    int id=ui.focus;Hit *h=find(id);
    if(!h)return;
    /* The dock already animates and labels the active icon. */
    if(id>LAUNCH&&id<=LAUNCH+DOCK_COUNT)return;
    if(glass_mode&&(id>=GL_TITLE||ui.app==CALC||ui.app==SETTINGS||ui.app==PROGRAMS||ui.app==FINDER||ui.app==GUIDE||glass_modal()))return;
    Rect r=h->r;
    if(r.y<39){fill(r.x+5,34,r.w-10,2,AQUA);return;}
    if(id==NOTE_TEXT||id==WIFI_KEY){fill(r.x,r.y,2,r.h,SEA);return;}
    if(id==SLIDER_LIGHT||id==SLIDER_VOLUME){
        fill(r.x+9,r.y+r.h-3,r.w-18,2,SEA);return;
    }
    if((!ui.confirm&&ui.app==PROGRAMS)||(id>=SEARCH_ROW&&id<SEARCH_ROW+SEARCH_COUNT)||
       (id>=NOTE_ITEM&&id<NOTE_ITEM+10)||(id>=GUIDE_ITEM&&id<GUIDE_ITEM+16)||
       (id>=CALC_HISTORY&&id<CALC_HISTORY+7)||(id>=WIFI_ITEM&&id<WIFI_ITEM+4)){
        fill(r.x+1,r.y+3,3,r.h-6,SEA);return;
    }
    if(ui.confirm)return;
    if((id>=CALC_KEY&&id<CALC_END)||id==BATTERY_VIEW||(id>=FILE_ITEM&&id<NOTE_NEW))
        focus_border(r,SEA);
}
static void scene(void){
    if(!glass_mode||ui.app!=PROGRAMS)glass_apps_detach();
    motion_scene();ui.nhit=0;
    if(glass_mode){
        if(ui.app==DESK)glass_background(1);
        else if(ui.app==PROGRAMS||ui.app==WALL)app_event(DRAW,0);
        else{
            glass_background(glass_can_zoom()&&glass_window().w!=WIDTH);
            glass_frame();
            Rect old=clip;
            if(!glass_can_zoom())clip=cut(old,(Rect){1,GL_LINE+24,798,HEIGHT-GL_LINE-25});
            app_event(DRAW,0);
            clip=old;
        }
        glass_bar();
        glass_overlay();
    }else{
        if(ui.app==DESK){
            if(clip.y+clip.h>39)for(int y=clip.y;y<clip.y+clip.h;y++)
                memcpy(canvas+y*WIDTH+clip.x,ui.back+y*WIDTH+clip.x,(size_t)clip.w*2);
            dock();
        }else{
            fill(0,39,800,441,WHITE);
            app_event(DRAW,0);
        }
        topbar();

    }
    if(ui.tasks)tasks_draw();
    if(ui.confirm)modal();
    keyboard_outline();
    if(ui.toast[0]&&!ui.confirm&&status_notice()){
        Rect r=notice_area();
        fill(r.x,r.y,r.w,r.h,MIST);fill(r.x,r.y,r.w,1,FAINT);
        elide(r.x+18,r.y+r.h/2,SB,DARKAQUA,r.w-32,ui.toast);
    }else if(ui.toast[0]&&!ui.confirm){
        int w=bound(width(SB,ui.toast)+44,100,552),x=400-w/2;
        int y=ui.tasks?362:329;
        shadow(x,y,w,41,8,3);roundbox(x,y,w,41,8,NAVY);
        elide(x+22,y+20,SB,WHITE,w-44,ui.toast);
    }
}
void present(void){
    int step=motion_step();
    if(step==1)return;
    if(motion_waiting()){
        /* A click can arrive in the report that moved the pointer.
         * Retire its previous position before replacing the source scene. */
        if(ui.need_cursor&&(ui.cursor_hidden||ui.presentX!=ui.mx||ui.presentY!=ui.my))
            panel_rect(&ui.display,canvas,(Rect){ui.presentX,ui.presentY,21,26});
        motion_target();clip=bounds;scene();motion_begin();
        if(motion_active())return;
    }
    if(ui.full){ui.count=1;ui.dirty[0]=bounds;}
    if(!ui.need_cursor&&!ui.count)return;
    /* Preserve the previous pointer on the LCD while computing all dirty
     * regions. Composite the new pointer once in RAM before sending any
     * screen updates, even for neighboring/overlapping pointer positions. */
    for(int i=0;i<ui.count;i++){
        clip=ui.dirty[i];
        if(!glass_mode||ui.full||!glass_menu_interior(clip))scene();
    }
    clip=bounds;
    if(step==2){
        /* The scene is already complete. Send it once with its pointer. */
        ui.full=ui.count=1;ui.dirty[0]=bounds;
    }
    Pixel save[26][21];
    Rect c=cut((Rect){ui.mx,ui.my,21,26},bounds);
    if(!ui.cursor_hidden){
        for(int j=0;j<c.h;j++)memcpy(save[j],canvas+(c.y+j)*WIDTH+c.x,c.w*2);
        draw_cursor(ui.mx,ui.my);
        if(ui.need_cursor&&!ui.full)panel_rect(&ui.display,canvas,c);
    }
    if(ui.need_cursor&&!ui.full)
        panel_rect(&ui.display,canvas,(Rect){ui.presentX,ui.presentY,21,26});
    if(step==3)motion_finish_close();
    else if(ui.full&&glass_mode&&(ui.app==DESK||ui.app==PROGRAMS))glass_screen();
    else for(int i=0;i<ui.count;i++)panel_rect(&ui.display,canvas,ui.dirty[i]);
    if(!ui.cursor_hidden)for(int j=0;j<c.h;j++)memcpy(canvas+(c.y+j)*WIDTH+c.x,save[j],c.w*2);
    ui.display.frames++;
    ui.presentX=ui.mx;ui.presentY=ui.my;
    ui.need_cursor=ui.count=ui.full=0;
}
void go(enum App app){
    if(ui.confirm)return;
    if(app_event(LEAVE,0)<0)return;
    if(glass_mode)glass_changing(ui.app,app);
    ui.keyboard=ui.hover=ui.down=ui.focus=ui.nhit=ui.return_focus=0;ui.toast[0]=0;
    if(app==DESK){memset(ui.lift,0,sizeof ui.lift);memset(ui.speed,0,sizeof ui.speed);}
    if(app==GAME){ui.game=1;return;}
    ui.app=app;
    app_event(BEGIN,0);redraw();
}
void dispatch(int id){
    if(ui.tasks){tasks_choose(id-TASK_ROW);return;}
    if(id==TASK_LIST){tasks_open(0);return;}
    if(ui.confirm){
        if(id==CANCEL){ui.confirm=NONE;ui.focus=ui.before_confirm;ui.keyboard=!!ui.focus;ui.nhit=0;redraw();return;}
        if(id!=ACCEPT)return;
        enum Confirm what=ui.confirm;
        ui.confirm=NONE;ui.focus=ui.keyboard=ui.nhit=0;redraw();
        if(what==OFF||what==REBOOT){
            if(pending_work())return;
            if(ui.preview||ui.diagnostic){notify("Power controls are disabled in preview");return;}
            if(app_event(LEAVE,0)<0){notify("Save your work before continuing");return;}
            char *argv[]={"sudo","-n",what==OFF?"/sbin/poweroff":"/sbin/reboot",NULL};
            if(run_command("/usr/bin/sudo",argv,0))notify("Power control is unavailable");
        }else app_event(CONFIRMED,what);
        return;
    }
    if(glass_mode&&glass_button(id))return;
    if(id==SHELL_LANGUAGE)preferences_set(PREF_LANGUAGE,!ink_ru);
    else if(id==HOME)go(DESK);
    else if(id==APP_LIST)go(PROGRAMS);
    else if(id==STATUS||id==PANEL_SETTINGS){
        int dest=id==STATUS?(ui.mx<540?WIFI_CONTROL:ui.mx<663?POWER_CONTROL:GENERAL):
            ui.app==ENERGY?POWER_CONTROL:ui.app==MONITOR?ABOUT_CONTROL:GENERAL;
        glass_settings_at(dest);
    }
    else if(id==WORKLOG||id==PANEL_LOG)ui.log=1;
    else if(id==BATTERY_VIEW)go(ENERGY);
    else if(id==RESOURCES)go(ui.app==MONITOR?DESK:MONITOR);
    else if(id==SEARCH)open_finder(0);
    else if(id==POWER)question(OFF,"Your work will be saved before shutdown.");
    else if(id>LAUNCH&&id<=LAUNCH+DOCK_COUNT)dock_open(id-LAUNCH-1);
    else app_event(CLICK,id);
}
static void hover_mark(int id){
    if(!id)return;
    if(!ui.down&&!ui.tasks){
        Hit *hit=find(id);
        if(hit&&no_hover[hit-ui.hit])return;
    }
    mark(id);
}
void pointer(int x,int y){
    ui.cursor_hidden=0;
    ui.mx=bound(x,0,WIDTH-1);ui.my=bound(y,0,HEIGHT-1);ui.need_cursor=1;
    int id=hit_at(ui.mx,ui.my);
    if(ui.keyboard){mark(ui.focus);ui.keyboard=0;}
    if(id!=ui.hover){hover_mark(ui.hover);ui.hover=id;hover_mark(id);}
    if(ui.tasks)tasks_pointer(id);
    else if(glass_mode&&!ui.confirm)glass_pointer(id);
    if((!glass_mode||ui.app!=SETTINGS)&&(ui.down==SLIDER_LIGHT||ui.down==SLIDER_VOLUME||ui.down==NOTE_TEXT))app_event(DRAG,ui.down);
}
void input(void *arg,unsigned type,unsigned code,int v){
    (void)arg;
    if(type==EV_KEY||type==EV_REL){ui.last_input=ui.now;settings_wake();}
    if(motion_active()&&((type==EV_KEY&&v)||(type==EV_REL&&v)||
       (type==EV_SYN&&code==SYN_DROPPED)))motion_stop();
    if(type==EV_SYN&&code==SYN_DROPPED){
        int was=ui.down;ui.down=0;
        if(was)mark(was);
        return;
    }
    if(type==EV_REL){
        if(code==REL_X||code==REL_Y){
            int n=desktop_delta(&ui.prefs,&ui.mouse,code,v);
            if(!n)return;
            pointer(ui.mx+(code==REL_X?n:0),ui.my+(code==REL_Y?n:0));
        }else if(code==REL_WHEEL&&!ui.confirm&&!ui.tasks){
            int steps=desktop_delta(&ui.prefs,&ui.mouse,code,v);
            if(!glass_mode||!glass_menu_active())app_event(WHEEL,steps);
            else glass_menu_wheel(steps);
        }
        return;
    }
    if(type!=EV_KEY||code>=KEY_CNT)return;
    ui.seat.down[code]=v!=0;
    code=desktop_button(&ui.prefs,code);
    if(code==BTN_RIGHT&&glass_mode&&!ui.tasks&&!ui.confirm){
        if(v==1&&!ui.down){
            if(glass_menu_active())glass_menu_key(KEY_ESC);
            if(!ui.nhit){Rect old=clip;clip=(Rect){0};scene();clip=old;}
            pointer(ui.mx,ui.my);
            if(ui.app!=SETTINGS||!glass_settings_modal())glass_dock_menu(ui.hover,0);
        }
        return;
    }
    if(code==BTN_LEFT){
        if(v==1){
            pointer(ui.mx,ui.my);ui.down=ui.hover;mark(ui.down);
            if(glass_mode&&!ui.tasks&&!ui.confirm&&glass_press(ui.down))return;
            if(ui.down==NOTE_TEXT)app_event(PRESS,NOTE_TEXT);
            else if(ui.down==SLIDER_LIGHT||ui.down==SLIDER_VOLUME)app_event(DRAG,ui.down);
        }else if(v==0){
            int was=ui.down;ui.down=0;mark(was);
            if(glass_mode&&glass_up(was))return;
            if(was&&was==hit_at(ui.mx,ui.my))dispatch(was);
        }
        return;
    }
    if(v==1&&code<BTN_MISC&&!ui.cursor_hidden){
        ui.cursor_hidden=ui.need_cursor=1;
        if(!ui.keyboard){mark(ui.hover);ui.hover=0;}
    }
    if(tasks_key(code,v))return;
    if(v==0)return;
    int repeat=v==2;
    if(settings_media(code,repeat))return;
    int shift=ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT];
    int ctrl=ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL];
    if(repeat&&(code==KEY_ENTER||code==KEY_KPENTER||code==KEY_F||code==KEY_ESC||
        (code>=KEY_F1&&code<=KEY_F10)||code==KEY_SPACE||ctrl))return;
    /* A keyboard can deliver several transitions in one input batch.
     * Build fresh hit targets even when the next panel flip is pending. */
    if(!ui.nhit){
        Rect old=clip;clip=(Rect){0,0,0,0};scene();clip=old;
    }
    if(ui.confirm){
        if(code==KEY_ESC)dispatch(CANCEL);
        else if(code==KEY_TAB)focus_on(ui.keyboard&&ui.focus==CANCEL?ACCEPT:CANCEL);
        else if(code==KEY_LEFT||code==KEY_UP)focus_on(CANCEL);
        else if(code==KEY_RIGHT||code==KEY_DOWN)focus_on(ACCEPT);
        else if(code==KEY_ENTER||code==KEY_KPENTER||code==KEY_SPACE)dispatch(ui.keyboard&&ui.focus==ACCEPT?ACCEPT:CANCEL);
        return;
    }
    int alt=ui.seat.down[KEY_LEFTALT]||ui.seat.down[KEY_RIGHTALT];
    if(ctrl&&alt&&(code==KEY_ENTER||code==KEY_KPENTER)&&ui.app!=WALL&&!find(WIFI_EXIT)){
        if(!repeat)catalog_open(CAT_TERMINAL);
        return;
    }
    if(ctrl&&alt&&code==KEY_SPACE){
        if(!repeat)preferences_set(PREF_LANGUAGE,!ink_ru);
        return;
    }
    if(ctrl&&alt&&code==KEY_T&&ui.app!=WALL&&!find(WIFI_EXIT)){
        if(glass_mode&&ui.app==FILES&&trash_window())glass_close(0);
        preferences_set(PREF_STYLE,!ui.prefs.v[PREF_STYLE]);
        if(ui.app==SETTINGS)go(SETTINGS);
        else if(ui.app==PROGRAMS)go(PROGRAMS);
        else {ui.focus=0;ui.keyboard=0;redraw();}
        notify(glass_mode?"Kalyazin appearance":"Original appearance");return;
    }
    if(glass_mode&&glass_key(code,repeat))return;
    /* F4 alone opens Calculator. Both appearances reserve Alt+F4. */
    if(alt&&code==KEY_F4){if(!repeat)go(DESK);return;}
    if(code==KEY_F11||(code==KEY_TAB&&alt)){if(!repeat)tasks_open(code==KEY_TAB);return;}
    if(alt&&ctrl&&code==KEY_W){go(WALL);return;}
    if(code==KEY_F12){if(!repeat)menu_bar();return;}
    if(code==KEY_F8){ui.log=1;return;}
    if(code==KEY_F10){go(ui.app==ENERGY?DESK:ENERGY);return;}
    if(code==KEY_F9){go(ui.app==MONITOR?DESK:MONITOR);return;}
    if(ctrl&&code==KEY_SPACE&&ui.app==NOTES){ui_notes(CLICK,NOTE_LANG);return;}
    if(ctrl&&code==KEY_SPACE){
        if(glass_mode)glass_toggle_search();
        else if(ui.app!=FINDER)open_finder(0);else go(DESK);
        return;
    }
    if(glass_mode&&ui.app==FINDER&&(code==KEY_HOME||code==KEY_END)){ui_finder(KEY,(int)code);return;}
    if(ui.app==PROGRAMS&&(code==KEY_HOME||code==KEY_END)){ui_programs(KEY,(int)code);return;}
    if(ui.app==PROGRAMS&&code==KEY_SPACE&&glass_apps_typing()){
        glass_programs(KEY,KEY_SPACE);return;
    }
    if(ui.app==FINDER&&code==KEY_SPACE&&(!ui.keyboard||!anchored(ui.focus))){ui_finder(KEY,KEY_SPACE);return;}
    if(code==KEY_F7){
        if(glass_mode&&ui.app==GUIDE)glass_close(0);
        else go(ui.app==GUIDE?DESK:GUIDE);
        return;
    }
    if(code==KEY_F6){go(ui.app==PROGRAMS?DESK:PROGRAMS);return;}
    if(code==KEY_6&&ui.app==DESK){go(PROGRAMS);return;}
    if(code==KEY_F1){open_files();return;}
    if(code==KEY_F2||code==KEY_F3||code==KEY_F4||code==KEY_F5){
        go((enum App)(code-KEY_F1+1));return;
    }
    if(code==KEY_ESC){
        if(ui.keyboard&&anchored(ui.focus)){menu_bar();return;}
        if(!app_event(KEY,(int)code))go(DESK);
        return;
    }
    if(code==KEY_HOMEPAGE||code==KEY_LEFTMETA||code==KEY_RIGHTMETA||
      (code==KEY_HOME&&ui.app!=NOTES)){go(DESK);return;}
    if(code==KEY_TAB){focus_move(shift?-1:1);return;}
    if(directional((int)code,alt))return;
    int editor=ui.focus==NOTE_TEXT||ui.focus==WIFI_KEY;
    if(ui.keyboard&&!editor&&ui.focus&&find(ui.focus)&&allowed(ui.focus)&&
        (code==KEY_ENTER||code==KEY_KPENTER||code==KEY_SPACE)){
        dispatch(ui.focus);return;
    }
    if(ui.app==CALC&&ui.keyboard&&!ctrl&&
       (key_ascii(code,shift)||code==KEY_DELETE||code==KEY_BACKSPACE||
        (code>=KEY_KP7&&code<=KEY_KPDOT)||code==KEY_KPSLASH||code==KEY_KPASTERISK)){
        mark(ui.focus);ui.focus=0;
    }
    if(ui.app==NOTES&&ui.keyboard&&!editor&&
       (key_ascii(code,shift)||code==KEY_DELETE||code==KEY_BACKSPACE)&&!alt)focus_on(NOTE_TEXT);
    if(ui.app==DESK&&code==KEY_1){open_files();return;}
    if(ui.app==DESK&&code>=KEY_2&&code<=KEY_5){go((enum App)(code-KEY_1+1));return;}
    if(code==KEY_POWER){dispatch(POWER);return;}
    int c=key_ascii(code,0);
    if(ui.app==DESK&&!ctrl&&c>='a'&&c<='z'){
        open_finder(code);return;
    }
    app_event(KEY,(int)code);
}
void ui_tick(void){
    if(ui.toast[0]&&ui.now>=ui.toast_until){ui.toast[0]=0;invalidate(notice_area());}
    ui_settings(TICK,0);
    if(ui.app!=SETTINGS)app_event(TICK,0);
    if(!ui.preview)poll_status();
    spring();
}
void shutdown_apps(void){
    app_event(LEAVE,0);
    ui_files(DISPOSE,0);ui_settings(DISPOSE,0);ui_notes(DISPOSE,0);
}
