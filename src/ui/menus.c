/* Compact, keyboard-addressable desktop menus. Actions have static
 * identifiers; text is never interpreted as a command. */
#include "shell.h"
#include "material.h"
#include "wifi.h"
#include <pwd.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
enum {
    ROOT_MENU, FILE_MENU, EDIT_MENU, VIEW_MENU, GO_MENU, WINDOW_MENU,
    INFO_MENU, QUICK_MENU, CLOCK_MENU, SEARCH_MENU, LOG_MENU, DOCK_MENU, LANGUAGE_MENU, MENU_COUNT
};
enum {
    DO_CLOSE=1,DO_HIDE,DO_ZOOM,DO_RESTART,DO_OFF,DO_TASKS,
    DO_WIFI,DO_MUTE,DO_NOTES,DO_HOME,DO_NEW,DO_UNDO,DO_COPY,DO_PASTE,DO_FIND,DO_LOG,DO_SD,DO_USB,DO_TRASH,
    DO_CUT,DO_ALL,DO_PREVIOUS,DO_NEXT,DO_RESULT,DO_EMPTY,DO_REFRESH,DO_INTERNAL,
    DO_EN=28,DO_RU,DO_FOLDER=30,DO_NET=35,DO_SLEEP=39,DO_SLOT=40,OPEN_CONTROL=50,OPEN_APP=70,RESUME_APP=90,OPEN_PROGRAM=110,CLICK_LOCAL=1000
};
typedef struct {int action,rule,on;char name[66],key[20];} Item;
static struct {
    int open,index,saved,keyboard,skip,count,active,wide,divider,l,top,high;
    int slot;
    Rect headings[MENU_COUNT],saved_area,anchor;
    Item items[18];
} nav;
static const char *const menu_titles[]={"","File","Edit","View","Go","Window"};
static const Pixel black=RGB(0x131417);
enum { DOCK_ROW=19,DOCK_PAD=3,DOCK_RULE=5 };
static void entry(int action,const char *text,const char *key){
    if(nav.count==NITEMS(nav.items))return;
    if(action!=DO_EN&&action!=DO_RU)text=ui_copy(text);
    Item *v=nav.items+nav.count++;
    v->action=action;v->on=0;v->rule=nav.divider;nav.divider=0;
    snprintf(v->name,sizeof v->name,"%.65s",text);
    snprintf(v->key,sizeof v->key,"%s",key?key:"");
    int w=width(SM,text)+width(UI12,v->key)+(key?79:52);
    if(w>nav.wide)nav.wide=w;
    nav.high+=21+v->rule;
}
static void check(int on){if(nav.count)nav.items[nav.count-1].on=on;}
static void divider(void){nav.divider=9;}
static void battery(int x,int y);
static void arrow_mark(int x,int y,Pixel c);
static void signal_meter(int cx,int cy,int db,int online,int lit);
#include "quick.h"
#include "calendar.h"
void glass_toggle_search(void){
    if(ui.app==FINDER)glass_close(0);
    else if(glass_is_hidden(FINDER))glass_restore_window(FINDER);
    else open_finder(0);
}
static void menu_entries(int menu){
    int win=glass_is_window(ui.app),note=ui.app==NOTES,calc=ui.app==CALC;
    nav.count=nav.divider=0;nav.wide=168;nav.high=9;
    char str[78];
    switch(menu){
        case LANGUAGE_MENU:
            entry(DO_EN,"English",NULL);check(!ink_ru);
            entry(DO_RU,"Русский",NULL);check(ink_ru);break;
        case ROOT_MENU:
            entry(OPEN_APP+SETTINGS,"Control Panel","F5");
            if(catalog_available(CAT_TERMINAL))entry(OPEN_PROGRAM+CAT_TERMINAL,"Terminal","Ctrl+Alt+Enter");
            if(ui.app!=GUIDE)entry(OPEN_APP+GUIDE,"User Guide","F7");
            entry(OPEN_CONTROL+ABOUT_CONTROL,"About Kalyazin OS",NULL);divider();
            if(sleep_available())entry(DO_SLEEP,"Sleep",NULL);
            entry(DO_RESTART,"Restart...",NULL);entry(DO_OFF,"Shut Down...",NULL);break;
        case FILE_MENU:
            if(note){
                entry(DO_NEW,"New Note","Ctrl+N");
                entry(CLICK_LOCAL+NOTE_SAVE,"Save","Ctrl+S");
                entry(CLICK_LOCAL+NOTE_WRITE,"Open in Write",NULL);
                divider();entry(OPEN_APP+FILES,"Open Files","F1");
            }else if(calc){
                entry(CLICK_LOCAL+CALC_KEY,"New Calculation","C");
                divider();entry(CLICK_LOCAL+CALC_CLEAR,"Clear History",NULL);
            }else if(ui.app==SETTINGS){
                entry(CLICK_LOCAL+GL_SEARCH,"Find a Setting...","Ctrl+F");
                entry(CLICK_LOCAL+GL_ALL,"All Settings",NULL);
            }else if(ui.app==ENERGY){
                entry(OPEN_CONTROL+POWER_CONTROL,"Power Settings...",NULL);
                entry(OPEN_CONTROL+DISPLAY_CONTROL,"Display Settings...",NULL);
            }else if(ui.app==FINDER){
                entry(DO_RESULT,"Open Selected Result","Enter");
                entry(DO_EMPTY,"Clear Search","Ctrl+U");
            }else if(ui.app==FILES&&trash_window()){
                entry(CLICK_LOCAL+FILE_RESTORE,"Restore",NULL);
                entry(CLICK_LOCAL+FILE_REMOVE,"Delete Permanently...","Del");divider();
                entry(CLICK_LOCAL+FILE_UP,"Show Original Folder","Backspace");
                entry(CLICK_LOCAL+FILE_TRASH,"Refresh","Ctrl+R");
            }else if(ui.app==FILES){
                entry(CLICK_LOCAL+FILE_UP,"Enclosing Folder","Backspace");
                entry(DO_TRASH,"Show Trash",NULL);
            }
            if(nav.count)divider();
            entry(win?DO_CLOSE:0,"Close Window","Alt+F4");break;
        case EDIT_MENU:
            if(note){
                entry(DO_UNDO,"Undo","Ctrl+Z");divider();
                entry(DO_CUT,"Cut","Ctrl+X");
            }
            entry(DO_COPY,calc?"Copy Result":"Copy","Ctrl+C");
            entry(DO_PASTE,"Paste","Ctrl+V");
            if(note)entry(DO_ALL,"Select All","Ctrl+A");
            if(calc){
                entry(CLICK_LOCAL+CALC_KEY+18,"Delete Last Digit","Backspace");divider();
                entry(CLICK_LOCAL+CALC_MEM+2,"Add to Memory",NULL);
                entry(CLICK_LOCAL+CALC_MEM+3,"Subtract from Memory",NULL);
                entry(CLICK_LOCAL+CALC_MEM+1,"Recall Memory",NULL);
                entry(CLICK_LOCAL+CALC_MEM,"Clear Memory",NULL);
            }
            break;
        case VIEW_MENU:
            if(ui.app==SETTINGS){
                static const char *const sections[]={"General","Displays","Sound","Keyboard",
                    "Mouse & Trackpad","Network","Energy Saver","Storage","System Information"};
                entry(glass_settings_can(-1)?CLICK_LOCAL+GL_BACK:0,"Back","Alt+Left");
                entry(glass_settings_can(1)?CLICK_LOCAL+GL_FORWARD:0,"Forward","Alt+Right");divider();
                for(int j=0;j<PANE_COUNT;j++){
                    char key[2]={(char)('1'+j),0};
                    entry(OPEN_CONTROL+j,sections[j],key);check(glass_settings_page()==j);
                }
            }else if(calc){
                entry(DO_PREVIOUS,"Newer Results","PgUp");entry(DO_NEXT,"Older Results","PgDn");
            }else if(note){
                entry(CLICK_LOCAL+NOTE_LANG,"Switch Keyboard Layout","Ctrl+Space");
                entry(OPEN_CONTROL+KEY_CONTROL,"Keyboard Settings...",NULL);
            }else if(ui.app==MONITOR||ui.app==ENERGY){
                entry(DO_REFRESH,"Refresh Now",NULL);
            }else if(ui.app==GUIDE||ui.app==FINDER){
                entry(DO_PREVIOUS,ui.app==GUIDE?"Previous Topic":"Previous Results","PgUp");
                entry(DO_NEXT,ui.app==GUIDE?"Next Topic":"Next Results","PgDn");
            }
            break;
        case GO_MENU:
            entry(DO_SD,"Home Folder",NULL);
            for(int i=0;i<NITEMS(work_folders);i++)if(has_work_folder(i))entry(DO_FOLDER+i,work_folders[i],NULL);
            divider();
            if(ui.drive==DRIVE_SD)entry(DO_INTERNAL,"Internal Flash",NULL);
            entry(DO_USB,"USB Drives",NULL);
            if(!ui.prefs.v[PREF_DRIVES])entry(OPEN_PROGRAM+5,"Disks",NULL);
            break;
        case WINDOW_MENU:
            entry(win?DO_HIDE:0,"Minimize","Alt+M");entry(glass_can_zoom()?DO_ZOOM:0,glass_window().w==WIDTH?"Restore Size":"Maximize","Alt+Z");
            entry(switch_count()?DO_TASKS:0,"Minimized Apps","F11");
            divider();if(win)entry(DO_HOME,"Show Desktop","Meta");
            for(int app=FILES;app<=WALL;app++)if(glass_windows()&(1u<<app)){
                entry(RESUME_APP+app,glass_window_name(app),NULL);
                check(app==(int)ui.app);
            }
            break;
        case INFO_MENU:
            entry(OPEN_APP+MONITOR,"System Monitor","F9");nav.wide=222;nav.high=104;break;
        case DOCK_MENU:{
            const DockEntry *it=glass_dock_item(nav.slot);
            if(!it)return;
            int state=glass_dock_state(nav.slot,NULL);
            /* The icon and pointer already identify the target. Fit the panel
             * to the commands, without another title or unused icon gutter. */
            if(state==SLOT_FRONT){
                entry(DO_SLOT+SLOT_MINIMIZE,"Minimize",NULL);
                if(glass_can_zoom())entry(DO_SLOT+SLOT_ZOOM,glass_window().w==WIDTH?"Restore Size":"Maximize",NULL);
            }else{
                const char *verb=it->app==PROGRAMS&&ui.app==PROGRAMS?"Hide":state==SLOT_CLOSED?"Open":"Show";
                snprintf(str,sizeof str,"%s %s",verb,it->name);
                entry(DO_SLOT+SLOT_SHOW,str,NULL);
            }
            if(state>SLOT_CLOSED){
                nav.divider=DOCK_RULE;
                /* SmartDesk shares one process, including its save checks. */
                int suite=state==SLOT_PARKED&&it->program>=0&&it->program<6;
                const char *quit=it->app==GAME?"Quit Mineclonia":suite?"Quit SmartDesk Apps":
                    state==SLOT_PARKED?"Quit Internet Apps":it->app==FILES?"Close Window":"Quit";
                entry(DO_SLOT+SLOT_QUIT,quit,!strcmp(quit,"Quit")?"Ctrl+Q":NULL);
            }
            nav.wide=90;nav.high=2*DOCK_PAD;
            for(int i=0;i<nav.count;i++){
                Item *v=nav.items+i;
                int need=width(UI12,v->name)+20;
                if(v->key[0])need+=width(UI12,v->key)+14;
                if(need>nav.wide)nav.wide=need;
                nav.high+=DOCK_ROW+v->rule;
            }
            nav.l=bound(nav.anchor.x+(nav.anchor.w-nav.wide)/2,8,WIDTH-nav.wide-8);
            nav.top=nav.anchor.y-nav.high-10;
            return;
        }
        case QUICK_MENU:quick_entries();return;
        case CLOCK_MENU:calendar_open();return;
        case LOG_MENU:
            entry(DO_LOG,"SSH sessions","F8");nav.wide=188;nav.high=40;break;
    }
    nav.wide=bound(nav.wide,152,565);
    nav.l=bound(nav.headings[menu].x,2,WIDTH-nav.wide-2);
    Rect r=nav.headings[menu];
    nav.top=bound(r.y+r.h,GL_LINE,HEIGHT-nav.high-2);
}
/* The SSH counter is itself the action. CPU and RAM keep their shared
 * readout above the System Monitor button. */
