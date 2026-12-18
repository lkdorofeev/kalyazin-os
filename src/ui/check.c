#include "shell.h"
#include "../platform/battery-rail.h"
#include "wifi.h"
#include "workspace.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define REQUIRE(a) do{if(!(a)){fprintf(stderr,"self-test failed at %s:%d: %s\n",__FILE__,__LINE__,#a);return 7;}}while(0)
static void key(int code){
    input(NULL,EV_KEY,code,1);input(NULL,EV_KEY,code,0);present();
}
static void click(int x,int y){
    pointer(x,y);present();
    input(NULL,EV_KEY,BTN_LEFT,1);present();
    input(NULL,EV_KEY,BTN_LEFT,0);present();
}
static int snap(const char *dir,const char *name){
    pointer(773,460);spring();present();
    char out[PATH_MAX];if(pathjoin(out,sizeof out,dir,name))return -1;
    if(dump_panel(&ui.display,out))return -1;
    /* Full redraw of identical state must equal the incremental result. */
    size_t n=WIDTH*HEIGHT*2u;void *copy=malloc(n);if(!copy)return -1;
    memcpy(copy,ui.display.base,n);
    redraw();present();
    int status=memcmp(copy,ui.display.base,n);
    if(status){
        for(size_t i=0;i<n/2;i++)if(((Pixel*)copy)[i]!=((Pixel*)ui.display.base)[i]){
            fprintf(stderr,"incremental mismatch %s at %d,%d\n",name,(int)i%800,(int)i/800);break;
        }
    }
    free(copy);return status;
}
/* Exercise the public evdev path, including events delivered together.
 * No synthetic pointer calls and no open network or file descriptors. */
static int keyshot(const char *dir,const char *file){
    char path[PATH_MAX];
    if(!ui.cursor_hidden||!ui.keyboard||pathjoin(path,sizeof path,dir,file))return -1;
    uint32_t before=2166136261u;
    for(int k=0;k<WIDTH*HEIGHT;k++)before=(before^((Pixel *)ui.display.base)[k])*16777619u;
    if(dump_panel(&ui.display,path))return -1;
    redraw();present();
    uint32_t after=2166136261u;
    for(int k=0;k<WIDTH*HEIGHT;k++)after=(after^((Pixel *)ui.display.base)[k])*16777619u;
    return before!=after;
}
static void chord(int mod,int code){
    input(NULL,EV_KEY,mod,1);key(code);input(NULL,EV_KEY,mod,0);present();
}
static int tab_walk(void){
    int ids[104],n=ui.nhit;REQUIRE(n>0);
    for(int i=0;i<n;i++){
        ids[i]=ui.hit[i].id;
        for(int j=0;j<i;j++)REQUIRE(ids[i]!=ids[j]);
    }
    for(int i=0;i<n;i++){
        key(KEY_TAB);REQUIRE(ui.keyboard&&ui.nhit==n);
        int k=0;while(k<n&&ids[k]!=ui.focus)k++;
        REQUIRE(k<n);ids[k]=0;
    }
    int id=ui.focus;chord(KEY_LEFTSHIFT,KEY_TAB);key(KEY_TAB);REQUIRE(ui.focus==id);
    return n;
}
static int keyboard_test(const char *dir){
    go(DESK);present();
    int count=0,n=0;int x=ui.mx,y=ui.my;
    key(KEY_LEFT);REQUIRE(ui.focus==LAUNCH+DOCK_COUNT);
    key(KEY_RIGHT);REQUIRE(ui.focus==LAUNCH+1);
    key(KEY_F12);REQUIRE(ui.focus==APP_LIST);
    key(KEY_RIGHT);REQUIRE(ui.focus==SEARCH&&!keyshot(dir,"MenuKeys.raw"));
    key(KEY_ESC);REQUIRE(ui.focus==LAUNCH+1);
    n=tab_walk();REQUIRE(n>=14&&n==ui.nhit);count+=n;
    key(KEY_F5);REQUIRE(ui.focus==CONTROL_PANE);
    static const char *const sheets[PANE_COUNT]={"General.raw","Display.raw","Sound.raw","Keyboard.raw","Mouse.raw","Network.raw","BatteryPower.raw","Storage.raw","About.raw"};
    for(int i=0;i<PANE_COUNT;i++){
        REQUIRE(ui.focus==CONTROL_PANE+i&&!keyshot(dir,sheets[i]));
        n=tab_walk();REQUIRE(n==ui.nhit);count+=n;
        key(KEY_RIGHT);REQUIRE(ui.focus!=CONTROL_PANE+i);
        key(KEY_ESC);REQUIRE(ui.app==SETTINGS&&ui.focus==CONTROL_PANE+i);
        key(KEY_DOWN);
    }
    REQUIRE(ui.focus==CONTROL_PANE);
    key(KEY_ENTER);REQUIRE(ui.focus==CONTROL_OPTION+PREF_24H);
    key(KEY_RIGHT);REQUIRE(!strcmp(ui.status.clock,"15:30"));
    key(KEY_DOWN);key(KEY_RIGHT);REQUIRE(ui.prefs.v[PREF_ZONE]==1);
    key(KEY_DOWN);key(KEY_LEFT);REQUIRE(ui.prefs.v[PREF_METERS]==2);
    key(KEY_DOWN);key(KEY_ENTER);REQUIRE(ui.prefs.v[PREF_REDUCE]);
    key(KEY_2);key(KEY_RIGHT);REQUIRE(ui.focus==SLIDER_LIGHT);
    key(KEY_LEFT);key(KEY_RIGHT);key(KEY_DOWN);REQUIRE(ui.focus==CONTROL_OPTION+PREF_DIM);
    key(KEY_RIGHT);REQUIRE(ui.prefs.v[PREF_DIM]==1);
    key(KEY_3);key(KEY_RIGHT);REQUIRE(ui.focus==SLIDER_VOLUME);
    key(KEY_LEFT);key(KEY_RIGHT);REQUIRE(!keyshot(dir,"VolumeKeys.raw"));
    key(KEY_DOWN);REQUIRE(ui.focus==CONTROL_MUTE);key(KEY_ENTER);key(KEY_ENTER);
    key(KEY_4);key(KEY_RIGHT);key(KEY_RIGHT);key(KEY_DOWN);key(KEY_LEFT);
    REQUIRE(ui.prefs.v[PREF_DELAY]==1&&ui.prefs.v[PREF_RATE]==2);
    key(KEY_5);key(KEY_RIGHT);key(KEY_LEFT);key(KEY_DOWN);key(KEY_ENTER);
    REQUIRE(ui.prefs.v[PREF_SPEED]==1&&ui.prefs.v[PREF_ACCEL]);
    key(KEY_ENTER);REQUIRE(!ui.prefs.v[PREF_ACCEL]);
    key(KEY_DOWN);key(KEY_RIGHT);key(KEY_DOWN);key(KEY_RIGHT);key(KEY_DOWN);key(KEY_RIGHT);
    REQUIRE(ui.prefs.v[PREF_BUTTON]&&ui.prefs.v[PREF_WHEEL]&&ui.prefs.v[PREF_CURSOR]==0);
    key(KEY_HOMEPAGE);REQUIRE(!settings_test(dir));
    key(KEY_F5);key(KEY_7);key(KEY_RIGHT);REQUIRE(ui.focus==BATTERY_VIEW);
    key(KEY_ENTER);REQUIRE(ui.app==ENERGY);
    key(KEY_DOWN);REQUIRE(ui.focus==PANEL_SETTINGS);
    key(KEY_ENTER);REQUIRE(ui.app==SETTINGS);
    n=tab_walk();REQUIRE(n==ui.nhit);count+=n;
    REQUIRE(!settings_keys(dir));
    if(getenv("SMARTBOOK_ART2")||!access("/usr/share/smartbook/rt64-rev2.rle",R_OK)){
        REQUIRE(artwork_revision()==3);
        key(KEY_W);REQUIRE(ui.app==WALL&&artwork_choice()==3);
        key(KEY_LEFT);REQUIRE(artwork_choice()==2&&!keyshot(dir,"Wallpaper2.raw"));
        key(KEY_ESC);REQUIRE(ui.app==SETTINGS&&artwork_revision()==3);
        key(KEY_W);key(KEY_LEFT);key(KEY_ENTER);
        REQUIRE(ui.app==DESK&&artwork_revision()==2&&!artwork_load()&&artwork_revision()==2);
        key(KEY_F5);key(KEY_W);key(KEY_RIGHT);REQUIRE(artwork_choice()==3&&!keyshot(dir,"Wallpaper3.raw"));
        key(KEY_ENTER);REQUIRE(ui.app==DESK&&artwork_revision()==3&&!artwork_load()&&artwork_revision()==3);
        key(KEY_F5);puts("PASS Rev 3 default, artwork toggle, Escape, save and cold load of both revisions");
    }
    key(KEY_POWER);REQUIRE(ui.confirm==OFF&&ui.focus==CANCEL);
    key(KEY_RIGHT);REQUIRE(ui.focus==ACCEPT);
    key(KEY_LEFT);key(KEY_ENTER);REQUIRE(!ui.confirm);
    key(KEY_F9);key(KEY_RIGHT);REQUIRE(ui.focus==PANEL_SETTINGS);
    key(KEY_RIGHT);REQUIRE(ui.focus==PANEL_LOG);
    n=tab_walk();REQUIRE(n==ui.nhit);count+=n;
    key(KEY_F4);key(KEY_C);key(KEY_DOWN);REQUIRE(ui.focus==CALC_KEY+4);
    key(KEY_DOWN);key(KEY_RIGHT);key(KEY_ENTER); /* 5 */
    key(KEY_RIGHT);key(KEY_RIGHT);key(KEY_DOWN);key(KEY_ENTER); /* + */
    key(KEY_LEFT);key(KEY_ENTER); /* 3 */
    key(KEY_RIGHT);key(KEY_DOWN);key(KEY_ENTER); /* = */
    char s[32];chord(KEY_LEFTCTRL,KEY_C);
    REQUIRE(workspace_paste(s,sizeof s)==1&&!strcmp(s,"8"));
    key(KEY_UP);key(KEY_LEFT);key(KEY_6);key(KEY_X);key(KEY_3);key(KEY_ENTER);
    chord(KEY_LEFTCTRL,KEY_C);
    REQUIRE(workspace_paste(s,sizeof s)==2&&!strcmp(s,"18"));
    key(KEY_RIGHT);REQUIRE(!keyshot(dir,"CalcKeys.raw"));
    n=tab_walk();REQUIRE(n==ui.nhit);count+=n;
    key(KEY_F2);chord(KEY_LEFTALT,KEY_LEFT);REQUIRE(ui.focus==NOTE_ITEM);
    key(KEY_ENTER);REQUIRE(ui.focus==NOTE_TEXT&&!keyshot(dir,"EditKeys.raw"));
    chord(KEY_LEFTALT,KEY_LEFT);key(KEY_UP);REQUIRE(ui.focus==NOTE_NEW);
    key(KEY_RIGHT);REQUIRE(ui.focus==NOTE_SAVE);
    chord(KEY_LEFTALT,KEY_RIGHT);REQUIRE(ui.focus==NOTE_TEXT);
    key(KEY_END);key(KEY_LEFT);key(KEY_RIGHT);REQUIRE(ui.focus==NOTE_TEXT);
    n=tab_walk();REQUIRE(n==ui.nhit);count+=n;
    key(KEY_F6);n=tab_walk();REQUIRE(n==ui.nhit);count+=n;
    key(KEY_F7);n=tab_walk();REQUIRE(n==ui.nhit);count+=n;
    key(KEY_HOMEPAGE);REQUIRE(ui.app==DESK);
    /* An entire menu and control transition before the next panel flip. */
    int seq[]={KEY_F5,KEY_DOWN,KEY_DOWN,KEY_7,KEY_RIGHT,KEY_ENTER};
    for(int j=0;j<NITEMS(seq);j++){input(NULL,EV_KEY,seq[j],1);input(NULL,EV_KEY,seq[j],0);}
    present();REQUIRE(ui.app==ENERGY);
    key(KEY_HOMEPAGE);REQUIRE(ui.app==DESK&&ui.mx==x&&ui.my==y);
    printf("PASS keyboard alone, %d tab stops both ways, arrows, calculator, Wi-Fi, volume, Notes, status bar, modal and queued input\n",count);
    return 0;
}

