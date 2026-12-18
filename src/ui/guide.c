/* Keyboard-first, available with the network offline. Keep all topics in
 * the shell's read-only mapping so help never depends on a live browser. */
#include "shell.h"
#include <stdio.h>
#include <string.h>

typedef struct {const char *keys,*use;} Tip;
typedef struct {const char *name,*line;Tip tips[6];} Page;
static const Page guide[]={
    {"Kalyazin OS","Arrows move. Enter opens. Esc returns. Alt+F4 closes.",
        {{"F1 / F2","Files or Notes"},{"F3 / F4","Mineclonia or Calculator"},
         {"F5 / F6","Control Panel or Applications"},{"F7 / F8","User Guide or Live Work Log"},
         {"Alt+Tab / F11","Switch apps or show minimized tasks"},{"F12 / Alt+Down","Menus or quick controls. Esc closes."}}},
    {"Paint","Draw with the trackpad. Right click uses the second color.",
        {{"B / P / E","Brush, pencil or eraser"},{"F / I / T","Fill, sample a color or add text"},
         {"L / R / O","Draw a line, rectangle or ellipse"},{"S, drag","Select an area, then drag it to move"},
         {"H / + / -","Pan, zoom in or zoom out"},{"Ctrl+S","Save a PNG or BMP picture"}}},
    {"Write and Sheet","Use Alt+2 for Write and Alt+3 for Sheet in SmartDesk.",
        {{"Ctrl+1 / 2","In Write, make a heading"},{"Ctrl+T","Make a task or mark it complete"},
         {"F4","Jump to the next unfinished task"},{"F2, Enter","In Sheet, edit and confirm a cell"},
         {"=SUM(B1:B5)","Add five cells in column B"},{"Ctrl+D","Fill down from the top row"}}},
    {"Files and disks","F1 opens Files. Ctrl+I opens Internal Flash. Alt+5 shows space.",
        {{"Enter / Space","Open a file or preview it in place"},{"Backspace","Go up one folder"},
         {"Ctrl+F / F2","Filter names or rename the selection"},{"Ctrl+C / V","Copy, then paste in another folder"},
         {"Delete","Move to Trash. Choose Restore to undo."},{"F5","Refresh the list of files and drives"}}},
    {"Storybook","Type the opening of a story. Both writers run offline.",
        {{"Enter","Write, pause or continue"},{"F2 / F3","Try an opening or change the style"},
         {"Ctrl+R","Start a different draft"},{"Ctrl+S","Save a text copy in Documents"},
         {"F4","Switch writer. Save your draft first."},{"Esc","Close Storybook and return to Apps"}}},
    {"Mineclonia","Press N to create a world. A blank seed gives fresh terrain.",
        {{"W A S D","Move. Use the trackpad to look around."},{"Space / Shift","Jump or sneak. Double jump to fly in Creative."},
         {"Mouse L / R","Mine or use. Ctrl + W to sprint."},{"1 to 9 / E","Select a slot or open the inventory"},
         {"Settings","Turn on Subtitles for nearby sounds"},{"F3 / Esc","World info or pause and save"}}},
    {"Terminal","Ctrl+Alt+Enter opens a shell. Type a command and press Enter.",
        {{"codex","Ask Codex or review an edit"},
         {"codex status","Check remaining plan usage"},
         {"edit file.txt","Edit a file offline. Ctrl+S saves."},
         {"Ctrl+Shift+F","Find text in the terminal history"},
         {"Ctrl+C","Interrupt the running command"},
         {"Alt+Tab","Keep the shell open while switching apps"}}},
    {"Internet","Use Wi-Fi directly. Video support depends on the source.",
        {{"Ctrl+1 to 4","Web, YouTube, Mail or Channels"},{"Ctrl+L","Enter a web address or video search"},
         {"Ctrl+T / W","Open or close a browser tab"},{"Ctrl+D / B","Save a public page or read saved pages"},
         {"Ctrl+J","Find public videos and open MP4 links"},{"F11","Toggle full-page reading"}}},
    {"Arcade","Press F6 and type either game name to open it.",
        {{"Rivet Run","WASD to drive, Space to skid, R to repair"},
         {"Signal Rush","WASD to move, Space to dash and E to scan"},
         {"F1","Show the controls for this game"},
         {"P","Pause or resume play"},
         {"Alt+Tab","Switch apps and keep your game open"},
         {"Alt+F4","Quit the game and return to the desktop"}}},
    {"YouTube","Ctrl+L opens search or a link. Alt+Down shows more results.",
        {{"Space / Enter","Play the result or open its details"},
         {"Space / J / L","Pause or skip ten seconds back or ahead"},
         {"C / V / M","Show captions, move them or toggle sound"},
         {"T / Ctrl+F","Read or search the loaded captions"},
         {"Arrows / Enter","Pick a line and play from that time"},
         {"Esc","Close the transcript or return to results"}}}
};
static int current;
/* Keep all ten number shortcuts in the same order in both appearances. */
enum { GUIDE_RAIL=172, GUIDE_COLUMN=149, GUIDE_FOOT=24, GUIDE_HEAD=56 };
static const uint8_t topic_art[]={
    ART_DISH,ART_PAINT,ART_WRITE,ART_FOLDER,ART_STORY,
    ART_MINE,ART_TERMINAL,ART_WEB,ART_RIVET,ART_VIDEO
};
_Static_assert(NITEMS(guide)==NITEMS(topic_art),"Missing help topic icon");
static const Tip shell_extra[]={
    {"F9 / F10","System Monitor or Battery"},
    {"Ctrl+Alt+Enter","Terminal, editor and Codex"},
    {"Ctrl+Space","Find apps and recent files"},
    {"Shift+F10","Open the selected dock icon's menu"}
};
static const Tip chat_extra[]={
    {"Discord","Ctrl+K searches chats. F1 shows keys."},
    {"Ctrl+1 / 2 / 3","Discord messages, servers or friends"},
    {"Ctrl+I / E","Write a message or pick an emoji"}
};
static int tip_count(int page){
    return NITEMS(guide[0].tips)+(page==0?NITEMS(shell_extra):page==7&&catalog_available(CAT_DISCORD)?NITEMS(chat_extra):0);
}
static Tip tip_at(int page,int i){
    int n=NITEMS(guide[0].tips);
    if(i>=n)return page==7?chat_extra[i-n]:shell_extra[i-n];
    if(!page&&i==5)return (Tip){"F12 / Alt+Down","Open menus or Quick Controls"};
    return guide[page].tips[i];
}
/* Titles and actions are not keys. Use the same artwork as their
 * launcher or menu entries instead of drawing keyboard caps for them. */
