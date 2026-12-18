/* Small native app switcher. All actions below are compile-time entries,
 * never labels, user data, filenames or commands interpreted by a shell. */
#include "shell.h"
#include <unistd.h>
#include <string.h>
typedef struct {const char *name,*option,*help;Pixel a,b;} Entry;
static const char *const binary[]={
    "/usr/bin/smartdesk","/usr/bin/smart-net","/usr/bin/smart-arcade",
    "/usr/bin/smart-ml","/usr/bin/mineclonia","/usr/bin/smart-courier",
    "/usr/bin/sb-supertux","/usr/bin/sb-tuxracer","/usr/bin/sb-tuxkart",
    "/usr/bin/smart-discord","/usr/bin/sb-terminal"
};
static const Entry list[]={
    {"SmartDesk",NULL,NULL,0,0},
    {"Paint","paint","Draw and edit pictures",RGB(0xfba960),RGB(0xd95142)},
    {"Write","write","Text documents",RGB(0x69b4f1),RGB(0x285bb0)},
    {"Sheet","sheet","Tables and formulas",RGB(0x43cba1),RGB(0x136c65)},
    {"File manager","files","Home and USB drives",RGB(0x5fcfec),RGB(0x227baf)},
    {"Disks","disks","Drives and free space",RGB(0x93aebb),RGB(0x3a556a)},
    {"Storybook",NULL,"Offline text generator",RGB(0xe29d5c),RGB(0x733f5a)},
    {"User Guide",NULL,"Quick guide, controls and help",RGB(0x8cabcf),RGB(0x43589c)},
    {"Internet",NULL,NULL,0,0},
    {"Web","web","Web and Wikipedia",RGB(0x50ced6),RGB(0x1778ad)},
    {"YouTube","youtube","Search and video links",RGB(0xf48079),RGB(0xc93d51)},
    {"Mail","mail","Inbox and drafts",RGB(0x9a99ea),RGB(0x534398)},
    {"Telegram","--open","Personal inbox",RGB(0x69caf9),RGB(0x1d76bd)},
    {"Channels & bots","telegram","Public Telegram feeds",RGB(0x5eafc5),RGB(0x1d637b)},
    /* Preserve the existing IDs of installed programs and parked sessions. */
    [CAT_ARCADE]={"Arcade",NULL,NULL,0,0},
    {"Rivet Run","drive","3D soft-body cars",RGB(0xf1c45c),RGB(0xbc5d2f)},
    {"Signal Rush","rush","First-person tag",RGB(0x57c4bd),RGB(0x276475)},
    {"SuperTux",NULL,"Side-scrolling platformer",RGB(0x61bdeb),RGB(0x285b9d)},
    {"Tux Racer",NULL,"Downhill racing",RGB(0x72c5e5),RGB(0x3173ab)},
    {"SuperTuxKart",NULL,"Kart racing",RGB(0xbdbfc5),RGB(0x4a5566)},
    {"Discord",NULL,"Direct messages and servers",RGB(0x929dff),RGB(0x4955cb)},
    {"Terminal",NULL,"Shell, vi and Codex",RGB(0x4e6372),RGB(0x152028)}
};
enum {ROWS=8,GUIDE_LINK=7,COURIER=12,CHANNELS=13};
_Static_assert(NITEMS(list)==CAT_COUNT,"launcher row count");
_Static_assert(CAT_COUNT<=32,"installed program bitmap");
static unsigned program_index(unsigned i){
    if(i==CAT_TERMINAL)return 10;
    if(i==CAT_DISCORD)return 9;
    if(i>=CAT_TUX&&i<=CAT_KART)return 6+i-CAT_TUX;
    if(i==6)return 3;
    if(i==COURIER)return 5;
    return i/ROWS;
}
static unsigned installed;
int program_info(int selection,const char **path,const char **option,const char **title){
    if(selection==OPEN_INTERNAL&&ui.drive!=DRIVE_SD)return -1;
    unsigned i=selection==OPEN_INTERNAL?4:(unsigned)selection-1;
    if(i>=NITEMS(list)||i==GUIDE_LINK||!(installed&(1u<<i)))return -1;
    *path=binary[program_index(i)];*option=selection==OPEN_INTERNAL?"--internal":list[i].option;
    *title=list[i].name;return 0;
}
static void glyph(int x,int y,int i){
    if(i==2||i==3||i==4||i==9){
        dock_image(x-22,y-22,i==2?3:i==3?4:i==4?0:1);return;
    }
    const Entry *e=list+i;Pixel c=e->b;
    int half=22;
    roundbox(x-half,y-half+2,2*half,2*half,7,FAINT);
    gradient(x-half,y-half,2*half,2*half,7,e->a,c);
    switch(i){
    case 1:
        disc(x-2,y,14,SNOW);disc(x+8,y+6,6,c);
        disc(x-10,y,3,SEA);disc(x-5,y-7,3,RGB(0xe06853));disc(x+3,y-8,3,AMBER);
        for(int j=-1;j<=1;j++)line(x+14,y-10+j,x,y+8+j,INK);
        disc(x-3,y+10,3,RGB(0x206faf));break;
    case 2:
        roundbox(x-11,y-14,22,28,3,WHITE);
        for(int j=0;j<4;j++)fill(x-7,y-8+j*5,j==3?9:14,2,j?e->a:c);
        break;
    case 3:
        roundbox(x-14,y-11,28,23,3,WHITE);
        fill(x-14,y-6,28,2,c);fill(x-14,y+2,28,1,c);fill(x-6,y-5,1,17,c);fill(x+4,y-5,1,17,c);
        fill(x-5,y-4,9,6,AMBER);break;
    case 4:
        roundbox(x-15,y-11,14,12,3,WHITE);roundbox(x-15,y-7,30,18,4,WHITE);
        fill(x-12,y-4,24,2,e->a);roundbox(x-15,y-1,30,13,3,RGB(0xb8f0ff));break;
    case 5:
        roundbox(x-12,y-14,24,28,5,SNOW);disc(x,y-3,8,SLATE);disc(x,y-3,3,WHITE);
        roundbox(x-9,y+7,18,4,2,INK);fill(x+4,y+8,3,2,AQUA);break;
    case 6:
        roundbox(x-15,y-10,14,22,3,WHITE);roundbox(x+1,y-10,14,22,3,SNOW);
        for(int j=0;j<3;j++){fill(x-12,y-5+j*5,8,2,e->a);fill(x+4,y-5+j*5,8,2,c);}
        fill(x-2,y-12,4,12,AMBER);break;
    case GUIDE_LINK:
        disc(x,y,15,SNOW);disc(x,y-8,2,c);
        fill(x-1,y-3,3,12,c);fill(x-4,y-3,5,2,c);fill(x-4,y+8,10,2,c);break;
    case 9:
        disc(x,y,15,WHITE);disc(x,y,13,c);
        for(int j=-6;j<=6;j+=6)fill(x-12,y+j,24,1,WHITE);
        for(int sign=-1;sign<2;sign+=2){
            for(int q=-1;q<=1;q+=2)line(x,y+q*14,x+sign*6,y+q*7,WHITE);
            fill(x+sign*6,y-7,1,15,WHITE);
        }
        break;
    case 10:
        disc(x,y,14,WHITE);
        for(int j=0;j<12;j++){int h=(12-j)*2/3;fill(x-4+j,y-h,1,2*h+1,c);}
        break;
    case 11:
        roundbox(x-15,y-10,30,21,4,WHITE);
        for(int j=0;j<2;j++){line(x-14,y-8+j,x,y+2+j,c);line(x,y+2+j,x+14,y-8+j,c);}
        break;
    case COURIER:
        for(int j=0;j<26;j++)line(x+12,y-13,x-14+j,y-4+j*2/3,WHITE);
        for(int j=-1;j<=1;j++)line(x-6,y+3+j,x+7,y-7+j,c);
        line(x-5,y+2,x-5,y+10,WHITE);break;
    case CHANNELS:
        roundbox(x-13,y-11,27,20,6,WHITE);
        for(int j=0;j<6;j++)fill(x-8,y+8+j,7-j,1,WHITE);
        for(int j=-6;j<=6;j+=6)disc(x+j,y-1,2,c);
        break;
    case CAT_RIVET:
        roundbox(x-8,y-9,18,14,5,SNOW);fill(x-5,y-6,12,6,SLATE);
        roundbox(x-16,y-1,32,10,4,RGB(0xec5845));fill(x-15,y+3,5,3,AMBER);
        for(int j=-9;j<=10;j+=18){disc(x+j,y+8,5,INK);disc(x+j,y+8,2,WHITE);}
        break;
    case CAT_SIGNAL:
        for(int j=-1;j<=1;j+=2){
            roundbox(x-11+j*4,y-12+j*5,22,24,4,j<0?DARKAQUA:WHITE);
            fill(x-5,y-12+j*5,10,4,AQUA);
        }
        disc(x+4,y+5,8,c);disc(x+4,y+5,4,AQUA);break;
    }
}
void catalog_scan(void){
        unsigned have=0;installed=0;
        for(unsigned j=0;j<NITEMS(binary);j++)if(ui.preview||!access(binary[j],X_OK))have|=1u<<j;
        for(unsigned i=0;i<NITEMS(list);i++){
            if(!list[i].name)continue;
            if(i==GUIDE_LINK||(have&(1u<<program_index(i))))installed|=1u<<i;
        }
}

