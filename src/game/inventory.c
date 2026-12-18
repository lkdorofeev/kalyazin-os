/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "hud.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
enum { COLUMNS=7, CAPACITY=COLUMNS*7, RC=7, GUIDE_SIZE=RC*4 };
static int filtered(Kind k,int tab){
    unsigned f=item[k].flags;
    switch(tab){
    case 1:return (f&(PLANT|LEAF|LOGS|CROP|LIQUID))||item[k].dig==DIG_SHOVEL;
    case 2:return (f&NODE)&&!(f&(PLANT|LEAF|LOGS|CROP|LIQUID|TOOL|BED|LIGHT|STORAGE));
    case 3:return (f&TOOL)||item[k].armor||item[k].slot;
    case 4:return f&FOOD;
    case 5:return !(f&(NODE|TOOL|FOOD))||(f&(BED|LIGHT|STORAGE))||
        !strncmp(item[k].id,"mesecons",8)||strstr(item[k].id,"redstone")||k==TABLE||k==FURNACE;
    }
    return 1;
}
enum { BOOK_ALL,BOOK_GEAR,BOOK_BUILD,BOOK_FOOD,BOOK_WIRE,BOOK_MISC,BOOK_TABS };
static const char *const book_names[BOOK_TABS]={"All","Equipment","Building","Food","Redstone","Other"};
typedef struct {
    int first,focus,tab,craftable;
    char query[sizeof ((Game *)0)->query];
} RecipePage;
static struct {Game *owner;int count;RecipePage pages[8];} history;
static int category(Kind k){
    const Item *def=item+k;
    if(def->slot||def->armor||def->flags&TOOL)return BOOK_GEAR;
    if(def->flags&FOOD)return BOOK_FOOD;
    const char *name=def->id;
    if(strstr(name,"redstone")||strstr(name,"_lever:")||strstr(name,"_buttons:")||
       strstr(name,"_pressureplates:")||strstr(name,"_repeaters:")||strstr(name,"_comparators:")||
       strstr(name,"_observers:")||strstr(name,"_pistons:")||strstr(name,"_dispensers:")||
       strstr(name,"_hoppers:")||strstr(name,"_rails:")||strstr(name,"_minecarts:"))return BOOK_WIRE;
    return def->flags&NODE?BOOK_BUILD:BOOK_MISC;
}
static int group_match(Kind k,const char *word){
    int exact=0;
    if(!strcasecmp(word,"planks")){word="wood";exact=1;}
    else if(!strcasecmp(word,"logs")){word="tree";exact=1;}
    else if(!strcasecmp(word,"tools"))return category(k)==BOOK_GEAR;
    else if(!strcasecmp(word,"armor"))return item[k].armor||item[k].slot;
    else if(!strcasecmp(word,"food"))return category(k)==BOOK_FOOD;
    else if(!strcasecmp(word,"redstone"))return category(k)==BOOK_WIRE;
    size_t len=strlen(word);
    for(int i=0;i<GROUP_COUNT;i++)if((item[k].groups>>i&1)&&
        !strncasecmp(groups[i],word,len)&&(!exact||!groups[i][len]))return 1;
    return 0;
}
static int matches(const Game *g,Kind k){
    if(!g->query_len)return 1;
    const char *p=g->query;
    while(*p){
        while(*p==' ')p++;
        if(!*p)break;
        char word[sizeof g->query];
        int n=0;while(*p&&*p!=' ')word[n++]=*p++;
        word[n]=0;
        if(word[0]=='#'){
            if(!group_match(k,word+1))return 0;
        }else if(word[0]=='@'){
            const char *id=item[k].id;
            if(strncasecmp(id,word+1,n-1)&&(strncmp(id,"mcl_",4)||strncasecmp(id+4,word+1,n-1)))return 0;
        }else if(!strcasestr(item[k].title,word)&&(!strpbrk(word,"_:")||!strcasestr(item[k].id,word))){
            const Song *s=song(k);
            if(!s||(!strcasestr(s->title,word)&&!strcasestr(s->artist,word)))return 0;
        }
    }
    return 1;
}
static int page_size(Game *g){return g->menu==CONTENT?CAPACITY:GUIDE_SIZE;}
static int usable(const Game *g,int index){
    if(banner(recipes[index].product)&&!recipes[index].width)return -1;
    RecipeView v;
    return !recipe_preview(g,index,g->menu==WORKBENCH?3:2,&v);
}
/* Avoid copying a 45-slot work area for recipes that cannot possibly
 * match. The exact planner still checks counts, tags, wear and room. */
typedef struct {uint32_t kinds[(ITEMS+31)/32],classes;} RecipeStock;
static void stock_add(RecipeStock *s,Kind k){
    if(!k||k>=ITEMS)return;
    s->kinds[k/32]|=1u<<(k&31);s->classes|=item[k].groups;
}
static int stocked(const RecipeStock *s,const Recipe *r,int size){
    int n=0;
    if(r->width>size)return 0;
    for(int j=0;j<9;j++){
        int k=r->in[j];
        if(!k)continue;
        if(++n>size*size||(r->width&&j>=size*r->width))return 0;
        if(k<0){if(!(s->classes&(1u<<(-k-1))))return 0;}
        else if(!(s->kinds[k/32]&(1u<<(k&31))))return 0;
    }
    return 1;
}
/* For a search for one kind of tool, suggest the closest plan. Prefer
 * a lower tier on ties, so a first pickaxe needs no mined ore. */
static void first_tool(Game *g,int n){
    if(n<2||n>GUIDE_SIZE)return;
    int dig=item[recipes[g->matches[0]].product].dig;
    if(!dig)return;
    int first=0,best=INT_MAX;
    for(int i=0;i<n;i++){
        int index=g->matches[i];const Item *tool=item+recipes[index].product;
        if(!(tool->flags&TOOL)||tool->dig!=dig)return;
        RecipeView v;
        int missing=recipe_preview(g,index,g->menu==WORKBENCH?3:2,&v)&RECIPE_MISSING;
        int score=__builtin_popcount(missing)*256+tool->level;
        if(score<best){first=i;best=score;}
    }
    if(first){
        int index=g->matches[first];
        memmove(g->matches+1,g->matches,first*sizeof g->matches[0]);
        g->matches[0]=index;
    }
}
/* Registry entries are sorted by output. Keep each output in one slot
 * and prefer an available variant, even on the unfiltered page. */
void catalog_search(Game *g){
    int n=0;
    if(history.owner!=g||!g->guide||g->menu==CONTENT){history.owner=g;history.count=0;}
    _Static_assert(RECIPES<=PALETTE_SIZE,"catalog index");
    if(g->menu==CONTENT){
        for(int i=0;i<PALETTE_SIZE;i++){
            Kind k=creative[i];
            if(net_online()&&!net_allowed(k))continue;
            if(filtered(k,g->tab)&&matches(g,k))g->matches[n++]=k;
        }
    }else{
        int grid=g->menu==WORKBENCH?3:2,plans=0;
        if(g->craftable==BOOK_PLANS)g->craftable=BOOK_DEFAULT;
        int suggest=g->guide&&g->craftable==BOOK_DEFAULT&&g->query_len;
        RecipeStock stock={0};
        for(int i=0;i<BAG;i++)stock_add(&stock,g->bag[i].kind);
        for(int j=0;j<grid;j++)for(int i=0;i<grid;i++)stock_add(&stock,g->grid[j*3+i].kind);
        for(int i=0;i<RECIPES;){
            Kind k=recipes[i].product;
            int end=i+1;
            while(end<RECIPES&&recipes[end].product==k)end++;
            if((!g->tab||category(k)==g->tab)&&matches(g,k)){
                int first=-1,ready=-1,current=-1,plan=-1;
                for(int j=i;j<end;j++){
                    if(banner(k)&&!recipes[j].width)continue;
                    int can=stocked(&stock,recipes+j,grid)&&usable(g,j)>0;
                    if(!can&&book_ready_only(g)){
                        if(plan<0||j==g->guide_focus)plan=j;
                        continue;
                    }
                    if(first<0)first=j;
                    if(can&&ready<0)ready=j;
                    if(j==g->guide_focus)current=j;
                }
                if(first>=0)g->matches[n++]=current>=0?current:ready>=0?ready:first;
                /* Reuse the result space while it is empty. The first
                 * ready result supersedes all plans, with no second scan. */
                else if(suggest&&!n&&plan>=0)g->matches[plans++]=plan;
            }
            i=end;
        }
        if(!n&&plans){n=plans;g->craftable=BOOK_PLANS;first_tool(g,n);}
    }
    int size=page_size(g);
    g->last_page=n?(n-1)/size:0;
    g->first=limit(g->first,0,g->last_page*size);
    g->match_count=n;g->ghost_recipe=0;
    int focus=-1;
    if(g->menu!=CONTENT)for(int i=g->first;i<n&&i<g->first+size;i++)
        if(g->matches[i]==g->guide_focus)focus=g->guide_focus;
    g->guide_focus=focus;
    event_dirty();
}
static int alternatives(const Game *g,int index,int *ordinal,int *next){
    Kind k=recipes[index].product;
    int start=index,first=-1,n=0;
    while(start>0&&recipes[start-1].product==k)start--;
    *ordinal=0;*next=-1;
    for(int i=start;i<RECIPES&&recipes[i].product==k;i++){
        int can=usable(g,i);if(can<0||(!can&&book_ready_only(g)))continue;
        n++;
        if(first<0)first=i;
        if(i==index)*ordinal=n;
        if(i>index&&*next<0)*next=i;
    }
    if(*next<0)*next=first;
    return n;
}
void guide_cycle(Game *g,int index){
    if((unsigned)index>=RECIPES)return;
    int ordinal,next;
    alternatives(g,index,&ordinal,&next);
    if(next<0)return;
    for(int i=g->first;i<g->match_count&&i<g->first+GUIDE_SIZE;i++)if(g->matches[i]==index){
        g->matches[i]=g->guide_focus=next;g->ghost_recipe=0;g->message_until=0;
        /* A second tap must use this pattern's materials and yield. */
        if(next!=index)widget_count=0;
        break;
    }
}
void guide_back(Game *g){
    if(history.owner!=g||!history.count)return;
    const RecipePage *p=history.pages+--history.count;
    g->first=p->first;g->guide_focus=p->focus;g->tab=p->tab;g->craftable=p->craftable;
    strcpy(g->query,p->query);g->query_len=strlen(g->query);
    g->message_until=0;g->selected=-2;catalog_search(g);
}
/* The registry includes conversions back from storage blocks. They
 * cannot explain how to get the first ingot or the first stick. */
