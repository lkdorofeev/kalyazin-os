/* A small window manager for the 800 x 480 shell. Windows retain their
 * native models when hidden. There is no per-window color buffer. */
#include "shell.h"
#include "material.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct { int x,y,w,h,maximized,placed; } Placement;
static struct {
    Placement place[WALL+1];
    unsigned hidden,opened;
    int drag,x,y,closing,last,restoring;
    unsigned resting;
    int shelf_rev,shelf_base;
    int32_t lift[GL_APPS],speed[GL_APPS],shift[GL_APPS],drift[GL_APPS];
} glass;
static const DockEntry shortcuts[GL_APPS]={
    {ART_FOLDER,FILES,4,"Files"},{ART_APPS,PROGRAMS,-1,"Applications"},
    {ART_WEB,0,9,"Web"},{ART_MAIL,0,11,"Mail"},{ART_NOTES,NOTES,-1,"Notes"},
    {ART_WRITE,0,2,"Write"},{ART_SHEET,0,3,"Sheet"},{ART_CALC,CALC,-1,"Calculator"},
    {ART_MINE,GAME,-1,"Mineclonia"},
    {ART_TRASH,FILES,-1,"Trash"}
};
static int is_window(int app){
    return app>DESK&&app<=WALL&&app!=GAME&&app!=WALL&&app!=PROGRAMS;
}
static int floating(int app){
    return app==SETTINGS||app==CALC||app==NOTES||app==FINDER||app==GUIDE||app==ENERGY||app==MONITOR||(app==FILES&&trash_window());
}
int glass_is_window(int app){return is_window(app);}
unsigned glass_windows(void){return glass.opened;}
int glass_restoring(int app){return app==glass.restoring;}
int glass_is_hidden(int app){return !!(glass.hidden&(1u<<app));}
int glass_can_zoom(void){return floating(ui.app);}
void glass_reset(void){
    motion_release();
    memset(&glass,0,sizeof glass);
    ui.hover=ui.down=ui.nhit=0;
    if(is_window(ui.app))glass.opened|=1u<<ui.app;
    glass_menu_clear();
}
void glass_init(void){glass_account();glass_reset();}
static void park_shelf(void){
    memset(glass.lift,0,sizeof glass.lift);
    memset(glass.speed,0,sizeof glass.speed);
    memset(glass.shift,0,sizeof glass.shift);
    memset(glass.drift,0,sizeof glass.drift);
}
void glass_changing(int from,int to){
    motion_arm(from,to,glass.closing);
    glass_menu_clear();glass.drag=0;
    if(from==SETTINGS)glass_settings_cancel();
    glass.restoring=glass_is_hidden(to)?to:0;
    if(is_window(from)&&from!=to&&glass.closing!=from){
        glass.hidden|=1u<<from;tasks_hidden(from);
    }
    if(glass.closing){glass.opened&=~(1u<<glass.closing);glass.hidden&=~(1u<<glass.closing);glass.closing=0;}
    if(is_window(to)){glass.opened|=1u<<to;glass.hidden&=~(1u<<to);}
    if(to==DESK||from!=to)park_shelf();
}
void glass_open(int app){
    if(app==FILES)open_files();
    else if(app==FINDER)open_finder(0);
    else if(app!=(int)ui.app)go((enum App)app);
}
void glass_restore_window(int app){
    if((unsigned)app>WALL)return;
    if(app==FILES)go(FILES);else glass_open(app);
}
void glass_close(int hide){
    if(ui.app==DESK)return;
    if(glass_settings_modal()){glass_settings_cancel();redraw();return;}
    if(!hide)glass.closing=ui.app;
    go(DESK);
    if(ui.app!=DESK)glass.closing=0;
}
Rect glass_window(void){
    if(!is_window(ui.app))return (Rect){0,0,0,0};
    Placement *p=glass.place+ui.app;
    if(!p->placed){
        int w=ui.app==CALC?614:ui.app==NOTES?710:650,h=359;
        if(ui.app==ENERGY){w=502;h=250;}
        if(ui.app==FINDER){w=536;h=332;}
        if(ui.app==GUIDE){w=640;h=352;}
        if(ui.app==MONITOR){w=584;h=314;}
        if(ui.app==FILES){w=482;h=284;}
        p->x=ui.app==NOTES?12:(WIDTH-w)/2;p->y=GL_LINE+(396-GL_LINE-h)/2+5;
        p->w=w;p->h=h;p->placed=1;
    }
    if(!floating(ui.app)||p->maximized)return (Rect){0,GL_LINE,WIDTH,HEIGHT-GL_LINE};
    return (Rect){p->x,p->y,p->w,p->h};
}
void glass_zoom(void){
    if(!floating(ui.app))return;
    Placement *p=glass.place+ui.app;
    p->maximized=!p->maximized;ui.nhit=0;redraw();
}
static int shelf_size(void){return 48+ui.prefs.v[PREF_DOCK_SIZE]*8;}
static int shelf_active(void){
    if(ui.app==DESK||ui.app==PROGRAMS)return 1;
    if(!floating(ui.app))return 0;
    return !glass.place[ui.app].maximized;
}
static void rim(int l,int r){
    /* A perspective glass shelf. Reflections are painted later, so they
     * inherit the same geometry and opacity as the moving application. */
    if(clip.y+clip.h<=436)return;
    for(int i=0;i<36;i++){
        int x=l-(i*27+14)/35,y=439+i;
        int w=r-l+2*(l-x);
        Pixel c=blend(RGB(0x50585b),RGB(0xabb3b9),i*30/35);
        pane(x,y,w,1,0,c,21);
        if(i<4)fill(x,y,w,1,i?RGB(0x9babae):RGB(0xf8fcfe));
        if(i==4)fill(x,y,w,1,RGB(0x77818c));
        pane(x,y,1,1,0,RGB(0xffffff),28);
        pane(x+w-1,y,1,1,0,WHITE,27);
        pane(x+1,y,1,1,0,BLACK,9);pane(x+w-2,y,1,1,0,BLACK,9);
    }
    fill(l-27,474,r-l+54,1,WHITE);
    glass_ramp(l-27,475,r-l+54,5,1,RGB(0xb1b6ba),RGB(0x545c62));
}
static int slot_icon(int id){
    return id>=GL_DOCK&&id<GL_DOCK+GL_APPS;
}
/* Mineclonia has its own launcher instead of a duplicate catalog entry. */
static int dock_program(int i){
    return shortcuts[i].app==GAME?PLAY_MINE-1:shortcuts[i].program;
}
static int slot_running(int i){
    int program=dock_program(i);
    if(program>=0&&task_current(program))return 1;
    if(shortcuts[i].app==FILES&&!!trash_window()!=(i==GL_APPS-1))return 0;
    return shortcuts[i].app&&(glass.opened&(1u<<shortcuts[i].app));
}
static void shine_bar(int x){
    pane(x-14,467,28,7,3,RGB(0x226080),10);
    pane(x-12,468,24,5,2,RGB(0xe4fdff),21);
    roundbox(x-9,469,18,3,1,RGB(0xedffff));fill(x-7,470,14,1,WHITE);
}
static void name_tip(int x,int y,const char *name){
    int w=width(SM,name)+25;
    int a=bound(x-w/2,4,796-w);
    shadow(a,y-26,w,25,6,1);
    pane(a,y-26,w,25,6,BLACK,26);
    for(int j=0;j<6;j++)pane(x-6+j,y-1+j,12-2*j,1,0,BLACK,26);
    center(a+w/2,y-14,SM,WHITE,name);
}
/* The deck stays fixed under the icons. Motion is in two springs per
 * icon. Only neighbors within the moving lens change as the pointer
 * crosses the shelf. This avoids a full strip repaint on every frame. */