int catalog_available(int i){return (unsigned)i<NITEMS(list)&&!!(installed&(1u<<i));}
int catalog_size(void){return NITEMS(list);}
const char *catalog_name(int i){
    if(i==PLAY_MINE-1)return "Mineclonia";
    if(i==PLAY_LOCAL-1)return "Video player";
    return (unsigned)i<NITEMS(list)&&list[i].name?list[i].name:"Application";
}
const char *catalog_title(int i){return ui_copy(catalog_name(i));}
const char *catalog_detail(int i){return ui_copy(list[i].help?list[i].help:"Open suite");}
void catalog_glyph(int x,int y,int index){if(index==PLAY_MINE-1||index==PLAY_LOCAL-1){
    glass_art(glass_program_icon(index),x,y,42);
}else if(index>=0&&index<NITEMS(list)){
    if(glass_mode||index>=CAT_TUX)glass_art(glass_program_icon(index),x,y,42);else glyph(x,y,index);
}}
void catalog_open(int i){
    if(i>=0&&i<NITEMS(list)){
        catalog_scan();
        ui_programs(CLICK,PROGRAM_ENTRY+i);
    }
}
int ui_programs(int event,int arg){
    if(event==BEGIN){
        catalog_scan();
        glass_apps_reset();return 1;
    }
    if(event!=CLICK||arg>=GL_DIRECT)return glass_programs(event,arg);
    if(event==CLICK){
        unsigned i=(unsigned)(arg-PROGRAM_ENTRY);
        if(i>=NITEMS(list)||!list[i].name)return 0;
        if(i==GUIDE_LINK){go(GUIDE);return 1;}
        if(!(installed&(1u<<i)))notify("App is not installed");
        else ui.program=(int)i+1;
        return 1;
    }
    return 0;
}