static const char *source_hint(int token){
    if(token<0){
        const char *s=groups[-1-token];
        if(!strcmp(s,"cobble"))return "Mine stone with a pickaxe";
        if(!strcmp(s,"tree"))return "Break a tree trunk for logs";
        if(!strcmp(s,"wood"))return "Craft planks from logs";
        if(!strcmp(s,"coal"))return "Smelt logs for charcoal";
        if(!strcmp(s,"wool"))return "Shear a sheep for wool";
        if(!strcmp(s,"sand"))return "Dig sand along a river";
        return NULL;
    }
    switch(token){
    case IRON:return "Smelt raw iron in a furnace";
    case INGOT_GOLD:return "Smelt raw gold in a furnace";
    case COPPER:return "Smelt raw copper in a furnace";
    case SCRAP:return "Smelt ancient debris";
    case STONE:return "Smelt cobblestone";
    case GLASS:return "Smelt sand in a furnace";
    case BRICK_ITEM:return "Smelt clay balls";
    case COAL:return "Use a pickaxe on coal ore";
    case COBBLE:return "Mine stone with a pickaxe";
    case OBSIDIAN:return "Mine with a diamond pickaxe";
    case DIAMOND:return "Mine with an iron pickaxe or better";
    case RAW_IRON:return "Mine iron ore with a stone pickaxe";
    case FLINT:return "Dig gravel for flint";
    case BLAZE_ROD:return "Defeat blazes in a Nether fortress";
    case PEARL:return "Trade gold with piglins or defeat an enderman";
    }
    return token&&item[token].flags&LOGS?"Chop a tree for logs":NULL;
}
/* Follow the ingredient using the normal query and filter machinery.
 * Neither browsing nor returning stages a stack or touches the grid. */
static void guide_follow(Game *g,int index,int token){
    if(!token)return;
    int cap=sizeof history.pages/sizeof *history.pages;
    if(history.count==cap){
        memmove(history.pages,history.pages+1,(cap-1)*sizeof *history.pages);
        history.count--;
    }
    RecipePage *p=history.pages+history.count++;
    *p=(RecipePage){.first=g->first,.focus=index,.tab=g->tab,.craftable=g->craftable};
    strcpy(p->query,g->query);
    if(token<0){
        const char *word=groups[-token-1];
        if(!strcmp(word,"wood"))word="planks";
        if(!strcmp(word,"tree"))word="logs";
        snprintf(g->query,sizeof g->query,"#%s",word);
    }else snprintf(g->query,sizeof g->query,"%.35s",item[token].title);
    g->query_len=strlen(g->query);
    g->first=g->tab=g->craftable=0;g->guide_focus=-1;
    catalog_search(g);
    int pick=-1;
    for(int i=0;i<g->match_count;i++){
        int j=g->matches[i];Kind k=recipes[j].product;
        if(token>0?k!=token:!(item[k].groups&(1u<<(-token-1))))continue;
        if(pick<0)pick=i;
        if(usable(g,j)>0){pick=i;break;}
    }
    if(pick<0){
        const char *where=source_hint(token);
        guide_back(g);last_message(g,where?where:"No crafting recipe for this material");return;
    }
    g->first=pick/GUIDE_SIZE*GUIDE_SIZE;g->guide_focus=g->matches[pick];
    g->message_until=0;g->selected=-2;
    const char *where=source_hint(token);
    if(where&&!usable(g,g->guide_focus))last_message(g,where);
}
void guide_material(Game *g,int index,int pos){
    if((unsigned)index>=RECIPES||(unsigned)pos>=9||!g->guide)return;
    RecipeView v;recipe_preview(g,index,g->menu==WORKBENCH?3:2,&v);
    guide_follow(g,index,v.tokens[pos]);
}
int guide_table(Game *g,int index){
    if(g->menu!=BACKPACK||!g->guide||(unsigned)index>=RECIPES)return 0;
    RecipeView v;
    if(!(recipe_preview(g,index,2,&v)&RECIPE_TABLE))return 0;
    if(possessions(g,TABLE)||g->held.kind==TABLE){
        last_message(g,"Place your crafting table and use it");
    }else guide_follow(g,index,TABLE);
    return 1;
}
void browse_page(Game *g,int move){
    if(g->menu==TRADE){
        int last=limit((market_count(g)-1)/TRADES_SHOWN,0,OFFER_SLOTS);
        g->first=TRADES_SHOWN*limit(g->first/TRADES_SHOWN+move,0,last);
        g->selected=0;g->pointer=0;widget_count=0;event_dirty();return;
    }
    if(g->menu==HELP){g->tab=(g->tab+(move<0?HELP_PAGES-1:1))%HELP_PAGES;event_dirty();return;}
    if(g->menu==WEAVING){loom_action(g,move<0?80:81);return;}
    if(g->menu==READING){page_action(g,move<0?PAGE_PREV:PAGE_NEXT);return;}
    if(g->menu!=CONTENT&&!(g->guide&&(g->menu==WORKBENCH||g->menu==BACKPACK)))return;
    int n=page_size(g);
    g->first=n*limit(g->first/n+move,0,g->last_page);
    g->guide_focus=-1;g->ghost_recipe=0;g->selected=g->menu==CONTENT?7:-2;
    widget_count=0;event_dirty();
}
static void inset(int x,int y,int focus){
    panel_slot(x,y,20,focus);
    if(focus)edge(x,y,20,20,WHITE);
}
enum { RECIPE_X=24,RECIPE_WIDTH=139,FIND_X=21,FIND_WIDTH=150 };
_Static_assert(sizeof ((Game*)0)->query>=sizeof(TagName),"shared edit buffer");
static int field_width(const char *text,int begin,int end){
    if(end<=begin)return 0;
    char part[sizeof ((Game*)0)->query];
    memcpy(part,text+begin,end-begin);part[end-begin]=0;
    return measure(part)+1;
}
static int field_start(const char *text,int pos,int width){
    int begin=0;while(begin<pos&&field_width(text,begin,pos)>width-9)begin++;
    return begin;
}
void search_focus(Game *g,int clear,int from_mouse){
    int x=g->menu==CONTENT?FIND_X:RECIPE_X;
    int width=g->menu==CONTENT?FIND_WIDTH:84;
    int start=field_start(g->query,g->searching?g->query_cursor:g->query_len,width);
    if(clear){g->first=g->query_len=0;g->query[0]=0;catalog_search(g);widget_count=0;}
    int pos=g->query_len;
    if(from_mouse&&!clear){
        pos=start;
        while(pos<g->query_len&&2*(g->mouse_x-x-4)>
              field_width(g->query,start,pos)+field_width(g->query,start,pos+1))pos++;
    }
    g->query_cursor=pos;g->query_anchor=from_mouse?pos:0;g->searching=1;
}
static void field_text(const char *text,int len,int cursor,int anchor,int editing,int x,int y,int w){
    int start=field_start(text,editing?cursor:len,w),end=len;
    while(end>start&&field_width(text,start,end)>w-9)end--;
    if(editing){
        int caret=x+4+field_width(text,start,limit(cursor,start,end));
        int other=x+4+field_width(text,start,limit(anchor,start,end));
        if(caret!=other)hud_box(caret<other?caret:other,y+2,abs(caret-other),11,RGB(0x3348aa));
        hud_box(caret,y+3,1,9,WHITE);
    }
    char s[sizeof ((Game*)0)->query];
    memcpy(s,text+start,end-start);s[end-start]=0;
    flat_text(x+4,y+4,s,WHITE,1);
}
static void find(Game *g,int x,int y,int w){
    int hot=widget(g,x,y,w,15,ACT_FIND,0,0);
    hud_box(x,y,w,15,RGB(0x181819));edge(x,y,w,15,g->searching||hot?WHITE:RGB(0x787878));
    if(!g->query_len&&!g->searching){flat_text(x+4,y+4,"/  Search",RGB(0xa5a5a6),1);return;}
    field_text(g->query,g->query_len,g->query_cursor,g->query_anchor,g->searching,x,y,w);
}
static void pages(Game *g,int x,int y,int w){
    button(g,x,y,19,16,"<",ACT_PREV,0);
    button(g,x+w-19,y,19,16,">",ACT_NEXT,0);
    char s[36];snprintf(s,sizeof s,"%d / %d",g->first/page_size(g)+1,g->last_page+1);
    text_center(x+w/2,y+4,s,INK);
}
static void label(int x,int y,const char *s,Pixel color,int width){
    char buf[80];
    snprintf(buf,sizeof buf,"%.70s",s);
    int n=strlen(buf);
    if(measure(buf)>width){
        while(n>0&&measure(buf)>width-7)buf[--n]=0;
        strcat(buf,"..");
    }
    flat_text(x,y,buf,color,1);
}
/* Preview one sealed store without opening a container, adding any
 * widgets or changing the item carried by the pointer. */