typedef struct { int x,y,n,bottom; } ShelfIcon;
static int slot_center(int i){
    int step=shelf_size()+1;
    return (WIDTH-GL_APPS*step-16)/2+i*step+step/2+(i==GL_APPS-1?16:0);
}
int glass_anchor(int app){
    if(app==FILES&&trash_window())return slot_center(GL_APPS-1);
    for(int i=0;i<GL_APPS;i++)if(shortcuts[i].app==app)return slot_center(i);
    return WIDTH/2;
}
static ShelfIcon measured(int i){
    int extra=bound((glass.lift[i]+32768)>>16,0,25);
    int n=shelf_size()+extra,end=462-(extra>>3);
    return (ShelfIcon){slot_center(i)+((glass.shift[i]+32768)>>16),end-n/2,n,end};
}
static int visual_target(void){
    int j=(ui.keyboard?ui.focus:ui.hover)-GL_DOCK;
    return j>=0&&j<GL_APPS?j:-1;
}
static int tooltip(void){
    return (ui.app==DESK||ui.app==PROGRAMS)&&!ui.confirm&&!ui.tasks&&!glass_menu_active();
}
static void mark_icon(int i,ShelfIcon p,int caption){
    int spread=p.n/2+6;
    int top=p.bottom-p.n-2;
    invalidate((Rect){p.x-spread,top,2*spread,474-top});
    if(caption&&tooltip()){
        int w=width(SM,shortcuts[i].name)+25;
        int x=bound(p.x-w/2,4,796-w);
        invalidate((Rect){x-11,top-39,w+22,49});
    }
}
void glass_shelf(int mode){
    int bake=mode==SHELF_BACKGROUND;
    if(!bake&&!shelf_active())return;
    int base=shelf_size(),step=base+1;
    if(mode==SHELF_HITS||mode==SHELF_LIGHTS){
        for(int i=0;i<GL_APPS;i++){
            int x=slot_center(i);
            add(GL_DOCK+i,(Rect){x-step/2,462-base,step,16+base});
            if(mode==SHELF_LIGHTS&&slot_running(i))shine_bar(x);
        }
        return;
    }
    int l=(WIDTH-step*GL_APPS-16)/2;
    int edge=bound(l-27,0,16);
    rim(l-edge,WIDTH-l+edge);
    int split=slot_center(GL_APPS-1)-step/2-6;
    line(split,444,split+7,470,RGB(0x555e65));
    line(split+1,444,split+8,470,RGB(0xe4e8ea));
    for(int i=0;i<GL_APPS;i++){
        int id=GL_DOCK+i,centerx=slot_center(i);
        ShelfIcon p=bake?(ShelfIcon){centerx,462-base/2,base,462}:measured(i);
        int x=p.x,y=p.y,n=p.n;
        if(!bake)add(id,(Rect){centerx-step/2,p.bottom-n,step,478-(p.bottom-n)});
        if(clip.x>=x+n/2+6||clip.x+clip.w<x-n/2-6||clip.y+clip.h<p.bottom-n)continue;
        pane(x-n/2+3,452,n-6,8,4,BLACK,4);
        pane(x-n/2+7,454,n-14,5,2,BLACK,7);
        glass_fade(shortcuts[i].icon,x,454,n,11,1);
        glass_art(shortcuts[i].icon,x,y,n);
        if(!bake&&ui.down==id)pane(x-n/2,y-n/2,n,n,6,BLACK,7);
        if(!bake&&slot_running(i))shine_bar(x);
    }
    int tip=visual_target();
    if(!bake&&tip>=0&&tooltip()){
        ShelfIcon p=measured(tip);
        name_tip(p.x,p.bottom-p.n-6,ui_copy(shortcuts[tip].name));
    }
}
void glass_mark(int id){
    if(slot_icon(id)&&shelf_active()){
        int i=id-GL_DOCK;mark_icon(i,measured(i),1);
    }
    /* mark() already covers a heading and its full pressed state.
     * Repainting the entire top bar here also hurt local window menus. */
    if(id==GL_CLOSE||id==GL_ZOOM||id==GL_HIDE){
        Rect w=glass_window();invalidate((Rect){w.x+w.w-80,w.y,80,25});
    }
}
static void spring_goals(int i,int32_t *lift,int32_t *offset){
    *lift=*offset=0;
    if(!ui.prefs.v[PREF_MAGNIFY]||ui.prefs.v[PREF_REDUCE]||ui.tasks||ui.confirm||glass_menu_active())return;
    int id=visual_target();
    if(id<0)return;
    int center=slot_center(i);
    int dx=center-(ui.keyboard?slot_center(id):ui.mx);
    int d=abs(dx),step=shelf_size()+1;
    int32_t k=(d%step)*65536/step;
    if(d<step){
        *lift=20*65536-13*k;
        *offset=13*k;
    }else if(d<step*2){
        *lift=7*(65536-k);
        *offset=13*65536+3*k;
    }else *offset=16*65536;
    if(dx<0)*offset=-*offset;
}
int glass_moving(void){
    if(ui.app==PROGRAMS&&!ui.tasks&&!ui.confirm&&glass_apps_moving())return 1;
    if(!shelf_active()||ui.tasks||ui.confirm)return 0;
    for(int i=0;i<GL_APPS;i++){
        int32_t a,b;
        spring_goals(i,&a,&b);
        if(glass.speed[i]||glass.drift[i]||glass.lift[i]!=a||glass.shift[i]!=b)return 1;
    }
    return 0;
}
void glass_approach(int32_t *v,int32_t *speed,int32_t target){
    if(*v==target&&!*speed)return;
    if(ui.prefs.v[PREF_REDUCE]){*v=target;*speed=0;return;}
    *speed+=((target-*v)>>2)-((*speed*9)>>4);
    *v+=*speed;
    if(abs(*v-target)<4096&&abs(*speed)<4096){*v=target;*speed=0;}
}
void glass_spring(void){
    if(motion_active())return;
    if(ui.app==PROGRAMS&&!ui.tasks&&!ui.confirm)glass_apps_spring();
    if(!shelf_active()||ui.tasks||ui.confirm)return;
    for(int i=0;i<GL_APPS;i++){
        int32_t a,b;
        spring_goals(i,&a,&b);
        ShelfIcon before=measured(i);
        glass_approach(&glass.lift[i],&glass.speed[i],a);
        glass_approach(&glass.shift[i],&glass.drift[i],b);
        ShelfIcon after=measured(i);
        if(before.n!=after.n||before.x!=after.x){
            int tip=i==visual_target();
            mark_icon(i,before,tip);mark_icon(i,after,tip);
        }
    }
}
void glass_key_focus(int id){
    mark(ui.hover);mark(ui.focus);
    ui.keyboard=1;ui.focus=id;mark(id);
}
int glass_dock_focus(int dir){
    if(!shelf_active())return 0;
    int i=ui.focus-GL_DOCK;
    if(i<0||i>=GL_APPS)i=dir>0?0:GL_APPS-1;
    else i=(i+dir+GL_APPS)%GL_APPS;
    glass_key_focus(GL_DOCK+i);return 1;
}
static void launch(int index){
    if(index==GL_APPS-1){
        if(ui.app==PROGRAMS)go(DESK);
        if(ui.app==FILES&&trash_window())glass_close(1);else open_place(FILE_TRASH);
    }else if(shortcuts[index].program>=0){
        if(ui.app==PROGRAMS)go(DESK);
        if(index==0)open_files();else catalog_open(shortcuts[index].program);
    }else{
        int dest=shortcuts[index].app;
        if((int)ui.app==dest){if(dest==PROGRAMS)go(DESK);else glass_close(1);}
        else glass_open(dest);
    }
}