static int instrument_open(void){return nav.open&&(nav.index==INFO_MENU||nav.index==LOG_MENU);}
static Rect instrument_button(void){
    if(nav.index==LOG_MENU)return (Rect){nav.l+5,nav.top+5,nav.wide-10,nav.high-10};
    return (Rect){nav.l+9,nav.top+nav.high-33,nav.wide-18,26};
}
static void instrument_draw(void){
    int perf=nav.index==INFO_MENU,x=nav.l,y=nav.top,w=nav.wide,h=nav.high;
    Rect btn=instrument_button();
    add(GL_ITEM+18,(Rect){x,y,w,h});add(GL_ITEM,btn);
    if(!cut(clip,(Rect){x-10,y-5,w+20,h+18}).w)return;
    roundbox(x-1,y-1,w+2,h+2,5,RGB(0x354d59));
    glass_ramp(x,y,w,h,4,RGB(0xe8eff3),RGB(0xbecdd7));
    cut_nickel(x+2,y+1,w-4,h-3,1);
    fill(x+4,y+h-1,w-8,1,WHITE);
    if(!perf){
        int held=ui.down==GL_ITEM,focus=nav.active==0;
        int cy=btn.y+btn.h/2+held;
        char caption[48];
        if(focus)roundbox(btn.x-2,btn.y-2,btn.w+4,btn.h+4,6,RGB(0x6fb9e8));
        roundbox(btn.x,btn.y,btn.w,btn.h,4,RGB(0x263f4f));
        glass_ramp(btn.x+1,btn.y+1,btn.w-2,btn.h-2,3,
                   held?RGB(0x081c2b):focus?RGB(0x17597a):RGB(0x163449),
                   held?RGB(0x153c4d):focus?RGB(0x143047):RGB(0x0c2632));
        if(!held)polished_window(btn.x+2,btn.y+2,btn.w-4,btn.h-4);
        disc(x+19,cy,4,RGB(0x0c2029));disc(x+19,cy,3,RGB(0x54cc76));
        disc(x+19,cy-1,2,RGB(0x93f6ab));fill(x+18,cy-2,2,1,WHITE);
        snprintf(caption,sizeof caption,"%d SSH session%s",ui.status.ssh,ui.status.ssh==1?"":"s");
        elide(x+31,cy,UI12_B,WHITE,w-71,caption);
        right(x+w-15,cy,UI12,RGB(0xc0deeb),nav.items[0].key);
        return;
    }
    roundbox(x+6,y+6,w-12,h-44,4,WHITE);
    roundbox(x+6,y+5,w-12,h-44,4,RGB(0x69808b));
    glass_ramp(x+7,y+6,w-14,h-46,3,RGB(0x0b202c),RGB(0x153848));
    polished_window(x+8,y+7,w-16,h-48);
    char b[64];
    {
        const Status *s=&ui.status;
        int free=s->free_kb/1024,total=s->total_kb/1024;
        int usage[2]={s->cpu_pct,total>0?(free*100+total/2)/total:-1};
        for(int i=0;i<2;i++){
            int cy=y+19+i*28;
            Pixel color=i?RGB(0x7adfff):RGB(0xbafa8b);
            label(x+16,cy,UI12_B,WHITE,i?ui_copy("Available"):ui_copy("CPU load"));
            if(usage[i]<0)strcpy(b,"--");
            else if(i)snprintf(b,sizeof b,ink_ru?"%d из %d МиБ":"%d of %d MiB",free,total);
            else snprintf(b,sizeof b,"%d%%",s->cpu_pct);
            right(x+w-16,cy,UI12_B,color,b);
            int n=w-32;
            fill(x+16,cy+8,n,4,RGB(0x071922));
            if(usage[i]>0)fill(x+16,cy+8,bound((usage[i]*n+50)/100,1,n),4,color);
            for(int j=10;j<n;j+=10)fill(x+16+j,cy+8,1,4,RGB(0x173644));
        }
    }
    glass_bevel(btn,0,ui.down==GL_ITEM,1,nav.active==0);
    glass_art(ART_TRACE,btn.x+16,btn.y+13,20);
    label(btn.x+32,btn.y+13,UI12_B,INK,nav.items[0].name);
    right(x+w-18,btn.y+13,UI12,SLATE,nav.items[0].key);
}
int glass_menu_active(void){return nav.open;}
void glass_status_update(void){
    calendar_sync();
    if(!nav.open||nav.index!=INFO_MENU)return;
    invalidate((Rect){nav.l+6,nav.top+5,nav.wide-12,nav.high-43});
}
void glass_session_update(void){
    if(!nav.open)return;
    if(nav.index!=LOG_MENU)return;
    if(!ui.status.ssh){glass_menu_key(KEY_ESC);return;}
    invalidate(instrument_button());
}
void glass_menu_clear(void){nav.open=0;nav.active=-1;}
/* A menu covers only its heading, the sheet and its feathered shadow.
 * Keep the hit table for the whole desktop even on a narrow repaint. */
