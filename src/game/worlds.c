/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Named worlds are independent save sets. Never use a typed name or
 * seed as a filename. A fresh random identifier also isolates two runs
 * of exactly the same terrain, including their Nether, End and edits. */
#include "hud.h"
#include "menu_private.h"
#include "world_info.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { ROWS=4 };
typedef struct {WorldInfo data;int64_t last;int map;uint32_t flags,difficulty;} Row;
static const char *const difficulties[]={"Normal","Peaceful","Easy","Hard"};
static struct {
    Row *rows;
    int count,allocated,page,failed;
    int field,replace,archives,hidden,edit,level,starter,cursor,anchor;
    unsigned random,version,last_default;
    WorldCard sheet[ROWS],draft;
    char name[24],seed[32],playing[36];
} shelf;
static unsigned draw_seed(void){
    static uint32_t counter;
    uint32_t v=0;
    int fd=open("/dev/urandom",O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    if(fd>=0){
        if(read(fd,&v,sizeof v)!=sizeof v)v=0;
        close(fd);
    }
    return dice(v^(unsigned)ns()^(unsigned)getpid()^(++counter*0x9e3779b9u));
}
static unsigned seed_value(const char *s){
    if(!*s)return shelf.random;
    char *end;errno=0;
    unsigned long n=strtoul(s,&end,10);
    if(!errno&&!*end&&n<=UINT32_MAX)return (uint32_t)n;
    return crc32_data(s,strlen(s));
}
static void prefix(Game *g,unsigned id){
    if(id)snprintf(g->slot_prefix,sizeof g->slot_prefix,"w%08x-",id);
    else g->slot_prefix[0]=0;
}
static int create(Game *g){
    WorldInfo w={.version=shelf.version,.creative=g->preferred,.seed=seed_value(shelf.seed)};
    const char *p=shelf.name;
    while(*p==' ')p++;
    snprintf(w.title,sizeof w.title,"%s",*p?p:"New World");
    for(int n=(int)strlen(w.title);n>0&&w.title[n-1]==' ';)w.title[--n]=0;
    int dir=world_dir(g);
    if(dir<0)return -1;
    int fd=-1;char file[32];
    for(int i=0;i<32&&fd<0;i++){
        w.id=draw_seed();if(!w.id)continue;
        snprintf(file,sizeof file,"world-%08x.mcw",w.id);
        fd=openat(dir,file,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
        if(fd<0&&errno!=EEXIST)break;
    }
    if(fd<0){close(dir);return -1;}
    w.check=world_info_check(&w);
    int ok=write(fd,&w,sizeof w)==sizeof w&&!fsync(fd);
    if(close(fd)||fsync(dir))ok=0;
    if(ok&&(shelf.starter||shelf.level)){
        WorldCard c;
        if(card_load(dir,&c,w.id,MAP_FRONTIER,w.seed,w.creative)!=0)ok=0;
        else{
            c.flags=shelf.starter?CARD_START:0;c.difficulty=shelf.level;
            if(card_store(dir,&c))ok=0;
        }
    }
    if(!ok)unlinkat(dir,file,0);
    close(dir);
    if(!ok)return -1;
    prefix(g,w.id);g->world_seed=w.seed;
    snprintf(shelf.playing,sizeof shelf.playing,"%s",w.title);
    return 0;
}
static int order(const void *pa,const void *pb){
    const Row *a=pa,*b=pb;
    if((a->flags^b->flags)&CARD_STAR)return a->flags&CARD_STAR?-1:1;
    if(a->last!=b->last)return a->last>b->last?-1:1;
    if(a->data.id!=b->data.id)return a->data.id>b->data.id?-1:1;
    return strcmp(a->data.title,b->data.title);
}
static int next_row(Row row){
    if(shelf.count==shelf.allocated){
        if(shelf.allocated>=4096)return 0;
        int n=shelf.allocated?shelf.allocated*2:16;
        Row *v=realloc(shelf.rows,(size_t)n*sizeof *v);
        if(!v)return 0;
        shelf.allocated=n;shelf.rows=v;
    }
    shelf.rows[shelf.count++]=row;return 1;
}
static void recent(Game *g){
    shelf.hidden=0;
    shelf.page=shelf.count=shelf.failed=0;
    int fd=world_dir(g);if(fd<0)return;
    DIR *d=fdopendir(fd);if(!d){close(fd);return;}
    struct dirent *e;
    while((e=readdir(d))){
        const char *file=e->d_name;
        Row row={.map=MAP_FRONTIER};
        WorldInfo *info=&row.data;
        char tag[12]={0};
        if(!strncmp(file,"world-",6)){
            if(!world_info_read(fd,file,info)){shelf.failed++;continue;}
            snprintf(tag,sizeof tag,"w%08x-",info->id);
        }else if(!strncmp(file,"map-",4)){
            /* Also surface the old saves. The Overworld file exists before
             * leaving for another realm, so each game appears only once. */
            unsigned m,seed;char mode,rest;
            if(sscanf(file,"map-%1u-%8x-%c.0.mcs%c",&m,&seed,&mode,&rest)!=3||
                m>=MAP_COUNT||(mode!='s'&&mode!='c'))continue;
            char expected[48];snprintf(expected,sizeof expected,"map-%u-%08x-%c.0.mcs",m,seed,mode);
            if(strcmp(file,expected))continue;
            row.map=m;info->seed=seed;info->creative=mode=='c';
            snprintf(info->title,sizeof info->title,"%s",map_names[m]);
        }else continue;
        struct stat st;
        if(fstatat(fd,file,&st,AT_SYMLINK_NOFOLLOW)||!S_ISREG(st.st_mode))continue;
        row.last=st.st_mtime;
        for(int j=0;j<REGIONS;j++){
            char name[64];snprintf(name,sizeof name,"%smap-%d-%08x-%c.%d.mcs",tag,row.map,
                     info->seed,info->creative?'c':'s',j);
            if(!fstatat(fd,name,&st,AT_SYMLINK_NOFOLLOW)&&S_ISREG(st.st_mode)&&st.st_mtime>row.last)
                row.last=st.st_mtime;
        }
        WorldCard info_card;
        int state=card_load(fd,&info_card,info->id,row.map,info->seed,info->creative);
        if(state<0)shelf.failed++;
        if(state>0){
            row.flags=info_card.flags;row.difficulty=info_card.difficulty;
            if(info_card.title[0])memcpy(info->title,info_card.title,sizeof info->title);
        }
        if(!!(row.flags&CARD_ARCHIVE)!=shelf.archives){shelf.hidden++;continue;}
        if(!next_row(row)){shelf.failed++;break;}
    }
    closedir(d);
    if(shelf.count>1)qsort(shelf.rows,shelf.count,sizeof(Row),order);
}
/* Keep at most four visible photos, even in a large directory. */
static void load_photos(Game *g){
    int dir=world_dir(g);
    memset(shelf.sheet,0,sizeof shelf.sheet);
    if(dir<0)return;
    for(int i=0;i<ROWS&&i+shelf.page*ROWS<shelf.count;i++){
        Row *r=shelf.rows+i+shelf.page*ROWS;
        card_load(dir,&shelf.sheet[i],r->data.id,r->map,r->data.seed,r->data.creative);
    }
    close(dir);
}
static void clear_rows(void){
    free(shelf.rows);shelf.rows=NULL;shelf.count=shelf.allocated=0;
}
const char *worlds_title(const Game *g){
    if(g->card.title[0])return g->card.title;
    return *g->slot_prefix?shelf.playing:map_names[g->world_id];
}
/* Keep default titles distinct without using a title as a save key. */
static void default_name(void){
    uint32_t used[129]={0};
    for(int i=0;i<shelf.count;i++){
        const char *p=shelf.rows[i].data.title;
        if(strncmp(p,"New World",9))continue;
        p+=9;
        if(!*p)used[0]|=2;
        else if(*p==' '&&p[1]>='1'&&p[1]<='9'){
            char *end;unsigned long n=strtoul(p+1,&end,10);
            if(!*end&&n>1&&n<=4096)used[n>>5]|=1u<<(n&31);
        }
    }
    unsigned n=1;while(used[n>>5]&(1u<<(n&31)))n++;
    if(n==1)strcpy(shelf.name,"New World");
    else snprintf(shelf.name,sizeof shelf.name,"New World %u",n);
}
void worlds_init(Game *g){
    prefix(g,0);
    if(g->menu==WORLDS){
        int previous=g->previous==WORLD_DETAIL;
        if(!previous)shelf.archives=0;
        clear_rows();recent(g);
        if(previous)for(int i=0;i<shelf.count;i++){
            const Row *r=shelf.rows+i;
            if(r->data.id==shelf.draft.id&&(unsigned)r->map==shelf.draft.map&&r->data.seed==shelf.draft.seed&&
               r->data.creative==shelf.draft.creative){
                shelf.page=i/ROWS;g->selected=2*(i%ROWS);break;
            }
        }
        load_photos(g);return;
    }
    if(g->previous==HOME_MENU||shelf.archives){shelf.archives=0;recent(g);}
    default_name();clear_rows();
    shelf.random=draw_seed();shelf.starter=0;shelf.level=STANDARD;shelf.version=WORLD_CITY;
    shelf.last_default=WORLD_CITY;
    shelf.field=1;shelf.replace=1;shelf.seed[0]=0;
    g->selected=0;
}
void worlds_page(Game *g,int dir){
    int n=(shelf.count+ROWS-1)/ROWS;
    shelf.page=limit(shelf.page+dir,0,n?n-1:0);
    load_photos(g);
    if(!g->pointer)g->selected=0;
    widget_count=0;event_dirty();
}
static void detail_open(Game *g,int i){
    if(i<0||i>=shelf.count||i/ROWS!=shelf.page)return;
    WorldCard c=shelf.sheet[i%ROWS];
    if(!c.magic){last_message(g,"World details are unreadable. Saves left alone.");return;}
    shelf.edit=i;shelf.draft=c;
    snprintf(shelf.name,sizeof shelf.name,"%s",shelf.rows[i].data.title);
    shelf.field=1;shelf.replace=1;
    go_menu(g,WORLD_DETAIL);
}
static void finish_detail(Game *g,int archive){
    WorldCard c=shelf.draft;
    const char *p=shelf.name;
    while(*p==' ')p++;
    if(!*p){last_message(g,"Enter a name first");return;}
    memset(c.title,0,sizeof c.title);
    snprintf(c.title,sizeof c.title,"%s",p);
    for(int n=(int)strlen(c.title);n>0&&c.title[n-1]==' ';)c.title[--n]=0;
    if(archive)c.flags^=CARD_ARCHIVE;
    int dir=world_dir(g);
    int error=card_store(dir,&c);
    if(dir>=0)close(dir);
    if(error){last_message(g,"World details could not be saved");return;}
    if(archive)shelf.archives=0;
    go_menu(g,WORLDS);
    last_message(g,!archive?"Changes saved":c.flags&CARD_ARCHIVE?
        "World archived. Press A to restore it.":"World restored");
}
static int text_extent(const char *s,int n);
static void focus_text(Game *g,int field){
    int click=field&&field==shelf.field&&g->pointer&&!shelf.replace;
    shelf.field=field;shelf.replace=1;
    if(!click)return;
    int detail=g->menu==WORLD_DETAIL;
    const char *s=field==1?shelf.name:shelf.seed;
    int first=0,cursor=limit(shelf.cursor,0,(int)strlen(s));
    while(first<cursor&&text_extent(s+first,cursor-first)>(detail?282:278))first++;
    int mouse=g->mouse_x-(detail?58:60);
    int i=first,left=0;
    while(s[i]){
        int right=text_extent(s+first,i-first+1);
        if(mouse<(left+right)/2)break;
        i++;left=right;
    }
    shelf.replace=0;shelf.cursor=shelf.anchor=i;
}
static void creator_tab(Game *g,int tab){
    g->tab=limit(tab,0,2);g->selected=0;
    shelf.field=g->tab==2?0:g->tab+1;shelf.replace=1;
    /* Invalidate stale targets on a rapid sequence of key or mouse events.
     * The text state is available before the next draw. */
    widget_count=0;event_dirty();
}
void worlds_edit(Game *g,int op,int value){
    if(g->menu==WORLDS){
        if(op==ACT_WPAGE){worlds_page(g,value);return;}
        if(op==ACT_ARCHIVES){
            shelf.archives^=1;recent(g);load_photos(g);g->selected=0;widget_count=0;event_dirty();return;
        }
        if(op==ACT_EDIT_WORLD||(op==ACT_RECENT&&shelf.archives)){detail_open(g,value);return;}
        if(op!=ACT_RECENT||value<0||value>=shelf.count)return;
        Row r=shelf.rows[value];
        prefix(g,r.data.id);
        if(r.map>=MAP_SEEDED)g->world_seed=r.data.seed;
        g->preferred=r.data.creative;
        snprintf(shelf.playing,sizeof shelf.playing,"%s",r.data.title);
        g->pending=r.map+1;clear_rows();
    }else if(g->menu==WORLD_DETAIL){
        if(op==ACT_RECREATE&&shelf.draft.id){
            WorldCard c=shelf.draft;
            /* go_menu releases the row list. Retain the source generator
             * so recreating an SDW1 seed reproduces its original terrain. */
            unsigned version=shelf.rows[shelf.edit].data.version;
            char title[24];snprintf(title,sizeof title,"%.16s (new)",shelf.name);
            go_menu(g,CREATE_WORLD);
            shelf.version=version;
            if(version!=WORLD_FLAT&&version!=WORLD_LEVEL&&version!=WORLD_VOID)shelf.last_default=version;
            snprintf(shelf.name,sizeof shelf.name,"%s",title);
            snprintf(shelf.seed,sizeof shelf.seed,"%u",c.seed);
            g->preferred=c.creative;shelf.level=c.difficulty;shelf.starter=!!(c.flags&CARD_START);
            return;
        }
        if(op==ACT_RENAME||op==ACT_SHELVE){finish_detail(g,op==ACT_SHELVE);return;}
        focus_text(g,op==ACT_NEW_FIELD?1:0);
        if(op==ACT_STAR)shelf.draft.flags^=CARD_STAR;
        if(op==ACT_DIFFICULTY)shelf.draft.difficulty=(shelf.draft.difficulty+LEVELS_GAME+value)%LEVELS_GAME;
    }else if(g->menu==CREATE_WORLD){
        if(op==ACT_WPAGE){creator_tab(g,value);return;}
        if(op==ACT_NEW_FIELD){
            focus_text(g,value);
            if(value)g->selected=0;
        }
        if(op==ACT_WORLD_TYPE){
            if(shelf.version==WORLD_FLAT||shelf.version==WORLD_LEVEL)shelf.version=WORLD_VOID;
            else if(shelf.version==WORLD_VOID)shelf.version=shelf.last_default;
            else {shelf.last_default=shelf.version;shelf.version=WORLD_LEVEL;}
            shelf.field=0;widget_count=0;
        }
        if(op==ACT_STRUCTURES&&shelf.version!=WORLD_FLAT&&shelf.version!=WORLD_LEVEL&&shelf.version!=WORLD_VOID){
            shelf.field=0;
            if(shelf.version==WORLD_CITY||shelf.version==WORLD_CITY_OPEN)
                shelf.version=shelf.version==WORLD_CITY?WORLD_CITY_OPEN:WORLD_CITY;
            else if(shelf.version==WORLD_ORCHARD||shelf.version==WORLD_ORCHARD_OPEN)
                shelf.version=shelf.version==WORLD_ORCHARD?WORLD_ORCHARD_OPEN:WORLD_ORCHARD;
            else if(shelf.version==WORLD_CLIMATE||shelf.version==WORLD_WILDERNESS)
                shelf.version=shelf.version==WORLD_CLIMATE?WORLD_WILDERNESS:WORLD_CLIMATE;
            else shelf.version=shelf.version==WORLD_OPEN?
                (shelf.last_default==WORLD_INFO?WORLD_INFO:WORLD_WILD):WORLD_OPEN;
        }
        if(op==ACT_ROLL){
            snprintf(shelf.seed,sizeof shelf.seed,"%u",draw_seed());
            if(g->tab==1){shelf.field=2;shelf.replace=1;g->selected=0;}
        }
        if(op==ACT_DIFFICULTY||op==ACT_START_KIT){
            shelf.field=0;
            if(op==ACT_DIFFICULTY)shelf.level=(shelf.level+LEVELS_GAME+value)%LEVELS_GAME;
            else shelf.starter^=1;
        }
        if(op==ACT_MAKE_WORLD){
            if(create(g)){last_message(g,"Could not save the new world");return;}
            g->pending=MAP_FRONTIER+1;
        }
    }
    event_dirty();
}
int world_text_active(const Game *g){
    return (g->menu==CREATE_WORLD||g->menu==WORLD_DETAIL)&&shelf.field;
}
static int text_extent(const char *s,int n){
    char buf[36];int len=limit(n,0,(int)sizeof buf-1);
    memcpy(buf,s,len);buf[len]=0;return measure(buf)+(len>0);
}
static int field_key(Game *g,unsigned code,int shift){
    char *s=shelf.field==1?shelf.name:shelf.seed;
    int cap=shelf.field==1?(int)sizeof shelf.name:(int)sizeof shelf.seed;
    const unsigned char *down=keys_now();
    int ctrl=down[KEY_LEFTCTRL]||down[KEY_RIGHTCTRL];
    int len=(int)strlen(s);
    int cursor=shelf.replace?len:limit(shelf.cursor,0,len);
    int anchor=shelf.replace?0:limit(shelf.anchor,0,len);
    int lo=cursor<anchor?cursor:anchor,hi=cursor<anchor?anchor:cursor;
    if(ctrl&&code==KEY_A){shelf.replace=1;g->pointer=0;g->selected=shelf.field-1;return 1;}
    if(code==KEY_LEFT||code==KEY_RIGHT||code==KEY_HOME||code==KEY_END){
        if(code==KEY_HOME)cursor=0;
        else if(code==KEY_END)cursor=len;
        else if(lo!=hi&&!shift)cursor=code==KEY_LEFT?lo:hi;
        else if(ctrl&&code==KEY_LEFT){
            while(cursor&&s[cursor-1]==' ')cursor--;
            while(cursor&&s[cursor-1]!=' ')cursor--;
        }else if(ctrl){
            while(cursor<len&&s[cursor]!=' ')cursor++;
            while(cursor<len&&s[cursor]==' ')cursor++;
        }else cursor=limit(cursor+(code==KEY_LEFT?-1:1),0,len);
    }else{
        int ch=key_ascii(code,shift);
        int remove=code==KEY_BACKSPACE||code==KEY_DELETE;
        if(!remove&&(ctrl||ch<32||ch>126))return 1;
        if(remove&&lo==hi){
            if(code==KEY_BACKSPACE&&lo)lo--;
            else if(code==KEY_DELETE&&hi<len)hi++;
        }
        if(!remove&&len-(hi-lo)+1>=cap)return 1;
        memmove(s+lo+!remove,s+hi,(size_t)(len-hi+1));
        if(!remove)s[lo]=(char)ch;
        cursor=lo+!remove;
        shift=0;
    }
    shelf.cursor=cursor;shelf.anchor=shift?anchor:cursor;shelf.replace=0;
    g->pointer=0;g->selected=0;
    return 1;
}
int worlds_key(Game *g,unsigned code,int shift){
    if(g->menu==WORLDS){
        if(code==KEY_N)go_menu(g,CREATE_WORLD);
        else if(code==KEY_P)go_menu(g,TEMPLATES);
        else if(code==KEY_A)worlds_edit(g,ACT_ARCHIVES,0);
        else if(code==KEY_E){
            if((unsigned)g->selected<(unsigned)widget_count){
                Widget w=widgets[g->selected];
                if(w.act==ACT_RECENT||w.act==ACT_EDIT_WORLD)detail_open(g,w.value);
            }
        }else if(code==KEY_PAGEUP||code==KEY_PAGEDOWN)worlds_page(g,code==KEY_PAGEUP?-1:1);
        else return 0;
        return 1;
    }
    int edit=g->menu==WORLD_DETAIL;
    if(!edit&&(code==KEY_PAGEUP||code==KEY_PAGEDOWN||
            (code==KEY_TAB&&(keys_now()[KEY_LEFTCTRL]||keys_now()[KEY_RIGHTCTRL])))){
        int back=code==KEY_PAGEUP||(code==KEY_TAB&&shift);
        g->pointer=0;creator_tab(g,(g->tab+(back?2:1))%3);return 1;
    }
    if(code==KEY_TAB){
        if(!edit&&((shelf.field==1&&!shift)||(shelf.field==2&&shift))){
            g->pointer=0;creator_tab(g,shelf.field==1);return 1;
        }
        int count=widget_count?widget_count:8;
        g->pointer=0;g->selected=(g->selected+(shift?count-1:1))%count;
        shelf.replace=1;shelf.field=g->selected==0?(edit?1:g->tab==2?0:g->tab+1):0;
        return 1;
    }
    if(shelf.field&&(code==KEY_LEFT||code==KEY_RIGHT)&&
            (!widget_count||g->selected==0))return field_key(g,code,shift);
    if(code==KEY_UP||code==KEY_DOWN||code==KEY_LEFT||code==KEY_RIGHT){
        widget_select(g,(code==KEY_RIGHT)-(code==KEY_LEFT),(code==KEY_DOWN)-(code==KEY_UP));
        shelf.field=g->selected==0?(edit?1:g->tab==2?0:g->tab+1):0;shelf.replace=1;return 1;
    }
    if(!shelf.field)return 0;
    if(code==KEY_ENTER||code==KEY_KPENTER){
        shelf.field=0;g->pointer=0;
        for(int i=0;i<widget_count;i++)if(widgets[i].act==(edit?ACT_RENAME:ACT_MAKE_WORLD)){g->selected=i;break;}
        return 1;
    }
    return field_key(g,code,shift);
}
static void input_box(Game *g,int x,int y,int w,int field,const char *label,const char *value,const char *hint){
    int focus=widget(g,x,y,w,21,ACT_NEW_FIELD,field,0);
    int active=shelf.field==field;
    hud_text(x,y-12,label,WHITE,1);
    hud_box(x,y,w,21,BLACK);
    edge(x,y,w,21,active?WHITE:focus?GOLDEN:RGB(0x85858b));
    int len=(int)strlen(value),first=0,last=len;
    int cursor=active&&!shelf.replace?limit(shelf.cursor,0,len):len;
    int anchor=shelf.replace?0:limit(shelf.anchor,0,len);
    while(first<cursor&&text_extent(value+first,cursor-first)>w-14)first++;
    while(last>cursor&&text_extent(value+first,last-first)>w-14)last--;
    char line[36];memcpy(line,value+first,last-first);line[last-first]=0;
    if(active&&anchor!=cursor){
        int mark=limit(anchor,first,last);
        int lo=cursor<mark?cursor:mark,hi=cursor<mark?mark:cursor;
        int a=text_extent(line,lo-first),b=text_extent(line,hi-first);
        hud_box(x+6+a,y+4,b-a,13,RGB(0x324d90));
    }
    hud_text(x+6,y+6,*line?line:hint,*line?WHITE:RGB(0x9a9aa2),1);
    if(active&&(!len||anchor==cursor))hud_box(x+5+text_extent(line,cursor-first),y+5,1,11,WHITE);
}
static void survey(unsigned seed){
    enum { N=46,X=248,Y=51 };
    static struct {unsigned seed,version;int valid,x,z;Pixel img[N*N];} p;
    int town=shelf.version==WORLD_CITY||shelf.version==WORLD_CLIMATE||shelf.version==WORLD_ORCHARD;
    int modern=town||shelf.version==WORLD_WILDERNESS||shelf.version==WORLD_ORCHARD_OPEN||shelf.version==WORLD_CITY_OPEN;
    if(!p.valid||p.seed!=seed||p.version!=shelf.version){
        p.valid=1;p.seed=seed;p.version=shelf.version;
        if(modern)climate_origin(seed,town,&p.x,&p.z);
        else natural_origin(seed,&p.x,&p.z);
        for(int j=0;j<N;j++)for(int i=0;i<N;i++){
            int a=p.x+3*(i-N/2),b=p.z+3*(j-N/2);
            p.img[j*N+i]=modern?climate_color(seed,a,b,town):relief_color(seed,a,b);
        }
    }
    hud_box(X-3,Y-3,2*N+6,2*N+6,RGB(0x151416));
    edge(X-2,Y-2,2*N+4,2*N+4,RGB(0xbdb1a0));
    for(int j=0;j<N;j++)for(int i=0;i<N;i++)hud_box(X+2*i,Y+2*j,2,2,p.img[j*N+i]);
    int x=X+N,y=Y+N;
    hud_box(x-1,y-5,3,11,BLACK);hud_box(x-5,y-1,11,3,BLACK);
    hud_box(x,y-4,1,9,WHITE);hud_box(x-4,y,9,1,WHITE);hud_box(x-1,y-1,3,3,RGB(0xfe4840));
    hud_text(X+3,Y+4,"N",WHITE,1);
    hud_mid(x,Y+2*N+8,modern?biome_names[surface_biome(seed,p.x,p.z,town)]:landscape(seed,p.x,p.z),GOLDEN,1);
}
/* Use the supplied soil tile from the world atlas. The face texture
 * stays at the same phase when switching between tabs or editing a seed. */
static void creation_ground(int tab){
    int tile=node_tile(SOIL,4);
    Pixel patch[32*32];
    for(int j=0;j<32;j++)for(int i=0;i<32;i++){
        Pixel c=RGB(0x72523a);
        if((scene->detail&1)&&tile>0)c=scene->palette[scene->textures[tile-1][j/2*16+i/2]];
        unsigned lift=(((i*4931u+j*2767u)*(i+3u*j+11u))>>7)&3;
        patch[j*32+i]=mix565(c,BLACK,20+lift);
    }
    for(int y=0;y<240;y++){
        const Pixel *row=patch+(y&31)*32;
        for(int x=0;x<384;x+=32)memcpy(view+y*400+x,row,64);
        memcpy(view+y*400+384,row,32);
    }
    shadow_box(0,0,400,22,22);shadow_box(0,203,400,37,12);
    hud_box(0,22,400,1,RGB(0x665345));
    int x=27+116*tab;
    for(int y=2;y<=22;y++)memcpy(view+y*400+x,view+(y+32)*400+x,114*sizeof(Pixel));
    hud_box(0,202,400,1,RGB(0x594638));hud_box(0,203,400,1,BLACK);
}
static void new_button(Game *g,int x,int y,int w,const char *title,int action,int value){
    int hot=widget(g,x,y,w,20,action,value,0);
    hud_box(x,y,w,20,hot?WHITE:BLACK);
    hud_box(x+1,y+1,w-2,18,RGB(0x414141));
    hud_box(x+1,y+1,w-3,16,hot?RGB(0xededed):RGB(0xb3b3b3));
    panel_noise(x+2,y+2,w-4,15,hot?RGB(0x999999):RGB(0x828282),2);
    hud_mid(x+w/2,y+6,title,WHITE,1);
}
static void creation_tabs(Game *g){
    static const char *const names[]={"Game","World","More"};
    for(int i=0;i<3;i++){
        int x=26+116*i,selected=i==g->tab;
        int hot=widget(g,x,2,116,20,ACT_WPAGE,i,0);
        if(selected){
            hud_box(x,1,116,1,WHITE);
            hud_box(x,2,1,20,WHITE);hud_box(x+115,2,1,20,WHITE);
            hud_box(x+45,21,26,1,WHITE);
        }else{
            hud_box(x+1,5,114,1,RGB(0x514335));
            hud_box(x+1,6,1,16,RGB(0x514335));hud_box(x+114,6,1,16,RGB(0x514335));
            if(hot)edge(x+1,5,114,18,WHITE);
        }
        hud_mid(x+58,selected?8:10,names[i],hot?GOLDEN:WHITE,1);
    }
}
static void create_menu(Game *g){
    int flat=shelf.version==WORLD_FLAT||shelf.version==WORLD_LEVEL;
    int empty=shelf.version==WORLD_VOID;
    int open_land=shelf.version==WORLD_OPEN||shelf.version==WORLD_WILDERNESS||shelf.version==WORLD_ORCHARD_OPEN||shelf.version==WORLD_CITY_OPEN;
    char s[84];
    creation_ground(g->tab);
    if(g->tab==0){
        static const char *const hints[]={"Standard damage and hunger.","No hostile spawns. Health and food refill.",
            "Less damage from attacks and hunger.","Stronger attacks. Starvation can be fatal."};
        input_box(g,54,49,292,1,"World Name",shelf.name,"New World");
        new_button(g,54,82,292,g->preferred?"Game Mode: Creative":"Game Mode: Survival",ACT_MODE,0);
        hud_text(54,106,g->preferred?"Unlimited materials, instant building and flight.":
            "Gather resources, craft tools and survive the night.",PAPER,1);
        snprintf(s,sizeof s,"Difficulty: %s",difficulties[shelf.level]);
        new_button(g,54,127,292,s,ACT_DIFFICULTY,0);
        hud_text(54,151,hints[shelf.level],PAPER,1);
        hud_text(54,177,"Tab to enter a seed or leave it blank for a random world.",RGB(0xb8b8b8),1);
    }else if(g->tab==1){
        input_box(g,54,76,292,2,"Seed for the world generator",shelf.seed,"Leave blank for a random seed");
        new_button(g,54,35,141,flat?"World Type: Flat":empty?"World Type: The Void":shelf.version==WORLD_INFO?"World Type: Classic":"World Type: Default",ACT_WORLD_TYPE,0);
        new_button(g,205,35,141,"Preview",ACT_WPAGE,2);
        hud_text(54,115,"Generate Structures",WHITE,1);
        if(flat||empty)hud_mid(325,115,"OFF",PAPER,1);
        else new_button(g,305,109,41,open_land?"OFF":"ON",ACT_STRUCTURES,0);
        hud_text(54,139,"Bonus Chest",WHITE,1);
        new_button(g,305,133,41,shelf.starter?"ON":"OFF",ACT_START_KIT,0);
        if(flat)hud_text(54,166,"Four flat layers. No villages, ruins or trial chambers.",PAPER,1);
        else if(empty)hud_text(54,166,"A stone platform in the void. Bring your own blocks.",PAPER,1);
        else if(open_land)hud_text(54,166,"Natural terrain without villages, ruins or trial chambers.",PAPER,1);
    }else{
        flat_text(55,41,shelf.name,WHITE,1);
        snprintf(s,sizeof s,"%s   %s",g->preferred?"Creative":"Survival",difficulties[shelf.level]);
        hud_text(54,56,s,PAPER,1);
        snprintf(s,sizeof s,"Seed   %u",seed_value(shelf.seed));hud_text(54,80,s,WHITE,1);
        hud_text(54,95,flat?"Flat":empty?"The Void":open_land?"Wilderness":"Default terrain",PAPER,1);
        hud_text(54,110,shelf.starter?"Bonus chest enabled":"No bonus chest",PAPER,1);
        new_button(g,54,132,155,"Random Seed",ACT_ROLL,0);
        new_button(g,54,158,155,"World Settings",ACT_WPAGE,1);
        if(flat){
            static const Kind layers[]={GRASS,SOIL,SOIL,BEDROCK};
            for(int j=0;j<4;j++){
                for(int i=0;i<5;i++)hud_stamp(252+i*16,59+17*j,layers[j],1);
            }
            hud_mid(292,143,"Flat",GOLDEN,1);
        }else if(empty){
            hud_box(245,48,98,98,RGB(0x16141a));
            edge(246,49,96,96,RGB(0xbdb1a0));
            for(int j=0;j<3;j++)for(int i=0;i<3;i++)
                hud_stamp(270+i*16,73+j*16,i==1&&j==1?COBBLE:STONE,1);
            hud_mid(294,151,"The Void",GOLDEN,1);
        }else survey(seed_value(shelf.seed));
    }
    /* Each tab offers Create. Show a permanent world limitation before
     * committing the slot, and distinguish a reversible difficulty. */
    if(!g->preferred){
        if(open_land||empty||flat)
            hud_text(54,190,"No strongholds. Survival cannot reach the End.",GOLDEN,1);
        else if(shelf.level==PEACEFUL)
            hud_text(54,190,"Switch from Peaceful to find blaze rods.",GOLDEN,1);
    }
    new_button(g,54,212,141,"Create New World",ACT_MAKE_WORLD,0);
    new_button(g,205,212,141,"Cancel",ACT_BACK,0);
    creation_tabs(g);
}
static void details(Game *g){
    const WorldCard *c=&shelf.draft;
    char s[72];
    hud_mid(200,9,"Edit world",WHITE,2);
    input_box(g,52,48,296,1,"World name",shelf.name,"New World");
    if(c->map>=MAP_SEEDED&&c->map!=MAP_DEPOT)
        snprintf(s,sizeof s,"%s    Seed %u",c->creative?"Creative":"Survival",c->seed);
    else snprintf(s,sizeof s,"%s    %s",c->creative?"Creative":"Survival",map_names[c->map]);
    hud_mid(200,78,s,GOLDEN,1);
    if(c->flags&CARD_PHOTO){
        const char *realm=c->region==NETHER?"Nether":c->region==END?"The End":"Overworld";
        snprintf(s,sizeof s,"%s   %d, %d, %d   %uh %02um",realm,c->x,c->y,c->z,c->ticks/72000,c->ticks/1200%60);
    }else snprintf(s,sizeof s,"Play this world to add a cover image.");
    hud_mid(200,91,s,RGB(0xc9c9cc),1);
    snprintf(s,sizeof s,"Difficulty: %s",difficulties[c->difficulty]);
    button(g,52,108,146,21,s,ACT_DIFFICULTY,0);
    button(g,202,108,146,21,c->flags&CARD_STAR?"Favorite: Yes":"Favorite: No",ACT_STAR,0);
    if(c->id)button(g,52,133,146,21,"Re-create from seed",ACT_RECREATE,0);
    button(g,c->id?202:52,133,c->id?146:296,21,c->flags&CARD_ARCHIVE?"Restore world":"Archive world",ACT_SHELVE,0);
    hud_mid(200,166,c->flags&CARD_ARCHIVE?"Restore to return to the play list.":"Archived worlds keep all terrain and items.",RGB(0xc9c9cc),1);
    button(g,52,193,146,23,"Save changes",ACT_RENAME,0);
    button(g,202,193,146,23,"Cancel",ACT_BACK,0);
}
static void draw_row(Game *g,int slot,int i){
    Row *r=shelf.rows+i;WorldInfo *m=&r->data;int y=37+slot*32;
    int focus=widget(g,32,y,279,30,ACT_RECENT,i,0);
    hud_box(32,y,279,30,focus?RGB(0x323245):RGB(0x19191c));
    edge(32,y,279,30,focus?WHITE:RGB(0x494850));
    static const Kind tiles[]={GRASS,SNOW,SP_WOOD,WOOD,SAND,COBBLE};
    WorldCard *c=shelf.sheet+slot;
    if(c->flags&CARD_PHOTO){
        for(int j=0;j<CARD_EDGE;j++)
            memcpy(view+(y+j+3)*400+35,c->photo+j*CARD_EDGE,2*CARD_EDGE);
    }else hud_stamp(39,y+7,tiles[dice(m->seed+r->map)%6],1);
    hud_text(65,y+5,m->title,focus?GOLDEN:WHITE,1);
    char desc[64];
    if(r->map>=MAP_SEEDED&&r->map!=MAP_DEPOT)
        snprintf(desc,sizeof desc,"%s / %s    Seed %u",m->creative?"Creative":"Survival",difficulties[r->difficulty],m->seed);
    else snprintf(desc,sizeof desc,"%s / %s    Preset map",m->creative?"Creative":"Survival",difficulties[r->difficulty]);
    flat_text(65,y+17,desc,RGB(0xbdbdc8),1);
    if(r->flags&CARD_STAR)hud_text(265,y+6,"*",GOLDEN,1);
    if(focus&&!shelf.archives)hud_text(279,y+6,"Play",MINT,1);
    button(g,314,y,54,30,"Edit",ACT_EDIT_WORLD,i);
}
void worlds_menu(Game *g){
    if(g->menu==CREATE_WORLD){create_menu(g);return;}
    shadow_box(0,0,400,240,19);
    if(g->menu==WORLD_DETAIL){details(g);return;}
    hud_mid(200,10,shelf.archives?"Archived worlds":"My worlds",WHITE,2);
    int from=shelf.page*ROWS;
    if(shelf.count){
        for(int i=0;i<ROWS&&i+from<shelf.count;i++)draw_row(g,i,i+from);
        if(shelf.count>ROWS){
            char t[36];snprintf(t,sizeof t,"%d / %d",shelf.page+1,(shelf.count+ROWS-1)/ROWS);
            hud_mid(200,172,t,WHITE,1);
            if(from)button(g,32,166,76,19,"Previous",ACT_WPAGE,-1);
            if(from+ROWS<shelf.count)button(g,292,166,76,19,"Next",ACT_WPAGE,1);
        }
    }else{
        hud_stamp(192,66,GRASS,1);
        hud_mid(200,94,shelf.archives?"No archived worlds":"No saved worlds yet",WHITE,1);
        hud_mid(200,111,shelf.archives?"Use Edit to archive a world.":"Choose Create new world for fresh terrain.",PAPER,1);
        if(!shelf.archives)hud_mid(200,124,"Preset maps have fixed starting locations.",PAPER,1);
    }
    button(g,32,193,139,23,"Create new world",ACT_GO,CREATE_WORLD);
    button(g,176,193,109,23,"Preset maps",ACT_GO,TEMPLATES);
    button(g,290,193,78,23,"Back",ACT_BACK,0);
    if(shelf.archives||shelf.hidden)button(g,307,8,61,20,shelf.archives?"Worlds":"Archive",ACT_ARCHIVES,0);
    const char *hint=shelf.archives?"Enter  Edit or restore    A  Back to worlds":
        shelf.count>ROWS?"Enter  Play   E  Edit   N  New   PgUp / PgDn  Page":
        shelf.count?"Enter  Play    E  Edit    N  New    P  Presets":"N  New world     P  Preset maps";
    if(!g->message_until)hud_mid(200,225,shelf.failed?"Some entries could not be read":hint,
                                  shelf.failed?GOLDEN:RGB(0xceced4),1);
}
#define VERIFY(x) do{if(!(x)){fprintf(stderr,"World test line %d: %s\n",__LINE__,#x);return -1;}}while(0)
static int generation_options_test(Game *g){
    const int variants[]={LAND_WILDERNESS,LAND_LEVEL,LAND_VOID};
    for(int i=0;i<3;i++){
        int style=variants[i];
        go_menu(g,CREATE_WORLD);g->preferred=0;
        paint_menu(g);
        VERIFY(worlds_key(g,KEY_TAB,0)&&shelf.field==2&&g->tab==1);
        VERIFY(worlds_key(g,KEY_9,0)&&worlds_key(g,KEY_3,0));
        paint_menu(g);VERIFY(!check_arrow_routes(g,0));
        /* Use the physical button at the center of the switch. */
        g->pointer=1;g->mouse_x=325;g->mouse_y=119;
        paint_menu(g);game_input(g,EV_KEY,BTN_LEFT,1);game_input(g,EV_KEY,BTN_LEFT,0);
        VERIFY(shelf.version==WORLD_CITY_OPEN);
        if(style==LAND_LEVEL||style==LAND_VOID){
            g->mouse_x=93;g->mouse_y=43;paint_menu(g);
            game_input(g,EV_KEY,BTN_LEFT,1);game_input(g,EV_KEY,BTN_LEFT,0);
            VERIFY(shelf.version==WORLD_LEVEL&&!check_arrow_routes(g,0));
            if(style==LAND_VOID){
                g->pointer=1;g->mouse_x=93;g->mouse_y=43;paint_menu(g);
                game_input(g,EV_KEY,BTN_LEFT,1);game_input(g,EV_KEY,BTN_LEFT,0);
                VERIFY(shelf.version==WORLD_VOID&&!check_arrow_routes(g,0));
            }
        }
        VERIFY(worlds_key(g,KEY_PAGEDOWN,0)&&g->tab==2);
        paint_menu(g);VERIFY(!check_arrow_routes(g,0));
        VERIFY(worlds_key(g,KEY_PAGEUP,0)&&g->tab==1&&!strcmp(shelf.seed,"93"));
        paint_menu(g);
        VERIFY(worlds_key(g,KEY_ENTER,0)&&widgets[g->selected].act==ACT_MAKE_WORLD);
        game_input(g,EV_KEY,KEY_ENTER,1);game_input(g,EV_KEY,KEY_ENTER,0);
        VERIFY(g->pending==1+MAP_FRONTIER&&g->world_seed==93);
        VERIFY(!start_loaded(g,MAP_FRONTIER,0));
        Level *w=g->world;
        VERIFY(w->land&&w->land->natural==style&&!collision(w,g->player.at));
        int ox=g->extra.ox,oz=g->extra.oz;
        VERIFY(!frontier_center(g,-96,-96));
        VERIFY(!coffer(block(w,64,35,75)));
        if(style==LAND_VOID)VERIFY(block(w,96,128,96)==COBBLE&&block(w,80,128,80)==STONE&&block(w,79,128,79)==AIR);
        if(style==LAND_LEVEL)for(int j=0;j<64;j++){
            int x=48+j,z=111-j;
            VERIFY(block(w,x,0,z)==BEDROCK&&block(w,x,1,z)==SOIL&&block(w,x,2,z)==SOIL);
            VERIFY(block(w,x,3,z)==GRASS&&block(w,x,4,z)==AIR&&block(w,x,35,z)==AIR);
        }
        VERIFY(!frontier_center(g,ox,oz));
        VERIFY(place(w,79,85,80,GLASS)&&place(w,80,85,80,BRICK));
        VERIFY(!frontier_center(g,400,-336)&&!frontier_center(g,ox,oz));
        VERIFY(block(w,79,85,80)==GLASS&&block(w,80,85,80)==BRICK);
        VERIFY(!keep_world(g)&&!start_loaded(g,MAP_FRONTIER,0));
        VERIFY(w->land->natural==style&&block(w,79,85,80)==GLASS&&block(w,80,85,80)==BRICK);
        VERIFY(!keep_world(g));
    }
    puts("PASS creator mouse and keys, flat layers and natural terrain without structures, cross-column edits evicted and reloaded");
    return 0;
}
int named_world_test(Game *g){
    g->world_ready=0;
    go_menu(g,WORLDS);paint_menu(g);VERIFY(!shelf.count);
    VERIFY(worlds_key(g,KEY_N,0)&&g->menu==CREATE_WORLD);paint_menu(g);
    game_input(g,EV_KEY,KEY_N,2);VERIFY(!strcmp(shelf.name,"New World"));
    VERIFY(worlds_key(g,KEY_A,1)&&!strcmp(shelf.name,"A"));
    VERIFY(worlds_key(g,KEY_C,0)&&worlds_key(g,KEY_LEFT,0)&&worlds_key(g,KEY_B,0));
    VERIFY(!strcmp(shelf.name,"Abc"));
    VERIFY(worlds_key(g,KEY_HOME,0)&&worlds_key(g,KEY_RIGHT,0)&&worlds_key(g,KEY_END,1));
    VERIFY(worlds_key(g,KEY_DELETE,0)&&!strcmp(shelf.name,"A"));
    VERIFY(worlds_key(g,KEY_TAB,0)&&shelf.field==2);
    VERIFY(worlds_key(g,KEY_2,0)&&worlds_key(g,KEY_4,0)&&!strcmp(shelf.seed,"24"));
    g->preferred=0;worlds_edit(g,ACT_MAKE_WORLD,0);
    VERIFY(g->pending==1+MAP_FRONTIER&&g->world_seed==24&&*g->slot_prefix);
    char first[sizeof g->slot_prefix];strcpy(first,g->slot_prefix);
    VERIFY(!start_loaded(g,MAP_FRONTIER,0));
    Vec at=g->player.at;
    int x=g->extra.ox,z=g->extra.oz;
    VERIFY(!collision(g->world,at)&&(x!=-80||z!=-80));
    VERIFY(g->world->h==LAND_TALL&&place(g->world,81,365,82,GLASS)&&!keep_world(g));
    go_menu(g,CREATE_WORLD);strcpy(shelf.name,"B");strcpy(shelf.seed,"24");g->preferred=0;
    worlds_edit(g,ACT_MAKE_WORLD,0);
    VERIFY(g->pending&&!start_loaded(g,MAP_FRONTIER,0)&&strcmp(first,g->slot_prefix));
    VERIFY(!memcmp(&at,&g->player.at,sizeof at)&&g->extra.ox==x&&g->extra.oz==z);
    VERIFY(block(g->world,81,365,82)==AIR&&!keep_world(g));
    go_menu(g,WORLDS);paint_menu(g);VERIFY(shelf.count==2);
    int which=!strcmp(shelf.rows[0].data.title,"A")?0:1;
    worlds_edit(g,ACT_RECENT,which);
    VERIFY(!strcmp(g->slot_prefix,first)&&!start_loaded(g,MAP_FRONTIER,0));
    VERIFY(block(g->world,81,365,82)==GLASS);
    VERIFY(!switch_region(g,NETHER)&&g->world->seed==24&&!collision(g->world,g->player.at));
    VERIFY(block(g->world,93-g->extra.ox,41,96-g->extra.oz)==PORTAL&&block(g->world,125-g->extra.ox,41,96-g->extra.oz)==SPAWNER);
    VERIFY(place(g->world,94-g->extra.ox,41,97-g->extra.oz,GLASS));
    VERIFY(!switch_region(g,END)&&g->world->seed==24&&!collision(g->world,g->player.at));
    VERIFY(!frontier_center(g,16,16)&&block(g->world,80,72,77)==BEDROCK&&g->extra.dragon.hp==200);
    for(int i=0;i<SPIRES;i++)VERIFY(block(g->world,spire[i][0]-g->extra.ox,spire[i][1],spire[i][2]-g->extra.oz)==BEDROCK);
    VERIFY(!switch_region(g,NETHER)&&block(g->world,94-g->extra.ox,41,97-g->extra.oz)==GLASS);
    VERIFY(!switch_region(g,OVERWORLD));
    VERIFY(!strcmp(first,g->slot_prefix)&&block(g->world,81,365,82)==GLASS);
    VERIFY(!keep_world(g));
    unsigned previous=24;
    for(int i=0;i<4;i++){
        go_menu(g,CREATE_WORLD);worlds_edit(g,ACT_MAKE_WORLD,0);
        VERIFY(g->pending&&g->world_seed!=previous);
        previous=g->world_seed;
        VERIFY(!start_loaded(g,MAP_FRONTIER,0)&&!collision(g->world,g->player.at));
        VERIFY(!keep_world(g));
    }
    go_menu(g,WORLDS);paint_menu(g);VERIFY(shelf.count==6);
    worlds_page(g,1);VERIFY(shelf.page==1);paint_menu(g);
    VERIFY(!check_arrow_routes(g,0));
    detail_open(g,5);VERIFY(g->menu==WORLD_DETAIL&&!check_arrow_routes(g,0));
    menu_back(g);paint_menu(g);VERIFY(g->menu==WORLDS&&shelf.page==1&&g->selected==2);
    VERIFY(seed_value("Polar lights")==seed_value("Polar lights")&&seed_value("0")==0);
    /* List cards never own the save. Test editing on a separate identity,
     * real terrain, photos taken before the HUD, and both archive views. */
    go_menu(g,CREATE_WORLD);snprintf(shelf.name,sizeof shelf.name,"Harbor");
    snprintf(shelf.seed,sizeof shelf.seed,"8505");g->preferred=0;
    worlds_edit(g,ACT_START_KIT,0);worlds_edit(g,ACT_DIFFICULTY,1);
    paint_menu(g);worlds_edit(g,ACT_MAKE_WORLD,0);
    VERIFY(g->pending&&!start_loaded(g,MAP_FRONTIER,0)&&g->card.difficulty==PEACEFUL);
    VERIFY(!summon(g,ZOMBIE,g->player.at,0));
    int chest=-1,number=0;
    for(int n=0;n<MAX_STORES;n++)if(g->world->stores[n].pos){
        Store *box=g->world->stores+n;
        for(int j=0;j<27;j++)if(box->cells[j].kind==AXE_WOOD){chest=n;number++;}
    }
    VERIFY(number==1&&chest>=0);
    VERIFY(!render_play(g));narrow_all();
    card_capture(g,view);
    uint32_t pic=crc32_data(g->card.photo,sizeof g->card.photo);
    uint32_t id=g->card.id;
    VERIFY(!keep_world(g)&&!g->card_dirty);
    go_menu(g,WORLDS);paint_menu(g);
    int k;
    for(k=0;k<shelf.count;k++)if(shelf.rows[k].data.id==id)break;
    VERIFY(k<shelf.count);worlds_page(g,k/ROWS);
    detail_open(g,k);VERIFY(g->menu==WORLD_DETAIL);paint_menu(g);
    VERIFY(shelf.draft.flags&CARD_PHOTO);
    VERIFY(pic==crc32_data(shelf.draft.photo,sizeof shelf.draft.photo));
    strcpy(shelf.name,"North Harbor");worlds_edit(g,ACT_STAR,0);worlds_edit(g,ACT_DIFFICULTY,2);
    worlds_edit(g,ACT_RENAME,0);VERIFY(g->menu==WORLDS&&shelf.rows[0].data.id==id);
    VERIFY(!strcmp(shelf.rows[0].data.title,"North Harbor")&&shelf.rows[0].difficulty==HARD_GAME);
    paint_menu(g);VERIFY(worlds_key(g,KEY_E,0)&&g->menu==WORLD_DETAIL);
    worlds_edit(g,ACT_SHELVE,0);
    VERIFY(g->menu==WORLDS&&shelf.count==6&&shelf.hidden==1);
    VERIFY(worlds_key(g,KEY_A,0)&&shelf.count==1&&shelf.rows[0].data.id==id);
    paint_menu(g);worlds_edit(g,ACT_RECENT,0);VERIFY(g->menu==WORLD_DETAIL);
    worlds_edit(g,ACT_SHELVE,0);VERIFY(shelf.count==7&&shelf.rows[0].data.id==id);
    detail_open(g,0);worlds_edit(g,ACT_RECREATE,0);paint_menu(g);
    VERIFY(g->menu==CREATE_WORLD&&!strcmp(shelf.seed,"8505")&&shelf.level==HARD_GAME&&shelf.starter);
    go_menu(g,WORLDS);worlds_edit(g,ACT_RECENT,0);
    VERIFY(!start_loaded(g,MAP_FRONTIER,0)&&g->card.id==id&&g->card.difficulty==HARD_GAME);
    VERIFY(g->world->stores[chest].pos);
    VERIFY(!strcmp(worlds_title(g),"North Harbor"));
    /* Difficulty survives realm travel without altering the existing save ABI. */
    VERIFY(!switch_region(g,NETHER)&&g->card.difficulty==HARD_GAME);
    VERIFY(!switch_region(g,OVERWORLD)&&g->card.id==id&&!keep_world(g));
    int f=world_dir(g);
    WorldCard clean,stale;
    VERIFY(f>=0&&card_load(f,&clean,id,MAP_FRONTIER,8505,0)==1);
    stale=clean;clean.flags^=CARD_STAR;
    VERIFY(!card_store(f,&clean)&&card_store(f,&stale)<0);
    close(f);
    puts("PASS world cards, map preview, one bonus chest, peaceful spawns, favorites, rename, archive, restore and stale-write protection");
    VERIFY(!generation_options_test(g));
    clear_rows();prefix(g,0);
    puts("PASS named worlds, seed replay, four random starts, independent edits, save list, realm travel");
    return 0;
}
