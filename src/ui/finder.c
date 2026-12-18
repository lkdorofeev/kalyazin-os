/* Search works entirely offline. The catalog is immutable and input never
 * becomes an executable name, a command line, or a filesystem path. */
#include "shell.h"
#include "search-text.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
/* Keep only metadata for the newest supported documents in the
 * top-level work folders. Never walk symlinks, profiles or game data. */
typedef struct {
    char leaf[256];
    uint8_t group,tool;
    dev_t device;ino_t inode;time_t time;
} Recent;
static Recent found[128];
static int nfound;
const char *const work_folders[]={"Documents","Downloads","Pictures","Videos"};
static int type_for(const char *s){
    const char *e=strrchr(s,'.');
    if(!e)return 0;
    if(!strcasecmp(e,".bmp")||!strcasecmp(e,".png"))return 1;
    if(!strcasecmp(e,".txt")||!strcasecmp(e,".md")||!strcasecmp(e,".odt")||!strcasecmp(e,".docx"))return 2;
    if(!strcasecmp(e,".csv")||!strcasecmp(e,".tsv")||!strcasecmp(e,".ods")||!strcasecmp(e,".xlsx"))return 3;
    if(!strcasecmp(e,".pdf"))return 5;
    if(!strcasecmp(e,".mp4")||!strcasecmp(e,".m4v"))return 4;
    return 0;
}
static int directory(int i,char *path){
    if((unsigned)i>=NITEMS(work_folders)||pathjoin(path,PATH_MAX,ui.home,work_folders[i]))return -1;
    return open(path,O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW);
}
int has_work_folder(int i){
    char path[PATH_MAX];
    int fd=directory(i,path);
    if(fd<0)return 0;
    close(fd);
    return 1;
}
void open_work_folder(int i){
    char path[PATH_MAX];
    int fd=directory(i,path);
    if(fd<0){notify("Folder unavailable. Open Files to check the location.");return;}
    close(fd);
    catalog_open(4);
    if(ui.program==5)strcpy(ui.document,path);
}
static void index_docs(void){
    nfound=0;
    for(int i=0;i<NITEMS(work_folders);i++){
        char path[PATH_MAX];int fd=directory(i,path);
        if(fd<0)continue;
        DIR *dir=fdopendir(fd);
        if(!dir){close(fd);continue;}
        struct dirent *e;
        int steps=0;
        while(steps++<512&&(e=readdir(dir))){
            int tool=type_for(e->d_name);
            if(!tool||e->d_name[0]=='.'||strpbrk(e->d_name,"\t\n\r"))continue;
            struct stat st;
            if(fstatat(fd,e->d_name,&st,AT_SYMLINK_NOFOLLOW)||!S_ISREG(st.st_mode))continue;
            int j=nfound;
            while(j&&found[j-1].time<st.st_mtime)j--;
            if(j==NITEMS(found))continue;
            if(nfound<NITEMS(found))nfound++;
            memmove(found+j+1,found+j,(size_t)(nfound-j-1)*sizeof *found);
            found[j]=(Recent){.tool=tool,.group=i,.device=st.st_dev,.inode=st.st_ino,.time=st.st_mtime};
            snprintf(found[j].leaf,sizeof found[j].leaf,"%s",e->d_name);
        }
        closedir(dir);
    }
}
static void launch_doc(int pos){
    if((unsigned)pos>=(unsigned)nfound)return;
    Recent *file=found+pos;
    char path[PATH_MAX],name[PATH_MAX];
    int fd=directory(file->group,path);
    struct stat st;
    int valid=fd>=0&&!fstatat(fd,file->leaf,&st,AT_SYMLINK_NOFOLLOW)&&S_ISREG(st.st_mode)&&
        st.st_dev==file->device&&st.st_ino==file->inode&&!pathjoin(name,sizeof name,path,file->leaf);
    if(fd>=0)close(fd);
    if(!valid){notify("The file changed. Open Search again to refresh.");return;}
    /* Files dispatches by the actual extension and validates again. */
    catalog_open(4);
    if(ui.program==5)strcpy(ui.document,name);
}