static int action_icon(int page,int i){
    static const int arcade[]={ART_RIVET,ART_SIGNAL};
    if(page==8&&i<NITEMS(arcade))return arcade[i];
    if(page==7&&i==6)return ART_DISCORD;
    if(page==6&&i<3)return ART_TERMINAL;
    if(page==5&&i==2)return ART_MOUSE;
    if(page==5&&i==4)return ART_SETTINGS;
    if(page==2&&i==4)return ART_SHEET;
    return -1;
}
static void keycap(int x,int cy,int w,const char *text){
    int y=cy-10;
    roundbox(x+1,y+2,w,20,4,RGB(0xc5ced5));
    roundbox(x,y,w,21,4,RGB(0x586875));
    glass_ramp(x+1,y+1,w-2,19,3,RGB(0xf5f9fb),RGB(0x8e9eaa));
    glass_ramp(x+2,y+1,w-4,16,2,RGB(0xe3ebf1),WHITE);
    fill(x+4,y+1,w-8,1,WHITE);
    center(x+w/2,cy-1,UI12_B,INK,text);
}
/* Use the same measurements for painting and the column-fit test. */
static int caps(int x,int cy,const char *keys,int draw){
    int left=x,wasd=!strcmp(keys,"W A S D");
    const char *s=keys;
    while(*s){
        const char *cutoff=wasd?strchr(s,' '):strstr(s," / ");
        if(!cutoff)cutoff=s+strlen(s);
        size_t n=(size_t)(cutoff-s);
        char part[32];
        if(n>=sizeof part)return INT_MAX;
        memcpy(part,s,n);part[n]=0;
        int w=bound(width(UI12_B,part)+10,22,512);
        if(draw)keycap(x,cy,w,part);
        x+=w;
        if(!*cutoff)break;
        if(!wasd&&draw)center(x+6,cy,UI12,SLATE,"/");
        x+=wasd?4:12;
        s=cutoff+(wasd?1:3);
    }
    return x-left;
}
int check_guide(void){
    for(int i=0;i<NITEMS(guide);i++){
        const Page *p=guide+i;
        if(width(BOLD,p->name)>157||width(SM,p->line)>503){
            fprintf(stderr,"Guide heading too wide %s\n",p->name);return -1;
        }
        for(int j=0;j<NITEMS(p->tips);j++){
            Tip t=p->tips[j];
            if(width(SB,t.keys)>134||width(SM,t.use)>351){
                fprintf(stderr,"Guide line too wide %s / %s\n",t.keys,t.use);return -1;
            }
        }
        /* A 640-pixel floating window is the narrowest layout. */
        int page=640-2-GUIDE_RAIL;
        if(width(UI12_B,p->name)>GUIDE_RAIL-57||width(SM,p->line)>page-26||
           width(BOLD,p->name)>page-26)return -2;
        for(int j=0;j<tip_count(i);j++){
            Tip t=tip_at(i,j);
            int keys=action_icon(i,j)<0?caps(0,0,t.keys,0):width(UI12_B,t.keys)+25;
            if(keys>GUIDE_COLUMN-20||width(SM,t.use)>page-GUIDE_COLUMN-12){
                fprintf(stderr,"Guide window text too wide %s / %s\n",t.keys,t.use);return -3;
            }
        }
    }
    return 0;
}
static void topic(int next){
    current=(next+NITEMS(guide))%NITEMS(guide);
    if(glass_mode){
        glass_key_focus(GUIDE_ITEM+current);
        Rect w=glass_window();
        invalidate((Rect){w.x+1,w.y+24,w.w-2,w.h-25});
        return;
    }
    ui.focus=GUIDE_ITEM+current;
    ui.keyboard=1;redraw();
}
static void guide_window(void){
    Rect w=glass_window();
    int x=w.x+1,y=w.y+24,wide=w.w-2,foot=w.y+w.h-1-GUIDE_FOOT;
    int px=x+GUIDE_RAIL,pw=wide-GUIDE_RAIL;
    const Page *p=guide+current;
    /* Divide the exact available height, retaining the final pixel of
     * each row in the hit table when changing between window sizes. */
    int list=y+23,area=foot-list;
    glass_ramp(x,y,GUIDE_RAIL,22,0,WHITE,RGB(0xc7d4df));
    fill(x,y+22,GUIDE_RAIL,1,RGB(0x96a5b3));
    glass_label(x+10,y+11,UI12_B,"Topics");
    right(px-9,y+11,UI12,SLATE,"Key");
    glass_ramp(x,list,GUIDE_RAIL,area,0,RGB(0xeaf0f5),RGB(0xcbd8e3));
    for(int i=0;i<NITEMS(guide);i++){
        int top=list+area*i/NITEMS(guide),end=list+area*(i+1)/NITEMS(guide);
        int cy=(top+end)/2,id=GUIDE_ITEM+i,selected=i==current;
        add(id,(Rect){x,top,GUIDE_RAIL-1,end-top});
        if(top>=clip.y+clip.h||end<=clip.y)continue;
        if(selected){
            glass_ramp(x,top,GUIDE_RAIL-1,end-top,0,RGB(0x5094b6),RGB(0x205779));
            fill(x,top,GUIDE_RAIL-1,1,RGB(0x377591));
            fill(x,top+1,GUIDE_RAIL-1,1,RGB(0x80b1c8));
        }else if(over(id))fill(x,top,GUIDE_RAIL-1,end-top,RGB(0xf5fbff));
        glass_art(topic_art[i],x+17,cy,20);
        label(x+33,cy,selected?UI12_B:UI12,selected?WHITE:INK,ui_copy(guide[i].name));
        char key[2]={(char)('0'+(i+1)%10),0};
        right(px-10,cy,UI12,selected?WHITE:SLATE,key);
    }
    fill(px-1,y,1,foot-y,RGB(0x899caa));
    glass_ramp(px,y,pw,GUIDE_HEAD,0,RGB(0xf9fbfc),RGB(0xd9e3ea));
    fill(px,y,pw,1,WHITE);fill(px,y+GUIDE_HEAD-1,pw,1,RGB(0x9bacb8));
    glass_label(px+13,y+17,BOLD,ui_copy(p->name));
    label(px+13,y+38,SM,SLATE,p->line);
    int start=y+GUIDE_HEAD,count=tip_count(current);
    fill(px,start,pw,foot-start,WHITE);
    for(int i=0;i<count;i++){
        int top=start+(foot-start)*i/count,end=start+(foot-start)*(i+1)/count;
        if(top>=clip.y+clip.h||end<=clip.y)continue;
        int cy=(top+end)/2,art=action_icon(current,i);
        Tip t=tip_at(current,i);
        if(i&1)fill(px,top,pw,end-top,RGB(0xf1f6fa));
        if(art>=0){
            glass_art(art,px+22,cy,20);
            label(px+37,cy,UI12_B,INK,t.keys);
        }else caps(px+12,cy,t.keys,1);
        label(px+GUIDE_COLUMN,cy,SM,INK,t.use);
    }
    glass_ramp(x,foot,wide,GUIDE_FOOT,0,RGB(0xeff3f6),RGB(0xcbd6de));
    fill(x,foot,wide,1,RGB(0x8b9ca9));fill(x,foot+1,wide,1,WHITE);
    char pos[24];snprintf(pos,sizeof pos,ink_ru?"Тема %d из %d":"Topic %d of %d",current+1,NITEMS(guide));
    label(x+10,foot+12,UI12_B,INK,pos);
    label(px+12,foot+12,UI12,SLATE,current?"Use arrows or number keys to change topics":
          "A lit terminal indicates an SSH connection.");
    right(x+wide-11,foot+12,UI12_B,INK,"Esc to close");
}
int ui_guide(int event,int arg){
    if(event==BEGIN){
        catalog_scan();
        topic(glass_mode&&glass_restoring(GUIDE)?current:0);
    }
    else if(event==DRAW&&glass_mode)guide_window();
    else if(event==DRAW){
        const Page *p=guide+current;
        fill(0,39,226,441,LIGHT);fill(226,39,1,441,FAINT);
        for(int i=0;i<NITEMS(guide);i++){
            int y=57+40*i,id=GUIDE_ITEM+i;
            add(id,(Rect){0,y,226,39});
            int hot=over(id);
            if(i==current||hot)fill(0,y,226,39,i==current?POND:MIST);
            if(i==current)fill(0,y,3,39,SEA);
            label(21,y+20,i==current?BOLD:REG,i==current?SEA:INK,guide[i].name);
            if(i==current)icon(205,y+20,I_RIGHT,SEA);
        }
        label(253,90,TITLE,INK,p->name);
        label(253,122,SM,SLATE,p->line);
        for(int i=0;i<NITEMS(p->tips);i++){
            int y=147+i*44;
            fill(252,y-3,504,1,LIGHT);
            label(253,y+19,SB,SEA,p->tips[i].keys);
            label(408,y+19,SM,INK,p->tips[i].use);
        }
        fill(252,418,504,1,FAINT);
        label(253,438,SM,SLATE,current==7&&catalog_available(CAT_DISCORD)?"In Discord, press Ctrl+K to find a chat.":
            current?"Up and down change topics":"F9  System monitor      F10  Battery");
        right(756,438,SB,SEA,"Esc   Back to Apps");
    }else if(event==CLICK){
        if((unsigned)(arg-GUIDE_ITEM)<NITEMS(guide))topic(arg-GUIDE_ITEM);
        else return 0;
    }else if(event==WHEEL)topic(current+(arg>0?-1:1));
    else if(event==KEY){
        if(arg==KEY_ESC){if(glass_mode)glass_close(0);else go(PROGRAMS);}
        else if(arg==KEY_UP||arg==KEY_LEFT||arg==KEY_PAGEUP)topic(current-1);
        else if(arg==KEY_DOWN||arg==KEY_RIGHT||arg==KEY_PAGEDOWN)topic(current+1);
        else if(arg>=KEY_1&&arg<=KEY_9)topic(arg-KEY_1);
        else if(arg==KEY_0)topic(9);
        else return 0;
    }else return 0;
    return 1;
}