static int glass_shot(const char *dir,const char *name){
    present();
    char path[PATH_MAX];
    if(pathjoin(path,sizeof path,dir,name)||dump_panel(&ui.display,path))return -1;
    size_t n=WIDTH*HEIGHT*2u;
    Pixel *copy=malloc(n);if(!copy)return -1;
    memcpy(copy,ui.display.base,n);
    redraw();present();
    int fail=memcmp(copy,ui.display.base,n);
    if(fail){
        for(unsigned i=0;i<WIDTH*HEIGHT;i++)if(copy[i]!=((Pixel*)ui.display.base)[i]){
            fprintf(stderr,"%s incremental difference x=%d y=%d\n",name,i%800,i/800);break;
        }
    }
    free(copy);return fail!=0;
}
static Rect target_for(int id){
    for(int i=ui.nhit-1;i>=0;i--)if(ui.hit[i].id==id)return ui.hit[i].r;
    return (Rect){0};
}
static int check_grid(void){
    static const int grid[]={
        4,2,3,1,-NOTES,-CALC,
        9,11,12,CAT_DISCORD,13,10,
        -GAME,CAT_RIVET,CAT_SIGNAL,CAT_TUX,CAT_RACER,CAT_KART,
        6,CAT_TERMINAL,
        5,-SETTINGS,-MONITOR,-ENERGY,-WALL,7
    };
    REQUIRE(catalog_size()==CAT_COUNT&&!catalog_available(14)&&!catalog_available(15));
    REQUIRE(target_for(GL_APPS_PREV).w&&target_for(GL_APPS_NEXT).w);
    for(int i=0;i<NITEMS(grid);i++){
        int v=grid[i],id=v<0?GL_DIRECT-v:PROGRAM_ENTRY+v;
        Rect r=target_for(id);
        REQUIRE(r.w&&r.h&&r.x+r.w/2==70+(i%20)%6*132&&r.y==58+(i%20)/6*84);
        REQUIRE(ui.focus==id);
        key(KEY_RIGHT);
    }
    REQUIRE(ui.focus==PROGRAM_ENTRY+4);
    key(KEY_LEFT);REQUIRE(ui.focus==PROGRAM_ENTRY+7);
    key(KEY_RIGHT);REQUIRE(ui.focus==PROGRAM_ENTRY+4);
    key(KEY_UP);REQUIRE(ui.focus==PROGRAM_ENTRY+5);
    key(KEY_DOWN);REQUIRE(ui.focus==PROGRAM_ENTRY+4);
    key(KEY_END);REQUIRE(ui.focus==PROGRAM_ENTRY+7);
    key(KEY_HOME);REQUIRE(ui.focus==PROGRAM_ENTRY+4);
    key(KEY_PAGEDOWN);REQUIRE(ui.focus==PROGRAM_ENTRY+5);
    key(KEY_PAGEUP);REQUIRE(ui.focus==PROGRAM_ENTRY+4);
    click(680,41);REQUIRE(ui.focus==PROGRAM_ENTRY+5);
    click(550,41);REQUIRE(ui.focus==PROGRAM_ENTRY+4);
    input(NULL,EV_REL,REL_WHEEL,-1);present();REQUIRE(ui.focus==PROGRAM_ENTRY+5);
    input(NULL,EV_REL,REL_WHEEL,1);present();REQUIRE(ui.focus==PROGRAM_ENTRY+4);
    key(KEY_DOWN);key(KEY_DOWN);key(KEY_DOWN);key(KEY_RIGHT);
    REQUIRE(ui.focus==PROGRAM_ENTRY+CAT_TERMINAL);
    REQUIRE(glass_program_icon(CAT_TERMINAL)==ART_TERMINAL);
    key(KEY_ENTER);REQUIRE(ui.program==CAT_TERMINAL+1);ui.program=0;
    click(202,338);REQUIRE(ui.program==CAT_TERMINAL+1);ui.program=0;
    key(KEY_J);key(KEY_A);key(KEY_V);key(KEY_A);
    REQUIRE(ui.focus==GL_FILTER&&!target_for(GL_APPS_NEXT).w);key(KEY_ESC);
    key(KEY_DOWN);key(KEY_RIGHT);key(KEY_RIGHT);REQUIRE(ui.focus==PROGRAM_ENTRY+12);
    key(KEY_RIGHT);REQUIRE(ui.focus==PROGRAM_ENTRY+CAT_DISCORD);
    key(KEY_ENTER);REQUIRE(ui.program==CAT_DISCORD+1);ui.program=0;
    click(466,172);REQUIRE(ui.program==CAT_DISCORD+1);ui.program=0;
    key(KEY_D);key(KEY_I);key(KEY_S);key(KEY_C);
    REQUIRE(ui.focus==PROGRAM_ENTRY+CAT_DISCORD&&glass_program_icon(CAT_DISCORD)==ART_DISCORD);
    key(KEY_ENTER);REQUIRE(ui.program==CAT_DISCORD+1);ui.program=0;
    key(KEY_ESC);
    REQUIRE(glass_programs(KEY,KEY_SPACE));present();
    int matched=0;
    for(int page=0;page<2;page++){
        REQUIRE(target_for(GL_APPS_NEXT).w);
        for(int i=0;i<ui.nhit;i++){
            int id=ui.hit[i].id;
            if((id>=PROGRAM_ENTRY&&id<PROGRAM_ENTRY+CAT_COUNT)||(id>=GL_DIRECT&&id<GL_FILTER)){
                matched++;
                REQUIRE(ui.hit[i].r.y+ui.hit[i].r.h<=392);
            }
        }
        key(KEY_PAGEDOWN);
    }
    REQUIRE(matched==NITEMS(grid));
    key(KEY_ESC);REQUIRE(ui.app==PROGRAMS&&ui.focus==PROGRAM_ENTRY+4);
    key(KEY_T);key(KEY_E);key(KEY_R);key(KEY_M);
    REQUIRE(ui.focus==PROGRAM_ENTRY+CAT_TERMINAL&&!target_for(GL_APPS_NEXT).w);
    key(KEY_ENTER);REQUIRE(ui.program==CAT_TERMINAL+1);ui.program=0;
    key(KEY_ESC);
    input(NULL,EV_KEY,KEY_LEFTALT,1);chord(KEY_LEFTCTRL,KEY_ENTER);input(NULL,EV_KEY,KEY_LEFTALT,0);
    REQUIRE(ui.program==CAT_TERMINAL+1);ui.program=0;
    puts("PASS 26 applications across two pages, wheel, page keys, arrow wrap, paging in search, Terminal tile and shortcut");
    return 0;
}
static int switch_target(void){
    REQUIRE(task_count()==3&&!ui.program&&!ui.tasks);
    for(int closing=0;closing<2;closing++){
        input(NULL,EV_KEY,KEY_LEFTALT,1);key(KEY_TAB);
        REQUIRE(ui.tasks);
        Rect r=target_for(TASK_ROW+1);
        REQUIRE(r.w>0&&r.h>0);
        pointer(r.x+r.w/2,r.y+r.h/2);present();
        REQUIRE(ui.hover==TASK_ROW+1);
        if(closing)key(KEY_F4);
        input(NULL,EV_KEY,KEY_LEFTALT,0);present();
        REQUIRE(!ui.tasks&&ui.program==10&&ui.resume==(closing?RESUME_QUIT:RESUME_SHOW));
        ui.program=ui.resume=0;present();
    }
    puts("PASS Alt release and Alt+F4 select the highlighted row after pointer motion");
    return 0;
}
static void secondary(int id){
    Rect r=target_for(id);
    pointer(r.x+r.w/2,r.y+r.h/2);present();
    input(NULL,EV_KEY,BTN_RIGHT,1);input(NULL,EV_KEY,BTN_RIGHT,0);present();
}
static int dock_controls(const char *dir){
    go(DESK);glass_reset();catalog_scan();ui.toast[0]=0;
    preferences_set(PREF_DOCK_SIZE,0);redraw();present();
    key(KEY_F4);REQUIRE(ui.app==CALC);
    secondary(GL_DOCK+7);REQUIRE(glass_menu_active());
    REQUIRE(!glass_shot(dir,"MDockMenu.raw"));
    Rect action=target_for(GL_ITEM);REQUIRE(action.w>=90&&action.w<=124&&action.h==19);
    click(action.x+42,action.y+8);
    REQUIRE(ui.app==DESK&&!glass_menu_active()&&glass_is_hidden(CALC));
    secondary(GL_DOCK+7);REQUIRE(glass_menu_active());
    action=target_for(GL_ITEM);REQUIRE(action.w>=90&&action.w<=124&&action.h==19);
    click(action.x+42,action.y+8);REQUIRE(ui.app==CALC&&!glass_menu_active());
    chord(KEY_LEFTALT,KEY_M);REQUIRE(glass_is_hidden(CALC));
    glass_key_focus(GL_DOCK+7);present();
    chord(KEY_LEFTSHIFT,KEY_F10);REQUIRE(glass_menu_active());
    key(KEY_DOWN);REQUIRE(!glass_shot(dir,"MDockQuit.raw"));key(KEY_ENTER);
    REQUIRE(ui.app==DESK&&!glass_is_hidden(CALC)&&!(glass_windows()&(1u<<CALC)));
    for(int i=0;i<GL_APPS;i++)REQUIRE(glass_dock_item(i)->app!=SETTINGS&&glass_dock_item(i)->app!=MONITOR);
    go(CALC);present();chord(KEY_LEFTALT,KEY_M);
    key(KEY_F11);REQUIRE(ui.tasks&&glass_is_hidden(CALC));
    chord(KEY_LEFTALT,KEY_F4);
    REQUIRE(ui.app==DESK&&!ui.tasks&&!glass_is_hidden(CALC)&&!(glass_windows()&(1u<<CALC)));
    go(CALC);present();secondary(GL_DOCK+7);
    REQUIRE(glass_menu_active());chord(KEY_LEFTCTRL,KEY_Q);
    REQUIRE(ui.app==DESK&&!glass_menu_active()&&!(glass_windows()&(1u<<CALC)));
    REQUIRE(!tasks_check());redraw();present();REQUIRE(!switch_target());
    REQUIRE(glass_dock_state(5,NULL)==SLOT_PARKED);
    secondary(GL_DOCK+5);key(KEY_DOWN);key(KEY_DOWN);
    chord(KEY_LEFTCTRL,KEY_Q);REQUIRE(!ui.program&&glass_menu_active());
    REQUIRE(!glass_shot(dir,"MDockJob.raw"));key(KEY_ENTER);
    REQUIRE(ui.program==3&&ui.resume==RESUME_QUIT&&task_count()==3);
    ui.program=ui.resume=0;
    secondary(GL_DOCK+2);key(KEY_DOWN);key(KEY_ENTER);
    REQUIRE(ui.program==10&&ui.resume==RESUME_SHOW);
    ui.program=ui.resume=0;
    REQUIRE(!tasks_check());
    REQUIRE(!game_tasks_check());
    redraw();present();
    glass_key_focus(GL_DOCK+2);key(KEY_MENU);REQUIRE(glass_menu_active());
    key(KEY_LEFT);key(KEY_LEFT);key(KEY_ESC);
    REQUIRE(!glass_menu_active()&&ui.focus==GL_DOCK&&!ui.program&&!ui.resume);
    puts("PASS dock context, right click and Shift+F10, show, minimize, close hidden, Ctrl+Q and parked app requests");
    return 0;
}
/* Exercise the same input and rendering paths as a running desktop. All
 * settings and captures are private to this test, including the audio level. */