static void preview_box(Game *g,const Store *parcel,int x,int y){
    for(int i=0;i<27;i++){
        int a=x+(i%9)*18,b=y+(i/9)*18;
        panel_slot(a,b,18,0);
        if(parcel->cells[i].kind)hud_item(g,a+1,b+1,parcel->cells[i]);
    }
}
void draw_inventory_hint(Game *g,int k){
    if(k<=0||k>=ITEMS)return;
    const char *title=item[k].title;
    Stack s=g->focus_stack;
    if(g->menu==CONTENT&&((unsigned)g->selected>=(unsigned)widget_count||
       widgets[g->selected].act!=ACT_CELL))s=(Stack){k,1,.wear=0};
    if(g->menu==CONTENT&&(unsigned)g->selected<(unsigned)widget_count&&widgets[g->selected].act==ACT_HOT){
        int hot=widgets[g->selected].value;if((unsigned)hot<HOT_COUNT)s=g->bag[hot];
    }
    if((item[k].uses||rune(s)||s.style||song(k)||(k==DECORATED_POT&&s.wear))&&s.kind==k){
        char line[MAX_CHARMS+8][70];
        Pixel color[MAX_CHARMS+8];
        const Store *preview=NULL;
        int n=0,cap=item[k].uses;
        if(carries_name(k)){
            const char *label=name_text(g->world,s.style);
            if(*label){
                if(k!=NAMETAG){
                    snprintf(line[n],sizeof line[n],"%.68s",title);
                    color[n++]=RGB(0xaaaaaa);
                }
                title=label;
            }
        }
        const Chart *village=chart_for(g,s);
        if(village&&chart_village(village)){
            title="Village Explorer Map";
            snprintf(line[n],sizeof line[n],"#%u   1:%u%s",s.style,1u<<chart_scale(village),chart_locked(village)?"   Locked":"");
            color[n++]=RGB(0xb7b7b7);
            snprintf(line[n],sizeof line[n],"X %d   Z %d",village->corner.x+64,village->corner.z+64);
            color[n++]=RGB(0x83d983);
        }
        const Song *music=song(k);
        if(music){
            unsigned sec=music->frames/24000;
            snprintf(line[n],sizeof line[n],"%s - %s",music->artist,music->title);color[n++]=RGB(0xaaaaaa);
            snprintf(line[n],sizeof line[n],"%u:%02u    Comparator %u",sec/60,sec%60,music->signal);color[n++]=RGB(0xaaaaaa);
        }
        if(k==DECORATED_POT){
            for(int j=0;j<4;j++){
                Kind piece=clay_piece((pottery(s)>>(5*j))&31);
                snprintf(line[n],sizeof line[n],"  %.50s",item[piece].title);
                color[n++]=RGB(0x83d983);
            }
        }
        if(s.style&&(banner(k)||shield_item(k))){
            const Silk *silk=silk_of(g->world,s);
            int count=layer_count(silk);
            for(int j=0;j<count&&j<6;j++){
                int l=silk->layer[j];
                const char *name=item[BLACK_DYE+(l&15)].title;
                int len=strlen(name);
                if(len>4&&!strcmp(name+len-4," Dye"))len-=4;
                snprintf(line[n],sizeof line[n],"%.*s %.38s",len,name,motifs[(l>>4)-1].name);
                color[n++]=mix565(WHITE,cloth_colors[l&15].rgb,17);
            }
            if(count>6){snprintf(line[n],sizeof line[n],"and %d more...",count-6);color[n++]=MINT;}
        }
        if(s.style&&manuscript(s.kind)){
            const Volume *v=edition(g->world,s);
            if(v&&v->signed_text){
                snprintf(line[n],sizeof line[n],"%.40s",v->title);color[n++]=GOLDEN;
                snprintf(line[n],sizeof line[n],"by %.18s",v->author);color[n++]=RGB(0xb7b7b7);
                const char *what=s.style<64?"Original":s.style<128?"Copy of original":"Copy of a copy";
                snprintf(line[n],sizeof line[n],"%s",what);color[n++]=RGB(0xb7b7b7);
            }else if(v){
                snprintf(line[n],sizeof line[n],"%u / %d characters",v->len,MAX_PAGES_TEXT);color[n++]=PAPER;
            }
        }
        if(s.style&&item[k].armor){
            Kind pattern=templates[(s.style-1)/MINERAL_COUNT],metal=minerals[(s.style-1)%MINERAL_COUNT];
            snprintf(line[n],sizeof line[n],"%.26s",item[pattern].title);color[n++]=GOLDEN;
            snprintf(line[n],sizeof line[n],"  %.32s",item[metal].title);color[n++]=mix565(trim_colors[(s.style-1)%MINERAL_COUNT],WHITE,12);
        }
        if(s.style&&crate_base[k]){
            const Store *parcel=g->world->personal.sealed[s.style-1];
            if(parcel){
                const unsigned char *keys=keys_now();
                int full=keys[KEY_LEFTSHIFT]||keys[KEY_RIGHTSHIFT];
                int slots=0;
                for(int i=0;i<27;i++)if(parcel->cells[i].kind){
                    Stack a=parcel->cells[i];
                    if(!full&&slots<5){
                        snprintf(line[n],sizeof line[n],"%.36s x%u",item[a.kind].title,a.n);
                        color[n++]=RGB(0xcdcdcd);
                    }
                    slots++;
                }
                if(full)preview=parcel;
                else if(slots){
                    if(slots>5){
                        snprintf(line[n],sizeof line[n],"and %d more...",slots-5);
                        color[n++]=RGB(0xaaaaaa);
                    }
                    snprintf(line[n],sizeof line[n],"Shift   View contents");
                    color[n++]=RGB(0xae96d9);
                }
            }
        }
        if(s.style&&potion(s.kind).id){
            snprintf(line[n],sizeof line[n],"%s",s.style==POTENT?"Increased potency":"Extended duration");
            color[n++]=MINT;
        }
        for(int j=0;j<MAX_CHARMS&&s.ench[j];j++){
            Charm c=charms[s.ench[j]];
            spell_line(line[n],sizeof line[n],c);
            color[n++]=spells[c.id].flags&CURSE?RGB(0xff5555):RGB(0xc0b3cc);
        }
        if(cap){
            if(item[k].slot&&item[k].armor)
                snprintf(line[n],sizeof line[n],"Armor +%d    Durability %d / %d",item[k].armor,cap-used(s),cap);
            else if(item[k].damage>1)
                snprintf(line[n],sizeof line[n],"Damage %d    Durability %d / %d",item[k].damage,cap-used(s),cap);
            else snprintf(line[n],sizeof line[n],"Durability %d / %d",cap-used(s),cap);
            color[n++]=RGB(0xb7b7b7);
        }
        int w=measure(title)+12,h=16+10*n;
        for(int j=0;j<n;j++)if(measure(line[j])+12>w)w=measure(line[j])+12;
        if(preview){if(w<172)w=172;h+=55;}
        w=limit(w,24,398);
        int cx=g->mouse_x,cy=g->mouse_y;
        if(!g->pointer&&(unsigned)g->selected<(unsigned)widget_count){
            Rect a=widgets[g->selected].r;cx=a.x+8;cy=a.y+8;
        }
        int x=limit(cx+w+14<400?cx+13:cx-w-12,1,399-w);
        int y=limit(cy-h/2,1,239-h);
        hud_box(x,y,w,h,RGB(0x100010));edge(x+1,y+1,w-2,h-2,RGB(0x40009b));
        hud_text(x+5,y+4,title,rune(s)?RGB(0x55ffff):WHITE,1);
        for(int j=0;j<n;j++)hud_text(x+5,y+14+10*j,line[j],color[j],1);
        if(preview)preview_box(g,preview,x+5,y+13+10*n);
        return;
    }
    if(g->pointer&&!g->held.kind)tool_tip(g,title);
    else if(!g->pointer){
        int y=224;
        if(g->menu==CONTENT)label(22,202,title,INK,149);
        else if(g->menu!=BACKPACK&&g->menu!=WORKBENCH&&g->menu!=OVEN&&g->menu!=BREW&&g->menu!=CONTAINER)
            hud_mid(200,y,title,WHITE,1);
    }
}
static void keyboard_outline(Game *g){
    if(g->pointer||g->searching||(unsigned)g->selected>=(unsigned)widget_count)return;
    Rect r=widgets[g->selected].r;
    edge(r.x-1,r.y-1,r.w+2,r.h+2,WHITE);
    edge(r.x,r.y,r.w,r.h,RGB(0x27262b));
}
static void player_grid(Game *g,int x,int book,int catalog);
static void icon_tab(Game *g,int x,int kind,int active,int op,int arg){
    int hot=widget(g,x,4,25,24,op,arg,0);
    panel_tab(x,active?3:5,25,active?26:21,active,hot);
    hud_stamp(x+4,active?7:8,kind,1);
}
static void catalog_rail(Game *g){
    int x=163;
    hud_box(x,54,9,140,WHITE);hud_box(x,54,8,139,RGB(0x484848));
    hud_box(x+1,55,7,138,RGB(0x767676));
    int max=g->last_page+1,sz=limit(115/max,11,115);
    int pos=66+(max>1?((115-sz)*(g->first/CAPACITY))/(max-1):0);
    hud_box(x+1,pos,7,sz,RGB(0x444444));hud_box(x+1,pos,6,sz-1,WHITE);
    hud_box(x+2,pos+1,5,sz-2,RGB(0xc7c7c7));
    for(int i=-1;i<=1;i++)hud_box(x+3,pos+sz/2+2*i,3,1,RGB(0x797979));
    for(int i=0;i<2;i++){
        int y=i?182:54;
        int hot=widget(g,x,y,9,12,i?ACT_NEXT:ACT_PREV,0,0);
        hud_box(x+1,y+1,7,10,hot?WHITE:RGB(0x909090));
        for(int b=0;b<3;b++)hud_box(x+4-b,y+6+(i?1-b:b-1),1+b*2,1,hot?INK:WHITE);
    }
}
void catalog_view(Game *g){
    static const char *const tabs[]={"All items","Nature","Construction","Equipment","Food","Other"};
    static const Kind pictures[]={TABLE,SAPLING,BRICK,PICK_IRON,APPLE,DUST};
    g->picked=0;g->focus_stack=(Stack){0};
    bevel(13,26,167,194);
    for(int i=0;i<6;i++)icon_tab(g,21+25*i,pictures[i],g->tab==i,ACT_TAB,i);
    find(g,FIND_X,34,FIND_WIDTH);
    for(int i=0;i<CAPACITY;i++){
        int x=21+i%COLUMNS*20,y=54+i/COLUMNS*20;
        int have=g->first+i<g->match_count;
        int k=have?g->matches[g->first+i]:0;
        int hot=have&&widget(g,x,y,20,20,ACT_EQUIP,k,0);
        inset(x,y,hot);
        if(hot)g->picked=k;
        if(k)hud_item(g,x+2,y+2,(Stack){.kind=k,.n=1});
    }
    if(!g->match_count)hud_mid(90,111,"No items found",WHITE,1);
    catalog_rail(g);
    player_grid(g,198,0,1);
    int n=g->selected;
    Widget w={0};if((unsigned)n<(unsigned)widget_count)w=widgets[n];
    if(!g->picked||g->pointer||g->held.kind){
        char s[40];snprintf(s,sizeof s,"%d / %d",g->first/CAPACITY+1,g->last_page+1);
        flat_text(21,202,tabs[g->tab],INK,1);flat_text(171-measure(s),202,s,INK,1);
    }
    const char *tip=w.act==ACT_TAB?tabs[w.value]:w.act==ACT_CLEAR?
        (g->held.kind?"Discard held stack":"Discard selected hotbar stack"):
        w.act==ACT_ITEMS?(w.value==1?"Recipe book":"Inventory"):
        w.act==ACT_PREV?"Previous page":w.act==ACT_NEXT?"Next page":NULL;
    if(!g->message_until){
        Stack held=bag_cursor(g);
        const char *note=g->searching?"Search by name, #group or @mod    Enter to select":
            held.kind?g->pointer?"Click to place    Right-click for one    Drag to divide":
                "Enter to place    Minus for one    1-9 for hotbar":
            tip&&!g->pointer?tip:net_online()?"1-9 to equip    / to search    Page Up or Down":
            g->pointer?"Click to take    Shift-click for a stack    1-9 for hotbar":
            "Enter to equip    1-9 for hotbar    / to search";
        int held_icon=!g->pointer&&held.kind?21:0;
        int width=measure(note)+10+held_icon;
        shadow_box(200-width/2,223,width,16,20);hud_mid(200+held_icon/2,227,note,WHITE,1);
        if(held_icon)hud_item(g,204-width/2,222,held);
    }
    if(!g->held.kind)draw_inventory_hint(g,g->picked);
    if(g->pointer&&tip&&!g->held.kind)tool_tip(g,tip);
    keyboard_outline(g);
}
static int cell(Game *g,int x,int y,int type,int n,Stack s){
    int focus=widget(g,x,y,20,20,ACT_CELL,type,n);
    int selected_cell=bag_preview(g,type,n,&s);
    inset(x,y,focus||selected_cell);hud_item(g,x+2,y+2,s);
    if(type==CELL_BAG&&n==g->player.slot)edge(x,y,20,20,RGB(0xffe690));
    if(focus){g->picked=s.kind;g->focus_stack=s;}
    return focus;
}
static Kind example(int token){
    if(token>0)return token;
    if(!token||token< -GROUP_COUNT)return 0;
    static Kind representative[GROUP_COUNT];
    int i=-token-1;
    if(!representative[i])for(int j=0;j<PALETTE_SIZE;j++)if(item[creative[j]].groups&(1u<<i)){
        representative[i]=creative[j];break;
    }
    return representative[i];
}
static const char *ingredient_name(int token){
    static const char *const group[]={
        "Bamboo","Any banner","Any bed","Any candle","Any carpet","Coal or charcoal",
        "Any cobbled stone","Brick or pottery sherd","Any dye","Filled map","Any metal nugget",
        "Any mushroom","Any purpur block","Any quartz block","Any sand","Any shulker box",
        "Soul sand or soul soil","Stew mushroom","Stick","Stew flower","Any log","Any wood planks",
        "Any wooden slab","Any wool","Any wool slab","Any wool stairs"
    };
    _Static_assert(sizeof group/sizeof *group==GROUP_COUNT,"recipe material names");
    return token<0?group[-token-1]:item[token].title;
}
static int ingredients(Game *g,int x,int y,int index){
    if((unsigned)index>=RECIPES)return 0;
    const Recipe *r=recipes+index;
    RecipeView v;
    int missing=recipe_preview(g,index,g->menu==WORKBENCH?3:2,&v);
    label(x,y,item[r->product].title,INK,139);
    int hover=-1;
    for(int i=0;i<9;i++)if(v.tokens[i]){
        int left=x+i%3*17,top=y+12+i/3*17;
        Kind k=v.grid[i].kind?v.grid[i].kind:example(v.tokens[i]);
        int hot=widget(g,left,top,16,16,ACT_RECIPE,index,2+i);
        hud_box(left,top,16,16,missing&(1<<i)?RGB(0xc5746e):RGB(0x98989b));
        if(k)hud_stamp(left,top,k,1);
        else text_center(left+8,top+4,"?",WHITE);
        if(missing&(1<<i))edge(left,top,16,16,RGB(0xa03026));
        if(hot&&g->pointer)hover=i;
    }
    int ordinal,next,total=alternatives(g,index,&ordinal,&next);
    char s[48];
    if(total>1){
        snprintf(s,sizeof s,"Pattern %d/%d",ordinal,total);
        button(g,x+56,y+11,83,16,s,ACT_RECIPE,-index-1);
    }else{
        snprintf(s,sizeof s,"Makes %u",(unsigned)r->n);
        text_center(x+97,y+15,s,INK);
    }
    if(missing&RECIPE_TABLE)strcpy(s,"Use a table");
    else if(missing&RECIPE_SPACE)strcpy(s,"Bag full");
    else if(missing)snprintf(s,sizeof s,"Missing %d",__builtin_popcount(missing&RECIPE_MISSING));
    else strcpy(s,"Ready");
    text_center(x+97,y+30,s,missing?RGB(0x7c3837):RGB(0x245318));
    if(!missing)button(g,x+56,y+41,83,18,"Craft",ACT_RECIPE,index);
    else if((missing&RECIPE_TABLE)&&!possessions(g,TABLE)&&g->held.kind!=TABLE)
        button(g,x+56,y+41,83,18,"Table recipe",ACT_RECIPE,GUIDE_TABLE);
    else hud_item(g,x+89,y+42,(Stack){r->product,r->n,.wear=0});
    if(hover>=0&&!g->held.kind){
        const char *title=v.grid[hover].kind?item[v.grid[hover].kind].title:ingredient_name(v.tokens[hover]);
        snprintf(s,sizeof s,"%s%.38s",missing&(1<<hover)?"Missing  ":"",title);
        tool_tip(g,s);
    }
    return missing;
}
static int guide(Game *g){
    static const Kind icons[]={TABLE,PICK_IRON,BRICK,APPLE,DUST,BOOK};
    int x=RECIPE_X,w=RECIPE_WIDTH,category_hint=-1;
    bevel(13,26,167,194);
    for(int i=0;i<BOOK_TABS;i++){
        icon_tab(g,21+25*i,icons[i],g->tab==i,ACT_TAB,i);
        if(g->selected==widget_count-1)category_hint=i;
    }
    button(g,x+87,34,52,15,book_ready_only(g)?"Ready":"All",ACT_FILTER,0);
    if(g->selected==-2&&!g->pointer&&!g->match_count)g->selected=widget_count;
    find(g,x,34,84);
    if(g->selected==-2&&!g->pointer){
        g->selected=widget_count;
        for(int i=g->first;i<g->match_count&&i<g->first+GUIDE_SIZE;i++)
            if(g->matches[i]==g->guide_focus)g->selected+=i-g->first;
    }
    for(int i=0;i<GUIDE_SIZE;i++){
        int u=x+i%RC*20,y=53+i/RC*20;
        int index=g->first+i<g->match_count?g->matches[g->first+i]:-1;
        int hot=index>=0&&widget(g,u,y,20,20,ACT_RECIPE,index,1);
        inset(u,y,hot);
        if(index<0)continue;
        const Recipe *r=recipes+index;
        hud_item(g,u+2,y+2,(Stack){r->product,r->n,.wear=0});
        if(!book_ready_only(g)&&!usable(g,index))hud_box(u+2,y+17,16,2,RGB(0xa03026));
        if(hot){
            if(g->guide_focus!=index)g->ghost_recipe=0;
            g->guide_focus=index;
        }
    }
    if(!g->match_count){
        hud_box(x+1,54,w-2,78,RGB(0x77777b));
        int starter=book_ready_only(g)&&!g->tab&&!g->query_len;
        hud_mid(x+w/2,78,starter?"Nothing ready yet":"No matches",WHITE,1);
        if(book_ready_only(g))hud_mid(x+w/2,93,starter?"Chop a log to start":"Try all recipes",GOLDEN,1);
    }
    if(history.count){
        button(g,x,136,19,16,"<",ACT_PREV,0);
        button(g,x+w-19,136,19,16,">",ACT_NEXT,0);
        button(g,x+23,136,37,16,"Back",ACT_RECIPE,GUIDE_BACK);
        char page[24];snprintf(page,sizeof page,"%d / %d",g->first/GUIDE_SIZE+1,g->last_page+1);
        text_center(x+90,140,page,INK);
    }else pages(g,x,136,w);
    if(g->guide_focus<0&&g->match_count)g->guide_focus=g->matches[g->first];
    int missing=ingredients(g,x,155,g->guide_focus);
    if(category_hint>=0&&g->pointer)tool_tip(g,book_names[category_hint]);
    return missing;
}
static void ghost(Game *g,int start,int top,int size){
    if(!g->ghost_recipe||g->held.kind)return;
    for(int i=0;i<9;i++)if(g->grid[i].kind)return;
    RecipeView v;
    int missing=recipe_preview(g,g->ghost_recipe-1,size,&v);
    if(missing&RECIPE_TABLE)return;
    for(int i=0;i<9;i++)if(v.tokens[i]){
        int x=start+i%3*20,y=top+i/3*20;
        Kind k=v.grid[i].kind?v.grid[i].kind:example(v.tokens[i]);
        if(k)hud_stamp(x+2,y+2,k,1);
        shadow_box(x+1,y+1,18,18,15);
        if(missing&(1<<i))edge(x+1,y+1,18,18,RGB(0xd8534a));
    }
}
static void arrow(int x,int y,int n){
    hud_box(x,y+4,18,4,RGB(0x8c8c8d));
    hud_box(x,y+4,n,4,WHITE);
    for(int i=0;i<6;i++)hud_box(x+16+i,y+i,1,12-i*2,n>=17?WHITE:RGB(0x8c8c8d));
}
/* Small monochrome equipment stamps are silhouettes, not placeable
 * items. One row per mask, drawn as a one pixel inset in the empty slot. */