static void menu_damage(void){
    if(!nav.open)return;
    Rect h=nav.index==DOCK_MENU?nav.anchor:nav.headings[nav.index];
    invalidate((Rect){h.x-2,h.y-2,h.w+4,h.h+4});
    invalidate((Rect){nav.l-10,nav.top-7,nav.wide+20,nav.high+20});
}
static void row_damage(int i){
    if(quick_open()){quick_damage(i);return;}
    if(nav.index==CLOCK_MENU){if(i>=0&&i<4)calendar_dirty();return;}
    if(i<0||i>=nav.count)return;
    if(instrument_open()){
        Rect r=instrument_button();
        invalidate((Rect){r.x-4,r.y-4,r.w+8,r.h+8});return;
    }
    int item_h=nav.index==DOCK_MENU?DOCK_ROW:21;
    int y=nav.top+(nav.index==DOCK_MENU?DOCK_PAD:4)+i*item_h;
    for(int n=0;n<=i;n++)y+=nav.items[n].rule;
    int inset=nav.index==DOCK_MENU?2:0;
    invalidate((Rect){nav.l+inset,y,nav.wide-2*inset,item_h});
}
int glass_menu_mark(int id){
    if(!nav.open||id<GL_ITEM||id>=GL_DOCK)return 0;
    /* Blank space within the tray has a hit target to swallow clicks.
     * It never highlights and therefore needs no invalidation. */
    int i=id-GL_ITEM;
    if(i<nav.count)row_damage(i);
    return 1;
}
static void hide(void){
    menu_damage();
    if(nav.keyboard)invalidate(nav.saved_area);
    glass_menu_clear();ui.keyboard=nav.keyboard;ui.focus=nav.saved;
    ui.nhit=ui.hover=ui.down=0;
    if(ui.keyboard)glass_mark(ui.focus);
}
static void execute(int action){
    if(!action)return;
    if(nav.index==CLOCK_MENU&&action>=CAL_PREV&&action<=CAL_NEXT){calendar_move(action);return;}
    if(nav.index==CLOCK_MENU&&action==CAL_NOTE){
        hide();note_for_day(almanac.shown,almanac.selected);return;
    }
    if(quick_open()&&action==DO_WIFI){quick_toggle();return;}
    if(quick_open()&&action>=DO_NET&&action<DO_NET+3){
        hide();settings_choose(action-DO_NET);return;
    }
    if(quick_open()&&action==DO_MUTE){settings_quick(CONTROL_MUTE,0);return;}
    hide();
    if(action==DO_EN||action==DO_RU){preferences_set(PREF_LANGUAGE,action==DO_RU);return;}
    if(action>=CLICK_LOCAL){dispatch(action-CLICK_LOCAL);return;}
    if(action>=OPEN_PROGRAM){catalog_open(action-OPEN_PROGRAM);return;}
    if(action>=RESUME_APP){glass_restore_window(action-RESUME_APP);return;}
    if(action>=OPEN_APP){glass_open(action-OPEN_APP);return;}
    if(action>=OPEN_CONTROL){glass_settings_at(action-OPEN_CONTROL);return;}
    if(action>=DO_SLOT){glass_dock_command(nav.slot,action-DO_SLOT);return;}
    if(action>=DO_FOLDER&&action<DO_FOLDER+NITEMS(work_folders)){
        open_work_folder(action-DO_FOLDER);return;
    }
    switch(action){
        case DO_RESULT:ui_finder(KEY,KEY_ENTER);break;
        case DO_EMPTY:case DO_CUT:case DO_ALL:{
            unsigned char held=ui.seat.down[KEY_LEFTCTRL];ui.seat.down[KEY_LEFTCTRL]=1;
            if(action==DO_EMPTY)ui_finder(KEY,KEY_U);
            else ui_notes(KEY,action==DO_CUT?KEY_X:KEY_A);
            ui.seat.down[KEY_LEFTCTRL]=held;
            break;
        }
        case DO_REFRESH:
            sync_status();if(ui.app==MONITOR)ui_monitor(TICK,0);redraw();break;
        case DO_PREVIOUS:case DO_NEXT:{
            int key=action==DO_NEXT?KEY_PAGEDOWN:KEY_PAGEUP;
            if(ui.app==CALC)ui_calc(KEY,key);
            else if(ui.app==FINDER)ui_finder(KEY,key);
            else if(ui.app==GUIDE)ui_guide(KEY,key);
            break;
        }
        case DO_CLOSE:case DO_HIDE:glass_close(action==DO_HIDE);break;
        case DO_ZOOM:glass_zoom();break;
        case DO_SLEEP:sleep_desktop();break;
        case DO_OFF:case DO_RESTART:
            question(action==DO_OFF?OFF:REBOOT,action==DO_OFF?"Save your work before shutting down.":restart_message(ui.drive));break;
        case DO_TASKS:tasks_open(0);break;
        case DO_HOME:go(DESK);break;
        case DO_INTERNAL:open_place(FILE_INTERNAL);break;
        case DO_SD:case DO_USB:case DO_TRASH:
            open_place(action==DO_USB?FILE_USB:action==DO_TRASH?FILE_TRASH:FILE_SD);break;
        case DO_NEW:glass_open(NOTES);if(ui.app==NOTES)ui_notes(CLICK,NOTE_NEW);break;
        case DO_COPY:case DO_PASTE:case DO_UNDO:
            if(ui.app==CALC)ui_calc(CLICK,action==DO_COPY?CALC_COPY:CALC_PASTE);
            else if(ui.app==NOTES)ui_notes(CLICK,action==DO_COPY?NOTE_COPY:action==DO_UNDO?NOTE_UNDO:NOTE_PASTE);
            break;
        case DO_FIND:open_finder(0);break;
        case DO_LOG:ui.log=1;break;
    }
}