static int planner_test(const char *dir){
    /* Controls tests have an isolated preview HOME and a fixed clock
     * (Sunday 13 December 2026). Never run against the desktop profile. */
    REQUIRE(ui.preview&&!ink_ru);
    char draft[PATH_MAX],date[PATH_MAX],leap[PATH_MAX],collision[PATH_MAX],line[128];
    REQUIRE(!pathjoin(draft,sizeof draft,ui.home,"Documents/Before planning.txt"));
    REQUIRE(!pathjoin(date,sizeof date,ui.home,"Documents/Plan 2026-12-14.txt"));
    REQUIRE(!pathjoin(leap,sizeof leap,ui.home,"Documents/Plan 2028-02-29.txt"));
    REQUIRE(!pathjoin(collision,sizeof collision,ui.home,"Documents/Plan 2026-12-15.txt"));
    key(KEY_F2);REQUIRE(ui.app==NOTES&&!save_text(draft,"check",5,0600)&&!open_document(draft));
    key(KEY_S);
    key(KEY_F12);key(KEY_LEFT);key(KEY_RIGHT);key(KEY_ENTER);
    REQUIRE(ui.app==NOTES&&ui.focus==NOTE_TEXT&&!glass_menu_active());
    REQUIRE(!read_line(draft,line,sizeof line)&&!strcmp(line,"checks"));
    REQUIRE(access(date,F_OK)&&errno==ENOENT);
    chord(KEY_LEFTSHIFT,KEY_M);key(KEY_E);key(KEY_E);key(KEY_T);key(KEY_SPACE);
    key(KEY_A);key(KEY_T);key(KEY_SPACE);key(KEY_9);
    REQUIRE((note_days(2026*12+11)&(1u<<14))&&!glass_shot(dir,"MPlanDraft.raw"));
    chord(KEY_LEFTCTRL,KEY_S);
    REQUIRE(!read_line(date,line,sizeof line)&&!strcmp(line,"Meet at 9"));
    key(KEY_ESC);REQUIRE(ui.app==DESK);
    char also[PATH_MAX];
    REQUIRE(!pathjoin(also,sizeof also,ui.home,"Documents/Plan 2026-12-21.txt"));
    const char *extra="Обзор проекта";
    REQUIRE(!save_text(also,extra,strlen(extra),0600));
    note_excerpt(2026*12+11,21,line,sizeof line);REQUIRE(!strcmp(line,extra));
    REQUIRE(!pathjoin(also,sizeof also,ui.home,"Documents/Plan 2026-12-16.txt"));
    REQUIRE(!symlink(draft,also)&&!(note_days(2026*12+11)&(1u<<16)));
    note_excerpt(2026*12+11,16,line,sizeof line);REQUIRE(!line[0]);
    key(KEY_F12);key(KEY_LEFT);
    Rect grid=target_for(GL_ITEM+17);REQUIRE(grid.w==210&&grid.h%6==0);
    int x=grid.x+45,y=grid.y+grid.h/3+10;
    pointer(x-30,y);present();uint64_t before=ui.display.bytes;
    pointer(x,y);present();REQUIRE(ui.display.bytes-before<9000);
    click(x,y);key(KEY_DOWN);key(KEY_UP);REQUIRE(!glass_shot(dir,"MPlanDay.raw"));
    Rect note=target_for(GL_ITEM+3);REQUIRE(note.w);
    click(note.x+27,note.y+11);REQUIRE(ui.app==NOTES&&ui.focus==NOTE_TEXT);
    key(KEY_0);chord(KEY_LEFTCTRL,KEY_S);
    REQUIRE(!read_line(date,line,sizeof line)&&!strcmp(line,"Meet at 90"));
    chord(KEY_LEFTCTRL,KEY_Z);chord(KEY_LEFTCTRL,KEY_S);
    REQUIRE(!read_line(date,line,sizeof line)&&!strcmp(line,"Meet at 9"));
    /* Page-stepping from the 31st restores that anchor after short months. */
    key(KEY_F12);key(KEY_LEFT);key(KEY_END);key(KEY_RIGHT);key(KEY_LEFT);
    for(int i=0;i<13;i++)key(KEY_PAGEDOWN);
    input(NULL,EV_REL,REL_WHEEL,-1);present();
    REQUIRE(!glass_shot(dir,"MPlanLeap.raw"));key(KEY_ENTER);
    key(KEY_A);chord(KEY_LEFTCTRL,KEY_S);
    REQUIRE(!read_line(leap,line,sizeof line)&&!strcmp(line,"a"));
    /* A second writer winning first save must not be overwritten. */
    key(KEY_F12);key(KEY_LEFT);key(KEY_HOME);key(KEY_RIGHT);key(KEY_RIGHT);key(KEY_ENTER);
    key(KEY_X);REQUIRE(!save_text(collision,"other",5,0600));
    key(KEY_F12);key(KEY_LEFT);key(KEY_RIGHT);key(KEY_ENTER);
    REQUIRE(ui.app==NOTES&&ui.toast[0]&&!read_line(collision,line,sizeof line)&&!strcmp(line,"other"));
    chord(KEY_LEFTCTRL,KEY_A);chord(KEY_LEFTCTRL,KEY_C);
    REQUIRE(workspace_paste(line,sizeof line)==1&&!strcmp(line,"x"));
    input(NULL,EV_KEY,KEY_LEFTSHIFT,1);chord(KEY_LEFTCTRL,KEY_S);input(NULL,EV_KEY,KEY_LEFTSHIFT,0);
    key(KEY_ESC);REQUIRE(ui.app==DESK);
    /* Monday-first selection under the Russian calendar. */
    ink_ru=1;redraw();present();key(KEY_F12);key(KEY_LEFT);
    grid=target_for(GL_ITEM+17);
    click(grid.x+15,grid.y+grid.h/2+10);key(KEY_LEFT);key(KEY_RIGHT);
    REQUIRE(!glass_shot(dir,"MPlanDayRU.raw"));key(KEY_ENTER);
    chord(KEY_LEFTCTRL,KEY_A);chord(KEY_LEFTCTRL,KEY_C);
    REQUIRE(workspace_paste(line,sizeof line)==(int)strlen(extra)&&!strcmp(line,extra));
    key(KEY_ESC);ink_ru=0;redraw();present();
    puts("PASS calendar draft handoff, hover damage, click, Enter, wheel, leap day, EN/RU, marks and conflict recovery");
    return 0;
}
int controls_test(const char *dir){
    if(!ui.preview||!ui.diagnostic||!glass_mode)return 1;
    CpuSample c={0};
    REQUIRE(status_cpu(&c,"cpu 10 1 10 79 0 0 0 0")==-1);
    REQUIRE(status_cpu(&c,"cpu 20 3 20 149 5 2 1 0 17 13")==25);
    REQUIRE(status_cpu(&c,"invalid")==-1);
    REQUIRE(status_cpu(&c,"cpu 20 3 20 249 5 2 1 0")==0);
    REQUIRE(status_cpu(&c,"cpu 120 3 20 249 5 2 1 0")==100);
    REQUIRE(status_cpu(&c,"cpu 0 0 1 1")==-1);
    go(DESK);ui.toast[0]=0;ui.cursor_hidden=1;
    preferences_set(PREF_DOCK_SIZE,0);redraw();present();
    REQUIRE(ui.prefs.v[PREF_METERS]==3);
    REQUIRE(!glass_shot(dir,"MTop.raw"));
    Status initial=ui.status;
    ui.status.cpu_pct=100;ui.status.free_kb=113*1024;
    strcpy(ui.status.power,"Full");status_power(&ui.status,-1,"Normal","1 100 3 0 0 0 0 0");
    redraw();present();REQUIRE(!glass_shot(dir,"MTopMax.raw"));
    ui.status.cpu_pct=4;ui.status.free_kb=87*1024;
    settings_quick(SLIDER_VOLUME,0);redraw();present();
    REQUIRE(!glass_shot(dir,"MTopCharge.raw"));
    ui.status.ssh=1;redraw();present();REQUIRE(!glass_shot(dir,"MTopRemote.raw"));
    ui.status.signal=-85;redraw();present();REQUIRE(!glass_shot(dir,"MTopWeak.raw"));
    ui.status.online=0;redraw();present();REQUIRE(!glass_shot(dir,"MTopOffline.raw"));
    ui.status.signal=initial.signal;ui.status.online=initial.online;redraw();present();
    /* The charge text, battery cell, speaker and Wi-Fi share one hit region. */
    chord(KEY_LEFTALT,KEY_DOWN);Rect tray=target_for(ui.focus);
    REQUIRE(tray.w>=134&&tray.y==0&&tray.h==GL_LINE);key(KEY_ESC);
    int points[]={12,42,tray.w-14,tray.w-46};
    for(int i=0;i<NITEMS(points);i++){
        click(tray.x+points[i],11);
        REQUIRE(glass_menu_active()&&target_for(GL_ITEM).w==261);
        REQUIRE(target_for(GL_ITEM+8).h==33&&!target_for(GL_ITEM+9).w);
        if(i==2)REQUIRE(!glass_shot(dir,"MQuickFull.raw"));
        key(KEY_ESC);REQUIRE(!glass_menu_active());
    }
    chord(KEY_LEFTALT,KEY_DOWN);key(KEY_UP);key(KEY_LEFT);key(KEY_LEFT);
    REQUIRE(glass_menu_active()&&target_for(GL_ITEM).h==30&&!target_for(GL_ITEM+1).w);
    key(KEY_ENTER);REQUIRE(ui.log&&!glass_menu_active());ui.log=0;
    chord(KEY_LEFTALT,KEY_DOWN);key(KEY_UP);key(KEY_LEFT);key(KEY_LEFT);
    ui.status.ssh=2;glass_session_update();present();
    REQUIRE(!glass_shot(dir,"MRemote.raw"));
    Rect count=target_for(GL_ITEM);click(count.x+46,count.y+count.h/2);
    REQUIRE(ui.log&&!glass_menu_active());ui.log=0;
    chord(KEY_LEFTALT,KEY_DOWN);key(KEY_UP);key(KEY_LEFT);key(KEY_LEFT);
    REQUIRE(glass_menu_active());
    ui.status.ssh=0;glass_session_update();redraw();present();REQUIRE(!glass_menu_active());
    settings_quick(SLIDER_VOLUME,55);ui.status=initial;redraw();present();
    chord(KEY_LEFTALT,KEY_DOWN);
    REQUIRE(glass_menu_active());
    int icon=ui.focus;
    REQUIRE(icon>=GL_TOP&&icon<GL_ITEM);
    Rect handle={0};
    for(int j=0;j<ui.nhit;j++)if(ui.hit[j].id==icon)handle=ui.hit[j].r;
    REQUIRE(handle.w>0);
    REQUIRE(!glass_shot(dir,"MControls.raw"));
    key(KEY_HOME);key(KEY_LEFT);REQUIRE(settings_light()==PANEL_DIM);
    key(KEY_END);key(KEY_RIGHT);REQUIRE(settings_light()==PANEL_BRIGHT);
    key(KEY_LEFT);key(KEY_LEFT);REQUIRE(settings_light()==14);
    key(KEY_DOWN);key(KEY_RIGHT);REQUIRE(settings_volume()==60);
    key(KEY_SPACE);REQUIRE(glass_menu_active()&&settings_volume()==0);
    REQUIRE(!glass_shot(dir,"MVolume.raw"));
    key(KEY_TAB);key(KEY_ENTER);REQUIRE(settings_volume()==60);
    chord(KEY_LEFTSHIFT,KEY_TAB);key(KEY_END);REQUIRE(settings_volume()==100);
    key(KEY_HOME);REQUIRE(settings_volume()==0);
    key(KEY_ESC);REQUIRE(!glass_menu_active()&&ui.app==DESK);
    click(handle.x+8,13);REQUIRE(glass_menu_active());
    int x=WIDTH-308-7,y=GL_LINE;
    click(x+54+114,y+123);REQUIRE(settings_volume()==50);
    input(NULL,EV_REL,REL_WHEEL,1);present();REQUIRE(settings_volume()==55);
    input(NULL,EV_KEY,BTN_LEFT,1);pointer(0,0);present();
    REQUIRE(glass_menu_active()&&!settings_volume()&&settings_light()==14);
    pointer(WIDTH-1,HEIGHT-1);present();input(NULL,EV_KEY,BTN_LEFT,0);present();
    REQUIRE(glass_menu_active()&&settings_volume()==100);
    click(x+24,y+111);REQUIRE(!settings_volume());
    click(x+24,y+111);REQUIRE(settings_volume()==100);
    click(x+54,y+63);REQUIRE(settings_light()==12);
    pointer(x+54+114,y+63);input(NULL,EV_KEY,BTN_LEFT,1);
    pointer(x+290,y+171);present();input(NULL,EV_KEY,BTN_LEFT,0);present();
    REQUIRE(glass_menu_active()&&settings_light()==16&&ui.app==DESK);
    click(x+54+114,y+63);REQUIRE(settings_light()==14);
    click(x+54+125,y+123);REQUIRE(settings_volume()==55);
    REQUIRE(!glass_shot(dir,"MLevels.raw"));
    click(x+100,y+164);REQUIRE(glass_menu_active()&&ui.app==DESK);
    REQUIRE(!wifi_check()&&settings_nearby(0)&&settings_nearby(0)->connected==1);
    REQUIRE(!glass_shot(dir,"MQuickList.raw"));
    Rect connected=target_for(GL_ITEM+4);REQUIRE(connected.h>0);
    click(connected.x+57,connected.y+8);REQUIRE(ui.app==DESK&&glass_menu_active());
    pointer(x+100,y+164);present();key(KEY_ESC);REQUIRE(glass_menu_active());
    key(KEY_RIGHT);key(KEY_DOWN);key(KEY_ENTER);
    REQUIRE(!glass_menu_active()&&ui.app==SETTINGS&&glass_settings_page()==WIFI_CONTROL&&ui.focus==WIFI_KEY);
    REQUIRE(!glass_shot(dir,"MQuickNetwork.raw"));key(KEY_ESC);
    chord(KEY_LEFTALT,KEY_DOWN);REQUIRE(glass_menu_active());
    key(KEY_UP);key(KEY_LEFT);
    REQUIRE(target_for(GL_ITEM).h==26&&!target_for(GL_ITEM+1).w);
    REQUIRE(!glass_shot(dir,"MPerformance.raw"));key(KEY_ENTER);
    REQUIRE(ui.app==MONITOR&&!glass_menu_active());
    REQUIRE(glass_window().w==584&&!glass_shot(dir,"MMonitor.raw"));
    chord(KEY_LEFTALT,KEY_Z);REQUIRE(glass_window().w==WIDTH&&!glass_shot(dir,"MMonitorLarge.raw"));
    chord(KEY_LEFTALT,KEY_Z);
    key(KEY_F12);REQUIRE(!glass_shot(dir,"MUser.raw"));key(KEY_ENTER);
    REQUIRE(ui.app==SETTINGS&&!glass_menu_active());
    chord(KEY_LEFTALT,KEY_DOWN);key(KEY_UP);key(KEY_ENTER);
    REQUIRE(ui.app==ENERGY&&!glass_menu_active());
    REQUIRE(glass_window().w==502&&!glass_shot(dir,"MBattery.raw"));
    strcpy(ui.status.power,"Full");ui.status.ac=1;
    status_power(&ui.status,-1,"Normal","1 100 3 0 0 0 0 0");redraw();present();
    REQUIRE(ui.status.battery==100&&!glass_shot(dir,"MBatteryFull.raw"));
    strcpy(ui.status.power,"Charging");
    status_power(&ui.status,-1,"Normal","1 42 2 162080 187000 183990 32 0");redraw();present();
    REQUIRE(ui.status.source==BAT_LAST&&!glass_shot(dir,"MBatteryLast.raw"));
    strcpy(ui.status.power,"Discharging");ui.status.ac=0;
    status_power(&ui.status,-1,"Low","1 -1 4 0 0 0 0 1");redraw();present();
    REQUIRE(ui.status.low&&ui.status.battery<0&&!glass_shot(dir,"MBatteryLow.raw"));
    status_power(&ui.status,-1,"Normal","1 74 1 162080 175050 174998 48 0");redraw();present();
    REQUIRE(!glass_shot(dir,"MBatteryUnplugged.raw"));
    chord(KEY_LEFTALT,KEY_Z);REQUIRE(glass_window().w==WIDTH&&!glass_shot(dir,"MBatteryLarge.raw"));
    chord(KEY_LEFTALT,KEY_Z);
    chord(KEY_LEFTALT,KEY_DOWN);click(81,260);REQUIRE(!glass_menu_active()&&ui.app==ENERGY);
    go(DESK);glass_reset();present();
    open_trash();present();REQUIRE(!trash_test(dir));
    chord(KEY_LEFTCTRL,KEY_SPACE);
    REQUIRE(ui.app==FINDER&&glass_window().w==536&&glass_can_zoom());
    REQUIRE(!glass_shot(dir,"MFind.raw"));key(KEY_END);
    REQUIRE(ui.app==FINDER&&ui.focus>=SEARCH_ROW);
    chord(KEY_LEFTALT,KEY_Z);REQUIRE(glass_window().w==WIDTH&&!glass_shot(dir,"MFindLarge.raw"));
    chord(KEY_LEFTALT,KEY_Z);key(KEY_HOME);
    REQUIRE(ui.focus==SEARCH_ROW&&glass_window().w==536);
    key(KEY_W);key(KEY_B);key(KEY_LEFT);key(KEY_E);
    REQUIRE(target_for(GL_ERASE).w>0&&target_for(SEARCH_ROW).w>0);
    REQUIRE(!glass_shot(dir,"MFindWeb.raw"));
    key(KEY_DELETE);key(KEY_BACKSPACE);chord(KEY_LEFTCTRL,KEY_U);
    REQUIRE(!target_for(GL_ERASE).w);
    key(KEY_Z);key(KEY_Z);key(KEY_Z);key(KEY_Z);
    REQUIRE(!target_for(SEARCH_ROW).w&&!glass_shot(dir,"MFindEmpty.raw"));
    Rect clear=target_for(GL_ERASE);REQUIRE(clear.w>0);
    click(clear.x+clear.w/2,clear.y+clear.h/2);
    REQUIRE(target_for(SEARCH_ROW).w&&!target_for(GL_ERASE).w);
    key(KEY_D);key(KEY_I);key(KEY_S);key(KEY_C);
    REQUIRE(ui.focus==SEARCH_ROW&&!glass_shot(dir,"MFindDiscord.raw"));
    key(KEY_ENTER);REQUIRE(ui.program==CAT_DISCORD+1);ui.program=0;
    chord(KEY_LEFTCTRL,KEY_U);
    key(KEY_C);key(KEY_A);key(KEY_L);key(KEY_C);
    chord(KEY_LEFTALT,KEY_M);REQUIRE(glass_is_hidden(FINDER));
    REQUIRE(!target_for(GL_RUNNING+FINDER).w);
    chord(KEY_LEFTCTRL,KEY_SPACE);
    REQUIRE(ui.app==FINDER&&target_for(GL_ERASE).w);
    key(KEY_ESC);REQUIRE(ui.app==FINDER&&!target_for(GL_ERASE).w);
    key(KEY_ESC);REQUIRE(ui.app==DESK&&!glass_is_hidden(FINDER));
    chord(KEY_LEFTCTRL,KEY_SPACE);chord(KEY_LEFTCTRL,KEY_SPACE);
    REQUIRE(ui.app==DESK&&!glass_is_hidden(FINDER));
    key(KEY_F12);key(KEY_RIGHT);
    REQUIRE(!glass_shot(dir,"MPlaces.raw"));key(KEY_ESC);
    key(KEY_F12);key(KEY_LEFT);REQUIRE(!glass_shot(dir,"MClock.raw"));
    Rect next_month=target_for(GL_ITEM+1);REQUIRE(next_month.w==26);
    click(next_month.x+10,next_month.y+10);REQUIRE(glass_menu_active());
    REQUIRE(!glass_shot(dir,"MJanuary.raw"));key(KEY_PAGEUP);key(KEY_PAGEUP);
    key(KEY_HOME);key(KEY_ESC);REQUIRE(!glass_menu_active()&&ui.app==DESK);
    key(KEY_F7);REQUIRE(ui.app==GUIDE&&glass_window().w==640&&!check_guide());
    REQUIRE(!glass_shot(dir,"MGuide.raw"));key(KEY_0);REQUIRE(!glass_shot(dir,"MGuide0.raw"));
    key(KEY_8);REQUIRE(!glass_shot(dir,"MGuideInternet.raw"));
    chord(KEY_LEFTALT,KEY_Z);REQUIRE(glass_window().w==WIDTH);chord(KEY_LEFTALT,KEY_Z);
    key(KEY_F7);REQUIRE(ui.app==DESK);
    key(KEY_F6);REQUIRE(ui.app==PROGRAMS&&!check_grid()&&!glass_shot(dir,"MApps.raw"));
    key(KEY_ESC);REQUIRE(ui.app==DESK);
    puts("PASS single Control Panel, live terminal, Wi-Fi bands, battery target, Places and User Guide");
    puts("PASS floating Search, caret, clear, results, end, zoom, minimize, restore, Escape and shared status menu");
    REQUIRE(!dock_controls(dir));
    puts("PASS quick controls, drag capture, click and wheel, mute restore, keyboard, Wi-Fi, power, monitor and CPU samples");
    REQUIRE(!planner_test(dir));
    return 0;
}
/* Cross every seam between icons. Time only the interactive path. Compare
 * selected rendered frames to a forced repaint outside the timed section. */