enum { EXTERNAL=32,DOCUMENT=80 };
typedef struct {int id,score;} Match;
static struct {
    char keys[43],query[85];
    Match match[184];
    int count,at,first,caret,page,highlight;
} finder;
static const int builtin[]={FILES,NOTES,GAME,CALC,SETTINGS,MONITOR,ENERGY,WALL,PROGRAMS};
const char *desktop_detail(int id){
    switch(id){
        case FILES:return ui.drive==DRIVE_SD?"File manager, folders, SD card, USB and video":
                                              "File manager, folders, internal flash, USB and video";
        case NOTES:return "Quick text editor";
        case GAME:return "Create and play worlds";
        case CALC:return "Arithmetic and memory";
        case SETTINGS:return "Wi-Fi, battery, display and sound";
        case ENERGY:return "Charging, voltage and calibration";
        case WALL:return "Kalyazin RT-64 desktop background";
        case MONITOR:return "CPU, RAM, storage and network";
        default:return "All installed applications";
    }
}
static const char *detail(int id){
    if(id>=DOCUMENT){
        int tool=found[id-DOCUMENT].tool;
        return tool==5?"PDF":catalog_title(tool);
    }
    return id>=EXTERNAL?catalog_detail(id-EXTERNAL):desktop_detail(id);
}
static const char *name(int id){return id>=DOCUMENT?found[id-DOCUMENT].leaf:id>=EXTERNAL?catalog_title(id-EXTERNAL):ui_copy(titles[id]);}
static const char *result_title(int id){
    return id==SETTINGS||id==MONITOR||id==PROGRAMS?glass_window_name(id):name(id);
}
static const char *document_kind(int id){
    static const char *const kind[]={"File","Image","Document","Spreadsheet","Video","PDF"};
    return kind[found[id-DOCUMENT].tool];
}
static const char *group(int id){
    if(id>=DOCUMENT)return work_folders[found[id-DOCUMENT].group];
    if(id<EXTERNAL)return "Kalyazin OS";
    int i=id-EXTERNAL;
    if(i==CAT_TERMINAL)return "Kalyazin OS";
    if(i==CAT_DISCORD)return "Internet";
    return i>=CAT_ARCADE?"Games":catalog_title(i-i%8);
}
/* A long download list can share the same translated type and folder.
 * Cache only this query's extra scores, once per type and directory. */
static signed char kind_match[6],folder_match[NITEMS(work_folders)];
static int score(int id){
    const char *q=finder.query;
    if(!*q)return id>=DOCUMENT?2:1;
    int p=search_score(name(id),q);
    if(ink_ru&&id<DOCUMENT){
        int en=search_score(id>=EXTERNAL?catalog_name(id-EXTERNAL):titles[id],q);
        if(en>p)p=en;
    }
    /* Match the name painted by the active theme as well as its keyboard
     * alias. Both “Settings” and “Control Panel” should find the same app. */
    if(glass_mode&&id<EXTERNAL){
        int alias=search_score(result_title(id),q);
        if(alias>p)p=alias;
    }
    if(p)return p;
    if(id>=DOCUMENT){
        const Recent *file=found+id-DOCUMENT;
        signed char *kind=kind_match+file->tool,*folder=folder_match+file->group;
        if(!*kind)*kind=search_score(document_kind(id),q)||search_score(detail(id),q)||
                         (ink_ru&&search_score(ui_copy(document_kind(id)),q))?3:-1;
        if(*kind>0)return *kind;
        if(!*folder)*folder=search_score(group(id),q)||(ink_ru&&search_score(ui_copy(group(id)),q))?2:-1;
        return *folder>0?*folder:0;
    }
    if(search_score(detail(id),q)||(ink_ru&&id<EXTERNAL&&search_score(ui_copy(detail(id)),q)))return 3;
    if(search_score(group(id),q)||(ink_ru&&search_score(ui_copy(group(id)),q)))return 2;
    return 0;
}
static void rank(int id){
    int p=score(id);
    if(!p||finder.count==NITEMS(finder.match))return;
    int i=finder.count++;
    while(i&&finder.match[i-1].score<p){finder.match[i]=finder.match[i-1];i--;}
    finder.match[i]=(Match){id,p};
}
/* The same 25-pixel rows fit nine results in a floating window and
 * fourteen when maximized. Never assign an ID from the task switcher. */
