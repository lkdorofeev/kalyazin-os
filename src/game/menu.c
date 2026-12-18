/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Menus reuse the most recent world image. A stationary cursor costs no
 * frames. All controls can also be reached from a physical keyboard. */
#include "hud.h"
#include "menu_private.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
Widget widgets[MAX_WIDGETS];
int widget_count;
static Pixel background[400*240];
/* Reopening E in one input poll can leave a previous dialog in view.
 * Keep its clean world backdrop until gameplay actually draws again. */
static int showing_panel;
void menu_world_frame(void){showing_panel=0;}
static int invalid;
void event_dirty(void){invalid=1;}
int input_dirty(void){int d=invalid;invalid=0;return d;}
int widget(Game *g,int x,int y,int w,int h,int act,int value,int data){
    if(widget_count>=MAX_WIDGETS)return 0;
    int id=widget_count++;
    Widget *p=&widgets[id];
    *p=(Widget){{x,y,w,h},act,value,data};
    if(g->pointer&&contains(p->r,g->mouse_x,g->mouse_y))g->selected=id;
    return id==g->selected;
}
void widget_select(Game *g,int dx,int dy){
    if(!widget_count)return;
    if((unsigned)g->selected>=(unsigned)widget_count){g->selected=0;g->pointer=0;return;}
    Rect a=widgets[g->selected].r;
    int bx=2*a.x+a.w,by=2*a.y+a.h;
    int best=INT_MAX,id=-1;
    for(int i=0;i<widget_count;i++){
        if(i==g->selected)continue;
        Rect b=widgets[i].r;int x=2*b.x+b.w-bx,y=2*b.y+b.h-by;
        int dist=dx*x+dy*y;if(dist<=0)continue;
        int lane=abs(dx*y-dy*x);
        int gap=lane-(dx?a.h+b.h:a.w+b.w);
        int d=dist+lane+(gap>0?gap*4:0);
        /* Options mixes full-, half- and third-width controls. A near
         * diagonal center must never divert Left/Right to another row
         * or let Up skip the row between a button and the FOV slider. */
        if(g->menu==OPTIONS||g->menu==HOME_MENU||g->menu==BREAK_MENU||
           g->menu==WORLDS||g->menu==CREATE_WORLD||g->menu==WORLD_DETAIL||g->menu==TEMPLATES){
            if(dx&&y)continue;
            d=dist*1024+lane;
        }
        if(d<best){id=i;best=d;}
    }
    if(id>=0)g->selected=id;
    g->pointer=0;event_dirty();
}
void bevel(int x,int y,int w,int h){
    /* Stepped corners leave the last world frame visible at the bevels. */
    hud_box(x+2,y,w-4,h,BLACK);hud_box(x,y+2,w,h-4,BLACK);
    hud_box(x+1,y+1,w-2,h-2,BLACK);
    hud_box(x+2,y+1,w-5,h-2,WHITE);hud_box(x+1,y+2,w-4,h-5,WHITE);
    hud_box(x+3,y+h-3,w-5,2,RGB(0x555555));
    hud_box(x+w-3,y+3,2,h-5,RGB(0x555555));
    hud_box(x+3,y+3,w-6,h-6,RGB(0xc6c6c6));
    hud_box(x+2,y+h-3,1,1,RGB(0xc6c6c6));hud_box(x+w-3,y+2,1,1,RGB(0xc6c6c6));
}
void panel_slot(int x,int y,int size,int hot){
    hud_box(x,y,size,size,WHITE);
    hud_box(x,y,size-1,size-1,RGB(0x373737));
    hud_box(x+1,y+1,size-2,size-2,hot?RGB(0xd6d6d6):RGB(0x8b8b8b));
}
void panel_tab(int x,int y,int w,int h,int selected,int focus){
    Pixel fill=selected?RGB(0xc6c6c6):focus?RGB(0xa4a4a4):RGB(0x777777);
    hud_box(x+2,y,w-4,h,BLACK);hud_box(x,y+2,w,h-2,BLACK);
    hud_box(x+1,y+1,w-2,h-1,BLACK);
    hud_box(x+2,y+1,w-4,h-1,selected||focus?WHITE:RGB(0xb3b3b3));
    hud_box(x+1,y+2,2,h-2,selected||focus?WHITE:RGB(0xb3b3b3));
    hud_box(x+w-3,y+2,2,h-2,selected?RGB(0x555555):RGB(0x363636));
    hud_box(x+3,y+3,w-6,h-3,fill);
    if(focus)edge(x+1,y+1,w-2,h-2,WHITE);
}
/* Repeat a small deterministic material grain. Its phase is locked to
 * the panel, so focus changes never shimmer or consume the world's RNG. */