static void move_item(int dir){
    int i=nav.active;row_damage(nav.active);
    if(i<0&&dir<0)i=0;
    for(int n=0;n<nav.count;n++){
        i=(i+dir+nav.count)%nav.count;
        if(nav.items[i].action){nav.active=i;break;}
    }
    row_damage(nav.active);
}
void glass_menu_open(int index){
    if(index==SEARCH_MENU){
        if(nav.open)hide();
        glass_toggle_search();
        return;
    }
    if((unsigned)index>=MENU_COUNT||!nav.headings[index].w)return;
    if(!nav.open){
        nav.saved=ui.focus;nav.keyboard=ui.keyboard;nav.saved_area=(Rect){0};
        if(ui.keyboard){
            for(int i=0;i<ui.nhit;i++)if(ui.hit[i].id==ui.focus){
                Rect r=ui.hit[i].r;
                nav.saved_area=(Rect){r.x-5,r.y-6,r.w+10,r.h+12};break;
            }
            mark(ui.focus);
        }else mark(ui.hover);
    }else menu_damage();
    nav.open=1;nav.index=index;nav.active=-1;
    ui.focus=GL_TOP+index;ui.nhit=0;
    menu_entries(index);
    menu_damage();
    if(index==CLOCK_MENU)nav.active=3;
    else if(index==LANGUAGE_MENU)nav.active=ink_ru;
    else if(ui.keyboard)move_item(1);
}
int glass_dock_menu(int id,int keyboard){
    int index=id-GL_DOCK;
    if(nav.open||glass_dock_state(index,&nav.anchor)<0)return 0;
    nav.slot=index;nav.headings[DOCK_MENU]=nav.anchor;
    if(keyboard)ui.keyboard=1;
    glass_menu_open(DOCK_MENU);
    return 1;
}
int glass_menu_wheel(int amount){
    if(!amount||!nav.open)return 0;
    if(nav.index==CLOCK_MENU){
        calendar_move(amount>0?CAL_PREV:CAL_NEXT);return 1;
    }
    return quick_change(ui.hover-GL_ITEM,bound(amount,-5,5),0);
}
int glass_menu_key(int code){
    if(nav.index==DOCK_MENU){
        if(code==KEY_Q&&(ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL])){
            for(int i=0;i<nav.count;i++)if(nav.items[i].action==DO_SLOT+SLOT_QUIT&&nav.items[i].key[0]){
                execute(DO_SLOT+SLOT_QUIT);break;
            }
            return 1;
        }
        if(code==KEY_MENU||code==KEY_F10){hide();return 1;}
        if(code==KEY_LEFT||code==KEY_RIGHT){
            int i=nav.slot;hide();
            int dest=GL_DOCK+(i+GL_APPS+(code==KEY_LEFT?-1:1))%GL_APPS;
            glass_key_focus(dest);glass_dock_menu(dest,1);return 1;
        }
    }
    if(quick_key(code))return 1;
    if(nav.index==CLOCK_MENU){
        if(calendar_key(code))return 1;
        if(code==KEY_ENTER||code==KEY_KPENTER||code==KEY_SPACE){
            execute(ui.keyboard&&nav.active>=0?nav.items[nav.active].action:CAL_NOTE);
            return 1;
        }
    }
    switch(code){
        case KEY_LEFT:case KEY_RIGHT:{
            static const int order[]={ROOT_MENU,GO_MENU,WINDOW_MENU,FILE_MENU,EDIT_MENU,VIEW_MENU,
                LANGUAGE_MENU,LOG_MENU,INFO_MENU,QUICK_MENU,CLOCK_MENU};
            int i=nav.index,dir=code==KEY_LEFT?-1:1,pos=0;
            while(pos<NITEMS(order)&&order[pos]!=i)pos++;
            for(int k=0;k<NITEMS(order);k++){
                pos=(pos+dir+NITEMS(order))%NITEMS(order);
                i=order[pos];if(nav.headings[i].w)break;
            }
            ui.keyboard=1;glass_menu_open(i);break;
        }
        case KEY_DOWN:case KEY_UP:case KEY_TAB:
            ui.keyboard=1;
            move_item(code==KEY_UP||(code==KEY_TAB&&(ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT]))?-1:1);
            break;
        case KEY_ENTER:case KEY_KPENTER:case KEY_SPACE:
            if(nav.active>=0&&nav.active<nav.count)execute(nav.items[nav.active].action);
            break;
        case KEY_ESC:case KEY_F12:case KEY_LEFTALT:case KEY_RIGHTALT:hide();break;
        default:
            if(code>=KEY_F1&&code<=KEY_F11){hide();return 0;}
            break;
    }
    return 1;
}
int glass_menu_click(int id){
    if(id>=GL_TOP&&id<GL_TOP+MENU_COUNT){
        int i=id-GL_TOP;
        if(nav.open&&i==nav.index)hide();else glass_menu_open(i);
    }else if(nav.open){
        if(nav.index==CLOCK_MENU&&id==CAL_GRID){calendar_pick();return 1;}
        if((quick_open()||instrument_open()||nav.index==CLOCK_MENU)&&id==GL_ITEM+18)return 1;
        if(id>=GL_ITEM&&id<GL_ITEM+nav.count)execute(nav.items[id-GL_ITEM].action);
        else hide();
    }
    return 1;
}
void glass_menu_motion(int id){
    if(nav.index==CLOCK_MENU)calendar_hover(id);
    if(nav.index!=DOCK_MENU&&id>=GL_TOP&&id<GL_TOP+MENU_COUNT&&id!=GL_TOP+SEARCH_MENU&&id!=GL_TOP+nav.index){
        glass_menu_open(id-GL_TOP);return;
    }
    int i=id-GL_ITEM;
    if(i<0||i>=nav.count||!nav.items[i].action)i=-1;
    if(i!=nav.active){
        row_damage(nav.active);nav.active=i;row_damage(i);
    }
}
static int active(int id){return (nav.open&&nav.index==id)||(!nav.open&&over(GL_TOP+id));}
static void heading_at(int id,Rect r){
    nav.headings[id]=r;
    add(GL_TOP+id,r);
    if(active(id)){
        roundbox(r.x+1,r.y+1,r.w-2,r.h-2,3,RGB(0x4d6977));
        glass_ramp(r.x+2,r.y+2,r.w-4,r.h-4,2,RGB(0x357293),RGB(0x629fc1));
        pane(r.x+3,r.y+2,r.w-6,(r.h-6)/2,2,WHITE,5);
    }
}
static void heading(int id,int x,int w){heading_at(id,(Rect){x,0,w,GL_LINE});}
static Pixel ink(int id){return active(id)?WHITE:black;}
static void bar_text(int id,int x,const char *s,int font){
    label(x,13,font,active(id)?RGB(0x275572):RGB(0xf9fbfc),s);
    label(x,12,font,ink(id),s);
}
static void divide(int x){
    fill(x,5,1,16,RGB(0x899aa5));fill(x+1,5,1,16,RGB(0xf9fcfd));
}
static void arrow_mark(int x,int y,Pixel c){
    for(int i=0;i<4;i++)fill(x-3+i,y-1+i,7-2*i,1,c);
}
static void local_menus(void){
    if(!glass_is_window(ui.app))return;
    Rect f=glass_window();
    int left=f.x+211;
    for(int i=FILE_MENU;i<=VIEW_MENU;i++){
        if(i==VIEW_MENU&&ui.app==FILES)continue;
        if(i==EDIT_MENU&&ui.app!=CALC&&ui.app!=NOTES)continue;
        const char *title=ui_copy(menu_titles[i]);
        int w=width(UI12,title)+18;
        if(left+w>f.x+f.w-78)break;
        heading_at(i,(Rect){left,f.y+1,w,22});
        label(left+9,f.y+13,UI12,active(i)?RGB(0x245077):RGB(0xf2f6f8),title);
        label(left+9,f.y+12,UI12,ink(i),title);left+=w;
    }
}
static void task_buttons(int left,int r){
    int live=task_count(),count=live;
    unsigned window=glass_windows();
    window&=~(1u<<FINDER);
    for(int a=FILES;a<=WALL;a++)if(window&(1u<<a))count++;
    if(!count)return;
    int gap=(r-left-4)/count;
    if(gap<14)return;
    if(gap>124)gap=124;
    for(int a=FILES;a<=WALL+live;a++){
        int job=a>WALL,index=job?task_index_at(a-WALL-1):-1;
        if(job?index<0:!(window&(1u<<a)))continue;
        int id=job?GL_JOB+a-WALL-1:GL_RUNNING+a;
        int chosen=!job&&a==(int)ui.app;
        Rect hit={left,2,gap-2,20};
        if(!nav.open)add(id,hit);
        if(chosen||over(id)){
            roundbox(left,2,gap-2,20,4,RGB(0x788e9d));
            glass_ramp(left+1,3,gap-4,18,3,chosen?RGB(0xa0b3be):WHITE,
                       chosen?RGB(0xe4eff6):RGB(0xb7c7d7));
        }
        int art=job?glass_program_icon(index):glass_window_icon(a);
        const char *name=job?catalog_title(index):glass_window_name(a);
        glass_art(art,left+(gap<66?gap/2:14),12,bound(gap-4,10,18));
        if(gap>=66)elide(left+27,12,UI12,RGB(0x192a3a),gap-32,name);
        left+=gap;
    }
}
/* Cache the login name outside the painting path. The test desktop has
 * the same short account label on the builder and the target. */