const DockEntry *glass_dock_item(int index){
    return (unsigned)index<GL_APPS?shortcuts+index:NULL;
}
int glass_dock_state(int index,Rect *anchor){
    if((unsigned)index>=GL_APPS||!shelf_active())return -1;
    if(anchor){
        ShelfIcon p=measured(index);
        *anchor=(Rect){p.x-p.n/2,p.bottom-p.n,p.n,p.n};
    }
    if(!slot_running(index))return SLOT_CLOSED;
    int program=dock_program(index);
    if(program>=0&&task_current(program))return SLOT_PARKED;
    return shortcuts[index].app==(int)ui.app?SLOT_FRONT:SLOT_HIDDEN;
}
void glass_quit_hidden(int app){
    if(!is_window(app)||!glass_is_hidden(app)||app==(int)ui.app)return;
    /* go() has already delivered LEAVE to a minimized window, including
     * the vetoable save in Notes. Keep the currently focused app intact. */
    glass.hidden&=~(1u<<app);glass.opened&=~(1u<<app);
    ui.nhit=0;redraw();
}
void glass_dock_command(int index,int op){
    int state=glass_dock_state(index,NULL);
    if(state<0||ui.confirm||ui.tasks)return;
    int program=dock_program(index),app=shortcuts[index].app;
    if(state==SLOT_PARKED){
        if(op==SLOT_SHOW||op==SLOT_QUIT)task_request(program,op==SLOT_QUIT);
        return;
    }
    if(op==SLOT_SHOW){
        if(state==SLOT_CLOSED)launch(index);
        else if(state==SLOT_HIDDEN)glass_restore_window(app);
        return;
    }
    if(state==SLOT_FRONT){
        if(op==SLOT_ZOOM)glass_zoom();
        else if(op==SLOT_QUIT||op==SLOT_MINIMIZE)glass_close(op==SLOT_MINIMIZE);
    }else if(state==SLOT_HIDDEN&&op==SLOT_QUIT){
        glass_quit_hidden(app);
    }
}