static void player_grid(Game *g,int x,int book,int catalog){
    const int table=g->menu==WORKBENCH;
    bevel(x-10,26,200,194);
    if(catalog){
        icon_tab(g,x,BOOK,0,ACT_ITEMS,1);
        icon_tab(g,x+26,CHEST,0,ACT_ITEMS,0);
        icon_tab(g,x+52,TABLE,1,ACT_ITEMS,CONTENT);
        int clear=widget(g,x+129,7,21,18,ACT_CLEAR,0,0);
        panel_tab(x+129,7,21,19,0,clear);
        hud_stamp(x+132,9,CAULDRON,1);
    }else{
        icon_tab(g,x,BOOK,book,ACT_BOOK,0);
        if(g->creative&&!table)icon_tab(g,x+26,TABLE,0,ACT_ITEMS,CONTENT);
        hud_text(x+(g->creative&&!table?57:30),12,book?"Hide Recipes":"Recipes",WHITE,1);
    }
    button(g,x+161,7,18,17,"x",ACT_BACK,0);
    if(!table){
        int hand=x+74;
        for(int n=0;n<4;n++){
            cell(g,x,34+n*20,CELL_ARMOR,n,g->armor[n]);
            if(!g->armor[n].kind)sprite(x+2,36+n*20,16,16,kit_slot(n));
        }
        inventory_portrait(g,x+20,34);
        cell(g,hand,94,CELL_OFF,0,g->extra.pack.offhand);
        if(!g->extra.pack.offhand.kind)sprite(hand+2,96,16,16,kit_slot(4));
    }
    int size=table?3:2,first=x+(table?32:75),top=table?49:51;
    flat_text(first,table?36:37,"Crafting",INK,1);
    for(int row=0;row<size;row++)for(int col=0;col<size;col++){
        int n=row*3+col;
        cell(g,first+20*col,top+20*row,CELL_GRID,n,g->grid[n]);
    }
    if(book)ghost(g,first,top,size);
    int middle=top+size*10;
    arrow(first+size*20+(table?15:5),middle-6,g->result.kind?18:0);
    cell(g,first+size*20+(table?47:30),middle-10,CELL_OUTPUT,0,g->result);
    for(int j=0;j<BAG;j++){
        int n=(j+9)%BAG,px=x+j%9*20,py=j<27?120+j/9*20:190;
        if(catalog&&net_online()&&n<9){
            int hot=widget(g,px,py,20,20,ACT_HOT,n,0);
            inset(px,py,hot);hud_item(g,px+2,py+2,g->bag[n]);
            if(hot)g->picked=g->bag[n].kind;
            if(g->player.slot==n)edge(px,py,20,20,GOLDEN);
        }else cell(g,px,py,CELL_BAG,n,g->bag[n]);
    }
}
/* Six rows plus the entire backpack fit at the original 18-pixel
 * spacing, with one-pixel highlights framing each 16-pixel sprite. */