static char account_name[64];
void glass_account(void){
    const struct passwd *p=ui.preview?NULL:getpwuid(geteuid());
    if(ui.preview)snprintf(account_name,sizeof account_name,"guest");
    else if(p&&p->pw_name&&*p->pw_name)snprintf(account_name,sizeof account_name,"%.63s",p->pw_name);
    else snprintf(account_name,sizeof account_name,"uid %u",(unsigned)geteuid());
}
static void battery(int x,int y){
    int pc=ui.status.battery,ac=ui.status.ac==1;
    /* A transparent cell with rolled chrome ends. Without a calibrated
     * reading only the charging lamp is live, never a made-up fill. */
    roundbox(x+21,y-3,4,7,1,RGB(0x455054));
    glass_ramp(x+22,y-2,2,5,0,WHITE,RGB(0x656969));
    roundbox(x,y-5,23,13,3,RGB(0xf7fdff));
    roundbox(x,y-6,23,13,3,RGB(0x253d49));
    glass_ramp(x+1,y-5,21,11,2,RGB(0xa7bac4),RGB(0x435561));
    glass_ramp(x+2,y-4,19,9,1,RGB(0x142631),RGB(0x475665));
    if(pc>0)glass_ramp(x+2,y-4,bound((pc*19+50)/100,1,19),9,1,
        pc<12?RGB(0xffbb72):RGB(0xcef274),pc<12?RGB(0xcd3917):RGB(0x4e921c));
    pane(x+2,y-4,19,4,1,WHITE,6);
    fill(x+2,y-5,19,1,WHITE);
    if(ac){
        for(int n=3;n>=0;n--){
            Pixel c=n>1?RGB(0x443414):RGB(0xffe477);
            int a=x+11+n;
            line(a+1,y-5,a-3,y,c);line(a-3,y,a+1,y,c);line(a+1,y,a-3,y+5,c);
        }
    }else if(ui.status.low){
        fill(x+10,y-4,3,6,RGB(0xffac83));fill(x+10,y+3,3,2,RGB(0xffac83));
    }else if(pc<0)fill(x+8,y,8,1,RGB(0xd7e0e3));
}
/* Rounded enamel signal bands. Precompute antialiasing once for both
 * the small panel icon and each entry in the network list. */