int glass_window_icon(int app){
    if(app==FILES&&trash_window())return ART_TRASH;
    static const unsigned char icon_for[]={ART_LAPTOP,ART_FOLDER,ART_NOTES,ART_MINE,ART_CALC,ART_SETTINGS,
        ART_APPS,ART_GUIDE,ART_MAGNIFIER,ART_TRACE,ART_POWER,ART_GENERAL};
    return (unsigned)app<NITEMS(icon_for)?icon_for[app]:ART_APPS;
}
static const char *window_title_en(int app){
    if(app==FILES&&trash_window())return "Trash";
    if(app==MONITOR)return "System Monitor";
    if(app==ENERGY)return "Battery";
    if(app==GUIDE)return "User Guide";
    return app==SETTINGS?"Control Panel":app==PROGRAMS?"Applications":titles[app];
}
const char *glass_window_name(int app){return ui_copy(window_title_en(app));}
/* The launcher stamps only the stationary glass and icons. Running
 * indicators remain live. A cached desktop includes these indicators. */
unsigned glass_shelf_state(int live){
    if(live){
        if(visual_target()>=0||slot_icon(ui.down))return 0;
        for(int i=0;i<GL_APPS;i++)if(glass.lift[i]||glass.shift[i])return 0;
    }
    return (unsigned)shelf_size();
}
static unsigned resting_desktop(void){
    unsigned shelf=glass_shelf_state(1);
    if(!shelf||over(GL_SD)||over(GL_INTERNAL))return 0;
    for(int i=0;i<GL_APPS;i++)shelf=shelf*2+slot_running(i);
    return 4*shelf+ui.prefs.v[PREF_DRIVES]*((ui.drive==DRIVE_SD)+1);
}
/* Keep moving panels and the two-line bar shadow out of the source.
 * A small overlap with one or both drive labels can be saved separately. */