static void small_cell(Game *g,int x,int y,int type,int n,Stack s){
    int focus=widget(g,x,y,18,18,ACT_CELL,type,n);
    int selected_cell=bag_preview(g,type,n,&s);
    hud_box(x,y,18,18,WHITE);hud_box(x,y,17,17,RGB(0x373737));
    hud_box(x+1,y+1,16,16,focus||selected_cell?RGB(0xd8d8d8):RGB(0x8b8b8b));
    hud_item(g,x+1,y+1,s);
    if(focus)edge(x,y,18,18,WHITE);
    if(type==CELL_BAG&&n==g->player.slot)edge(x,y,18,18,RGB(0xffe690));
    if(focus){g->picked=s.kind;g->focus_stack=s;}
}
static void large_chest(Game *g,Store *a,Store *b,Kind k){
    int x=119,y=9;
    bevel(x-7,y,176,222);
    flat_text(x,y+6,chest_base(k)==TRAPPED?"Large Trapped Chest":"Large Chest",INK,1);
    button(g,x+148,y+3,14,13,"x",ACT_BACK,0);
    for(int i=0;i<54;i++){
        Stack stack=i<27?a->cells[i]:b->cells[i-27];
        small_cell(g,x+i%9*18,y+17+i/9*18,CELL_STORE,i,stack);
    }
    flat_text(x,y+129,"Inventory",INK,1);
    for(int n=9;n<BAG;n++)small_cell(g,x+n%9*18,y+140+(n-9)/9*18,CELL_BAG,n,g->bag[n]);
    for(int n=0;n<9;n++)small_cell(g,x+n*18,y+198,CELL_BAG,n,g->bag[n]);
}
static void oven_view(Game *g,Store *c,Kind oven,int x){
    int rate=hearth(oven)==FURNACE?20:40;
    Stack *in=c->cells,*fuel=in+1,*out=in+2;
    Kind result=prepare_item(oven,in->kind);
    int blocked=result&&out->kind&&(out->kind!=result||out->n>=stack_limit(result));
    const char *notice=!in->kind?"":!result?"Wrong input":blocked?"Output full":
        !c->heat&&!item[fuel->kind].fuel?"Needs fuel":"";
    if(*notice)label(x+91,19,notice,RGB(0x8b3026),70);
    flat_text(x+3,39,"Input",INK,1);
    flat_text(x+3,82,"Fuel",INK,1);
    text_center(x+126,42,"Result",INK);
    cell(g,x+45,33,CELL_STORE,0,*in);
    cell(g,x+45,76,CELL_STORE,1,*fuel);
    cell(g,x+116,56,CELL_STORE,2,*out);
    arrow(x+80,60,c->progress*18/200);
    for(int i=0;i<5;i++)hud_box(x+49+i,59-i,12-i*2,10+i,c->heat?RGB(0xff7c0c):RGB(0x909091));
    char text[24];
    if(c->heat){
        hud_box(x+53,63,4,6,RGB(0xffe371));
        int seconds=(c->heat+rate-1)/rate;
        snprintf(text,sizeof text,"%d:%02d",seconds/60,seconds%60);
        text_center(x+19,60,text,RGB(0x783913));
        if(result&&!blocked){
            snprintf(text,sizeof text,"%ds",(200-c->progress+rate-1)/rate);
            text_center(x+90,46,text,INK);
        }
    }
    if(c->has_xp&&c->xp_twentieths&&c->xp_twentieths<=MAX_FURNACE_CREDIT){
        unsigned whole=c->xp_twentieths/20,fraction=(c->xp_twentieths%20)*5;
        if(fraction)snprintf(text,sizeof text,"%u.%02u XP",whole,fraction);
        else snprintf(text,sizeof text,"%u XP",whole);
        text_center(x+126,82,text,RGB(0x346124));
    }
}
void storage_view(Game *g){
    int crafting=g->menu==BACKPACK||g->menu==WORKBENCH;
    int book=crafting&&g->guide,missing=0;
    int x=book?198:110;
    if(!book&&g->menu==BACKPACK)show_effects(g,1);
    Store *active=active_container(g);
    Kind storage=storage_type(g,active);
    const char *title=g->menu==BREW?"Brewing Stand":g->menu==CONTAINER?item[storage].title:
        g->menu==OVEN?item[hearth(storage)].title:g->menu==WORKBENCH?"Crafting table":"Backpack";
    g->picked=0;
    Store *other=second_container(g,active);
    if(other){large_chest(g,active,other,storage);goto cursor;}
    if(crafting){
        player_grid(g,x,book,0);
        if(book)missing=guide(g);
        goto cursor;
    }
    bevel(x-10,9,200,211);
    flat_text(x,19,title,INK,1);
    button(g,x+164,15,16,16,"x",ACT_BACK,0);
    if(active){
        Store *c=active;
        if(g->menu==BREW){
            Pixel rail=RGB(0x7c797c);
            flat_text(x+2,36,"Fuel",INK,1);
            cell(g,x,47,CELL_STORE,4,c->cells[4]);
            hud_box(x,69,20,3,rail);hud_box(x,69,c->heat,3,RGB(0xffac24));
            hud_box(x+22,55,57,2,rail);hud_box(x+64,67,53,2,rail);
            hud_box(x+89,52,3,25,rail);hud_box(x+63,68,2,8,rail);hud_box(x+116,68,2,8,rail);
            cell(g,x+80,34,CELL_STORE,3,c->cells[3]);
            for(int i=0;i<3;i++)cell(g,x+54+26*i,76,CELL_STORE,i,c->cells[i]);
            for(int i=0;i<4;i++){
                int a=x+71-((i&1)<<2),b=61-((c->progress/3+i*7)%27);
                if(c->progress){hud_box(a,b,4,4,WHITE);hud_box(a+1,b+1,2,2,RGB(0x8cc3ff));}
            }
            int level=c->progress*25/200;
            hud_box(x+130,38,4,25,rail);hud_box(x+130,38,4,level,WHITE);
            for(int i=0;i<6;i++)hud_box(x+126+i,63+i,12-i*2,1,rail);
            if(c->progress){
                char s[12];snprintf(s,sizeof s,"%ds",(219-c->progress)/20);
                flat_text(x+142,51,s,INK,1);
            }else if(!c->heat&&!c->cells[4].kind)flat_text(x,79,"Powder",INK,1);
        }else if(g->menu==OVEN){
            oven_view(g,c,storage,x);
        }else if(storage==ARMOR_STAND){
            static const char *label[]={"Helmet","Chestplate","Leggings","Boots"};
            for(int i=0;i<4;i++){
                int u=x+(i&1)*90,v=43+26*(i>>1);
                cell(g,u,v,CELL_STORE,i,c->cells[i]);
                flat_text(u+23,v+6,label[i],INK,1);
            }
        }else{
            int count=storage_capacity(storage),cols=count==9?3:count==5?5:9;
            for(int n=0;n<count;n++)cell(g,x+(9-cols)*10+n%cols*20,(count==5?56:36)+n/cols*20,CELL_STORE,n,c->cells[n]);
        }
    }
    flat_text(x,104,"Inventory",INK,1);
    for(int n=9;n<BAG;n++)cell(g,x+n%9*20,115+(n-9)/9*20,CELL_BAG,n,g->bag[n]);
    for(int n=0;n<9;n++)cell(g,x+n*20,190,CELL_BAG,n,g->bag[n]);
cursor:
    if(g->picked&&!g->held.kind)draw_inventory_hint(g,g->picked);
    keyboard_outline(g);
    Widget w={0};
    if((unsigned)g->selected<(unsigned)widget_count)w=widgets[g->selected];
    Stack carried=bag_cursor(g);
    if(other){
        if(!g->pointer&&w.act==ACT_CELL){
            shadow_box(5,88,102,64,25);
            if(carried.kind){
                hud_item(g,48,93,carried);
                label(10,113,item[carried.kind].title,WHITE,92);
                hud_mid(56,127,"Enter to place",WHITE,1);
                hud_mid(56,139,"Minus for one",WHITE,1);
            }else{
                label(10,95,g->picked?item[g->picked].title:"Empty slot",WHITE,92);
                hud_mid(56,111,"Enter to pick up",WHITE,1);
                hud_mid(56,123,"Minus to split",WHITE,1);
                hud_mid(56,135,"Shift to move",WHITE,1);
                hud_mid(56,144,"Ctrl to gather",PAPER,1);
            }
        }
        return;
    }
    if(g->message_until)return;
    int count=bag_dragging(g);
    const char *help=NULL;char hint[96];
    if(count>1){
        if(keys_now()[BTN_MIDDLE]||keys_now()[KEY_I])snprintf(hint,sizeof hint,"Fill %d slots",count);
        else snprintf(hint,sizeof hint,"%d slots selected    %u remaining",count,(unsigned)carried.n);
        help=hint;
    }else if(g->searching)help="Ctrl+A to select all    Down to see results";
    else if(g->pointer&&g->held.n>1)help="Drag to divide    Right-drag for one per slot";
    else if(!g->pointer&&g->held.kind)help="Enter to place    Hold Enter or minus and use arrows to divide";
    else if(w.act==ACT_BOOK)help=book?"G to hide recipes    / to search":"G for recipes    / to find a recipe";
    else if(w.act==ACT_RECIPE){
        if(w.value==GUIDE_BACK)help="Backspace to return to the previous recipe";
        else if(w.value==GUIDE_TABLE)help="Show how to make a crafting table";
        else if(w.value<0)help=g->pointer?"Click for another pattern":"Enter for another pattern";
        else if(w.data>=2){
            RecipeView v;
            int need=recipe_preview(g,w.value,g->menu==WORKBENCH?3:2,&v);
            int i=w.data-2;
            const char *where=(need&(1<<i))?source_hint(v.tokens[i]):NULL;
            snprintf(hint,sizeof hint,"%s%.27s    %s",need&(1<<i)?"Missing  ":"",ingredient_name(v.tokens[i]),
                where?where:g->pointer?"Click to see recipes":"Enter to follow    R to return");
            help=hint;
        }
        else if(!w.data)help=g->pointer?"Click to craft    Shift-click for all":"Enter to craft    Shift+Enter for all";
        else if(missing&RECIPE_TABLE){
            if(possessions(g,TABLE)||g->held.kind==TABLE)help="Place your crafting table and use it";
            else help=g->pointer?"Click for the table recipe    Click an ingredient to follow it":
                "Enter for the table recipe    R to inspect ingredients";
        }
        else if(missing&RECIPE_SPACE)help="Make room in your backpack for the current ingredients";
        else if(missing)help=g->pointer?"Click an ingredient to find its recipe":
            "R to inspect ingredients    Enter to show the pattern";
        else help=g->pointer?"Click to fill    Shift-click for all    Right-click for patterns":
            "Enter fills    Shift+Enter all    R ingredients    Minus patterns";
    }else if(g->menu==OVEN&&active&&w.act==ACT_CELL){
        Kind k=g->picked,product=k?prepare_item(storage,k):0;
        if(w.value==CELL_STORE&&w.data==2)
            help=k?(g->pointer?"Take the result to collect XP":"Enter to collect    Shift+Enter to move all"):"Finished items appear here";
        else if(product){
            snprintf(hint,sizeof hint,"%.20s  >  %.20s    %ds each",item[k].title,item[product].title,
                     hearth(storage)==FURNACE?10:5);
            help=hint;
        }else if(k&&item[k].fuel){
            int fuel=item[k].fuel*g->focus_stack.n;
            if(fuel<10)snprintf(hint,sizeof hint,"%.24s    %ds fuel per stack",item[k].title,
                (fuel+(hearth(storage)!=FURNACE))/(hearth(storage)==FURNACE?1:2));
            else snprintf(hint,sizeof hint,"%.24s    Fuel for %d item%s",item[k].title,fuel/10,fuel/10==1?"":"s");
            help=hint;
        }else if(w.value==CELL_STORE&&w.data==1)help="Add fuel here. Coal smelts eight items.";
        else if(w.value==CELL_STORE)help=hearth(storage)==BLAST?"Add ore or metal equipment":
            hearth(storage)==SMOKER?"Add raw food":"Add ore, raw food, logs or sand";
        else if(k){
            snprintf(hint,sizeof hint,"%.28s    %s",item[k].title,
                k==BUCKET&&hearth(storage)==FURNACE?"Catches water from wet sponges":
                prepare_item(FURNACE,k)?"Use a regular furnace":"Cannot smelt this");
            help=hint;
        }
    }else if(!g->pointer&&w.act==ACT_TAB){
        snprintf(hint,sizeof hint,"%s    Enter to browse recipes",book_names[w.value]);help=hint;
    }else if(!g->pointer&&w.act==ACT_CELL&&w.value==CELL_OUTPUT){
        help=g->result.kind?"Enter to take    Shift+Enter for all    1-9 or F for a slot":"Crafting result";
    }else if(!g->pointer&&g->picked){
        if(w.act==ACT_CELL&&(w.value==CELL_BAG||w.value==CELL_STORE||w.value==CELL_GRID)&&stack_limit(g->picked)>1)
            snprintf(hint,sizeof hint,"%.23s    Enter pick up    Minus split    Ctrl+Enter gather",item[g->picked].title);
        else snprintf(hint,sizeof hint,"%.40s    Enter to pick up    Minus to split",item[g->picked].title);
        help=hint;
    }else if(!g->pointer)help="Arrows to move    Enter to select    Shift+Enter to transfer";
    else if(!g->picked)help="Shift-click to transfer    Right-click to split";
    if(help){
        int icon=!g->pointer&&carried.kind?21:0;
        int width=limit(measure(help)+10+icon,0,398),left=200-width/2;
        shadow_box(left,icon?221:223,width,icon?19:14,24);
        if(icon)hud_item(g,left+3,222,carried);
        label(left+5+icon,226,help,WHITE,width-10-icon);
    }
}


