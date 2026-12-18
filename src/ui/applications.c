/* Searchable Applications shelf. Keep one optional RGB565 backdrop for
 * the current artwork. The small filter grid doubles as a fallback. */
#include "shell.h"
#include "search-text.h"
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

static const uint8_t badges[]={
    ART_APPS,ART_PAINT,ART_WRITE,ART_SHEET,ART_FOLDER,ART_DRIVE,ART_STORY,ART_GUIDE,
    ART_WEB,ART_WEB,ART_VIDEO,ART_MAIL,ART_MESSAGE,ART_CHANNELS,
    [CAT_ARCADE]=ART_APPS,ART_RIVET,ART_SIGNAL,
    ART_BOOT,ART_SLOPE,ART_WHEEL,ART_DISCORD,ART_TERMINAL
};
int glass_program_icon(int i){
    if(i==PLAY_MINE-1)return ART_MINE;
    if(i==PLAY_LOCAL-1)return ART_VIDEO;
    return (unsigned)i<NITEMS(badges)?badges[i]:ART_APPS;
}
_Static_assert(NITEMS(badges)==CAT_COUNT,"An icon for every program");
enum { PER_LINE=6, GRID_LIMIT=4*PER_LINE, COLUMN_STEP=132, FIRST_CENTER=(WIDTH-(PER_LINE-1)*COLUMN_STEP)/2 };
static int tile_x(int i){return FIRST_CENTER+COLUMN_STEP*(i%PER_LINE);}
static const int sequence[]={
    4,2,3,1,-NOTES,-CALC,
    9,11,12,CAT_DISCORD,13,10,
    -GAME,CAT_RIVET,CAT_SIGNAL,CAT_TUX,CAT_RACER,CAT_KART,
    6,CAT_TERMINAL,
    5,-SETTINGS,-MONITOR,-ENERGY,-WALL,7
};
/* Keep a whole row of utilities together when the complete collection
 * needs a second page. Smaller installations use all 24 positions. */
static int page_span(int total){
    if(total<=GRID_LIMIT)return GRID_LIMIT;
    int pages=(total+GRID_LIMIT-1)/GRID_LIMIT;
    return bound((total+pages-1)/pages,20,GRID_LIMIT);
}
static int visible(int item){return item<0||catalog_available(item);}
static struct {
    int all[NITEMS(sequence)],total,offset;
    int ids[GRID_LIMIT],count;
    char keys[31],query[61];
    uint32_t soft[61][101];
    Pixel *paper,*loan;
    uint32_t saved;
    unsigned shelf;
    int first;
    int backdrop_rev, label_ru;
    int8_t printed[GRID_LIMIT];
    int32_t lift[GRID_LIMIT],speed[GRID_LIMIT];
} apps;
static int ident(int item){return item>0?PROGRAM_ENTRY+item:GL_DIRECT-item;}
static const char *app_title(int item){
    switch(item){
        case 4:return "Files";
        case 13:return "Channels";
        case 7:return "User Guide";
        case -MONITOR:return "System Monitor";
        case -SETTINGS:return "Control Panel";
    }
    return item<0?titles[-item]:catalog_name(item);
}
/* Cyrillic glyphs share the small face, even in the micro font.
 * Keep the full system name as a search alias and window title. */
static const char *tile_name(int item){
    if(ink_ru&&item==-MONITOR)return "Монитор";
    return ui_copy(app_title(item));
}
static int app_art(int item){
    if(item==-NOTES)return ART_NOTES;
    if(item==-CALC)return ART_CALC;
    if(item==-GAME)return ART_MINE;
    if(item==-MONITOR)return ART_TRACE;
    if(item==-ENERGY)return ART_POWER;
    if(item==-WALL)return ART_DISH;
    if(item==-SETTINGS)return ART_SETTINGS;
    return glass_program_icon(item);
}
/* Three seven-bit channels, each with three spare bits for linear
 * interpolation. Quantize only once, at the LCD. Ordinary RGB565 blends
 * used twice in succession left visible eight-pixel tiles in the snow. */