int glass_plain(Rect w){
    if(!glass_mode||ui.app!=DESK||ui.tasks||ui.confirm||ui.toast[0]||
       glass_menu_active()||!glass_shelf_state(1))return 0;
    return w.y>=GL_LINE+2&&w.y+w.h<=462-shelf_size();
}
Rect glass_drive_overlap(Rect w){
    if(!ui.prefs.v[PREF_DRIVES])return (Rect){0};
    /* Drive centers are at 747/762. Include the caption outlines in
     * both languages and the full height of the lower drive's label. */
    return cut(w,(Rect){676,0,WIDTH-676,ui.drive==DRIVE_SD?204:120});
}
/* Keep just the stationary glass, reflections and icons over the
 * wallpaper. The hover, pressed states, magnification, tooltips and
 * running lights are live. The launcher uses a different backdrop. */
static int stationary_shelf(void){
    int base=(int)glass_shelf_state(1),rev=artwork_revision();
    if(!rev||base<48||base>64||!shelf_active()||ui.app==PROGRAMS)return 0;
    int edge=((WIDTH-(base+1)*GL_APPS-16)/2-48)&~7;
    if(edge<0)return 0;
    Rect all={edge,462-base,WIDTH-2*edge,HEIGHT-462+base};
    Rect q=cut(clip,all);
    if(q.w&&q.h){
        /* Packed rows touch 80,256 bytes at the small setting. Static
         * storage avoids page allocation on each window transition. */
        static Pixel pixels[WIDTH*(HEIGHT-462+64)];
        if(base!=glass.shelf_base||rev!=glass.shelf_rev){
            if(q.w!=all.w||q.h!=all.h||ui.app!=DESK)return 0;
            glass_shelf(SHELF_BACKGROUND);
            for(int j=0;j<all.h;j++)
                memcpy(pixels+j*all.w,canvas+(all.y+j)*WIDTH+all.x,(size_t)all.w*sizeof(Pixel));
            glass.shelf_base=base;glass.shelf_rev=rev;
        }else{
            const Pixel *p=pixels+(q.y-all.y)*all.w+q.x-all.x;
            for(int j=0;j<q.h;j++)
                memcpy(canvas+(q.y+j)*WIDTH+q.x,p+j*all.w,(size_t)q.w*sizeof(Pixel));
        }
    }
    glass_shelf(SHELF_LIGHTS);
    return 1;
}
/* Copy only the visible wallpaper. The centre of a window is either
 * completely opaque or reserved as the shrinking window's source. */