static void part(Game *g,int x,int y,int i,int key){
    int hot=widget(g,x,y,20,20,ACT_PART,key,0);
    inset(x,y,hot);
    if((unsigned)i>=BAG)return;
    Stack s=g->bag[i];hud_item(g,x+2,y+2,s);
    if(hot){g->picked=s.kind;g->focus_stack=s;}
}
/* Open book with moving gilded page edges. The menu is repainted only
 * for input. Page position follows the selected offer. */
static void open_book(int x,int y,int select){
    for(int j=0;j<38;j++){
        int n=j<19?j:37-j,d=(n*n)>>6;
        hud_box(x+j,y+d+2,1,18,RGB(0x70321b));
        hud_box(x+j,y+d+1,1,17,RGB(0xb17d49));
        if(n>1){
            hud_box(x+j,y+d,1,15,RGB(0xd7be84));
            hud_box(x+j,y+d,1,13,n>16?RGB(0xc69f66):RGB(0xffefb3));
            if(n>4&&n<16)for(int r=3;r<=10;r+=3)
                if((r+n+select+j/19)%5)hud_box(x+j,y+d+r,1,1,RGB(0x947855));
        }
    }
    hud_box(x+20,y+14,2,10,RGB(0x982c1f));
}
static void enchant_panel(Game *g){
    char s[52];int shelves=0;
    for(int i=0;i<3;i++){
        Work w;station_preview(g,&w,i);shelves=w.shelves;
        int y=32+22*i;
        int hot=widget(g,151,y,164,21,ACT_WORK,i,0);
        Pixel base=hot?RGB(0x7868ab):w.hint?RGB(0x746253):RGB(0xb18d68);
        hud_box(151,y,164,21,RGB(0x3c2c24));
        hud_box(152,y+1,162,19,mix565(base,BLACK,10));
        hud_box(152,y+1,161,18,mix565(base,WHITE,11));
        hud_box(153,y+2,160,17,base);
        if(hot)edge(151,y,164,21,WHITE);
        if(!w.out.kind){hud_mid(233,y+7,w.hint?w.hint:"Unavailable",PAPER,1);continue;}
        hud_stamp(155,y+2,LAPIS,1);
        snprintf(s,sizeof s,"%d",w.lapis);hud_text(166,y+10,s,WHITE,1);
        spell_line(s,sizeof s,charms[w.out.ench[0]]);
        hud_text(177,y+7,s,hot?GOLDEN:WHITE,1);
        snprintf(s,sizeof s,"%d",w.required);
        hud_text(310-measure(s),y+7,s,w.hint?RGB(0xff9e8f):MINT,1);
        if(hot&&w.hint)g->tips=i+1;
    }
    open_book(96,32,limit(g->selected,0,2));
    part(g,93,61,g->spell_slot,-1);
    inset(115,61,0);
    int n=possessions(g,LAPIS);
    if(n)hud_item(g,117,63,(Stack){.kind=LAPIS,.n=limit(n,1,99)});
    snprintf(s,sizeof s,"Shelves %d",shelves);
    flat_text(89,87,s,INK,1);
}
static void forge_panel(Game *g,Kind b){
    int smith=b==SMITH;
    Work w;station_preview(g,&w,0);
    char price[52]="";
    int hot=widget(g,262,45,28,28,ACT_WORK,0,0);
    hud_box(262,45,28,28,RGB(0x424244));
    hud_box(263,46,27,27,WHITE);
    hud_box(263,46,26,26,hot?RGB(0xaaaed0):RGB(0x89898d));
    edge(261,44,30,30,hot?WHITE:PAPER);
    if(w.out.kind)hud_item(g,268,51,w.out);
    if(hot&&w.out.kind&&g->pointer){g->picked=w.out.kind;g->focus_stack=w.out;}
    if(is_anvil(b)&&(unsigned)g->spell_slot<BAG&&g->bag[g->spell_slot].kind==NAMETAG){
        flat_text(89,33,"Tag",INK,1);
        flat_text(118,33,"Name",INK,1);
        flat_text(261,33,"Result",INK,1);
        part(g,88,49,g->spell_slot,-1);
        int focus=widget(g,116,49,100,20,ACT_PART,-4,0);
        hud_box(116,49,100,20,RGB(0x373737));
        hud_box(117,50,99,19,WHITE);
        hud_box(117,50,98,18,RGB(0x171719));
        if(focus||g->inscribe)edge(116,49,100,20,WHITE);
        field_text(g->inscription.text,strlen(g->inscription.text),g->tag_caret,
                   g->tag_anchor,g->inscribe,117,52,98);
        arrow(221,53,w.out.kind?18:0);
        const char *cost=w.hint?w.hint:g->creative?"Free":"Cost   1 level";
        int width=measure(cost)+12;
        hud_box(200-width/2,81,width,15,RGB(0x404040));
        hud_mid(200,85,cost,w.hint?WHITE:MINT,1);
        return;
    }
    int first=smith?142:114,second=smith?182:167;
    if(smith){
        flat_text(89,33,"Pattern",INK,1);
        part(g,101,49,g->third,-3);
    }
    flat_text(first-1,33,"Gear",INK,1);
    flat_text(second-5,33,b==GRIND?"Gear":smith?"Metal":"Add",INK,1);
    flat_text(261,33,"Result",INK,1);
    part(g,first,49,g->spell_slot,-1);
    flat_text((first+second)/2+8,55,"+",INK,1);
    part(g,second,49,g->second,-2);
    if(smith)flat_text(128,55,"+",INK,1);
    arrow(221,53,w.out.kind?18:0);
    if(w.hint)snprintf(price,sizeof price,"%s",w.hint);
    else if(w.levels)snprintf(price,sizeof price,"Cost    %d level%s",w.levels,w.levels==1?"":"s");
    else snprintf(price,sizeof price,"%.36s",item[w.out.kind].title);
    int width=measure(price)+10;
    hud_box(200-width/2,81,width,15,w.hint?RGB(0x635c5a):RGB(0x404040));
    hud_mid(200,85,price,w.hint?WHITE:MINT,1);
}
static void survey_panel(Game *g){
    Work w;station_preview(g,&w,0);
    Stack source=(unsigned)g->spell_slot<BAG?g->bag[g->spell_slot]:(Stack){0};
    const Chart *p=chart_for(g,source);
    Kind k=(unsigned)g->second<BAG?g->bag[g->second].kind:AIR;
    int ready=w.out.kind!=AIR,zoom=ready&&k==MAP_PAPER;
    if(p){
        char id[30];
        snprintf(id,sizeof id,"#%u   1:%u",source.style,1u<<chart_scale(p));
        flat_text(288-measure(id),18,id,INK,1);
    }
    int hot=widget(g,255,48,28,28,ACT_WORK,0,0);
    hud_box(255,48,28,28,RGB(0x424244));
    hud_box(256,49,27,27,WHITE);
    hud_box(256,49,26,26,hot?RGB(0xaaaed0):RGB(0x89898d));
    edge(254,47,30,30,hot?WHITE:PAPER);
    part(g,99,35,g->spell_slot,-1);
    part(g,99,76,g->second,-2);
    flat_text(106,62,"+",INK,1);
    if(ready&&k==EMPTY_MAP)chart_preview(NULL,148,27,0);
    chart_preview(p,140,ready&&k==EMPTY_MAP?31:30,zoom);
    if(p&&(chart_locked(p)||(ready&&k==CLEAR_PANE))){
        hud_box(194,37,8,7,INK);hud_box(196,39,4,4,RGB(0xe2d6a6));
        hud_box(192,42,12,9,INK);hud_box(193,43,10,7,GOLDEN);
        hud_box(197,45,2,3,INK);
    }
    arrow(221,56,ready?18:0);
    char label[22]="Result";
    if(ready){
        hud_item(g,261,54,w.out);
        if(hot&&g->pointer){g->picked=w.out.kind;g->focus_stack=w.out;}
        if(zoom)snprintf(label,sizeof label,"1:%u",2u<<chart_scale(p));
        else strcpy(label,k==EMPTY_MAP?"Copy":"Lock");
    }
    flat_text(269-measure(label)/2,83,label,INK,1);
}
/* There are at most 17 outcomes for any registered stone. Show every
 * available cut at once, with stable selection independent of hover. */