int launcher_test(void){
    if(!ui.preview)return 1;
    go(DESK);ui.prefs.v[PREF_STYLE]=STYLE_MAVERICKS;ink_theme(1);cursor_style(1);
    go(PROGRAMS);present();
    size_t len=ui.display.pitch*HEIGHT;
    void *saved=malloc(len);
    if(!saved)return 2;
    enum { COUNT=300 };
    int us[COUNT],large=0,checks=0;
    long long elapsed=0;uint64_t traffic=0;
    for(int i=0;i<COUNT;i++){
        int sweep=i/75,offset=i%75;
        int x=(sweep&1)?796-11*offset:3+11*offset;
        int y=84+sweep*84+offset%12;
        uint64_t bytes=ui.display.bytes;
        int64_t start=ns();
        pointer(x,y);spring();present();
        int dt=(int)((ns()-start)/1000);
        uint64_t cost=ui.display.bytes-bytes;
        if(cost>len/2)large++;
        traffic+=cost;elapsed+=dt;
        int k=i;
        while(k&&us[k-1]>dt){us[k]=us[k-1];k--;}
        us[k]=dt;
        if(i%23==0||offset==74){
            memcpy(saved,ui.display.base,len);redraw();present();
            if(memcmp(saved,ui.display.base,len)){
                fprintf(stderr,"launcher hover mismatch step %d x=%d y=%d\n",i,x,y);
                free(saved);return 3;
            }
            checks++;
        }
    }
    /* Both locales must repaint labels on a warm, completely settled grid.
     * Compare only a static label, excluding panel, pointer and icons. */
    key(KEY_HOME);redraw();present();
    int language=ink_ru;
    const size_t span=ui.display.pitch*19,at=ui.display.pitch*116;
    memcpy(saved,(char*)ui.display.base+at,span);
    ink_ru=!language;redraw();present();
    REQUIRE(memcmp(saved,(char*)ui.display.base+at,span)!=0);
    ink_ru=language;redraw();present();
    REQUIRE(!memcmp(saved,(char*)ui.display.base+at,span));
    puts("PASS cached launcher labels change language and restore pixel for pixel");
    free(saved);
    printf("Launcher sweep backend=memory bpp=%d steps=%d mean_us=%lld p95_us=%d max_us=%d large_redraws=%d bytes=%llu exact_checks=%d\n",
        ui.display.bpp,COUNT,elapsed/COUNT,us[COUNT*95/100-1],us[COUNT-1],large,(unsigned long long)traffic,checks);
    return 0;
}
static void settle_dock(void){
    for(int j=0;j<48;j++)spring();
    present();
}
int glass_test(const char *dir){
    if(!ui.preview)return 1;
    go(DESK);
    REQUIRE(preferences_set(PREF_STYLE,STYLE_MAVERICKS)>=0&&glass_mode);
    ui.cursor_hidden=0;ui.keyboard=ui.focus=0;ui.toast[0]=0;
    pointer(627,328);redraw();REQUIRE(!glass_shot(dir,"MDesk.raw"));
    {
        /* Both arrows and pointer use the same persisted desktop value. */
        Rect language=target_for(GL_TOP+12);REQUIRE(language.w==36);
        click(language.x+9,12);REQUIRE(glass_menu_active());
        REQUIRE(!glass_shot(dir,"MLanguage.raw"));
        key(KEY_DOWN);key(KEY_ENTER);
        DesktopProfile lang;
        REQUIRE(ink_ru&&desktop_load(&lang,ui.home)==1&&lang.v[PREF_LANGUAGE]);
        key(KEY_F6);key(KEY_T);key(KEY_E);key(KEY_R);key(KEY_M);
        REQUIRE(ui.app==PROGRAMS&&ui.focus==PROGRAM_ENTRY+CAT_TERMINAL);
        key(KEY_ESC);key(KEY_ESC);REQUIRE(ui.app==DESK);
        key(KEY_F12);REQUIRE(!glass_shot(dir,"MUserRU.raw"));key(KEY_ESC);
        REQUIRE(!strcmp(ui.status.day,"Вс 13 дек"));
        key(KEY_F12);key(KEY_LEFT);REQUIRE(!glass_shot(dir,"MClockRU.raw"));key(KEY_ESC);
        glass_settings_at(DISPLAY_CONTROL);redraw();present();
        REQUIRE(ui.app==SETTINGS&&target_for(COLOR_MODE).w>0&&!glass_shot(dir,"MDisplayRU.raw"));
        int rev=artwork_revision();
        key(KEY_W);REQUIRE(ui.app==WALL&&artwork_choice()==rev);
        REQUIRE(target_for(GL_TOP+12).w==36&&!target_for(HOME).w);
        REQUIRE(!glass_shot(dir,"MWallRU.raw"));
        key(KEY_F12);REQUIRE(glass_menu_active());key(KEY_ESC);
        if(target_for(WALL_TWO).w&&target_for(WALL_THREE).w){
            key(KEY_LEFT);REQUIRE(artwork_choice()==2);
            key(KEY_RIGHT);REQUIRE(artwork_choice()==3);
        }
        Rect back=target_for(WALL_BACK);REQUIRE(back.h==25);
        click(back.x+1,back.y+1);REQUIRE(ui.app==SETTINGS&&artwork_revision()==rev);
        question(REBOOT,restart_message(ui.drive));present();
        REQUIRE(ui.nhit==2&&ui.focus==CANCEL&&!glass_shot(dir,"MRestartRU.raw"));
        key(KEY_RIGHT);REQUIRE(ui.focus==ACCEPT&&!glass_shot(dir,"MRestartAcceptRU.raw"));
        key(KEY_ESC);REQUIRE(!ui.confirm);
        key(KEY_F12);key(KEY_ESC);
        click(language.x+9,12);key(KEY_UP);key(KEY_ENTER);
        REQUIRE(!ink_ru&&desktop_load(&lang,ui.home)==1&&!lang.v[PREF_LANGUAGE]);
        REQUIRE(!glass_shot(dir,"MDisplayColors.raw"));
        key(KEY_W);REQUIRE(ui.app==WALL&&!glass_shot(dir,"MWall.raw"));
        key(KEY_ESC);REQUIRE(ui.app==SETTINGS&&artwork_revision()==rev);
        question(OFF,"Save your work before shutting down.");present();
        Rect cancel=target_for(CANCEL);REQUIRE(cancel.w&&cancel.h==25);
        pointer(cancel.x+4,cancel.y+4);input(NULL,EV_KEY,BTN_LEFT,1);
        REQUIRE(ui.down==CANCEL&&!glass_shot(dir,"MShutdownDown.raw"));
        pointer(cancel.x-2,cancel.y);input(NULL,EV_KEY,BTN_LEFT,0);
        REQUIRE(ui.confirm==OFF&&!glass_shot(dir,"MShutdown.raw"));
        click(cancel.x+4,cancel.y+4);REQUIRE(!ui.confirm);
        go(DESK);pointer(627,328);redraw();present();
    }
    click(762,62);REQUIRE(ui.program==5&&!strcmp(ui.document,ui.home));
    ui.program=0;click(747,148);
    const char *drvpath,*drvarg,*drvtitle;
    REQUIRE(ui.program==OPEN_INTERNAL&&!ui.document[0]);
    REQUIRE(!program_info(ui.program,&drvpath,&drvarg,&drvtitle));
    REQUIRE(!strcmp(drvpath,"/usr/bin/smartdesk")&&!strcmp(drvarg,"--internal"));
    ui.program=0;key(KEY_UP);REQUIRE(ui.focus==GL_INTERNAL);
    key(KEY_UP);REQUIRE(ui.focus==GL_SD);key(KEY_ENTER);
    REQUIRE(ui.program==5&&!strcmp(ui.document,ui.home));
    ui.program=0;key(KEY_DOWN);REQUIRE(ui.focus==GL_INTERNAL);key(KEY_ENTER);
    REQUIRE(ui.program==OPEN_INTERNAL&&!ui.document[0]);
    ui.program=0;key(KEY_DOWN);REQUIRE(ui.focus==GL_DOCK);
    key(KEY_F12);key(KEY_RIGHT);key(KEY_UP);key(KEY_UP);key(KEY_ENTER);
    REQUIRE(ui.program==OPEN_INTERNAL&&!ui.document[0]);
    ui.program=0;
    REQUIRE(preferences_set(PREF_DRIVES,0)>=0);redraw();present();
    REQUIRE(!target_for(GL_SD).w&&!target_for(GL_INTERNAL).w);
    key(KEY_F12);key(KEY_RIGHT);key(KEY_UP);key(KEY_UP);key(KEY_UP);key(KEY_ENTER);
    REQUIRE(ui.program==OPEN_INTERNAL&&!ui.document[0]);ui.program=0;
    REQUIRE(preferences_set(PREF_DRIVES,1)>=0);
    for(int k=DRIVE_NAND;k<=DRIVE_TRIAL;k++){
        ui.drive=k;redraw();present();
        REQUIRE(!target_for(GL_INTERNAL).w&&program_info(OPEN_INTERNAL,&drvpath,&drvarg,&drvtitle));
        click(762,62);REQUIRE(ui.program==6&&!ui.document[0]);ui.program=0;
        key(KEY_UP);REQUIRE(ui.focus==GL_SD);key(KEY_DOWN);REQUIRE(ui.focus==GL_DOCK);
        key(KEY_F12);key(KEY_RIGHT);key(KEY_UP);key(KEY_ENTER);
        REQUIRE(ui.program==5&&!strcmp(ui.document,ui.media));ui.program=0;ui.document[0]=0;
    }
    ui.drive=DRIVE_SD;redraw();present();
    puts("PASS SD Card and Internal Flash in Files, keyboard, Places and no duplicate NAND drive");
    key(KEY_F12);key(KEY_RIGHT);key(KEY_ENTER);
    REQUIRE(ui.program==5&&!strcmp(ui.document,ui.home));
    ui.program=0;ui.document[0]=0;open_place(FILE_USB);
    REQUIRE(ui.program==5&&!strcmp(ui.document,ui.media));ui.program=0;ui.document[0]=0;
    Rect bin=target_for(GL_DOCK+GL_APPS-1);REQUIRE(bin.w>0);
    click(bin.x+bin.w/2,bin.y+bin.h/2);REQUIRE(ui.app==FILES&&trash_window()&&!ui.program&&glass_window().w<WIDTH);
    REQUIRE(!trash_test(dir));REQUIRE(ui.app==DESK);
    Rect file_icon=target_for(GL_DOCK);REQUIRE(file_icon.w>0);
    click(file_icon.x+file_icon.w/2,file_icon.y+file_icon.h/2);REQUIRE(ui.program==5&&!ui.document[0]);ui.program=0;
    pointer(627,328);settle_dock();
    for(int k=0;k<62;k++){
        pointer(33+12*k,422);spring();present();
        if(k%4==0)REQUIRE(!glass_shot(dir,"MMove.raw"));
    }
    pointer(627,328);settle_dock();
    key(KEY_LEFT);REQUIRE(ui.focus==GL_DOCK+GL_APPS-1);
    key(KEY_LEFT);settle_dock();REQUIRE(!glass_shot(dir,"MDock.raw"));
    REQUIRE(ui.focus==GL_DOCK+8);key(KEY_F12);key(KEY_ENTER);REQUIRE(ui.app==SETTINGS);
    REQUIRE(!glass_shot(dir,"MPreferences.raw"));
    Rect before=glass_window();
    pointer(before.x+156,before.y+11);
    input(NULL,EV_KEY,BTN_LEFT,1);pointer(ui.mx-36,ui.my+16);present();
    input(NULL,EV_KEY,BTN_LEFT,0);present();
    Rect moved=glass_window();
    REQUIRE(moved.x==before.x-36&&moved.y==before.y+16);
    REQUIRE(!glass_shot(dir,"MDrag.raw"));
    click(moved.x+moved.w-39,moved.y+11);REQUIRE(glass_window().w==WIDTH);
    click(WIDTH-39,GL_LINE+11);REQUIRE(glass_window().w==moved.w);
    click(moved.x+moved.w-61,moved.y+11);REQUIRE(ui.app==DESK&&glass_is_hidden(SETTINGS));
    Rect task=target_for(GL_RUNNING+SETTINGS);
    REQUIRE(task.w>=12&&task.h>0&&task.x>=180&&task.x+task.w<530);
    click(task.x+task.w/2,task.y+task.h/2);REQUIRE(ui.app==SETTINGS);
    click(moved.x+moved.w-17,moved.y+11);REQUIRE(ui.app==DESK&&!glass_is_hidden(SETTINGS));
    key(KEY_F5);
    pointer(moved.x+156,moved.y+11);input(NULL,EV_KEY,BTN_LEFT,1);
    pointer(ui.mx+36,ui.my-16);present();input(NULL,EV_KEY,BTN_LEFT,0);present();
    REQUIRE(glass_window().x==before.x&&glass_window().y==before.y);
    static const char *const names[PANE_COUNT]={"MGeneral.raw","MDisplays.raw","MSound.raw","MKeyboard.raw","MMouse.raw","MNetwork.raw","MEnergy.raw","MStorage.raw","MSystem.raw"};
    for(int j=0;j<PANE_COUNT;j++){
        key(KEY_1+j);REQUIRE(ui.app==SETTINGS);
        REQUIRE(!glass_shot(dir,names[j]));
    }
    key(KEY_5);REQUIRE(ui.focus==CONTROL_OPTION+PREF_SPEED);
    int speed=ui.prefs.v[PREF_SPEED];
    key(KEY_RIGHT);REQUIRE(ui.prefs.v[PREF_SPEED]==speed+1);
    key(KEY_LEFT);REQUIRE(ui.prefs.v[PREF_SPEED]==speed);
    REQUIRE(!glass_shot(dir,"MTrackpad.raw"));
    key(KEY_9);chord(KEY_LEFTALT,KEY_M);
    REQUIRE(ui.app==DESK&&glass_is_hidden(SETTINGS)&&switch_count()==1);
    key(KEY_F11);REQUIRE(ui.tasks);key(KEY_ENTER);
    REQUIRE(ui.app==SETTINGS&&ui.focus==GL_ALL&&!ui.tasks);
    chord(KEY_LEFTALT,KEY_LEFT);REQUIRE(ui.focus==CONTROL_OPTION+PREF_SPEED);
    chord(KEY_LEFTALT,KEY_RIGHT);REQUIRE(ui.focus==GL_ALL);
    key(KEY_F12);REQUIRE(glass_menu_active());
    for(int k=0;k<3;k++)key(KEY_RIGHT);
    REQUIRE(!glass_shot(dir,"MWindowMenu.raw"));key(KEY_RIGHT);
    REQUIRE(!glass_shot(dir,"MWindowView.raw"));key(KEY_ENTER);
    REQUIRE(!glass_menu_active()&&ui.focus==CONTROL_OPTION+PREF_SPEED);
    chord(KEY_LEFTALT,KEY_RIGHT);REQUIRE(ui.focus==GL_ALL);
    key(KEY_1);key(KEY_ENTER);REQUIRE(glass_settings_modal());
    REQUIRE(!glass_shot(dir,"MChoose.raw"));
    key(KEY_ESC);key(KEY_ESC);REQUIRE(ui.app==SETTINGS);
    chord(KEY_LEFTCTRL,KEY_F);key(KEY_R);key(KEY_E);key(KEY_P);
    REQUIRE(ui.focus==GL_SEARCH&&!glass_shot(dir,"MSearch.raw"));
    key(KEY_ENTER);REQUIRE(ui.focus==CONTROL_OPTION+PREF_DELAY);
    /* Bare S, B and W search on the overview, not scan, power or wallpaper. */
    key(KEY_ESC);key(KEY_S);key(KEY_O);key(KEY_U);key(KEY_N);key(KEY_D);
    REQUIRE(ui.focus==GL_SEARCH);key(KEY_ENTER);REQUIRE(glass_settings_page()==SOUND_CONTROL);
    key(KEY_ESC);key(KEY_B);key(KEY_A);key(KEY_T);key(KEY_ENTER);
    REQUIRE(ui.app==SETTINGS&&glass_settings_page()==POWER_CONTROL);
    REQUIRE(!glass_shot(dir,"MPowerSleep.raw"));
    ui.focus=CONTROL_OPTION+PREF_COUNT;ui.keyboard=1;
    key(KEY_ENTER);REQUIRE(glass_settings_modal());
    REQUIRE(!glass_shot(dir,"MPowerTimeout.raw"));
    key(KEY_DOWN);key(KEY_ENTER);REQUIRE(!glass_settings_modal());
    key(KEY_LEFT);REQUIRE(!glass_settings_modal());
    key(KEY_ESC);key(KEY_W);key(KEY_I);key(KEY_F);key(KEY_I);key(KEY_DOWN);
    REQUIRE(ui.focus==GL_SECTION+WIFI_CONTROL);
    key(KEY_ESC);key(KEY_D);key(KEY_I);key(KEY_S);key(KEY_P);
    key(KEY_L);key(KEY_A);key(KEY_Y);key(KEY_S);key(KEY_ENTER);
    REQUIRE(glass_settings_page()==DISPLAY_CONTROL);
    key(KEY_ESC);key(KEY_M);key(KEY_O);key(KEY_U);key(KEY_S);key(KEY_E);
    key(KEY_SPACE);chord(KEY_LEFTSHIFT,KEY_7);key(KEY_SPACE);key(KEY_P);key(KEY_ENTER);
    REQUIRE(glass_settings_page()==MOUSE_CONTROL);
    key(KEY_ESC);key(KEY_ESC);REQUIRE(ui.app==DESK);
    key(KEY_F12);REQUIRE(glass_menu_active());
    REQUIRE(!glass_shot(dir,"MMenu.raw"));
    key(KEY_RIGHT);key(KEY_DOWN);
    REQUIRE(!glass_shot(dir,"MFile.raw"));
    key(KEY_ESC);REQUIRE(!glass_menu_active()&&ui.app==DESK);
    key(KEY_F6);REQUIRE(ui.app==PROGRAMS&&ui.focus==PROGRAM_ENTRY+4);
    REQUIRE(!glass_shot(dir,"MApps.raw"));
    click(70,87);REQUIRE(ui.program==5&&!ui.document[0]);ui.program=0;
    for(int i=0;i<6;i++){
        uint64_t a=ui.display.bytes;
        pointer(130+i*132,86);present();
        REQUIRE(ui.display.bytes-a<WIDTH*HEIGHT/2);
        pointer(70+i*132,85);present();
        REQUIRE(ui.display.bytes-a<WIDTH*HEIGHT/2);
    }
    REQUIRE(!glass_shot(dir,"MHover.raw"));
    key(KEY_PAGEDOWN);REQUIRE(!glass_shot(dir,"MUtilities.raw"));
    key(KEY_U);key(KEY_S);key(KEY_E);key(KEY_R);key(KEY_SPACE);
    REQUIRE(ui.app==PROGRAMS&&!ui.program&&ui.focus==PROGRAM_ENTRY+7);
    key(KEY_G);REQUIRE(!ui.program&&ui.focus==PROGRAM_ENTRY+7&&!target_for(GL_APPS_NEXT).w);
    key(KEY_ESC);
    key(KEY_C);key(KEY_O);key(KEY_N);key(KEY_T);key(KEY_R);key(KEY_O);key(KEY_L);key(KEY_SPACE);key(KEY_P);
    REQUIRE(ui.app==PROGRAMS&&!ui.program&&ui.focus==GL_DIRECT+SETTINGS);
    key(KEY_ESC);
    key(KEY_T);key(KEY_U);key(KEY_X);
    REQUIRE(!glass_shot(dir,"MTux.raw"));
    for(int i=CAT_TUX;i<=CAT_KART;i++){
        REQUIRE(ui.focus==PROGRAM_ENTRY+i);
        key(KEY_ENTER);REQUIRE(ui.program==i+1);ui.program=0;
        key(KEY_RIGHT);
    }
    key(KEY_ESC);REQUIRE(ui.app==PROGRAMS);
    key(KEY_R);key(KEY_A);key(KEY_C);key(KEY_I);key(KEY_N);key(KEY_G);
    REQUIRE(ui.focus==PROGRAM_ENTRY+CAT_RACER);
    key(KEY_RIGHT);REQUIRE(ui.focus==PROGRAM_ENTRY+CAT_KART);
    key(KEY_ENTER);REQUIRE(ui.program==CAT_KART+1);ui.program=0;
    key(KEY_ESC);key(KEY_B);key(KEY_A);key(KEY_T);
    REQUIRE(ui.focus==GL_DIRECT+ENERGY);
    key(KEY_ESC);key(KEY_T);key(KEY_E);key(KEY_X);key(KEY_T);
    REQUIRE(ui.focus==PROGRAM_ENTRY+2);
    key(KEY_RIGHT);REQUIRE(ui.focus==GL_DIRECT+NOTES);
    key(KEY_ESC);
    key(KEY_C);key(KEY_A);key(KEY_L);key(KEY_ENTER);REQUIRE(ui.app==CALC);
    key(KEY_2);key(KEY_KPASTERISK);key(KEY_9);key(KEY_ENTER);key(KEY_6);key(KEY_SLASH);key(KEY_8);key(KEY_ENTER);
    REQUIRE(!glass_shot(dir,"MCalculator.raw"));
    key(KEY_F12);for(int i=0;i<3;i++)key(KEY_RIGHT);
    REQUIRE(!glass_shot(dir,"MCalcFile.raw"));
    key(KEY_RIGHT);key(KEY_ENTER);
    char number[16];REQUIRE(workspace_paste(number,sizeof number)==4&&!strcmp(number,"0.75"));
    ui.toast[0]=0;redraw();present();chord(KEY_LEFTALT,KEY_Z);
    REQUIRE(glass_window().w==WIDTH&&!glass_shot(dir,"MCalculatorLarge.raw"));
    chord(KEY_LEFTALT,KEY_Z);chord(KEY_LEFTALT,KEY_M);
    REQUIRE(ui.app==DESK&&glass_is_hidden(CALC));
    chord(KEY_LEFTALT,KEY_TAB);REQUIRE(ui.app==CALC&&!ui.tasks&&!ui.resume);
    chord(KEY_LEFTALT,KEY_M);key(KEY_F5);key(KEY_5);chord(KEY_LEFTALT,KEY_M);
    REQUIRE(!tasks_check());key(KEY_F11);
    REQUIRE(ui.tasks&&switch_count()==5&&!glass_shot(dir,"MSwitch.raw"));
    key(KEY_END);key(KEY_ENTER);REQUIRE(ui.app==CALC&&!ui.tasks&&!ui.resume);
    REQUIRE(!tasks_check());chord(KEY_LEFTALT,KEY_TAB);REQUIRE(ui.app==SETTINGS&&ui.focus==CONTROL_OPTION+PREF_SPEED);
    chord(KEY_LEFTALT,KEY_F4);REQUIRE(ui.app==DESK);
    key(KEY_F6);
    key(KEY_N);key(KEY_O);key(KEY_T);key(KEY_ENTER);REQUIRE(ui.app==NOTES);
    REQUIRE(!glass_shot(dir,"MNotes.raw"));
    Rect edit=target_for(NOTE_TEXT),save=target_for(NOTE_SAVE);
    REQUIRE(edit.w&&save.w);
    pointer(save.x+8,save.y+8);present();
    pointer(edit.x+8,edit.y+8);
    REQUIRE(ui.hover==NOTE_TEXT&&!ui.full&&!ui.count);
    present();REQUIRE(!glass_shot(dir,"MNotesPointer.raw"));
    chord(KEY_LEFTCTRL,KEY_N);key(KEY_R);key(KEY_A);key(KEY_D);key(KEY_I);key(KEY_O);
    key(KEY_SPACE);key(KEY_T);key(KEY_E);key(KEY_L);key(KEY_E);key(KEY_S);key(KEY_C);key(KEY_O);key(KEY_P);key(KEY_E);
    Rect paper=glass_window();
    pointer(paper.x+203,paper.y+107);input(NULL,EV_KEY,BTN_LEFT,1);
    pointer(paper.x+240,paper.y+107);input(NULL,EV_KEY,BTN_LEFT,0);present();
    REQUIRE(!glass_shot(dir,"MNoteSelection.raw"));
    key(KEY_F12);for(int i=0;i<4;i++)key(KEY_RIGHT);
    REQUIRE(!glass_shot(dir,"MNoteEdit.raw"));key(KEY_ESC);
    chord(KEY_LEFTCTRL,KEY_C);char sample[32];
    REQUIRE(workspace_paste(sample,sizeof sample)==5&&!strcmp(sample,"radio"));
    chord(KEY_LEFTALT,KEY_Z);REQUIRE(!glass_shot(dir,"MNotesLarge.raw"));chord(KEY_LEFTALT,KEY_Z);
    key(KEY_ESC);REQUIRE(ui.app==DESK);
    key(KEY_F5);key(KEY_1);key(KEY_ENTER);key(KEY_DOWN);key(KEY_ENTER);
    REQUIRE(!glass_mode&&ui.app==SETTINGS);
    printf("PASS appearance switch, window controls, menus, magnification, Preferences search and 9 panes\n");
    return 0;
}