static void wallpaper_rows(int top,Rect skip){
    int end=clip.y+clip.h;
    if(!clip.w||top>=end)return;
    Rect hole=cut(skip,(Rect){clip.x,top,clip.w,end-top});
    for(int y=top;y<end;y++){
        int pos=y*WIDTH+clip.x;
        if(!hole.w||y<hole.y||y>=hole.y+hole.h){
            memcpy(canvas+pos,ui.back+pos,(size_t)clip.w*sizeof(Pixel));
        }else{
            int left=hole.x-clip.x,right=left+hole.w;
            if(left)memcpy(canvas+pos,ui.back+pos,(size_t)left*sizeof(Pixel));
            if(right<clip.w)memcpy(canvas+pos+right,ui.back+pos+right,(size_t)(clip.w-right)*sizeof(Pixel));
        }
    }
}
void glass_background(int desktop){
    /* Draw the restored wallpaper only in the damaged region. All windows
     * use the same canvas, so a drag or a zoom does not allocate a screen. */
    int top=clip.y<GL_LINE?GL_LINE:clip.y;
    int reuse=0;
    if(desktop&&ui.app==DESK&&clip.y+clip.h>GL_LINE+2){
        unsigned stamp=clip.w==WIDTH&&clip.h==HEIGHT?resting_desktop():0;
        reuse=motion_reuse()&&stamp&&stamp==glass.resting;
        glass.resting=stamp;
    }
    Rect save=clip;
    if(reuse){
        /* The menu-bar shadow is translucent. Restore just its base and
         * rebuild every desktop hit target with drawing clipped away. */
        memcpy(canvas+GL_LINE*WIDTH,ui.back+GL_LINE*WIDTH,2*WIDTH*sizeof(Pixel));
        clip=(Rect){0};
    }else{
        Rect skip=ui.app==DESK?motion_source():glass_window();
        if(ui.app!=DESK&&skip.w&&skip.w<WIDTH){
            /* glass_frame's four-pixel corners blend with the desktop. */
            skip.x+=4;skip.w-=8;
        }
        wallpaper_rows(top,skip);
    }
    if(!desktop)return;
    if(ui.prefs.v[PREF_DRIVES]){
        int sd=ui.drive==DRIVE_SD,cx=sd?747:762;
        for(int i=0;i<=sd;i++){
            int cy=64+i*84,id=i?GL_INTERNAL:GL_SD,w=i?98:70;
            add(id,(Rect){cx-w/2,cy-34,w,84});
            if(over(id))pane(cx-30,cy-30,60,60,6,BLACK,9);
            if(sd&&!i)glass_sd_card(cx,cy);else glass_art(ART_DRIVE,cx,cy,50);
            const char *name=sd?(i?"Internal Flash":"SD Card"):"Internal";
            glass_caption(cx,cy+34,w,ui_copy(name),over(id));
        }
    }
    if(reuse)glass_shelf(SHELF_HITS);
    else if(!stationary_shelf())glass_shelf(SHELF_LIVE);
    clip=save;
}
/* A solid inset with the same corner radius covers every outer pixel
 * except this one-pixel border and the two antialiased end strips. */