enum {LOOK_TOP=81,LOOK_ROW=25,LOOK_FOOT=24};
static int page_size(void){
    if(!glass_mode)return SEARCH_COUNT;
    return bound((glass_window().h-LOOK_TOP-LOOK_FOOT)/LOOK_ROW,1,TASK_LIST-SEARCH_ROW);
}
static void keep_visible(int at){
    finder.page=page_size();
    finder.at=finder.count?bound(at,0,finder.count-1):0;
    if(finder.at<finder.first)finder.first=finder.at;
    if(finder.at>=finder.first+finder.page)finder.first=finder.at-finder.page+1;
    if(finder.first>finder.count-finder.page)finder.first=bound(finder.count-finder.page,0,finder.count);
}
static void select_row(int at){
    int prior=finder.first;
    if(glass_mode){mark(ui.focus);if(!ui.keyboard)mark(ui.hover);}
    keep_visible(at);
    ui.focus=finder.count?SEARCH_ROW+finder.at-finder.first:glass_mode?GL_FILTER:0;
    finder.highlight=finder.count!=0;
    ui.keyboard=1;
    if(!glass_mode)invalidate((Rect){28,129,744,325});
    else if(prior!=finder.first){
        Rect r=glass_window();
        invalidate((Rect){r.x+1,r.y+LOOK_TOP,r.w-2,r.h-LOOK_TOP-1});
    }else mark(ui.focus);
}
static void collect_matches(void){
    finder.count=finder.first=0;
    memset(kind_match,0,sizeof kind_match);
    memset(folder_match,0,sizeof folder_match);
    for(int i=0;i<NITEMS(builtin);i++){
        int id=builtin[i];
        if(glass_mode&&!*finder.query&&(id==MONITOR||id==SETTINGS||id==ENERGY||id==PROGRAMS))continue;
        rank(id);
    }
    for(int j=0;j<catalog_size();j++)if(j!=4&&catalog_available(j)&&j%8)rank(j+EXTERNAL);
    for(int j=0;j<nfound;j++)if(*finder.query||j<4)rank(j+DOCUMENT);
}
static void refresh(void){
    int translated=search_text(finder.query,finder.keys,0);
    collect_matches();
    if(translated&&!finder.count){
        search_text(finder.query,finder.keys,1);
        collect_matches();
        if(!finder.count)search_text(finder.query,finder.keys,0);
    }
    select_row(0);
    if(glass_mode){
        Rect r=glass_window();invalidate((Rect){r.x+1,r.y+24,r.w-2,r.h-25});
    }else redraw();
}
void open_finder(int code){
    go(FINDER);
    if(ui.app==FINDER&&code){
        finder.keys[0]=0;finder.caret=0;ui_finder(KEY,code);
    }
}
static void open_row(int i){
    if((unsigned)i>=(unsigned)finder.count)return;
    int id=finder.match[i].id;
    if(id>=DOCUMENT)launch_doc(id-DOCUMENT);
    else if(id==FILES)open_files();
    else if(id<EXTERNAL)go((enum App)id);
    else catalog_open(id-EXTERNAL);
}
static void draw(void){
    roundbox(32,66,736,49,9,SEA);roundbox(34,68,732,45,8,LIGHT);
    disc(58,88,9,SEA);disc(58,88,7,LIGHT);
    for(int i=0;i<3;i++)line(64+i,94,71+i,101,SEA);
    if(!*finder.query)label(84,91,REG,SLATE,ui_copy("Search applications and recent files"));
    else label(84,91,REG,INK,finder.query);
    fill(80+width(REG,finder.query)+(*finder.query?7:0),79,2,23,SEA);
    char str[32];
    if(ink_ru)snprintf(str,sizeof str,"Найдено %d",finder.count);
    else snprintf(str,sizeof str,"%d result%s",finder.count,finder.count==1?"":"s");
    right(749,91,SB,SLATE,str);
    if(!finder.count){
        center(400,243,TITLE,INK,ui_copy("No results"));
        center(400,279,REG,SLATE,ui_copy("Try a shorter name, or press Esc to start over."));
    }
    for(int i=0;i<SEARCH_COUNT&&i+finder.first<finder.count;i++){
        int row=SEARCH_ROW+i,j=finder.first+i,id=finder.match[j].id;
        int y=130+53*i,cy=y+25;
        int selected=(ui.hover>=SEARCH_ROW&&ui.hover<SEARCH_ROW+SEARCH_COUNT&&!ui.keyboard)?over(row):finder.at==j;
        add(row,(Rect){33,y,723,51});
        if(selected)roundbox(33,y,723,51,8,ui.down==row?POND:MIST);
        else if(i)fill(97,y-1,639,1,LIGHT);
        if(id>=DOCUMENT)catalog_glyph(62,cy,found[id-DOCUMENT].tool);
        else if(id==FILES||id==NOTES||id==GAME||id==CALC||id==SETTINGS)
            dock_image(40,cy-22,id==FILES?0:id==NOTES?2:id==GAME?6:id==CALC?5:7);
        else if(id>=EXTERNAL&&(id-EXTERNAL)%8)catalog_glyph(62,cy,id-EXTERNAL);
        else{
            roundbox(41,cy-20,42,40,9,DARKAQUA);
            int glyph=id==FILES?I_FOLDER:id==NOTES?I_KEYS:id==MONITOR?I_RISE:id==SETTINGS?I_SYS:
                id==GAME?I_PIN:id==CALC?I_CODE:I_MORE;
            icon(62,cy,glyph,WHITE);
        }
        elide(101,cy,BOLD,INK,id>=DOCUMENT?342:167,name(id));
        elide(id>=DOCUMENT?457:275,cy,SM,SLATE,id>=DOCUMENT?116:303,ui_copy(detail(id)));
        right(706,cy,SB,SEA,ui_copy(group(id)));
        if(selected)icon(730,cy,I_ENTER,SEA);
    }
    if(finder.count>SEARCH_COUNT){
        roundbox(761,131,5,313,2,MIST);
        int y=131+313*finder.first/finder.count;
        roundbox(761,y,5,313*SEARCH_COUNT/finder.count,2,SEA);
    }
}
/* Search shares the window manager's frame, dock and title controls.
 * The entry uses a clipped text viewport so a long query is still
 * editable after restoring a maximized window to its original size. */