#define GRAIN 0x00100401u
#define CHANNELS (127u*GRAIN)
static inline uint32_t mix8(uint32_t a,uint32_t b,unsigned t){
    return ((a*(8-t)+b*t+4*GRAIN)>>3)&CHANNELS;
}
static void frosted(void){
    for(int y=0;y<60;y++)for(int x=0;x<100;x++){
        unsigned r=0,g=0,b=0;
        for(int j=0;j<8;j++){
            const Pixel *p=ui.back+WIDTH*(y*8+j)+8*x;
            for(int i=0;i<8;i++){
                unsigned c=p[i];
                r+=c>>11;g+=c>>5&63;b+=c&31;
            }
        }
        r=(r*13+16*19*10+256)>>9;
        g=(g*13+32*19*19+512)>>10;
        b=(b*13+16*19*28+256)>>9;
        apps.soft[y][x]=(r<<20)|(g<<10)|b;
    }
    /* Apply the separable kernel before expanding the frosted glass. */
    for(int y=0;y<60;y++){
        uint32_t *row=apps.soft[y],last=row[0];
        for(int x=0;x<100;x++){
            uint32_t a=row[x],b=x==99?a:row[x+1];
            row[x]=mix8(a,mix8(last,b,4),4);last=a;
        }
    }
    for(int x=0;x<100;x++){
        uint32_t last=apps.soft[0][x];
        for(int y=0;y<60;y++){
            uint32_t a=apps.soft[y][x],b=y==59?a:apps.soft[y+1][x];
            apps.soft[y][x]=mix8(a,mix8(last,b,4),4);last=a;
        }
    }
    for(int y=0;y<60;y++)apps.soft[y][100]=apps.soft[y][99];
    memcpy(apps.soft[60],apps.soft[59],sizeof apps.soft[0]);
}
/* The frosted() output is at most 56, 62, 67 per channel even for
 * white, far below the seven-bit ceiling. Adding the dither before
 * dropping the three fractional bits cannot carry into another lane. */
static inline Pixel paper_color(uint32_t v){
    return (Pixel)(((v>>14)&0xf800u)|((v>>9)&0x07e0u)|((v>>5)&31));
}
static void expand_paper(Pixel *surface,Rect q){
    static const uint32_t noise[4]={0,2*(GRAIN-1024)+1024,3*(GRAIN-1024)+1024,GRAIN-1024};
    for(int y=q.y;y<q.y+q.h;y++){
        uint32_t row[101];
        for(int i=q.x>>3;i<=((q.x+q.w-1)>>3)+1;i++)
            row[i]=mix8(apps.soft[y>>3][i],apps.soft[(y>>3)+1][i],y&7);
        Pixel *out=surface+(y-GL_LINE)*WIDTH;
        const uint32_t *d=noise+2*(y&1);
        int stop=q.x+q.w;
        for(int i=q.x;i<stop;){
            uint32_t a=row[i>>3],delta=row[(i>>3)+1]-a;
            uint32_t z=a*8+4*GRAIN+(i&7)*delta;
            int end=(i|7)+1;if(end>stop)end=stop;
            if(end-i==8){
                /* Every full cell starts at an even x. The two dither
                 * phases form independent sequences with a 2*delta step. */
                uint32_t even=z+8*d[0],odd=z+8*d[1]+delta;
                if(!delta){
                    Pixel e=paper_color(even),o=paper_color(odd);
                    for(;i<end;i+=2){out[i]=e;out[i+1]=o;}
                }else{
                    for(;i<end;i+=2){
                        out[i]=paper_color(even);out[i+1]=paper_color(odd);
                        even+=delta*2;odd+=delta*2;
                    }
                }
            }else for(;i<end;i++,z+=delta)out[i]=paper_color(z+8*d[i&1]);
        }
    }
}
static const Rect paper_rect={0,GL_LINE,WIDTH,HEIGHT-GL_LINE};
static void tile_at(int item,int x,int y,int hot,int pressed,int z){
    if(hot){
        pane(x-32,y-29,64,59,9,WHITE,9);
        pane(x-31,y-28,62,57,8,BLACK,pressed?18:10);
    }
    if(z>0){
        pane(x-20,y+21,40,5,2,BLACK,4);
        pane(x-16,y+22,32,3,1,BLACK,6);
    }
    glass_art(app_art(item),x,y-z,56);
    const char *title=tile_name(item);
    int font=width(UI12_B,title)>103?MICRO_B:UI12_B;
    if(hot){
        int w=bound(width(font,title)+10,32,108);
        roundbox(x-w/2,y+28,w,19,5,RGB(0x173e78));
        glass_ramp(x-w/2+1,y+29,w-2,17,4,RGB(0x548eed),RGB(0x245cc5));
    }
    center(x,y+38,font,RGB(0x132531),title);
    center(x,y+37,font,WHITE,title);
}
/* The launcher is already composed in memory. For a full fade give
 * that surface to the renderer and use its spare as a sparse backup.
 * A band is copied at most once, before its first write. Unchanged
 * parts of the grid never fault in a second set of pages. */