void panel_noise(int x,int y,int w,int h,Pixel base,unsigned contrast){
    static uint8_t grain[32*32];static int ready;
    if(!ready){
        unsigned v=8505;
        for(int n=0;n<1024;n++){
            v^=v<<13;v^=v>>17;v^=v<<5;
            grain[n]=((v>>28)+((v>>20)&15))>>2;
        }
        ready=1;
    }
    Pixel tones[8];
    for(int n=0;n<8;n++)tones[n]=mix565(base,BLACK,(n*contrast)>>2);
    for(int j=0;j<h;j++){
        Pixel *row=view+400*(y+j)+x;
        const uint8_t *strip=grain+32*((j+y)&31);
        for(int i=0;i<w;i++)row[i]=tones[strip[(i+x)&31]];
    }
}
static void face_button(int x,int y,int w,int h,int focus){
    hud_box(x,y,w,h,RGB(0x110f13));
    hud_box(x+1,y+1,w-2,h-2,focus?RGB(0x383860):RGB(0x38383b));
    hud_box(x+1,y+1,w-3,h-3,focus?RGB(0xbbc8ff):RGB(0xbababa));
    Pixel c=focus?RGB(0x787bbc):RGB(0x79797b);
    hud_box(x+2,y+2,w-4,h-5,c);
    hud_box(x+2,y+2,w-4,(h-5)/2,mix565(c,WHITE,2));
    if(focus)edge(x,y,w,h,WHITE);
}
void button(Game *g,int x,int y,int w,int h,const char *s,int act,int value){
    int focus=widget(g,x,y,w,h,act,value,0);
    face_button(x,y,w,h,focus);
    hud_mid(x+w/2,y+(h-8)/2,s,focus?GOLDEN:WHITE,1);
}
void menu_prepare(Game *g){
    narrow_all();
    memcpy(background,view,sizeof background);
    int strength=g->world_ready?16:5;
    for(int y=0;y<240;y++){
        int fade=g->world_ready?strength:strength+(y*y>>12);
        for(int x=0;x<400;x++)background[400*y+x]=mix565(background[400*y+x],RGB(0x111628),fade);
    }
    event_dirty();
}
void find_saves(Game *g){
    g->map_mask=0;
    for(int i=0;i<MAP_COUNT;i++)
        if(save_exists(g,i,g->preferred,g->world_seed))g->map_mask|=1<<i;
}
void go_menu(Game *g,int mode){
    if(g->menu==mode)return;
    g->inscribe=0;
    if(g->menu==CONTAINER)close_box(g);
    if(g->menu==PLAY&&mode!=PLAY&&g->world_ready&&!showing_panel)menu_prepare(g);
    worker.cached=0;worker.last.rev=0;g->view_active=0;
    g->extra.bow_ticks=g->blocking=g->telescope=g->use_ticks=g->sprint_latch=0;
    cancel_meal(g);
    g->attack=g->using_item=g->left_swing=g->swing=g->dig_time=g->jump_pending=0;g->dig_index=-1;
    g->previous=g->menu;g->menu=mode;g->selected=0;g->lens_drag=0;
    g->binding=g->bind_page=g->clear_all=0;
    memset(g->mouse_frac,0,sizeof g->mouse_frac);
    memset(g->turn_frac,0,sizeof g->turn_frac);
    if(mode==JOURNAL){
        unsigned flags=g->extra.pack.goals;
        g->tips=flags?limit(32-__builtin_clz(flags),0,CHAPTER_COUNT-1):0;
        g->selected=g->tips;
    }
    g->pointer=0;g->mouse_x=200;g->mouse_y=120;
    g->first=g->query_len=g->searching=g->seed_entry=g->guide=g->tab=0;
    g->query[0]=0;g->guide_focus=-1;
    g->message_until=0;
    g->return_menu=g->previous;
    /* Return to the control that opened a subpage. Never leave focus
     * on a save, a quit action or another unrelated row. */
    if(mode==HOME_MENU){
        if(g->previous==OPTIONS)g->selected=2;
        if(g->previous==HELP)g->selected=3;
    }else if(mode==BREAK_MENU){
        if(g->previous==OPTIONS)g->selected=1;
        if(g->previous==HELP)g->selected=2;
        if(g->previous==JOURNAL&&!net_online())g->selected=4;
    }else if(mode==OPTIONS&&g->previous==KEYSET_MENU){
        g->selected=g->world_ready&&g->creative&&!net_online()?12:11;
    }
    if(mode==WORLDS||mode==CREATE_WORLD)worlds_init(g);
    if(mode==TEMPLATES){g->slot_prefix[0]=0;find_saves(g);g->selected=limit(g->preferred_map,0,MAP_COUNT-1);}
    if(mode==CONTENT){match_grid(g,2);catalog_search(g);}
    if(mode==BACKPACK||mode==WORKBENCH){
        g->craftable=BOOK_DEFAULT;match_grid(g,mode==WORKBENCH?3:2);catalog_search(g);
    }
    if(mode==CONNECT)net_setup(g);
    widget_count=0;menu_controls(g);event_dirty();
}
void show_title(Game *g){
    if(net_online())net_end(g);
    g->slot_prefix[0]=0;
    if(new_run(g,MAP_WINTER,1,2674)==0){
        g->player.pitch=-46;
        draw_actors(g);
        if(session_render(g)){g->errors++;g->quit=1;return;}
    }else{g->errors++;g->quit=1;return;}
    g->world_ready=0;menu_prepare(g);go_menu(g,HOME_MENU);
    free_world(g->world);
}
int start_loaded(Game *g,int map,int mode){
    int fresh=*g->slot_prefix&&!save_exists(g,map,mode,g->world_seed);
    g->preferred_map=map;g->preferred=mode;
    if(load_or_create(g,map,mode,g->world_seed)){
        char msg[sizeof g->message];snprintf(msg,sizeof msg,"%s",g->message);
        g->world_ready=0;go_menu(g,WORLDS);
        last_message(g,msg[0]?msg:"Could not open this world");return -1;
    }
    g->world_ready=1;
    card_begin(g,map,fresh);
    if(g->menu!=PLAY)menu_prepare(g);
    widget_count=0;controls_reset();event_dirty();
    const char *title=g->card.title[0]?g->card.title:*g->slot_prefix?worlds_title(g):map_names[map];
    if(fresh){
        char text[72];snprintf(text,sizeof text,"%.24s    H  How to play",title);
        last_message(g,text);g->message_until=msec()+3600;
    }else last_message(g,title);
    return 0;
}
static void home_menu(Game *g){
    hud_title();
    button(g,101,82,198,22,"My worlds",ACT_GO,WORLDS);
    button(g,101,108,198,22,"Create new world",ACT_GO,CREATE_WORLD);
    button(g,101,140,97,21,"Settings",ACT_GO,OPTIONS);
    button(g,202,140,97,21,"How to play",ACT_GO,HELP);
    button(g,101,165,198,21,"Return to desktop",ACT_QUIT,0);
    hud_mid(200,196,"N  New world     H  How to play",RGB(0xd4d4da),1);
    hud_text(6,226,"Mineclonia 0.124.1",WHITE,1);
    const char *port="Smartbook Edition";
    hud_text(394-measure(port),226,port,WHITE,1);
}
static void worlds(Game *g){
    static const Kind pic[]={WOOD,SNOW,BIRCH,TRIM,SP_LEAVES,GRASS,SP_WOOD,SAPLING,EMERALD,CART};
    static const char *const tag[]={"Forest lake","Taiga settlement","Birch grove","Dry hills","Pine forest","Building plot","Snowy cabin","Generated","Streaming world","Lake railway"};
    shadow_box(0,0,400,240,11);hud_mid(200,9,"Preset maps",WHITE,2);
    for(int i=0;i<MAP_COUNT;i++){
        int x=24+(i&1)*178,y=30+(i>>1)*32;
        int focus=widget(g,x,y,174,31,ACT_MAP,i,0);
        hud_box(x,y,174,31,focus?RGB(0x303052):RGB(0x19191c));
        edge(x,y,174,31,focus?WHITE:RGB(0x555456));
        hud_box(x+4,y+4,23,23,RGB(0x49494d));hud_stamp(x+8,y+7,pic[i],1);
        hud_text(x+32,y+6,map_names[i],focus?GOLDEN:WHITE,1);
        flat_text(x+32,y+17,tag[i],RGB(0xb3b3b6),1);
        const char *s=g->map_mask&(1<<i)?"Saved":"New";
        flat_text(x+167-measure(s),y+17,s,g->map_mask&(1<<i)?MINT:RGB(0xa7acc2),1);
    }
    button(g,183,202,115,22,g->preferred?"Mode   Creative":"Mode   Survival",ACT_MODE,0);
    char label[48];snprintf(label,sizeof label,"Seed   %u%s",g->world_seed,g->seed_entry?"_":"");
    button(g,24,202,154,22,label,ACT_SEED,0);
    button(g,303,202,73,22,"Back",ACT_BACK,0);
}
static void options(Game *g){
    shadow_box(0,0,400,240,8);
    hud_mid(200,8,"Settings",WHITE,2);
    char s[60];
    snprintf(s,sizeof s,"Field of view   %d degrees",lens_degrees(g));
    int focus=widget(g,32,33,336,27,ACT_SET,5,0);
    face_button(32,33,336,27,focus);
    hud_box(42,52,316,3,RGB(0x38383b));
    int slider=42+(g->fov*307+5)/11;
    hud_box(42,52,slider-42,3,RGB(0xace1a1));
    face_button(slider,48,9,10,focus||g->lens_drag);
    hud_mid(200,37,s,focus?GOLDEN:WHITE,1);
    snprintf(s,sizeof s,"View distance: %d blocks",g->range);
    button(g,32,65,165,21,s,ACT_SET,0);
    snprintf(s,sizeof s,"Look sensitivity: %d",g->look_speed);
    button(g,203,65,165,21,s,ACT_SET,1);
    button(g,32,89,108,21,!g->sound?"Sounds: Off":sound_muted()?"Sounds: Muted":"Sounds: On",ACT_SET,2);
    button(g,146,89,108,21,g->visuals&SHOW_SUBTITLES?"Subtitles: On":"Subtitles: Off",ACT_SET,11);
    button(g,260,89,108,21,g->info?"Show FPS: On":"Show FPS: Off",ACT_SET,3);
    const char *const names[]={"Sky and clouds","View bobbing","Sprint FOV","Weather","Smooth steps"};
    for(int i=0;i<5;i++){
        snprintf(s,sizeof s,"%s: %s",names[i],g->visuals&(1u<<i)?"On":"Off");
        button(g,32+(i&1)*171,113+(i>>1)*24,165,21,s,ACT_SET,6+i);
    }
    if(g->world_ready&&g->creative&&!net_online()){
        button(g,203,161,165,21,!g->day_mode?"Time: Natural":g->night?"Time: Night":"Time: Noon",ACT_SET,4);
    }
    button(g,32,190,165,21,"Key binds...",ACT_GO,KEYSET_MENU);
    button(g,203,190,165,21,"Done",ACT_BACK,0);
    static const char *const tips[]={
        "Farther views take longer to draw. Minus reduces range.",
        "Press Enter for faster turning, minus for slower.",
        "Toggle sound effects and music discs.",
        "Show coordinates, frame rate and renderer statistics.",
        "Choose a natural cycle, fixed daylight or fixed night.",
        "Drag the slider or press Left and Right to adjust FOV.",
        "Draw the sky and moving clouds.",
        "Move the camera slightly with each step.",
        "Widen the view while sprinting.",
        "Show rain and snow outdoors.",
        "Smooth the camera while climbing stairs.",
        "Show nearby sounds even with audio off."
    };
    const char *hint="C  Key binds     Esc  Save and go back";
    if((unsigned)g->selected<(unsigned)widget_count&&widgets[g->selected].act==ACT_SET){
        int current=widgets[g->selected].value;
        if((unsigned)current<sizeof tips/sizeof *tips)hint=tips[current];
        if(current==2&&sound_muted())hint="Desktop volume is muted.";
    }
    int hint_width=measure(hint)+14;
    shadow_box(200-hint_width/2,216,hint_width,17,24);
    hud_mid(200,220,hint,WHITE,1);
}
typedef struct { const char *title; Kind icon; const char *row[11][2]; } HelpPage;
static const HelpPage help[]={
    {"Controls",PICK_IRON,{
        {"W A S D","Move"},{"Trackpad / arrows","Look around"},{"Space","Jump, swim up, climb or glide"},
        {"Shift / Ctrl or W W","Sneak or descend / sprint"},{"Left click / J","Dig or hit"},{"Right click / K","Use, place or eat"},
        {"Shift + K","Place on an interactive block"},{"Middle click / I","Pick the targeted block"},
        {"1 to 9 / [ ] / wheel","Choose a hotbar slot"},{"Double Space / R","Creative flight / respawn"},
        {"Esc or P / Home","Pause / save and return to desktop"}
    }},
    {"Inventory",TABLE,{
        {"E","Inventory or Creative items"},{"B / G","Backpack / toggle recipe book"},{"F","Swap with offhand"},
        {"Q / left Ctrl + Q","Drop one item / whole stack"},{"1 to 9 in inventory","Swap with that hotbar slot"},
        {"/ then type","Find an item or recipe"},{"Enter / click","Pick up a stack or use a recipe"},
        {"Shift + click","Transfer, equip or craft in bulk"},{"Minus / right click","Split a stack or place one item"},
        {"Page Up / Down","Previous or next page"},{"Esc in a menu","Finish typing or go back"}
    }},
    {"Survival",DIAMOND,{
        {"Hold J on a tree","Collect a log to start crafting"},{"E then G","Make planks in the recipe book"},
        {"Four planks","Make a crafting table"},{"K on a table","Open the larger crafting grid"},
        {"Wooden pickaxe","Mine stone for a stone pickaxe"},{"Stone pickaxe","Collect iron and smelt it with fuel"},
        {"Iron pickaxe","Mine diamonds deep underground"},{"Item bar","Green lasts longest. Red is worn."},
        {"L","See your next advancement"},{"Shift with shield","Guard using your offhand"},
        {"Hold K, release","Charge and fire a bow"}
    }},
    {"Travel",EMERALD,{
        {"N in My worlds","Create a world with a random seed"},{"E on a saved world","Rename, favorite or archive"},
        {"K on a villager","Choose a trade and press Enter"},{"K on a boat or cart","Get aboard. Use Shift to get off."},
        {"W S / A D","Move and steer a boat"},{"F1 / F3","Toggle HUD / show statistics"},
        {"Tab in preset maps","Switch Survival and Creative"},{"Pause, then Ctrl + S","Save and keep playing"},
        {"F2 / F5","Screenshot / change camera"},{"H","Open or close this guide"},
        {"Esc then Settings","Adjust sound, view and sensitivity"}
    }}
};
_Static_assert(sizeof help/sizeof help[0]==HELP_PAGES,"help navigation");
/* Read live key bindings for actions used in the world. Text fields,
 * inventory shortcuts and menus always use their physical key names. */