static Rect entry_box(void){
    Rect w=glass_window();
    return (Rect){w.x+11,w.y+29,w.w-22,26};
}
static int caret_x(void){
    int n=0;
    const char *s=finder.query;
    for(int i=0;i<finder.caret&&*s;i++)n+=advance(SM,text_next(&s));
    return n;
}
static int text_left(Rect r){
    int extra=caret_x()-(r.w-63);
    return r.x+31-(extra>0?extra:0);
}
static void move_caret(int i){
    finder.caret=bound(i,0,(int)strlen(finder.keys));
    invalidate(entry_box());
}
static void find_entry(Rect w){
    Rect field=entry_box();
    int x=field.x,y=field.y,wide=field.w,cy=y+13;
    add(GL_FILTER,field);
    glass_ramp(w.x+1,w.y+24,w.w-2,36,0,RGB(0xe4ebef),RGB(0xc2ced6));
    fill(w.x+1,w.y+24,w.w-2,1,WHITE);
    fill(w.x+1,w.y+59,w.w-2,1,RGB(0x899aa6));
    roundbox(x,y+1,wide,26,13,WHITE);
    roundbox(x,y,wide,26,13,over(GL_FILTER)?RGB(0x28688e):RGB(0x667d8a));
    glass_ramp(x+1,y+1,wide-2,24,12,RGB(0xb4c4cf),WHITE);
    roundbox(x+2,y+3,wide-4,22,11,WHITE);
    glass_art(ART_MAGNIFIER,x+16,cy,18);
    if(finder.query[0]){
        int cx=x+wide-15;
        add(GL_ERASE,(Rect){cx-11,cy-11,22,22});
        disc(cx,cy,8,ui.down==GL_ERASE?INK:over(GL_ERASE)?RGB(0x226084):RGB(0x8395a1));
        for(int j=0;j<2;j++){
            line(cx-3+j,cy-3,cx+3+j,cy+3,WHITE);
            line(cx-3+j,cy+3,cx+3+j,cy-3,WHITE);
        }
        Rect saved=clip;
        clip=cut(clip,(Rect){x+30,y+3,wide-59,21});
        int start=text_left(field);
        label(start,cy,SM,INK,finder.query);
        fill(start+caret_x(),cy-8,1,16,RGB(0x185981));
        clip=saved;
    }else{
        label(x+33,cy,SM,RGB(0x667d8a),ui_copy("Search applications and recent files"));
        if(over(GL_FILTER))fill(x+30,cy-8,1,16,RGB(0x185981));
    }
}
static int find_art(int id){
    if(id>=DOCUMENT){
        static const int tools[]={ART_FOLDER,ART_PAINT,ART_WRITE,ART_SHEET,ART_VIDEO,ART_WRITE};
        return tools[found[id-DOCUMENT].tool];
    }
    if(id>=EXTERNAL)return glass_program_icon(id-EXTERNAL);
    if(id==FILES)return ART_FOLDER;
    if(id==MONITOR)return ART_TRACE;
    return glass_window_icon(id);
}
static void find_window(void){
    Rect w=glass_window();
    int x=w.x+1,y=w.y,wide=w.w-2,mid=x+wide/2;
    if(finder.page!=page_size()){
        keep_visible(finder.at);
        if(ui.focus>=SEARCH_ROW&&ui.focus<TASK_LIST)ui.focus=SEARCH_ROW+finder.at-finder.first;
    }
    /* Menus temporarily own ui.focus. Preserve the underlying row until
     * they release it, including under partial repaints. */
    if(!glass_menu_active()&&!ui.tasks&&!ui.confirm){
        int row=ui.focus-SEARCH_ROW;
        finder.highlight=(unsigned)row<(unsigned)finder.page&&row+finder.first<finder.count;
        if(finder.highlight)finder.at=finder.first+row;
    }
    int foot=y+LOOK_TOP+finder.page*LOOK_ROW;
    find_entry(w);
    glass_ramp(x,y+60,wide,20,0,WHITE,RGB(0xd4dee4));
    fill(x,y+80,wide,1,RGB(0x8b9da9));
    fill(mid,y+61,1,18,RGB(0xb5c3cc));fill(mid+1,y+61,1,18,WHITE);
    glass_label(x+12,y+70,UI12_B,ui_copy("Name"));
    glass_label(mid+11,y+70,UI12_B,ui_copy("Details"));
    fill(x,y+LOOK_TOP,wide,foot-y-LOOK_TOP,WHITE);
    if(!finder.count){
        int cy=(y+LOOK_TOP+foot)/2;
        glass_art(ART_MAGNIFIER,x+wide/2,cy-25,40);
        center(x+wide/2,cy+12,SB,INK,ui_copy("No matches"));
        center(x+wide/2,cy+34,UI12,SLATE,ui_copy("Try part of a name or press Esc to clear the search."));
    }
    for(int i=0;i<finder.page&&i+finder.first<finder.count;i++){
        int j=finder.first+i,id=finder.match[j].id;
        int top=y+LOOK_TOP+i*LOOK_ROW,cy=top+LOOK_ROW/2;
        int hit=SEARCH_ROW+i;
        add(hit,(Rect){x,top,wide,LOOK_ROW});
        if(top>=clip.y+clip.h||top+LOOK_ROW<=clip.y)continue;
        int selected=finder.highlight&&j==finder.at;
        if(selected)glass_ramp(x,top,wide,LOOK_ROW,0,RGB(0x5397bf),RGB(0x245f86));
        else if(over(hit)||(j&1))fill(x,top,wide,LOOK_ROW,over(hit)?RGB(0xdbeef8):RGB(0xf1f6fa));
        Pixel fg=selected?WHITE:INK,secondary=selected?WHITE:SLATE;
        glass_art(find_art(id),x+19,cy,20);
        elide(x+38,cy,UI12,fg,mid-x-46,result_title(id));
        if(id>=DOCUMENT){
            int folder=mid+(wide/2-16)/2;
            elide(mid+11,cy,UI12,secondary,folder-mid-21,ui_copy(document_kind(id)));
            glass_art(ART_FOLDER,folder,cy,16);
            elide(folder+13,cy,UI12,secondary,x+wide-folder-28,ui_copy(group(id)));
        }else elide(mid+11,cy,UI12,secondary,x+wide-mid-27,
                    id==FILES?(ui.drive==DRIVE_SD?KL("Browse SD and USB drives","Карта SD и USB"):
                    KL("Browse internal flash and USB","Внутренняя память и USB")):ui_copy(detail(id)));
    }
    glass_scroll(x+wide-10,y+LOOK_TOP+1,foot-y-LOOK_TOP-2,finder.count,finder.first,finder.page);
    int fh=y+w.h-foot-1;
    glass_ramp(x,foot,wide,fh,0,RGB(0xeff3f6),RGB(0xcbd6de));
    fill(x,foot,wide,1,RGB(0x8d9ba5));fill(x,foot+1,wide,1,WHITE);
    char count[48];
    if(ink_ru)snprintf(count,sizeof count,"Найдено %d",finder.count);
    else snprintf(count,sizeof count,"%d result%s",finder.count,finder.count==1?"":"s");
    label(x+11,foot+fh/2,UI12_B,INK,count);
    if(finder.count)label(x+125,foot+fh/2,UI12,SLATE,ui_copy("Enter to open"));
    if(finder.count>finder.page){
        snprintf(count,sizeof count,"%d - %d",finder.first+1,finder.first+finder.page);
        right(x+wide-12,foot+fh/2,UI12,SLATE,count);
    }
}
int ui_finder(int event,int arg){
    if(event==BEGIN){
        int keep=glass_mode&&glass_restoring(FINDER),at=finder.at;
        if(!keep){finder.keys[0]=0;finder.caret=0;}
        catalog_scan();index_docs();refresh();
        if(keep)select_row(at);
    }
    if(event==RESUME){index_docs();refresh();}
    if(event==DRAW){if(glass_mode)find_window();else draw();}
    if(event==CLICK){
        if(glass_mode&&arg==GL_ERASE){finder.keys[0]=0;finder.caret=0;refresh();}
        else if(glass_mode&&arg==GL_FILTER){
            int at=finder.caret;
            if(!ui.keyboard){
                int px=text_left(entry_box());
                const char *s=finder.query;
                for(at=0;*s;at++){
                    int dx=advance(SM,text_next(&s));
                    if(ui.mx<px+dx/2)break;
                    px+=dx;
                }
            }
            move_caret(at);select_row(finder.at);
        }else if(arg>=SEARCH_ROW&&arg<SEARCH_ROW+finder.page)open_row(finder.first+arg-SEARCH_ROW);
    }
    if(event==WHEEL)select_row(finder.at-arg);
    if(event!=KEY)return 0;
    int ctrl=ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL];
    int shifted=ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT];
    size_t len=strlen(finder.keys);
    if(arg==KEY_DOWN||arg==KEY_UP||arg==KEY_PAGEDOWN||arg==KEY_PAGEUP)
        select_row(finder.at+(arg==KEY_DOWN?1:arg==KEY_UP?-1:arg==KEY_PAGEUP?-page_size():page_size()));
    else if(glass_mode&&(arg==KEY_HOME||arg==KEY_END))select_row(arg==KEY_HOME?0:finder.count-1);
    else if(glass_mode&&(arg==KEY_LEFT||arg==KEY_RIGHT))
        move_caret(ctrl?(arg==KEY_LEFT?0:(int)len):finder.caret+(arg==KEY_LEFT?-1:1));
    else if(arg==KEY_ENTER||arg==KEY_KPENTER)open_row(finder.at);
    else if(arg==KEY_ESC||(ctrl&&arg==KEY_U)){
        if(!len&&arg==KEY_ESC){
            if(!glass_mode)return 0;
            glass_close(0);return 1;
        }
        finder.keys[0]=0;finder.caret=0;refresh();
    }else if(arg==KEY_BACKSPACE||(glass_mode&&arg==KEY_DELETE)){
        if(arg==KEY_BACKSPACE){
            if(!finder.caret)return 1;
            finder.caret--;
        }
        if((size_t)finder.caret>=len)return 1;
        char *p=finder.keys+finder.caret;
        memmove(p,p+1,len-finder.caret);
        refresh();
    }else if(!ctrl&&len<sizeof finder.keys-1){
        int key=key_ascii(arg,shifted);
        if(key&&(finder.caret||key!=' ')){
            char *p=finder.keys+finder.caret;
            memmove(p+1,p,len+1-finder.caret);*p=search_key(key);
            if(!glass_mode)search_text(finder.query,finder.keys,0);
            if(!glass_mode&&width(REG,finder.query)>540)memmove(p,p+1,len+1-finder.caret);
            else finder.caret++;
            refresh();
        }
    }
    return 1;
}