static int signal_bands(int db,int online){
    return !online?-1:db<=-110?0:db<-77?1:db<-62?2:3;
}
static void signal_meter(int cx,int cy,int db,int online,int lit){
    static unsigned char coverage[16][21];
    static int ready;
    int x=cx-10,y=cy-8;
    if(clip.y>=y+17||clip.y+clip.h<=y||clip.x>=x+21||clip.x+clip.w<=x)return;
    if(!ready){
        for(int j=0;j<16;j++)for(int i=0;i<21;i++){
            int count=0,band=0;
            for(int v=0;v<4;v++)for(int u=0;u<4;u++){
                int a=8*i+2*u-83,b=107-(8*j+2*v);
                if(a<0)a=-a;
                int d=a*a+b*b;
                if(d<=13*13){count++;continue;}
                for(int k=1;k<=3;k++){
                    int r=33*k+2;
                    if(a*7>b*8){
                        int dx=a-(r*12>>4),dy=b-(r*11>>4);
                        if(dx*dx+dy*dy>62)continue;
                    }else if(d<(r-8)*(r-8)||d>(r+8)*(r+8))continue;
                    count++;band=k;break;
                }
            }
            coverage[j][i]=(unsigned char)(count*4+band);
        }
        ready=1;
    }
    int bars=signal_bands(db,online);
    Pixel shadow=lit?RGB(0x143448):WHITE;
    for(int j=0;j<16;j++)for(int i=0;i<21;i++){
        unsigned dot=coverage[j][i];if(!dot)continue;
        int a=(int)(dot>>2)*2,band=(int)(dot&3);
        Pixel ink=band>bars?(lit?RGB(0x99bbce):RGB(0x8a9ba6)):
            lit?WHITE:j<3?RGB(0x296691):j<7?RGB(0x0d5582):RGB(0x123a57);
        pane(x+i,y+1+j,1,1,0,shadow,a*3/4);
        pane(x+i,y+j,1,1,0,ink,a);
    }
    if(!online){
        line(x+4,y+1,x+17,y+14,WHITE);
        line(x+3,y+1,x+16,y+14,ROSE);
    }
}
static void session_badge(int x){
    /* A live terminal and its activity lamp, the same size as the speaker. */
    int hot=active(LOG_MENU);
    roundbox(x,5,21,16,3,hot?RGB(0x1a425c):WHITE);
    roundbox(x,4,21,16,3,hot?WHITE:RGB(0x384f5d));
    glass_ramp(x+1,5,19,14,2,RGB(0xbecdd4),RGB(0x748a98));
    glass_ramp(x+2,6,17,12,1,RGB(0x0b1e2c),RGB(0x173649));
    pane(x+2,6,17,5,1,WHITE,4);
    for(int i=0;i<2;i++){
        line(x+4+i,9,x+7+i,12,RGB(0xdafff6));
        line(x+7+i,12,x+4+i,15,RGB(0xdafff6));
    }
    fill(x+9,15,5,1,RGB(0xb8ffea));
    disc(x+18,17,4,hot?WHITE:RGB(0x304a50));
    disc(x+18,17,3,RGB(0x279651));
    disc(x+18,16,2,RGB(0x6ee782));fill(x+17,15,2,1,WHITE);
}
static int start_key(void){
    int w=bound(49+width(SB,account_name),75,130);
    heading(ROOT_MENU,0,w+2);
    int held=active(ROOT_MENU);
    /* Enamel cap with a nickel rim and a darker seat beneath it. */
    roundbox(1,2,w,21,5,RGB(0xf6fbff));
    roundbox(1,1,w,21,5,RGB(0x192d3b));
    glass_ramp(2,2,w-2,19,4,RGB(0x86bcca),RGB(0x426373));
    glass_ramp(3,3,w-4,17,3,held?RGB(0x2c7183):RGB(0x195068),held?RGB(0x103448):RGB(0x173c51));
    if(held)glass_ramp(4,12,w-6,7,2,RGB(0x174152),RGB(0x277689));
    else{
        glass_ramp(3,3,w-4,10,3,RGB(0x699eac),RGB(0x37667a));
        fill(4,11,w-6,2,RGB(0x346277));
        glass_ramp(4,16,w-6,4,2,RGB(0x173e56),RGB(0x216581));
        fill(7,2,w-12,1,RGB(0xb0e3e8));
    }
    if(held)glass_ramp(29,19,w-39,1,0,RGB(0xfac779),RGB(0xed9d50));
    glass_art(ART_DISH,16,12,22);
    int x=29+(w-46-bound(width(SB,account_name),0,w-46))/2;
    elide(x,13+held,SB,RGB(0x0b2837),w-46,account_name);
    elide(x,12+held,SB,WHITE,w-46,account_name);
    arrow_mark(w-10,13+held,RGB(0x132e3b));arrow_mark(w-10,12+held,RGB(0xcde6f0));
    return w+5;
}
static int cap(int id,int x,int w,int art,const char *title){
    heading(id,x,w);
    int pressed=active(id);
    roundbox(x,3,w,20,4,RGB(0xe7edf0));
    roundbox(x,2,w,20,4,pressed?RGB(0x1c4050):RGB(0x687a89));
    if(pressed){
        glass_ramp(x+1,3,w-2,18,3,RGB(0x164e65),RGB(0x55a4c1));
        pane(x+2,4,w-4,8,2,WHITE,4);
    }else{
        glass_ramp(x+1,3,w-2,18,3,WHITE,RGB(0x9daeba));
        glass_ramp(x+2,4,w-4,16,2,RGB(0xf7fcfe),RGB(0xd8e0e8));
        glass_ramp(x+2,12,w-4,7,1,RGB(0xc2cdd7),RGB(0xe2e8eb));
    }
    glass_art(art,x+12,12+pressed,18);
    if(title)bar_text(id,x+24,title,UI12);
    else arrow_mark(x+w-8,12,ink(id));
    return x+w+1;
}
static int clock_key(int right,int meters){
    char time[64];
    if(meters==2)snprintf(time,sizeof time,"%.*s  %s",(int)strcspn(ui.status.day," "),ui.status.day,ui.status.clock);
    else snprintf(time,sizeof time,"%s",ui.status.clock);
    int w=width(UI12_B,time)+16,x=right-w;
    heading(CLOCK_MENU,x,w);
    roundbox(x,3,w,20,4,WHITE);
    roundbox(x,2,w,20,4,RGB(0x5d7280));
    glass_ramp(x+1,3,w-2,18,3,RGB(0x152632),RGB(0x899aa8));
    glass_ramp(x+2,4,w-4,16,2,RGB(0x091b23),active(CLOCK_MENU)?RGB(0x166583):RGB(0x1a4048));
    pane(x+3,5,w-6,8,2,WHITE,4);
    fill(x+6,5,w-12,1,RGB(0x516976));
    polished_window(x+2,4,w-4,16);
    label(x+8,13,UI12_B,RGB(0x0d222b),time);
    label(x+8,12,UI12_B,RGB(0xd0fff1),time);
    return x-3;
}
/* The clock, charge label and presence of a remote session can shift the
 * window buttons. Meter values and signal strength have fixed cells. Use
 * the actual last layout, including the user's choice of visible meters. */