static const char *help_control(const Game *g,int page,int row,char out[80]){
    char a[20],b[20],c[20],d[20];
    const char *base=help[page].row[row][0];
#define KEY(k,tmp) binding_label(g,KEY_##k,tmp)
    switch(11*page+row){
    case 0:snprintf(out,80,"%s %s %s %s",KEY(W,a),KEY(A,b),KEY(S,c),KEY(D,d));break;
    case 2:return KEY(SPACE,out);
    case 3:snprintf(out,80,"%s / %s",KEY(LEFTSHIFT,a),KEY(LEFTCTRL,b));break;
    case 4:snprintf(out,80,"Left click / %s",KEY(J,a));break;
    case 5:snprintf(out,80,"Right click / %s",KEY(K,a));break;
    case 6:snprintf(out,80,"%s + %s",KEY(LEFTSHIFT,a),KEY(K,b));break;
    case 7:snprintf(out,80,"Middle click / %s",KEY(I,a));break;
    case 9:snprintf(out,80,"Double %s / %s",KEY(SPACE,a),KEY(R,b));break;
    case 11:return KEY(E,out);
    case 12:snprintf(out,80,"%s / G",KEY(B,a));break;
    case 13:return KEY(F,out);
    case 14:snprintf(out,80,"%s / %s + %s",KEY(Q,a),KEY(LEFTCTRL,b),KEY(Q,c));break;
    case 22:snprintf(out,80,"Hold %s on a tree",KEY(J,a));break;
    case 23:snprintf(out,80,"%s then G",KEY(E,a));break;
    case 25:snprintf(out,80,"%s on a table",KEY(K,a));break;
    case 30:return KEY(L,out);
    case 31:snprintf(out,80,"%s with shield",KEY(LEFTSHIFT,a));break;
    case 32:snprintf(out,80,"Hold %s, release",KEY(K,a));break;
    case 35:snprintf(out,80,"%s on a villager",KEY(K,a));break;
    case 36:snprintf(out,80,"%s on boat or cart",KEY(K,a));break;
    case 37:snprintf(out,80,"%s %s / %s %s",KEY(W,a),KEY(S,b),KEY(A,c),KEY(D,d));break;
    case 38:snprintf(out,80,"%s / F3",KEY(F1,a));break;
    case 41:snprintf(out,80,"F2 / %s",KEY(F5,a));break;
    default:return base;
    }
#undef KEY
    return measure(out)<=126?out:"See Key binds";
}
static void draw_help(Game *g){
    const HelpPage *p=&help[g->tab];
    shadow_box(20,9,360,184,25);edge(20,9,360,184,RGB(0x827f8d));
    hud_stamp(34,18,p->icon,1);hud_mid(200,18,p->title,WHITE,2);
    char page[24];snprintf(page,sizeof page,"%d / %d",g->tab+1,HELP_PAGES);
    hud_text(365-measure(page),22,page,WHITE,1);
    for(int i=0;i<11;i++){
        int y=46+i*13;
        char label[80];
        hud_text(34,y,help_control(g,g->tab,i,label),GOLDEN,1);
        if(g->tab==3&&i==3){
            char key[20];
            snprintf(label,sizeof label,"Get aboard. Use %s to get off.",binding_label(g,KEY_LEFTSHIFT,key));
            hud_text(166,y,label,WHITE,1);
        }else hud_text(166,y,p->row[i][1],WHITE,1);
    }
    button(g,132,203,136,22,"Done",ACT_BACK,0);
    button(g,20,203,106,22,"<  Previous",ACT_PREV,0);
    button(g,274,203,106,22,"Next  >",ACT_NEXT,0);
    hud_mid(200,229,"PgUp / PgDn  Change page     Esc  Back",PAPER,1);
}
int help_check(void){
    for(int p=0;p<HELP_PAGES;p++)for(int i=0;i<11;i++)
        if(measure(help[p].row[i][0])>126||measure(help[p].row[i][1])>204)return 0;
    return 1;
}
static void pause_menu(Game *g){
    int online=net_online();
    hud_mid(200,20,online?"Classic v7":"Game paused",WHITE,2);
    if(!online){
        char msg[72];
        const char *realm=g->region==NETHER?"Nether":g->region==END?"The End":NULL;
        snprintf(msg,sizeof msg,"%.23s    %s%s%s",worlds_title(g),g->creative?"Creative":"Survival",
                 realm?"    ":"",realm?realm:"");
        hud_mid(200,44,msg,PAPER,1);
    }
    button(g,99,66,202,22,"Back to game",ACT_RESUME,0);
    button(g,99,93,99,21,"Settings",ACT_GO,OPTIONS);
    button(g,202,93,99,21,"How to play",ACT_GO,HELP);
    if(!online){
        button(g,99,120,99,21,"Save world",ACT_SAVE,0);
        button(g,202,120,99,21,"Advancements",ACT_GO,JOURNAL);
    }
    button(g,99,151,202,22,online?"Disconnect":"Save and return to title",ACT_LEAVE,0);
    button(g,99,179,202,21,"Return to desktop",ACT_QUIT,0);
    hud_mid(200,211,online?"Esc  Resume     H  How to play":"Esc  Resume     Ctrl + S  Save world",PAPER,1);
}
void paint_menu(Game *g){
    showing_panel=1;
    /* Overlay menus may touch any part of the shared surface. */
    worker.cached=0;worker.last.rev=0;scene->retain=0;worker.prepared_feed=0;
    worker.mirror=NULL;
    memcpy(view,background,sizeof background);
    widget_count=0;if(g->pointer)g->selected=-1;
    if(g->message_until<=msec())g->message_until=0;
    switch(g->menu){
    case HOME_MENU:home_menu(g);break;
    case JOURNAL:journal_view(g);break;
    case WEAVING:loom_view(g);break;
    case BEACON_MENU:beacon_view(g);break;
    case GALLERY:gallery_view(g);break;
    case SIGN_EDIT:sign_view(g);break;
    case READING:reading_view(g);break;
    case WORLDS:case CREATE_WORLD:case WORLD_DETAIL:worlds_menu(g);break;
    case TEMPLATES:worlds(g);break;
    case TRADE:market_view(g);break;
    case ARCANA:case FORGE:workshop_view(g);break;
    case CONTENT:catalog_view(g);break;
    case BREW:
    case OVEN:case CONTAINER:case BACKPACK:case WORKBENCH:storage_view(g);break;
    case BREAK_MENU:pause_menu(g);break;
    case OPTIONS:options(g);break;
    case KEYSET_MENU:keys_panel(g);break;
    case HELP:draw_help(g);break;
    case CONNECT:draw_connect(g);break;
    case CHAT:chat_menu(g);break;
    case DEAD:
        hud_mid(200,46,"You died",WHITE,2);
        button(g,99,112,202,22,"Respawn",ACT_RESPAWN,0);
        button(g,99,141,202,22,"Save and return to title",ACT_LEAVE,0);break;
    }
    if(g->pending){
        shadow_box(0,0,400,240,26);
        int map=g->pending-1;
        const char *title=*g->slot_prefix?worlds_title(g):(unsigned)map<MAP_COUNT?map_names[map]:"";
        hud_mid(200,96,"Loading world...",WHITE,1);
        hud_mid(200,115,title,GOLDEN,1);
        hud_mid(200,132,g->preferred?"Creative":"Survival",PAPER,1);
    }else if(g->message_until>msec()){
        const char *s=g->message;
        shadow_box(195-measure(s)/2,223,10+measure(s),15,26);
        hud_mid(200,226,s,WHITE,1);
    }
    if(!g->pointer&&g->selected>=widget_count)g->selected=0;
    game_cursor(g);
}
