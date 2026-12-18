/* Native wallpaper preview. Only the second image needs temporary memory,
 * and Save swaps the buffers once the preference is safely on disk. */
#include "shell.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Wallpaper primary,alternate;
static int desktop_rev,shown;
static const char *image_path(int n){
    const char *file=getenv(n==2?"SMARTBOOK_ART2":"SMARTBOOK_ART");
    if(file&&file[0])return file;
    return n==2?"/usr/share/smartbook/rt64-rev2.rle":"/usr/share/smartbook/rt64.rle";
}
static int path(char *buf){
    return pathjoin(buf,PATH_MAX,ui.home,".smart-wallpaper");
}
int artwork_revision(void){return desktop_rev;}
int artwork_choice(void){return shown;}
int artwork_load(void){
    char pref[PATH_MAX];
    Wallpaper fresh={0};
    int rev=!path(pref)&&number(pref,3)==2?2:3;
    if(wallpaper_open(&fresh,image_path(rev))){
        rev=5-rev;
        if(wallpaper_open(&fresh,image_path(rev)))return -1;
    }
    artwork_release();
    primary=fresh;ui.back=fresh.pixels;desktop_rev=shown=rev;
    return 0;
}
void artwork_release(void){
    wallpaper_close(&primary);
    wallpaper_close(&alternate);
    ui.back=NULL;
}
static void compare(int rev){
    if(!alternate.pixels&&rev!=desktop_rev){notify(KL("The other drawing is unavailable","Другой рисунок недоступен"));return;}
    shown=rev;
    if(ui.keyboard)ui.focus=rev==2?WALL_TWO:WALL_THREE;
    redraw();
}
static void apply(void){
    if(shown!=desktop_rev&&alternate.pixels){
        char pref[PATH_MAX];char value[2]={(char)('0'+shown),'\n'};
        if(path(pref)||save_text(pref,value,2,0600)){
            notify(KL("Could not save the wallpaper setting","Не удалось сохранить фон"));return;
        }
        Wallpaper last=primary;primary=alternate;alternate=last;ui.back=primary.pixels;desktop_rev=shown;
    }
    go(DESK);
}
static void paint(void){
    const Pixel *bg=shown==desktop_rev||!alternate.pixels?ui.back:alternate.pixels;
    for(int y=clip.y;y<clip.y+clip.h;y++)
        memcpy(canvas+y*WIDTH+clip.x,bg+y*WIDTH+clip.x,(size_t)clip.w*sizeof(Pixel));
    if(glass_mode){
        glass_sheet((Rect){84,408,632,58},0);
        glass_art(ART_DISH,112,436,40);
        glass_label(140,428,SB,ui_copy("Kalyazin RT-64"));
        label(140,446,UI12,RGB(0x324454),
              shown==2?KL("Winter light","Зимний свет"):KL("Reflected light","Отражённый свет"));
        fill(338,419,1,36,RGB(0x9aa6ae));fill(339,419,1,36,WHITE);
        button(desktop_rev==2||alternate.pixels?WALL_TWO:0,352,424,68,25,KL("Rev 2","Вер. 2"),-1,shown==2?1:0);
        button(desktop_rev==3||alternate.pixels?WALL_THREE:0,428,424,68,25,KL("Rev 3","Вер. 3"),-1,shown==3?1:0);
        fill(508,419,1,36,RGB(0x9aa6ae));fill(509,419,1,36,WHITE);
        button(WALL_BACK,521,424,84,25,ui_copy("Cancel"),-1,0);
        button(WALL_APPLY,614,424,89,25,ui_copy("Apply"),-1,1);
        return;
    }
    shadow(117,406,618,59,9,2);
    roundbox(117,406,618,59,9,NAVY);
    label(134,425,SB,WHITE,ui_copy("Kalyazin RT-64"));
    label(134,445,SM,COOL,shown==2?"Winter light":"Reflected light");
    button(desktop_rev==2||alternate.pixels?WALL_TWO:0,292,418,87,35,"Rev 2",-1,shown==2?1:4);
    button(desktop_rev==3||alternate.pixels?WALL_THREE:0,383,418,87,35,"Rev 3",-1,shown==3?1:4);
    button(WALL_BACK,491,418,96,35,ui_copy("Cancel"),-1,4);
    button(WALL_APPLY,594,418,126,35,ui_copy("Apply"),-1,1);
}
int ui_wall(int event,int arg){
    if(event==BEGIN){
        shown=desktop_rev;
        wallpaper_close(&alternate);
        if(wallpaper_open(&alternate,image_path(5-shown))){
            notify(KL("Only the current drawing is available","Доступен только текущий рисунок"));
        }
        ui.focus=shown==2?WALL_TWO:WALL_THREE;ui.keyboard=1;
    }else if(event==DRAW)paint();
    else if(event==LEAVE){wallpaper_close(&alternate);shown=desktop_rev;}
    else if(event==CLICK){
        if(arg==WALL_BACK)go(SETTINGS);
        else if(arg==WALL_APPLY)apply();
        else if(arg==WALL_TWO||arg==WALL_THREE){
            int rev=arg==WALL_TWO?2:3;
            if(ui.keyboard&&rev==shown)apply();
            else compare(rev);
        }
    }else if(event==ARROW||event==KEY){
        if(arg==KEY_ESC){go(SETTINGS);return 1;}
        if(arg==KEY_2||arg==KEY_3){compare(arg==KEY_2?2:3);return 1;}
        if(arg==KEY_ENTER||arg==KEY_KPENTER){apply();return 1;}
        if(arg==KEY_LEFT||arg==KEY_RIGHT){
            if(ui.focus==WALL_BACK||ui.focus==WALL_APPLY)return 0;
            compare(arg==KEY_LEFT?2:3);return 1;
        }
    }
    return 0;
}