void glass_mark_status(const Status *old){
    const Status *s=&ui.status;
    Rect quick=nav.headings[QUICK_MENU],meters=nav.headings[INFO_MENU];
    if(!quick.w||!!old->ssh!=!!s->ssh||strcmp(old->clock,s->clock)||strcmp(old->day,s->day)||
       (old->battery<0)!=(s->battery<0)||(s->battery>=0&&strcmp(old->charge,s->charge))){
        invalidate((Rect){147,0,WIDTH-147,GL_LINE});
        return;
    }
    if(old->battery!=s->battery||old->ac!=s->ac||old->low!=s->low)
        invalidate((Rect){quick.x+68,0,quick.w-68,GL_LINE});
    if(signal_bands(old->signal,old->online)!=signal_bands(s->signal,s->online))
        invalidate((Rect){quick.x+4,0,24,GL_LINE});
    if(meters.w){
        int cpu=old->cpu_pct!=s->cpu_pct,ram=old->free_kb/1024!=s->free_kb/1024;
        if(cpu||ram){
            int first=cpu?32:106,end=ram?meters.w:76;
            invalidate((Rect){meters.x+first,0,end-first,GL_LINE});
        }
    }
}
void glass_bar(void){
    glass_ramp(0,0,WIDTH,GL_LINE-1,0,RGB(0xf8fbfc),RGB(0xa6b6c3));
    cut_nickel(0,1,WIDTH,GL_LINE-3,1);
    fill(0,0,WIDTH,1,WHITE);
    fill(0,GL_LINE-2,WIDTH,1,RGB(0xcbdae3));
    fill(0,GL_LINE-1,WIDTH,1,RGB(0x526673));
    if(ui.app==DESK)pane(0,GL_LINE,WIDTH,2,0,BLACK,4);
    if(nav.open){ui.nhit=0;add(GL_ITEM+19,(Rect){0,0,WIDTH,HEIGHT});}
    memset(nav.headings,0,sizeof nav.headings);
    int left=start_key();
    left=cap(GO_MENU,left,71,ART_FOLDER,KL("Places","Папки"));
    int meters=desktop_meters(&ui.prefs);
    int crowded=task_count();
    for(unsigned flags=glass_windows()&~(1u<<FINDER);flags;flags>>=1)crowded+=(int)(flags&1u);
    if(crowded||ui.app==FINDER)left=cap(WINDOW_MENU,left,34,ART_WINDOWS,NULL);
    left+=3;
    int r=clock_key(798,(ui.prefs.v[PREF_METERS]==3&&crowded>=2)?0:meters);
    int w=33;
    if(ui.status.battery>=0)w+=width(UI12,ui.status.charge)+6;
    /* One continuous target for Wi-Fi, volume, battery and the arrow. */
    r-=w+71;heading(QUICK_MENU,r,w+71);
    signal_meter(r+16,12,ui.status.signal,ui.status.online,active(QUICK_MENU));
    glass_art(settings_volume()>0?ART_AUDIO:ART_QUIET,r+42,12,18);
    arrow_mark(r+61,12,ink(QUICK_MENU));
    if(ui.status.battery>=0)bar_text(QUICK_MENU,r+77,ui.status.charge,UI12);
    battery(r+71+w-29,12);
    divide(r-2);r-=3;
    if(ui.prefs.v[PREF_METERS]==3||meters==1){
        /* Fixed cells prevent every load change from shifting the labels,
         * neighboring windows or the target of an incoming mouse press. */
        int wide=meters==1?210:168;
        r-=wide;heading(INFO_MENU,r,wide);
        char cpu[12],memory[18],fps[16];
        if(ui.status.cpu_pct<0)strcpy(cpu,"--");
        else snprintf(cpu,sizeof cpu,"%d%%",bound(ui.status.cpu_pct,0,100));
        snprintf(memory,sizeof memory,"%d MiB",ui.status.free_kb/1024);
        int hot=active(INFO_MENU);
        Pixel labelink=hot?RGB(0xd9f2ff):RGB(0x364f5e);
        Pixel number=hot?WHITE:RGB(0x112a38);
        label(r+5,12,UI12,labelink,"CPU");
        label(r+35,12,UI12_B,number,cpu);
        label(r+77,12,UI12,labelink,"RAM");
        label(r+109,12,UI12_B,number,memory);
        if(meters==1){
            snprintf(fps,sizeof fps,"%d fps",bound((ui.status.fps10+5)/10,0,99));
            label(r+165,12,UI12,number,fps);
        }
    }
    if(ui.status.ssh>0){
        r-=30;heading(LOG_MENU,r,30);session_badge(r+3);
    }
    heading(SEARCH_MENU,r-28,28);
    if((ui.app==FINDER||glass_is_hidden(FINDER))&&!active(SEARCH_MENU)){
        roundbox(r-26,3,24,18,4,RGB(0xf3f9fc));
        roundbox(r-26,2,24,18,4,RGB(0x7b929e));
        glass_ramp(r-25,3,22,16,3,RGB(0x88a0af),RGB(0xd1e3ec));
    }
    glass_art(ART_MAGNIFIER,r-14,12,18);r-=28;
    r-=36;heading(LANGUAGE_MENU,r,36);
    bar_text(LANGUAGE_MENU,r+5,KL("EN","RU"),UI12_B);
    arrow_mark(r+28,12,ink(LANGUAGE_MENU));
    task_buttons(left,r);
    local_menus();
}
static int menu_glyph(int action){
    if(action>=CLICK_LOCAL){
        int id=action-CLICK_LOCAL;
        if(id==GL_SEARCH)return ART_MAGNIFIER;
        if(id==GL_ALL)return ART_SETTINGS;
        if(id==NOTE_WRITE)return ART_WRITE;
        if(id==NOTE_LANG)return ART_KEYBOARD;
        if(id==CALC_KEY)return ART_CALC;
        return -1;
    }
    if(action>=OPEN_PROGRAM)return glass_program_icon(action-OPEN_PROGRAM);
    if(action>=RESUME_APP)return glass_window_icon(action-RESUME_APP);
    if(action>=OPEN_APP)return glass_window_icon(action-OPEN_APP);
    if(action==OPEN_CONTROL+ABOUT_CONTROL||action==DO_HOME)return ART_LAPTOP;
    if(action>=OPEN_CONTROL){
        static const int art[]={ART_GENERAL,ART_SCREEN,ART_SPEAKER,ART_KEYBOARD,ART_MOUSE,
            ART_WIFI,ART_POWER,ART_DRIVE,ART_LAPTOP};
        int index=action-OPEN_CONTROL;
        return index<NITEMS(art)?art[index]:ART_GENERAL;
    }
    if(action==DO_SD||(action>=DO_FOLDER&&action<DO_FOLDER+NITEMS(work_folders)))return ART_FOLDER;
    if(action==DO_USB||action==DO_INTERNAL)return ART_DRIVE;
    if(action==DO_TRASH)return ART_TRASH;
    if(action==DO_LOG)return ART_SCREEN;
    if(action==DO_NEW)return ART_NOTES;
    return -1;
}
static void dock_panel(int x,int y,int w,int h){
    int a=bound(nav.anchor.x+nav.anchor.w/2,x+10,x+w-10);
    shadow(x,y,w,h,4,2);
    roundbox(x-1,y-1,w+2,h+2,5,RGB(0x607483));
    glass_ramp(x,y,w,h,4,RGB(0xfbfdff),RGB(0xe8eef2));
    fill(x+4,y,w-8,1,WHITE);
    for(int j=0;j<7;j++){
        fill(a-7+j,y+h+j,15-2*j,1,RGB(0x607483));
        fill(a-6+j,y+h+j,13-2*j,1,RGB(0xe8eef2));
    }
    y+=DOCK_PAD;
    for(int i=0;i<nav.count;i++){
        const Item *v=nav.items+i;
        if(v->rule){
            fill(x+6,y+1,w-12,1,RGB(0xbac9d3));
            fill(x+6,y+2,w-12,1,WHITE);
            y+=v->rule;
        }
        add(GL_ITEM+i,(Rect){x,y,w,DOCK_ROW});
        int hot=i==nav.active;
        if(hot){
            glass_ramp(x+2,y,w-4,DOCK_ROW,3,RGB(0x4c92b1),RGB(0x1e5574));
            fill(x+5,y+1,w-10,1,RGB(0x76b5cb));
        }
        label(x+10,y+DOCK_ROW/2,UI12,hot?WHITE:INK,v->name);
        if(v->key[0])right(x+w-10,y+DOCK_ROW/2,UI12,hot?WHITE:SLATE,v->key);
        y+=DOCK_ROW;
    }
}
/* Only menu item pixels change on hover. For an interior repaint, a
 * valid hit list and an opaque panel let us skip the covered window.
 * Menus changing size or opening have ui.nhit == 0 and take the normal
 * path. Always use the compositor for rounded edges and shadows. */