void glass_outline(int x,int y,int w,int h,int radius,Pixel color){
    Rect save=clip;
    int ends=radius+1;
    clip=cut(save,(Rect){x,y,w,ends});
    if(clip.h)roundbox(x,y,w,h,radius,color);
    clip=cut(save,(Rect){x,y+h-ends,w,ends});
    if(clip.h)roundbox(x,y,w,h,radius,color);
    clip=save;
    fill(x,y+ends,1,h-ends*2,color);
    fill(x+w-1,y+ends,1,h-ends*2,color);
}
/* A floating tool strip or a confirmation sheet. Share the window's
 * cut metal and reflected rim without adding draggable window controls. */
void glass_sheet(Rect r,int title){
    int x=r.x,y=r.y,w=r.w,h=r.h;
    shadow(x,y,w,h,7,4);
    roundbox(x,y,w,h,6,RGB(0x455767));
    glass_ramp(x+1,y+1,w-2,h-2,5,RGB(0xf7f9fa),title?RGB(0xd7dce0):RGB(0xb4c1cc));
    if(title){
        glass_ramp(x+1,y+1,w-2,22,5,RGB(0xe8eff3),RGB(0x9baebd));
        glass_ramp(x+1,y+15,w-2,8,0,RGB(0xb3c4d0),RGB(0x9baebd));
        fill(x+1,y+23,w-2,1,RGB(0x858d94));fill(x+1,y+24,w-2,1,WHITE);
    }
    cut_nickel(x+3,y+2,w-6,title?20:h-4,0);
    polished_window(x+3,y+1,w-6,title?21:h-2);
}
void glass_frame(void){
    Rect w=glass_window();
    if(!w.w)return;
    int x=w.x,y=w.y;
    if(w.x||w.y!=GL_LINE){
        shadow(x,y,w.w,w.h,7,4);
    }
    int r=w.w==WIDTH?0:4;
    glass_outline(x,y,w.w,w.h,r,RGB(0x455767));
    roundbox(x+1,y+1,w.w-2,w.h-2,r,RGB(0xededed));
    glass_ramp(x+1,y+1,w.w-2,22,r,RGB(0xe8eff3),RGB(0x9baebd));
    glass_ramp(x+1,y+15,w.w-2,8,0,RGB(0xb3c4d0),RGB(0x9baebd));
    fill(x+r,y+1,w.w-2*r,1,RGB(0xfdfdfd));fill(x,y+23,w.w,1,RGB(0x858585));
    cut_nickel(x+3,y+2,w.w-6,20,0);
    polished_window(x+3,y+1,w.w-6,21);
    const char *name=glass_window_name(ui.app);
    if(ui.app==SETTINGS)name=glass_preferences_title();
    glass_art(glass_window_icon(ui.app),x+15,y+12,20);
    glass_label(x+29,y+12,SB,name);
    add(GL_STAGE,(Rect){x,y,w.w,w.h});
    if(floating(ui.app))add(GL_TITLE,(Rect){x+2,y,w.w-75,24});
    /* Standard PC ordering. Leave a working title-bar grip between the
     * local menu and the task controls. */
    for(int i=0;i<3;i++){
        int type=i==0?1:i==1?2:0,xx=x+w.w-61+22*i,id=GL_CLOSE+type;
        int enabled=type!=2||glass_can_zoom();
        if(!enabled)continue;
        glass_lamp(xx,y+11,type,over(id));
        add(id,(Rect){xx-11,y+1,22,21});
    }
}
int glass_press(int id){
    if(glass_quick_press(id))return 1;
    if(id==GL_TITLE&&floating(ui.app)){
        Rect r=glass_window();
        if(r.w<WIDTH){
            glass.drag=1;glass.x=ui.mx-r.x;glass.y=ui.my-r.y;
        }
        return 1;
    }
    return ui.app==SETTINGS&&glass_settings_drag(id);
}
int glass_up(int id){
    if(glass_quick_press(id))return 1;
    if(glass.drag){glass.drag=0;return 1;}
    return 0;
}
void glass_pointer(int id){
    if(glass.drag&&ui.down==GL_TITLE){
        Placement *p=glass.place+ui.app;
        int x=p->x,y=p->y;
        p->x=bound(ui.mx-glass.x,0,WIDTH-p->w);
        p->y=bound(ui.my-glass.y,GL_LINE,HEIGHT-p->h);
        if(x!=p->x||y!=p->y){
            /* The only exposed pixels are in the old and new window
             * extents, including the offset shadow in glass_shadow(). */
            invalidate((Rect){(x<p->x?x:p->x)-10,(y<p->y?y:p->y)-7,
                              p->w+20+abs(x-p->x),p->h+20+abs(y-p->y)});
        }
        return;
    }
    if(ui.down&&glass_quick_press(ui.down))return;
    if(ui.app==SETTINGS&&ui.down)glass_settings_drag(ui.down);
    if(glass_menu_active())glass_menu_motion(id);
}
int glass_button(int id){
    if(id>=GL_TOP&&id<GL_DOCK)return glass_menu_click(id);
    if(slot_icon(id)){launch(id-GL_DOCK);return 1;}
    if(id>GL_RUNNING&&id<=GL_RUNNING+WALL){
        int dest=id-GL_RUNNING;
        if(dest==(int)ui.app)glass_close(1);else glass_restore_window(dest);
        return 1;
    }
    if(id>=GL_JOB&&id<GL_JOB+task_count()){tasks_choose(id-GL_JOB);return 1;}
    switch(id){
        case GL_SD:
            if(ui.drive==DRIVE_SD)open_place(FILE_SD);else catalog_open(5);
            return 1;
        case GL_INTERNAL:open_place(FILE_INTERNAL);return 1;
        case GL_ZOOM:glass_zoom();return 1;
        case GL_CLOSE:glass_close(0);return 1;
        case GL_HIDE:glass_close(1);return 1;
        case GL_TITLE:case GL_STAGE:return 1;
    }
    if(ui.app==SETTINGS&&glass_settings_press(id))return 1;
    return 0;
}
int glass_key(int code,int repeat){
    if(glass_menu_active())return glass_menu_key(code);
    if(ui.app==SETTINGS&&glass_settings_modal())return glass_settings_key(code);
    int alt=ui.seat.down[KEY_LEFTALT]||ui.seat.down[KEY_RIGHTALT];
    int ctrl=ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL];
    if((code==KEY_MENU||(code==KEY_F10&&(ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT])))&&
       !repeat&&glass_dock_menu(ui.keyboard?ui.focus:ui.hover,1))return 1;
    if(alt&&code==KEY_DOWN){if(!repeat)glass_quick_open();return 1;}
    if((code==KEY_F12||(alt&&code==KEY_UP))&&!repeat){ui.keyboard=1;glass_menu_open(0);return 1;}
    if(alt&&code==KEY_F4){if(!repeat)glass_close(0);return 1;}
    if(alt&&code==KEY_M&&is_window(ui.app)){if(!repeat)glass_close(1);return 1;}
    if(alt&&code==KEY_Z&&glass_can_zoom()){if(!repeat)glass_zoom();return 1;}
    if(ctrl&&code==KEY_COMMA){if(!repeat)glass_settings_at(GENERAL);return 1;}
    if(ui.app==DESK&&ui.prefs.v[PREF_DRIVES]){
        int two=ui.drive==DRIVE_SD;
        if(code==KEY_UP){
            glass_key_focus(two&&ui.focus!=GL_INTERNAL&&ui.focus!=GL_SD?GL_INTERNAL:GL_SD);
            return 1;
        }
        if(code==KEY_DOWN&&(ui.focus==GL_SD||ui.focus==GL_INTERNAL)){
            glass_key_focus(two&&ui.focus==GL_SD?GL_INTERNAL:GL_DOCK);return 1;
        }
    }
    if(ui.app==SETTINGS&&glass_settings_key(code))return 1;
    return 0;
}
void glass_overlay(void){
    if(ui.app==SETTINGS)glass_settings_popup();
    if(glass_menu_active())glass_menu_draw();
}
int glass_modal(void){return glass_menu_active()||(ui.app==SETTINGS&&glass_settings_modal());}