enum { BAND=16, BANDS=HEIGHT/BAND };
_Static_assert(HEIGHT%BAND==0&&BANDS<32,"launcher backup mask");
static void bands(int y,int end,int restore){
    if(!apps.loan||end<=y)return;
    for(int i=y/BAND;i<(end+BAND-1)/BAND;i++){
        uint32_t bit=1u<<i;
        if(!!(apps.saved&bit)!=restore)continue;
        int first=i*BAND;
        if(first<GL_LINE)first=GL_LINE;
        int n=(i+1)*BAND-first;
        if(n<=0)continue;
        Pixel *live=apps.loan+first*WIDTH,*copy=apps.paper+first*WIDTH;
        memcpy(restore?live:copy,restore?copy:live,(size_t)n*WIDTH*sizeof(Pixel));
        apps.saved|=bit;
    }
}
/* The first query may change all four rows in one input report.
 * Use the time after the fade, while there is no input or animation,
 * to preserve one 16-line strip per poll. A key can interrupt between
 * any two strips. bands() fills any gaps on demand, just as before. */
#define PAPER_BANDS ((1u<<BANDS)-(1u<<(GL_LINE/BAND)))
int glass_apps_prepare(int commit){
    if(ui.app!=PROGRAMS||!apps.loan||canvas!=apps.loan||apps.first)return 0;
    uint32_t missing=PAPER_BANDS&~apps.saved;
    if(!missing)return 0;
    if(commit){
        int y=__builtin_ctz(missing)*BAND;
        bands(y,y+BAND,0);
    }
    return 1;
}
static void sync_grid(void);
static void stamp_shelf(unsigned state){
    /* At rest the largest icons are 64 pixels high, ending at y=462.
     * On the first hover revert once to the normal live shelf path. */
    enum { TOP=462-64 };
    bands(TOP,HEIGHT,0);
    if(apps.shelf)expand_paper(apps.paper+WIDTH*GL_LINE,(Rect){0,TOP,WIDTH,HEIGHT-TOP});
    if(state){
        Pixel *save=canvas;Rect prior=clip;
        canvas=apps.paper;clip=paper_rect;
        glass_shelf(SHELF_BACKGROUND);
        canvas=save;clip=prior;
    }
    apps.shelf=state;
}
void glass_apps_target(void){
    if(!apps.paper||apps.loan||!canvas||ui.tasks||ui.confirm||ui.toast[0]||
       glass_menu_active()||apps.query[0]||!ui.keyboard||!apps.count||
       ui.focus!=ident(apps.ids[0])||ui.down)return;
    unsigned shelf=glass_shelf_state(1);
    if(!shelf)return;
    sync_grid();
    if(shelf!=apps.shelf)stamp_shelf(shelf);
    apps.loan=apps.paper;apps.paper=canvas;canvas=apps.loan;
    apps.saved=0;apps.first=1;
}
/* If a fade was bypassed, the live surface has become an ordinary
 * canvas. Preserve the remaining rows before a different app uses it. */
void glass_apps_detach(void){
    if(!apps.loan||canvas!=apps.loan)return;
    bands(GL_LINE,HEIGHT,0);
    apps.loan=NULL;apps.first=0;
}
int glass_apps_reclaim(Pixel *old){
    if(!old||old!=apps.loan)return 0;
    if(apps.saved==PAPER_BANDS){
        apps.loan=NULL;apps.first=0;
        return 0; /* The spare already holds the entire wallpaper. */
    }
    bands(GL_LINE,HEIGHT,1);
    free(apps.paper);apps.paper=old;apps.loan=NULL;apps.first=0;
    /* The dock and grid start below the panel. Return any full pages
     * of the now-unused panel to the OS without touching heap metadata. */
#ifdef MADV_DONTNEED
    long page=sysconf(_SC_PAGESIZE);
    if(page>0){
        uintptr_t first=((uintptr_t)old+page-1)/page*page;
        uintptr_t end=(uintptr_t)(old+GL_LINE*WIDTH)/page*page;
        if(end>first)madvise((void*)first,end-first,MADV_DONTNEED);
    }
#endif
    return 1;
}
/* The unfiltered grid is part of the existing wallpaper cache. Restore
 * only the two pieces of paper under a moving or selected shortcut.
 * Use the original dither phase and fixed-point filter. */