int selftest(const char *dir){
    if(mkdir(dir,0700)&&errno!=EEXIST)return 1;
    REQUIRE(calc_check()==0);
    REQUIRE(!wifi_check());
    REQUIRE(preferences_test()==0);
    REQUIRE(desktop_glass(&ui.prefs));
    REQUIRE(preferences_set(PREF_STYLE,STYLE_ORIGINAL)==1);
    REQUIRE(panel_step(-60)==12&&panel_step(0)==12&&panel_step(26)==13&&panel_step(50)==14);
    REQUIRE(panel_step(75)==15&&panel_step(100)==16&&panel_step(130)==16);
    REQUIRE(key_ascii(KEY_A,0)=='a'&&key_ascii(KEY_F,1)=='F'&&key_ascii(KEY_MINUS,1)=='_');
    REQUIRE(snap(dir,"Home.raw")==0);
    click(195,18);REQUIRE(ui.app==PROGRAMS);
    REQUIRE(snap(dir,"Apps.raw")==0);
    const char *bin,*opt,*title;
    REQUIRE(!program_info(2,&bin,&opt,&title)&&!strcmp(opt,"paint")&&!strcmp(bin,"/usr/bin/smartdesk"));
    REQUIRE(program_info(0,&bin,&opt,&title)<0&&program_info(CAT_COUNT+1,&bin,&opt,&title)<0);
    REQUIRE(!program_info(13,&bin,&opt,&title)&&!strcmp(opt,"--open")&&!strcmp(bin,"/usr/bin/smart-courier"));
    REQUIRE(!program_info(14,&bin,&opt,&title)&&!strcmp(opt,"telegram")&&!strcmp(bin,"/usr/bin/smart-net"));
    REQUIRE(!program_info(CAT_DISCORD+1,&bin,&opt,&title)&&!opt&&
        !strcmp(title,"Discord")&&!strcmp(bin,"/usr/bin/smart-discord"));
    key(KEY_ESC);REQUIRE(ui.app==DESK);
    key(KEY_F6);REQUIRE(ui.focus==PROGRAM_ENTRY+4);
    key(KEY_DOWN);key(KEY_RIGHT);key(KEY_RIGHT);key(KEY_RIGHT);key(KEY_RIGHT);key(KEY_RIGHT);key(KEY_ENTER);
    REQUIRE(!program_info(ui.program,&bin,&opt,&title)&&!strcmp(opt,"youtube")&&!strcmp(bin,"/usr/bin/smart-net"));
    ui.program=0;key(KEY_LEFT);key(KEY_LEFT);key(KEY_LEFT);key(KEY_LEFT);key(KEY_DOWN);key(KEY_SPACE);
    REQUIRE(!program_info(ui.program,&bin,&opt,&title)&&!strcmp(opt,"drive")&&!strcmp(bin,"/usr/bin/smart-arcade"));
    ui.program=0;click(70,398);REQUIRE(!program_info(ui.program,&bin,&opt,&title)&&!opt&&!strcmp(bin,"/usr/bin/smart-ml"));
    ui.program=0;click(334,304);REQUIRE(!program_info(ui.program,&bin,&opt,&title)&&!strcmp(opt,"rush")&&!strcmp(bin,"/usr/bin/smart-arcade"));
    ui.program=0;click(730,304);REQUIRE(!program_info(ui.program,&bin,&opt,&title)&&!opt&&!strcmp(bin,"/usr/bin/sb-tuxkart"));
    ui.program=0;click(202,398);REQUIRE(!program_info(ui.program,&bin,&opt,&title)&&!opt&&!strcmp(bin,"/usr/bin/sb-terminal"));
    ui.program=0;click(680,60);REQUIRE(ui.focus==PROGRAM_ENTRY+5&&!snap(dir,"AppsTools.raw"));
    key(KEY_PAGEUP);REQUIRE(ui.focus==PROGRAM_ENTRY+4);
    key(KEY_PAGEDOWN);REQUIRE(ui.focus==PROGRAM_ENTRY+5);
    click(730,116);REQUIRE(ui.app==GUIDE&&!check_guide());
    REQUIRE(snap(dir,"Guide.raw")==0);
    key(KEY_DOWN);REQUIRE(ui.focus==GUIDE_ITEM+1);
    click(106,245);REQUIRE(ui.focus==GUIDE_ITEM+4);
    key(KEY_6);REQUIRE(ui.focus==GUIDE_ITEM+5&&!snap(dir,"GuideGame.raw"));
    key(KEY_0);REQUIRE(ui.focus==GUIDE_ITEM+9&&!snap(dir,"GuideVideo.raw"));
    key(KEY_ESC);REQUIRE(ui.app==PROGRAMS);
    click(598,210);REQUIRE(ui.program==14);ui.program=0;
    click(334,210);REQUIRE(ui.program==13);ui.program=0;
    click(466,210);REQUIRE(ui.program==CAT_DISCORD+1);ui.program=0;
    ui.keyboard=1;ui.focus=PROGRAM_ENTRY+12;key(KEY_RIGHT);REQUIRE(ui.focus==PROGRAM_ENTRY+CAT_DISCORD);
    key(KEY_RIGHT);REQUIRE(ui.focus==PROGRAM_ENTRY+13);
    key(KEY_LEFT);key(KEY_ENTER);REQUIRE(ui.program==CAT_DISCORD+1);ui.program=0;
    REQUIRE(!program_info(CAT_ARCADE+1,&bin,&opt,&title)&&!opt);
    ui.program=0;key(KEY_F6);REQUIRE(ui.app==DESK);
    key(KEY_F9);REQUIRE(ui.app==MONITOR&& !snap(dir,"Monitor.raw"));key(KEY_ESC);
    key(KEY_W);key(KEY_E);key(KEY_B);REQUIRE(ui.app==FINDER&&!snap(dir,"Search.raw"));
    key(KEY_ENTER);REQUIRE(ui.program==10);ui.program=0;
    key(KEY_ESC);key(KEY_ESC);REQUIRE(ui.app==DESK);
    click(223,423);REQUIRE(ui.program==10);ui.program=0;
    REQUIRE(!tasks_check());redraw();present();REQUIRE(!switch_target());
    input(NULL,EV_KEY,KEY_LEFTALT,1);key(KEY_TAB);
    REQUIRE(ui.tasks&&!snap(dir,"Tasks.raw"));
    key(KEY_TAB);input(NULL,EV_KEY,KEY_LEFTALT,0);
    REQUIRE(!ui.tasks&&ui.resume&&ui.program==10);
    ui.resume=ui.program=0;present();
    key(KEY_F11);REQUIRE(ui.tasks);click(560,250);REQUIRE(!ui.tasks&&ui.resume);
    ui.resume=ui.program=0;present();
    key(KEY_POWER);REQUIRE(ui.tasks&&!ui.confirm);key(KEY_ESC);
    key(KEY_F5);REQUIRE(ui.app==SETTINGS);
    dispatch(CONFIRM_OFF);REQUIRE(ui.tasks&&!ui.confirm);key(KEY_ESC);
    dispatch(CONFIRM_RESTART);REQUIRE(ui.tasks&&!ui.confirm&&!snap(dir,"Guard.raw"));key(KEY_ESC);
    ui.confirm=REBOOT;dispatch(ACCEPT);REQUIRE(ui.tasks&&!ui.confirm);key(KEY_ESC);
    key(KEY_ESC);REQUIRE(ui.app==DESK);
    REQUIRE(!tasks_check());ui.toast[0]=0;present();
    pointer(149,410);
    for(int i=0;i<38;i++){spring();present();}
    REQUIRE(ui.lift[0]==(7<<16));
    input(NULL,EV_KEY,BTN_LEFT,1);pointer(126,334);input(NULL,EV_KEY,BTN_LEFT,0);
    REQUIRE(ui.app==DESK);
    click(297,413);REQUIRE(ui.app==NOTES);
    int keys[]={KEY_T,KEY_H,KEY_E,KEY_SPACE,KEY_L,KEY_A,KEY_K,KEY_E,KEY_SPACE,KEY_I,KEY_S,
        KEY_SPACE,KEY_F,KEY_R,KEY_O,KEY_Z,KEY_E,KEY_N,KEY_DOT};
    for(int j=0;j<NITEMS(keys);j++){
        if(j==0)ui.seat.down[KEY_LEFTSHIFT]=1;
        key(keys[j]);ui.seat.down[KEY_LEFTSHIFT]=0;
    }
    input(NULL,EV_KEY,KEY_ENTER,2);input(NULL,EV_KEY,KEY_F,2);
    key(KEY_ENTER);key(KEY_ENTER);key(KEY_6);key(KEY_4);key(KEY_SPACE);key(KEY_M);
    ui.seat.down[KEY_LEFTCTRL]=1;key(KEY_S);ui.seat.down[KEY_LEFTCTRL]=0;
    REQUIRE(snap(dir,"Notes.raw")==0);
    char path[PATH_MAX],line[100];
    REQUIRE(!pathjoin(path,sizeof path,ui.home,"Documents/Note 001.txt"));
    REQUIRE(!read_line(path,line,sizeof line)&&!strcmp(line,"The lake is frozen."));
    char selected[128];
    pointer(227,132);input(NULL,EV_KEY,BTN_LEFT,1);pointer(228+width(REG,"The lake"),132);
    input(NULL,EV_KEY,BTN_LEFT,0);
    ui.seat.down[KEY_LEFTCTRL]=1;key(KEY_C);ui.seat.down[KEY_LEFTCTRL]=0;
    REQUIRE(workspace_paste(selected,sizeof selected)==8&&!strcmp(selected,"The lake"));
    key(KEY_RIGHT);ui.seat.down[KEY_LEFTCTRL]=1;key(KEY_END);key(KEY_SPACE);ui.seat.down[KEY_LEFTCTRL]=0;
    key(KEY_ENTER);key(KEY_J);key(KEY_P);key(KEY_T);key(KEY_H);key(KEY_J);
    ui.seat.down[KEY_LEFTCTRL]=1;key(KEY_A);key(KEY_C);ui.seat.down[KEY_LEFTCTRL]=0;
    REQUIRE(workspace_paste(selected,sizeof selected)>10&&strstr(selected,"озеро"));
    REQUIRE(!snap(dir,"NoteLang.raw"));
    key(KEY_END);ui.seat.down[KEY_LEFTCTRL]=1;key(KEY_SPACE);key(KEY_S);ui.seat.down[KEY_LEFTCTRL]=0;
    dispatch(NOTE_WRITE);REQUIRE(ui.program==3&&!strcmp(ui.document,path));
    ui.program=0;ui.document[0]=0;
    puts("PASS drag selection, shared clipboard, Cyrillic input, Write handoff");
    key(KEY_ESC);REQUIRE(ui.app==DESK);
    key(KEY_N);key(KEY_O);key(KEY_T);key(KEY_E);key(KEY_SPACE);key(KEY_0);
    REQUIRE(ui.app==FINDER&&!snap(dir,"Documents.raw"));key(KEY_ENTER);
    REQUIRE(ui.program==5&&!strcmp(ui.document,path));ui.document[0]=0;ui.program=0;
    key(KEY_ESC);key(KEY_ESC);
    click(149,412);REQUIRE(ui.program==5);ui.program=0;
    key(KEY_F1);REQUIRE(ui.program==5);ui.program=0;
    key(KEY_F);key(KEY_I);key(KEY_L);key(KEY_ENTER);REQUIRE(ui.program==5);ui.program=0;
    key(KEY_ESC);go(FILES);present();REQUIRE(ui.app==FILES);
    click(105,144);REQUIRE(snap(dir,"Files.raw")==0);
    click(120,145);click(84,424);click(225,422);
    for(int i=0;i<8;i++){ui_tick();present();}
    REQUIRE(!pathjoin(path,sizeof path,ui.home,"Documents/Copy 1 - Note 001.txt"));
    REQUIRE(!read_line(path,line,sizeof line)&&!strcmp(line,"The lake is frozen."));
    click(122,145);click(701,425);REQUIRE(ui.confirm==TRASH);
    key(KEY_ESC);REQUIRE(!access(path,F_OK));
    click(704,425);REQUIRE(ui.confirm==TRASH);click(530,285);REQUIRE(access(path,F_OK));
    click(500,421);click(99,143);click(236,425);REQUIRE(!access(path,F_OK));
    key(KEY_F4);REQUIRE(ui.app==CALC);
    key(KEY_C);key(KEY_1);key(KEY_2);key(KEY_5);key(KEY_KPASTERISK);key(KEY_9);key(KEY_ENTER);
    key(KEY_LEFTCTRL);ui.seat.down[KEY_LEFTCTRL]=1;key(KEY_C);ui.seat.down[KEY_LEFTCTRL]=0;
    key(KEY_C);ui.seat.down[KEY_LEFTCTRL]=1;key(KEY_V);ui.seat.down[KEY_LEFTCTRL]=0;
    key(KEY_KPSLASH);key(KEY_4);key(KEY_ENTER);
    key(KEY_C);key(KEY_6);key(KEY_X);key(KEY_7);key(KEY_ENTER);
    REQUIRE(workspace_paste(selected,sizeof selected)==4&&!strcmp(selected,"1125"));
    ui.now+=2400;ui_tick();REQUIRE(!snap(dir,"Calculator.raw"));
    click(647,155);dispatch(CALC_COPY);
    REQUIRE(workspace_paste(selected,sizeof selected)==6&&!strcmp(selected,"281.25"));
    key(KEY_F5);REQUIRE(ui.app==SETTINGS);
    REQUIRE(!snap(dir,"Settings.raw"));
    click(96,119);click(650,157);REQUIRE(ui.prefs.v[PREF_LIGHT]==4);
    click(96,346);click(332,225);REQUIRE(ui.app==ENERGY&&!snap(dir,"BatteryInfo.raw"));
    key(KEY_ESC);REQUIRE(ui.app==SETTINGS);
    Status original=ui.status;
    REQUIRE(ui.status.source==BAT_UNKNOWN&&ui.status.battery<0&&!strcmp(ui.status.charge,"Charging"));
    status_power(&ui.status,-1,"Unknown","1 -1 0 0 0 0 0 0");
    REQUIRE(ui.status.battery<0&&strstr(ui.status.battery_detail,"unplug once"));
    REQUIRE(width(UI12,ui.status.battery_detail)<376);
    status_power(&ui.status,-1,"Unknown","1 -1 0 149000 0 0 0 0");
    REQUIRE(ui.status.battery<0&&!strstr(ui.status.battery_detail,"Charge to Full"));
    status_power(&ui.status,-1,"Unknown","1 61 2 160000 180000 173000 9 0");
    REQUIRE(ui.status.source==BAT_LAST&&!strcmp(ui.status.charge,"Last 61%"));
    redraw();REQUIRE(!snap(dir,"Charging.raw"));
    strcpy(ui.status.power,"Full");
    status_power(&ui.status,-1,"Full","");
    REQUIRE(ui.status.battery==100&&ui.status.source==BAT_KERNEL);
    redraw();REQUIRE(!snap(dir,"Full.raw"));
    REQUIRE(rail_estimate_uv(4000000,7975000,142961,142961)>7974000);
    REQUIRE(rail_estimate_uv(4000000,7975000,142961,146526)<7900000);
    REQUIRE(rail_estimate_uv(4000000,7975000,0,142961)==-1);
    REQUIRE(rail_estimate_uv(4000000,7975000,142961,500000)==-1);
    strcpy(ui.status.power,"Discharging");
    status_power(&ui.status,-1,"Unknown","1 73 1 160000 170000 171000 2 0");
    REQUIRE(ui.status.source==BAT_ESTIMATE&&!strcmp(ui.status.charge,"~73%")&&!ui.status.ac);
    redraw();REQUIRE(!snap(dir,"Battery.raw"));
    status_power(&ui.status,8,"Low","1 35 1 160000 170000 171000 2 0");
    REQUIRE(ui.status.source==BAT_KERNEL&&ui.status.battery==8&&ui.status.low);
    redraw();REQUIRE(!snap(dir,"Low.raw"));
    ui.status.calibrated=1;ui.status.uv=6775432;ui.status.ocv=6825040;
    key(KEY_F10);REQUIRE(ui.app==ENERGY&&!snap(dir,"Sensor.raw"));
    key(KEY_ESC);REQUIRE(ui.app==SETTINGS);
    status_power(&ui.status,-1,"Low","1 35 1 160000 170000 171000 2 1");
    REQUIRE(ui.status.source==BAT_UNKNOWN&&ui.status.low&&ui.status.battery<0);
    status_power(&ui.status,-1,"Unknown","1 999 1 166000 134000 164000 3 0");
    REQUIRE(ui.status.battery<0&&!ui.status.low);
    ui.status=original;redraw();present();
    click(671,402);REQUIRE(ui.confirm==OFF);REQUIRE(!snap(dir,"Power.raw"));
    key(KEY_ENTER);REQUIRE(ui.confirm==NONE);
    key(KEY_ESC);key(KEY_F3);REQUIRE(ui.game==1);ui.game=0;go(DESK);
    REQUIRE(!keyboard_test(dir));
    REQUIRE(!glass_test(dir));
    printf("OK: desktop, native Apps, spring, input, Notes, files, copy, Trash, restore, calculator, Wi-Fi, settings, power and game launch\n");
    return 0;
}