static void stone_panel(Game *g){
    Stack choices[STONE_OPTIONS];
    int count=cut_list(g->cut_from,choices);
    Work w;station_preview(g,&w,0);
    int active=widget(g,279,49,28,28,ACT_CUT,0,0);
    hud_box(279,49,28,28,RGB(0x424244));
    hud_box(280,50,27,27,WHITE);
    hud_box(280,50,26,26,active?RGB(0xaaaed0):RGB(0x89898d));
    edge(278,48,30,30,active?WHITE:PAPER);
    if(w.out.kind){
        hud_item(g,285,55,w.out);
        if(active&&g->pointer){g->picked=w.out.kind;g->focus_stack=w.out;}
    }
    part(g,94,53,g->spell_slot,-1);
    text_center(104,79,"Input",INK);
    text_center(293,82,"Result",INK);
    arrow(253,57,w.out.kind?18:0);
    hud_box(123,31,124,64,RGB(0x434343));
    hud_box(124,32,123,63,WHITE);
    hud_box(124,32,122,62,RGB(0x727274));
    for(int i=0;i<count;i++){
        int x=125+i%6*20,y=33+i/6*20,marked=choices[i].kind==g->cut_into;
        int hot=widget(g,x,y,20,20,ACT_CUT,choices[i].kind,0);
        Pixel color=hot?RGB(0xb2b8dc):marked?RGB(0x9382a5):RGB(0xc5c5c5);
        hud_box(x,y,20,20,RGB(0x444447));
        hud_box(x+1,y+1,18,18,marked?RGB(0x604870):WHITE);
        hud_box(x+2,y+2,17,17,color);
        if(marked||hot)edge(x,y,20,20,hot?WHITE:RGB(0x5e4268));
        hud_item(g,x+2,y+2,choices[i]);
        if(hot){g->picked=choices[i].kind;g->focus_stack=choices[i];}
    }
    if(!count){
        hud_mid(185,55,"Select a block",WHITE,1);
        hud_mid(185,67,"from your inventory",WHITE,1);
    }
    if(g->cut_into){
        const char *label=item[g->cut_into].title;
        if(measure(label)<116)flat_text(287-measure(label),18,label,INK,1);
    }
}
void workshop_view(Game *g){
    g->tips=g->picked=0;
    Kind b=station_at(g);
    const char *name=b==STONECUTTER?"Stonecutter":b==CARTOGRAPHY_TABLE?"Cartography Table":b==ENCHANT?"Enchant":b==SMITH?"Smithing Table":b==GRIND?"Grindstone":"Repair and Combine";
    bevel(76,8,248,227);
    flat_text(85,18,name,INK,1);
    char level[40];snprintf(level,sizeof level,"Level %d",xp_level(g->player.xp));
    if(b==STONECUTTER)stone_panel(g);
    else if(b==CARTOGRAPHY_TABLE)survey_panel(g);
    else{
        flat_text(288-measure(level),18,level,RGB(0x245521),1);
        if(b==ENCHANT)enchant_panel(g);else forge_panel(g,b);
    }
    button(g,299,14,16,16,"x",ACT_BACK,0);
    flat_text(110,103,"Inventory",INK,1);
    for(int i=0;i<BAG;i++){
        int n=(i+9)%BAG,x=110+i%9*20,y=i<27?114+i/9*20:190;
        part(g,x,y,n,n);
        if(n==g->spell_slot||n==g->second||n==g->third)edge(x,y,20,20,RGB(0xffed6f));
    }
    hud_box(84,214,232,1,RGB(0x979797));
    hud_box(84,215,232,1,WHITE);
    if(g->picked)draw_inventory_hint(g,g->picked);
    else if(!g->message_until){
        const char *tip=b==ENCHANT?"Select gear, then choose an enchantment":"Select ingredients, then take the result";
        Work w;
        if(b==STONECUTTER){
            tip=!g->cut_from?"Choose stone, copper or a similar block":
                !g->cut_into?"Choose a shape to preview the result":"Take one cut or hold Shift for more";
        }else if(b==CARTOGRAPHY_TABLE){
            station_preview(g,&w,0);
            if(w.hint)tip=w.hint;
            else if(g->bag[g->second].kind==EMPTY_MAP)tip="Copy this map and keep the original";
            else if(g->bag[g->second].kind==MAP_PAPER)tip="Double the width and height of the survey";
            else tip="Keep this landscape as it is today";
        }else if(g->tips){station_preview(g,&w,g->tips-1);if(w.hint)tip=w.hint;}
        if(g->inscribe)tip="Enter to select result    Esc to stop typing";
        if(measure(tip)<=232)text_center(200,221,tip,INK);
        else text_center(200,221,"Choose ingredients and take the result",INK);
    }
}