int glass_menu_interior(Rect r){
    if(!nav.open||!ui.nhit||ui.confirm||ui.tasks||ui.toast[0])return 0;
    int edge=nav.index==DOCK_MENU?2:0;
    int rim=edge?3:5;
    if(r.x<nav.l+edge||r.x+r.w>nav.l+nav.wide-edge||
       r.y<nav.top+rim||r.y+r.h>nav.top+nav.high-rim)return 0;
    int saved=ui.nhit;
    glass_menu_draw();
    ui.nhit=saved;
    return 1;
}
void glass_menu_draw(void){
    if(!nav.open)return;
    if(quick_open()){quick_draw();return;}
    if(nav.index==CLOCK_MENU){calendar_draw();return;}
    if(instrument_open()){shadow(nav.l,nav.top,nav.wide,nav.high,5,4);instrument_draw();return;}
    int x=nav.l,y=nav.top,w=nav.wide,h=nav.high;
    if(nav.index==DOCK_MENU){dock_panel(x,y,w,h);return;}
    shadow(x,y,w,h,5,3);
    glass_outline(x-1,y-1,w+2,h+2,5,RGB(0x8f9297));
    roundbox(x,y,w,h,5,RGB(0xfafafa));
    fill(x,y,w,8,RGB(0xfafafa));
    glass_ramp(x+1,y+1,24,h-3,0,RGB(0xe8edf1),RGB(0xdde5eb));
    fill(x+25,y+1,1,h-3,RGB(0xc5ced6));fill(x+26,y+1,1,h-3,WHITE);
    y+=4;
    for(int i=0;i<nav.count;i++){
        Item *v=nav.items+i;
        if(v->rule){fill(x+27,y+4,w-29,1,RGB(0xd2d3d7));y+=v->rule;}
        add(GL_ITEM+i,(Rect){x,y,w,21});
        if(y>=clip.y+clip.h||y+21<=clip.y||x>=clip.x+clip.w||x+w<=clip.x){y+=21;continue;}
        int hot=i==nav.active&&v->action;
        Pixel fg=hot?WHITE:v->action?black:RGB(0x70757b);
        if(hot)glass_ramp(x,y,w,21,0,RGB(0x5397bf),RGB(0x245f86));
        if(v->on){line(x+7,y+10,x+10,y+14,fg);line(x+10,y+14,x+16,y+5,fg);}
        else glass_art(menu_glyph(v->action),x+13,y+10,20);
        elide(x+32,y+10,SM,fg,w-48-width(UI12,v->key),v->name);
        if(v->key[0])right(x+w-10,y+10,UI12,fg,v->key);
        y+=21;
    }
}