static void stamp(int i,int item){
    int x=tile_x(i),y=88+84*(i/PER_LINE);
    bands(y-33,y+48,0);
    if(apps.printed[i]){
        Pixel *paper=apps.paper+WIDTH*GL_LINE;
        if(!i)expand_paper(paper,(Rect){x-54,y-33,109,81});
        else{
            expand_paper(paper,(Rect){x-28,y-28,56,56});
            expand_paper(paper,(Rect){x-54,y+28,109,20});
        }
    }
    if(item){
        Pixel *save=canvas;Rect prior=clip;
        canvas=apps.paper;clip=paper_rect;
        tile_at(item,x,y,i==0,0,0);
        canvas=save;clip=prior;
    }
    apps.printed[i]=(int8_t)item;
}
void glass_apps_dispose(void){
    free(apps.paper);apps.paper=apps.loan=NULL;apps.backdrop_rev=apps.first=0;
}
void glass_apps_prime(void){
    int rev=artwork_revision();
    if(rev&&rev==apps.backdrop_rev)return;
    glass_apps_detach();
    frosted();
    if(!apps.paper)apps.paper=malloc((size_t)WIDTH*HEIGHT*sizeof(Pixel));
    memset(apps.printed,0,sizeof apps.printed);
    apps.shelf=0;
    if(apps.paper){
        expand_paper(apps.paper+WIDTH*GL_LINE,paper_rect);
        if(ui.app!=PROGRAMS)catalog_scan();
        int n=0,total=0;
        for(int i=0;i<NITEMS(sequence);i++)total+=visible(sequence[i]);
        int limit=page_span(total);
        for(int i=0;i<NITEMS(sequence);i++){
            int item=sequence[i];
            if(!visible(item))continue;
            if(n==limit)break;
            stamp(n,item); /* The first result starts selected. */
            n++;
        }
        stamp_shelf(glass_shelf_state(0));
    }
    apps.backdrop_rev=rev;apps.label_ru=ink_ru;
}
static void backdrop(void){
    Rect q=cut(clip,paper_rect);
    if(!q.w||!q.h)return;
    if(!apps.paper){expand_paper(canvas+GL_LINE*WIDTH,q);return;}
    if(apps.first){
        /* The search bar and running indicators stay live. */
        apps.first=0;
        bands(GL_LINE,54,0);bands(467,474,0);
        return;
    }
    bands(q.y,q.y+q.h,0);
    Pixel *dst=canvas+q.y*WIDTH+q.x;
    const Pixel *src=apps.paper+q.y*WIDTH+q.x;
    if(q.w==WIDTH)memcpy(dst,src,(size_t)q.w*q.h*sizeof(Pixel));
    else for(int i=0;i<q.h;i++,src+=WIDTH,dst+=WIDTH)
        memcpy(dst,src,(size_t)q.w*sizeof(Pixel));
}
#undef GRAIN
#undef CHANNELS
static int pages(void){
    int span=page_span(apps.total);
    return apps.total?(apps.total+span-1)/span:1;
}
static int current_page(void){return apps.offset/page_span(apps.total);}
static int locate_app(int id){
    for(int i=0;i<apps.count;i++)if(ident(apps.ids[i])==id)return i;
    return -1;
}
static void select_page(int page,int selected){
    int old[GRID_LIMIT],before=apps.count;
    memcpy(old,apps.ids,(size_t)before*sizeof *old);
    mark(ui.hover);mark(ui.focus);mark(ui.down);
    for(int i=0;i<before;i++)if(apps.lift[i])old[i]=0;
    memset(apps.lift,0,sizeof apps.lift);memset(apps.speed,0,sizeof apps.speed);
    int span=page_span(apps.total),count=pages();
    apps.offset=((page+count)%count)*span;
    apps.count=bound(apps.total-apps.offset,0,span);
    memcpy(apps.ids,apps.all+apps.offset,(size_t)apps.count*sizeof apps.ids[0]);
    ui.focus=apps.count?ident(apps.ids[bound(selected,0,apps.count-1)]):GL_FILTER;
    ui.keyboard=1;ui.nhit=ui.hover=ui.down=0;
    if(!glass_mode){invalidate((Rect){0,40,WIDTH,HEIGHT-40});return;}
    invalidate((Rect){274,GL_LINE,495,55-GL_LINE});
    if(!before||!apps.count)invalidate((Rect){235,184,330,34});
    /* Only damaged tile runs are redrawn. No page transition changes
     * wallpaper, dock or menu bar. Hover remains a single-tile update. */
    int changed=before>apps.count?before:apps.count;
    for(int i=0;i<changed;i+=PER_LINE){
        int start=-1,last=0;
        for(int j=i;j<changed&&j<i+PER_LINE;j++){
            if(j&&j<before&&j<apps.count&&old[j]==apps.ids[j])continue;
            if(start<0)start=j;
            last=j;
        }
        if(start>=0)invalidate((Rect){tile_x(start)-54,55+84*(i/PER_LINE),109+COLUMN_STEP*(last-start),81});
    }
}
static int name_match(int v){
    const char *q=apps.query;
    if(!*q||search_score(app_title(v),q)||search_score(ui_copy(app_title(v)),q))return 1;
    if(v==-SETTINGS&&search_score("settings",q))return 1;
    return v>0&&(search_score(catalog_name(v),q)||search_score(catalog_title(v),q));
}
static void collect_results(void){
    int related[NITEMS(sequence)],n=0;
    apps.total=0;
    for(int j=0;j<NITEMS(sequence);j++){
        int v=sequence[j];
        if(!visible(v))continue;
        if(name_match(v))apps.all[apps.total++]=v;
        else if(search_score(v>0?catalog_detail(v):desktop_detail(-v),apps.query))related[n++]=v;
    }
    for(int i=0;i<n;i++)apps.all[apps.total++]=related[i];
}
static void results(void){
    int translated=search_text(apps.query,apps.keys,0);
    collect_results();
    if(translated&&!apps.total){
        search_text(apps.query,apps.keys,1);
        collect_results();
        if(!apps.total)search_text(apps.query,apps.keys,0);
    }
    select_page(0,0);
}
int glass_apps_typing(void){return apps.query[0]!=0;}
void glass_apps_reset(void){
    if(glass_mode)glass_apps_prime();
    apps.keys[0]=0;
    results();
}
static int32_t target(int i){
    if(ui.prefs.v[PREF_REDUCE]||glass_menu_active())return 0;
    int id=ident(apps.ids[i]);
    return over(id)?(ui.down==id?-65536:3*65536):0;
}
int glass_apps_moving(void){
    for(int i=0;i<apps.count;i++)
        if(apps.speed[i]||apps.lift[i]!=target(i))return 1;
    return 0;
}
static int height(int i){return bound((apps.lift[i]+32768)>>16,-1,4);}
void glass_apps_spring(void){
    for(int i=0;i<apps.count;i++){
        int z=height(i);
        glass_approach(&apps.lift[i],&apps.speed[i],target(i));
        if(z==height(i))continue;
        int x=tile_x(i),y=88+84*(i/PER_LINE);
        invalidate((Rect){x-34,y-33,68,65});
    }
}
static void sync_grid(void){
    /* Moving shortcuts use plain paper. Repaint a settled shortcut
     * into the cache instead of repainting it on every later redraw.
     * Keep search results live since their positions change per key. */
    /* A label is part of its tile even when its id and focus are unchanged.
     * Keep the filtered wallpaper and shelf when the language switches. */
    int relabel=apps.label_ru!=ink_ru;
    apps.label_ru=ink_ru;
    if(apps.paper)for(int i=0;i<GRID_LIMIT;i++){
        int item=i<apps.count?apps.ids[i]:0;
        if(item&&(over(ident(item))!=(i==0)||ui.down==ident(item)||height(i)||
            (*apps.query&&apps.printed[i]!=item)))item=0;
        if(item!=apps.printed[i]||(item&&relabel))stamp(i,item);
    }
}
static void navigation(int top){
    if(pages()==1)return;
    int page=current_page();
    char position[28];snprintf(position,sizeof position,"%d / %d",page+1,pages());
    /* The next page is named when it contains the utility group. */
    const char *next=*apps.query?KL("Next","Далее"):
        page+1<pages()?KL("Utilities","Система"):KL("Apps","Программы");
    int x=537;
    Rect prev={x,top,31,24},advance={x+86,top,122,24};
    add(GL_APPS_PREV,prev);add(GL_APPS_NEXT,advance);
    for(int i=0;i<2;i++){
        Rect b=i?advance:prev;
        int id=i?GL_APPS_NEXT:GL_APPS_PREV,hot=over(id);
        if(glass_mode)glass_bevel(b,0,ui.down==id&&hot,1,hot);
        else roundbox(b.x,b.y,b.w,b.h,5,hot?COOL:MIST);
        int cx=i?b.x+b.w-15:b.x+15,cy=b.y+11,dir=i?1:-1;
        for(int d=0;d<2;d++){
            line(cx-2*dir,cy-4+d,cx+2*dir,cy+d,INK);
            line(cx-2*dir,cy+4+d,cx+2*dir,cy+d,INK);
        }
        if(i)center(b.x+(b.w-15)/2,cy+1,UI12_B,INK,next);
    }
    if(glass_mode)center(x+59,top+13,UI12_B,BLACK,position);
    center(x+58,top+12,UI12_B,glass_mode?WHITE:INK,position);
}
static void search_bar(int top){
    add(GL_FILTER,(Rect){275,top,250,25});
    roundbox(275,top+1,250,24,12,RGB(0x92a4b0));
    roundbox(275,top,250,24,12,RGB(0x273440));
    glass_ramp(276,top+1,248,22,11,RGB(0xc1c7ce),WHITE);
    roundbox(277,top+3,246,20,10,WHITE);
    Pixel muted=RGB(0x5a6773);
    disc(291,top+11,5,muted);disc(291,top+11,4,WHITE);
    line(294,top+14,298,top+18,muted);line(295,top+14,299,top+18,muted);
    if(!apps.query[0])label(305,top+12,SM,muted,ui_copy("Search Applications"));
    else {
        label(305,top+12,SM,BLACK,apps.query);
        disc(511,top+12,7,RGB(0x838b94));
        line(508,top+9,513,top+14,WHITE);line(508,top+14,513,top+9,WHITE);
        add(GL_ERASE,(Rect){501,top+2,22,21});
    }
    if(over(GL_FILTER)||*apps.query)fill(303+width(SM,apps.query),top+5,1,15,RGB(0x1452ae));
    navigation(top);
}
static void show_plain(void){
    search_bar(49);
    if(!apps.count)center(400,219,REG,SLATE,ui_copy("No matching applications"));
    for(int i=0;i<apps.count;i++){
        int item=apps.ids[i],id=ident(item),x=tile_x(i),y=116+94*(i/PER_LINE);
        Rect box={x-61,y-33,122,83};
        add(id,box);
        Rect q=cut(clip,box);if(!q.w||!q.h)continue;
        if(over(id))roundbox(box.x,box.y,box.w,box.h,7,ui.down==id?COOL:POND);
        if(item>0)catalog_glyph(x,y,item);else glass_art(app_art(item),x,y,46);
        const char *name=tile_name(item);
        center(x,y+35,width(SB,name)>116?UI12_B:SB,over(id)?DARKAQUA:INK,name);
    }
}
static void show(void){
    if(!glass_mode){show_plain();return;}
    if(apps.first&&apps.label_ru!=ink_ru)apps.first=0;
    if(!apps.first){
        sync_grid();
        if(apps.paper&&apps.shelf&&apps.shelf!=glass_shelf_state(1))stamp_shelf(0);
    }
    backdrop();
    add(GL_OUTSIDE,(Rect){0,GL_LINE,WIDTH,HEIGHT-GL_LINE});
    search_bar(29);
    if(!apps.count)center(400,201,REG,WHITE,ui_copy("No matching applications"));
    for(int i=0;i<apps.count;i++){
        int item=apps.ids[i],id=ident(item);
        int x=tile_x(i),y=88+84*(i/PER_LINE);
        Rect box={x-54,y-30,109,78};
        add(id,box);
        Rect q=cut((Rect){x-54,y-33,109,81},clip);
        if(!q.w||!q.h)continue;
        if(apps.paper&&apps.printed[i])continue;
        tile_at(item,x,y,over(id),ui.down==id,height(i));
    }
    glass_shelf(apps.paper&&apps.shelf?SHELF_LIGHTS:SHELF_LIVE);
}
static void step_page(int direction){
    if(pages()>1)select_page(current_page()+direction,0);
}
static void step_tile(int key){
    int i=locate_app(ui.keyboard?ui.focus:ui.hover);
    if(!apps.count)return;
    if(i<0){glass_key_focus(ident(apps.ids[0]));return;}
    int page=current_page(),next=page;
    int col=i%PER_LINE;
    if(key==KEY_LEFT){
        if(i)i--;
        else{next--;i=GRID_LIMIT;}
    }else if(key==KEY_RIGHT){
        if(++i==apps.count){next++;i=0;}
    }else if(key==KEY_UP){
        if(i>=PER_LINE)i-=PER_LINE;
        else{
            next=(page+pages()-1)%pages();
            int span=page_span(apps.total);
            int n=bound(apps.total-next*span,1,span);
            i=col<n?col+((n-1-col)/PER_LINE)*PER_LINE:n-1;
        }
    }else{
        if(i+PER_LINE<apps.count)i+=PER_LINE;
        else{next++;i=col;}
    }
    if(next!=page&&pages()>1)select_page(next,i);
    else glass_key_focus(ident(apps.ids[bound(i,0,apps.count-1)]));
}
int glass_programs(int event,int arg){
    if(event==DRAW){show();return 1;}
    if(event==WHEEL){if(arg)step_page(arg>0?-1:1);return 1;}
    if(event==CLICK){
        if(arg==GL_APPS_PREV||arg==GL_APPS_NEXT){step_page(arg==GL_APPS_PREV?-1:1);return 1;}
        if(arg==GL_ERASE){apps.keys[0]=0;results();return 1;}
        if(arg==GL_OUTSIDE){go(DESK);return 1;}
        if(arg==GL_FILTER){glass_key_focus(apps.count?ident(apps.ids[0]):GL_FILTER);return 1;}
        for(int j=0;j<apps.count;j++)if(apps.ids[j]<0&&ident(apps.ids[j])==arg){
            go((enum App)-apps.ids[j]);return 1;
        }
    }
    if(event!=KEY)return 0;
    int n=apps.count,k=(int)strlen(apps.keys);
    if(arg==KEY_ESC){
        if(!k)return 0;
        *apps.keys=0;results();return 1;
    }
    if(arg==KEY_BACKSPACE){if(k)apps.keys[k-1]=0;results();return 1;}
    if(arg==KEY_ENTER||arg==KEY_KPENTER){
        int at=locate_app(ui.focus);
        if(n)dispatch(ident(apps.ids[at>=0?at:0]));
        return 1;
    }
    if(arg==KEY_PAGEUP||arg==KEY_PAGEDOWN){step_page(arg==KEY_PAGEUP?-1:1);return 1;}
    if(arg==KEY_HOME||arg==KEY_END){select_page(arg==KEY_HOME?0:pages()-1,arg==KEY_HOME?0:GRID_LIMIT);return 1;}
    if(arg==KEY_LEFT||arg==KEY_RIGHT||arg==KEY_UP||arg==KEY_DOWN){
        step_tile(arg);return 1;
    }
    int c=key_ascii(arg,0);
    if(c>=32&&c<=126&&k+1<(int)sizeof apps.keys){
        char candidate[sizeof apps.query];
        apps.keys[k]=search_key(c);apps.keys[k+1]=0;
        int translated=search_text(candidate,apps.keys,0);
        int wide=width(SM,candidate)>189;
        if(translated&&!wide){
            search_text(candidate,apps.keys,1);
            wide=width(SM,candidate)>189;
        }
        if(wide)apps.keys[k]=0;
        else results();
        return 1;
    }
    return 0;
}