/* At most 16 available patterns share one compact page. The loom never
 * removes an input while the player is browsing. All three ghost inputs
 * point into the backpack, just like the other native workstations. */
void loom_action(Game *g,int value){
    Weave *m=&g->loom;
    if((unsigned)value<MOTIFS){m->motif=value;return;}
    if(value==90){weave_take(g);return;}
    if(value==80||value==81){
        if(m->card>=0)return;
        m->page=value-80;m->motif=m->page*16+(m->motif&15);
        g->selected=m->motif&15;return;
    }
    if(!loom_select(g,value>=100?value-100:value))last_message(g,"Choose a banner, dye or pattern");
    else g->message_until=0;
}
static void loom_input(Game *g,int x,int y,int n,int act,const char *name){
    int hot=widget(g,x,y,20,20,ACT_WEAVE,act,0);
    inset(x,y,hot);
    if((unsigned)n<BAG){
        hud_item(g,x+2,y+2,g->bag[n]);
        if(hot){g->picked=g->bag[n].kind;g->focus_stack=g->bag[n];}
    }
    text_center(x+10,y+22,name,INK);
}
void loom_view(Game *g){
    Weave *m=&g->loom;g->picked=0;
    int base=14,dye=0;
    Stack flag={0};
    if((unsigned)m->banner<BAG&&banner(g->bag[m->banner].kind)){
        flag=g->bag[m->banner];base=flag.kind-BANNER;
    }
    int thread=(unsigned)m->dye<BAG&&(unsigned)(g->bag[m->dye].kind-BLACK_DYE)<16;
    if(thread)dye=g->bag[m->dye].kind-BLACK_DYE;
    const Silk *current=silk_of(g->world,flag);
    Silk preview=current?*current:(Silk){0};
    int layers=layer_count(current);
    int count=m->card>=0?1:16;
    bevel(78,3,244,226);
    flat_text(88,11,"Loom",INK,1);
    label(130,11,motifs[m->motif].name,INK,160);
    hud_box(126,23,84,90,RGB(0x727272));
    for(int j=0;j<count;j++){
        int id=count==1?m->motif:j+16*m->page;
        int x=128+(j&3)*20,y=24+(j>>2)*22;
        int hot=widget(g,x,y,20,22,ACT_WEAVE,id,0);
        Pixel p=hot?RGB(0xc4c9ed):id==m->motif?RGB(0xf1d997):RGB(0xb1b1b1);
        hud_box(x,y,20,22,RGB(0x484848));hud_box(x,y,19,21,WHITE);hud_box(x+1,y+1,18,20,p);
        for(int b=0;b<16;b++)for(int a=0;a<9;a++){
            unsigned n=motifs[id].alpha[((b*40+20)/16)*20+(a*20+9)/9];
            hud_box(x+5+a,y+3+b,1,1,mix565(RGB(0xeee9dc),RGB(0x333337),n));
        }
        if(hot||id==m->motif)edge(x,y,20,22,hot?WHITE:RGB(0x8c5304));
    }
    loom_input(g,92,24,m->banner,-1,"Banner");
    loom_input(g,92,58,m->dye,-2,"Dye");
    loom_input(g,92,92,m->card,-3,"Pattern");
    if(count>1){
        button(g,128,115,16,15,"<",ACT_WEAVE,80);
        text_center(168,119,m->page?"2 / 2":"1 / 2",INK);
        button(g,191,115,16,15,">",ACT_WEAVE,81);
    }
    if(thread&&layers<SILK_LAYERS)preview.layer[layers]=((m->motif+1)<<4)|dye;
    hud_box(233,23,46,86,RGB(0x6c6c6c));hud_box(234,24,44,84,RGB(0x918a80));
    for(int y=0;y<40;y++)for(int x=0;x<20;x++)
        hud_box(236+x*2,26+y*2,2,2,fabric_pixel(&preview,base,x,y,0));
    char s[10];snprintf(s,sizeof s,"%d/12",layers);flat_text(283,61,s,INK,1);
    button(g,231,114,50,17,"Weave",ACT_WEAVE,90);
    button(g,298,9,15,14,"x",ACT_BACK,0);
    flat_text(119,132,"Inventory",INK,1);
    for(int j=0;j<BAG;j++){
        int i=(j+9)%BAG,x=119+j%9*18,y=143+j/9*18+(j>=27?5:0);
        int hot=widget(g,x,y,18,18,ACT_WEAVE,100+i,0);
        hud_box(x,y,18,18,WHITE);hud_box(x,y,17,17,RGB(0x383838));
        hud_box(x+1,y+1,16,16,hot?RGB(0xc8cded):RGB(0x89898c));hud_item(g,x+1,y+1,g->bag[i]);
        if(hot){g->picked=g->bag[i].kind;g->focus_stack=g->bag[i];}
        if(hot||i==m->banner||i==m->dye||i==m->card)edge(x,y,18,18,hot?WHITE:RGB(0xffdf78));
    }
    if(g->picked)draw_inventory_hint(g,g->picked);
}
