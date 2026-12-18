/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Shared transactional inventory exchange for merchants and workstations.
 * Check the complete result in a scratch bag before touching the live one. */
#include "hud.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int possessions(const Game *g,Kind k){
    int n=0;
    for(int i=0;i<BAG;i++)if(g->bag[i].kind==k)n+=g->bag[i].n;
    return n;
}
int collect_cost(Stack *bag,int k,int n){
    for(int i=0;i<BAG&&n;i++)if(bag[i].kind==k){
        int count=bag[i].n<n?bag[i].n:n;
        take(&bag[i],count);n-=count;
    }
    return !n;
}
typedef struct {Kind price,bonus,product;uint8_t lo,hi,blo,bhi,outlo,outhi,limit,xp,mult;} Deal;
typedef struct {const char *name;uint16_t off[6];} Profession;
#include "trades.inc"
static const uint16_t threshold[]={0,10,70,150,250};
static const char *const title[]={"Novice","Apprentice","Journeyman","Expert","Master"};
static const Kind station[]={COMPOST,SMITH,LECTERN,BLAST,SMOKER,CARTOGRAPHY_TABLE,BREWER,
    BARREL,FLETCHING_TABLE,CAULDRON,STONECUTTER,LOOM,GRIND,EMERALD};
#define LENGTH(v) (sizeof(v)/sizeof((v)[0]))
_Static_assert(LENGTH(jobs)==JOB_WANDERER+1&&LENGTH(station)==LENGTH(jobs),"career list");
static int stage(int xp){
    return (xp>=10)+(xp>=70)+(xp>=150)+(xp>=250);
}
/* Sorted by the slot currently owning the villager. A rare reassignment
 * is worth the memmove to keep lookups cheap even in an old world. */
static unsigned location(const Level *w,unsigned slot){
    unsigned lo=0,hi=w->markets;
    while(lo<hi){
        unsigned mid=(lo+hi)>>1;
        if(w->market[mid].owner<slot)lo=mid+1;else hi=mid;
    }
    return lo;
}
Merchant *market_find(Level *w,int slot){
    unsigned i=location(w,slot);
    return i<w->markets&&w->market[i].owner==slot?w->market+i:NULL;
}
void market_forget(Level *w,int slot){
    Merchant *m=market_find(w,slot);
    if(m)memmove(m,m+1,(w->market+--w->markets-m)*sizeof *m);
}
static Merchant *insert(Level *w,Merchant value){
    if(w->market_cap==w->markets){
        unsigned n=w->market_cap?2*w->market_cap:2;
        Merchant *v=realloc(w->market,n*sizeof *v);
        if(!v)return NULL;
        w->market=v;w->market_cap=n;
    }
    unsigned i=location(w,value.owner);
    Merchant *m=w->market+i;
    memmove(m+1,m,(w->markets-i)*sizeof *m);
    w->markets++;*m=value;return m;
}
void market_move(Level *w,int from,int to){
    if(from==to)return;
    Merchant *m=market_find(w,from);
    if(!m)return;
    Merchant copy=*m;
    market_forget(w,from);
    copy.owner=to;insert(w,copy); /* Removal already reserved the space. */
}
static Merchant *meet(Game *g,int i){
    Merchant *m=market_find(g->world,i);
    if(!m){
        uint32_t seed=random_u(g)|1u;
        m=insert(g->world,(Merchant){.seed=seed,.owner=i,.job=village_role(g,i),.sun=g->clock});
        if(m)g->auto_save=1;
    }
    return m;
}
void market_cured(Game *g,int i){
    Merchant *m=meet(g,i);
    if(m)m->cured=1;
}
void market_switch(Game *g,int i,int role){
    Merchant *m=market_find(g->world,i);
    if(!m||m->job==role||m->xp)return;
    *m=(Merchant){.seed=random_u(g)|1u,.owner=i,.job=role,.sun=g->clock,.cured=m->cured};
    g->auto_save=1;
}
static int available(const Merchant *m){
    const Profession *p=jobs+m->job;
    return m->job==JOB_WANDERER?9:p->off[stage(m->xp)+1]-p->off[0];
}
static int random_range(uint32_t *seed,int lo,int hi){
    if(hi<=lo)return lo;
    *seed=dice(*seed+0x9e3779b9u);
    return lo+(int)((uint64_t)*seed*(hi-lo+1)>>32);
}
/* Sampling without replacement from each travelling trader pool.
 * Reconstruct the same nine choices on demand, with no world RNG use. */
static int deal_id(const Merchant *m,int i){
    const Profession *p=jobs+m->job;
    if(m->job!=JOB_WANDERER)return p->off[0]+i;
    unsigned group=i>=4?2:i&1;
    int choice=i>=4?i-4:i>>1;
    uint32_t seed=m->seed^dice(group);
    int n=p->off[group+1]-p->off[group];
    uint8_t temp[64];
    for(int k=0;k<n;k++)temp[k]=k;
    for(int k=0;k<choice;k++){
        int j=random_range(&seed,0,n-1);temp[j]=temp[--n];
    }
    return p->off[group]+temp[random_range(&seed,0,n-1)];
}
/* A new offer between apprentice and journeyman must not shift a single
 * stored stock counter for old cartographers. Keep its counter at the
 * unused end of the merchant and map the visible row to it on demand. */
enum { SURVEY_ROW=3, SURVEY_STOCK=OFFER_SLOTS-1, SURVEY_CODE=LENGTH(trades), SURVEY_MAX=8 };
static int sale_limit(const Merchant *m,int j,int n){
    if(j<n)return trades[deal_id(m,j)].limit;
    return j==SURVEY_STOCK&&m->job==JOB_CARTOGRAPHER&&stage(m->xp)?SURVEY_MAX:0;
}
int valid_market(const Merchant *m,int type){
    if(!m->seed||m->job>JOB_WANDERER||m->xp>250||m->sun>=24000||m->stocks>2||
       m->reputation>25||m->cured>1||m->dirty>1||m->pad)return 0;
    if(m->job==JOB_WANDERER){
        if(type!=BEAST_WANDERING_TRADER||m->cured||m->xp||m->stocks||m->reputation)return 0;
    }else if(type!=VILLAGER)return 0;
    int n=available(m),spent=0;
    for(int j=0;j<OFFER_SLOTS;j++){
        int count=sale_limit(m,j,n);
        if(m->used[j]>count||(!count&&m->demand[j]))return 0;
        spent|=m->used[j];
    }
    return !!spent==m->dirty;
}
static void refill(Merchant *m){
    int n=available(m);
    for(int j=0;j<OFFER_SLOTS;j++){
        int limit0=sale_limit(m,j,n);
        if(!limit0)continue;
        m->demand[j]=limit(m->demand[j]+2*m->used[j]-limit0,-127,127);
        m->used[j]=0;
    }
    m->dirty=0;
}
void market_tick(Game *g,int i,int at_work){
    Merchant *m=market_find(g->world,i);
    if(!m||m->job==JOB_WANDERER)return;
    if(m->sun>g->clock||(m->stocks&&g->ticks-m->stamp>=24000)){
        if(m->reputation)m->reputation--;
        m->stocks=0;
    }
    m->sun=g->clock;
    if(at_work&&m->dirty&&m->stocks<2&&(!m->stocks||g->ticks-m->stamp>=2400)){
        refill(m);m->stocks++;m->stamp=g->ticks;
        g->mobs[i].timer=8;g->auto_save=1;
    }
}
static Mob *vendor(Game *g){
    if(g->menu!=TRADE||(unsigned)g->vendor>=MAX_MOBS)return NULL;
    Mob *m=g->mobs+g->vendor;
    return (m->type==VILLAGER||m->type==BEAST_WANDERING_TRADER)&&m->hp&&!(m->state&SLEEPING)?m:NULL;
}
/* Keep the settlement search independent of loaded chunks and discovery order.
 * Each grid cell has one jittered plains village. Skip the merchant's own
 * cell. Search the second ring too, since a nearer cell can jitter away.
 * No tint is filled until the player actually surveys the surface. */
static int sells_survey(const Game *g,const Merchant *m){
    return m->job==JOB_CARTOGRAPHER&&stage(m->xp)>0&&g->world->land&&
        g->world->land->natural==LAND_CLIMATE&&g->region==OVERWORLD;
}
static int survey_slot(const Game *g,Waypoint *mark){
    const Mob *a=g->mobs+g->vendor;
    int x=g->extra.ox+(a->at.x>>16),z=g->extra.oz+(a->at.z>>16);
    int cx=(x+256)&~511,cz=(z+256)&~511;
    int best=0;
    for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++){
        if(!i&&!j)continue;
        int u=cx+i*512,v=cz+j*512,dx,dz;
        settlement(g->world->seed,u,v,&dx,&dz);
        u-=dx;v-=dz;
        if(abs(u)>WORLD_EDGE-40||abs(v)>WORLD_EDGE-40)continue;
        int d=(u-x)*(u-x)+(v-z)*(v-z);
        if(best&&d>=best)continue;
        int zoom=abs(u-x)>=496||abs(v-z)>=496?4:3;
        best=d;
        *mark=(Waypoint){u-64,v-64,CHART_VILLAGE+zoom,OVERWORLD,1};
    }
    if(!best)return -1;
    int slot=-1;
    for(int i=0;i<MAX_CHARTS;i++){
        Chart *sheet=g->world->personal.card[i];
        if(!sheet){if(slot<0)slot=i;continue;}
        if(chart_village(sheet)&&!chart_locked(sheet)&&sheet->corner.x==mark->x&&
           sheet->corner.z==mark->z&&sheet->corner.y==mark->y)return i;
    }
    return slot;
}
int market_count(Game *g){
    Merchant *m=vendor(g)?meet(g,g->vendor):NULL;
    return m?available(m)+sells_survey(g,m):0;
}
static Kind product(Kind k,uint32_t *seed){
#define PICK(v) v[random_range(seed,0,LENGTH(v)-1)]
    switch(k){
    case 4096:return PICK(get_random_tree);
    case 4097:return PICK(get_random_sapling);
    case 4098:return PICK(get_random_dye);
    case 4099:return PICK(get_random_flower);
    default:return k;
    }
#undef PICK
}
static void magic_item(Stack *s,uint32_t *seed){
    Kind base=plain_kind(s->kind);
    if(base==s->kind)return;
    s->kind=base;
    if(base!=BOOK){
        int power=random_range(seed,5,19);
        trial_enchant(s,power,seed);
        if(rune(*s))return;
    }
    int count=0;
    uint64_t candidates=ability(base)->allowed&~effect_bit(EN_SOUL_SPEED);
    for(int k=1;k<EN_COUNT;k++)count+=!!(candidates&effect_bit(k));
    int slot=random_range(seed,0,count-1);
    for(int k=1;k<EN_COUNT;k++)if(candidates&effect_bit(k)){
        if(!slot--){add_charm(s,k,random_range(seed,1,spells[k].cap));return;}
    }
}
static void price(const Merchant *m,int i,Stack *s,int mult){
    if(!s->kind||!mult)return;
    int rep=m->reputation+(m->cured?100:0);
    int extra=m->demand[i]>0?s->n*m->demand[i]*mult/20:0;
    s->n=limit(s->n+extra-(rep*mult+19)/20,1,stack_limit(s->kind));
}
int market_offer(Game *g,int i,Offer *o){
    if((unsigned)i>=(unsigned)market_count(g))return 0;
    Merchant *m=market_find(g->world,g->vendor);
    if(sells_survey(g,m)){
        if(i==SURVEY_ROW){
            Waypoint mark;
            int slot=survey_slot(g,&mark);
            *o=(Offer){.code=SURVEY_CODE,.tier=1,.xp=5,.base=8,
                .stock=SURVEY_MAX-m->used[SURVEY_STOCK],
                .cost={.kind=EMERALD,.n=8},.bonus={.kind=SPAWN_COMPASS,.n=1},
                .out={.kind=FILLED_MAP,.style=slot+1,.n=1}};
            price(m,SURVEY_STOCK,&o->cost,1);
            return 1;
        }
        if(i>SURVEY_ROW)i--;
    }
    int code=deal_id(m,i);
    const Deal *d=trades+code;
    uint32_t seed=m->seed^dice(code+137u);
    *o=(Offer){.code=code,.stock=d->limit-m->used[i],.xp=d->xp};
    o->cost.kind=d->price;o->cost.n=o->base=random_range(&seed,d->lo,d->hi);
    o->bonus.kind=d->bonus;o->bonus.n=random_range(&seed,d->blo,d->bhi);
    o->out.kind=product(d->product,&seed);o->out.n=random_range(&seed,d->outlo,d->outhi);
    price(m,i,&o->cost,d->mult);price(m,i,&o->bonus,d->mult);
    if(m->job!=JOB_WANDERER)while(o->tier<4&&code>=jobs[m->job].off[o->tier+1])o->tier++;
    magic_item(&o->out,&seed);
    return 1;
}
/* Never sell a journal the player has already started writing. */
static int payable(const Game *g,Kind k){
    int n=0;
    for(int i=0;i<BAG;i++){
        Stack s=g->bag[i];
        if(s.kind==k&&!(k==QUILL&&s.style))n+=s.n;
    }
    return n;
}
static int pay(Stack *bag,Stack cost){
    if(cost.kind!=QUILL)return collect_cost(bag,cost.kind,cost.n);
    for(int i=0;i<BAG&&cost.n;i++)if(bag[i].kind==QUILL&&!bag[i].style){
        take(&bag[i],1);cost.n--;
    }
    return !cost.n;
}
static int can_pay(Game *g,const Offer *o){
    return o->stock&&payable(g,o->cost.kind)>=o->cost.n&&
           (!o->bonus.kind||payable(g,o->bonus.kind)>=o->bonus.n);
}
int market_use(Game *g,int i){
    Offer o;if(!market_offer(g,i,&o))return 0;
    Merchant *m=market_find(g->world,g->vendor);
    if(!o.stock){
        last_message(g,m->job==JOB_WANDERER?"Sold out":"Sold out until the next restock");return 0;
    }
    if(o.code==SURVEY_CODE&&!o.out.style){last_message(g,"Map book full");return 0;}
    if(!can_pay(g,&o)){last_message(g,"You need more items");return 0;}
    Stack copy[BAG];memcpy(copy,g->bag,sizeof copy);
    if(!pay(copy,o.cost)||!pay(copy,o.bonus)||
       !add_stack(copy,BAG,o.out)){
        last_message(g,"Make room in your backpack");return 0;
    }
    if(o.code==SURVEY_CODE){
        Waypoint mark;
        int slot=survey_slot(g,&mark);
        if(slot<0||slot+1!=o.out.style){last_message(g,"Map book full");return 0;}
        if(!g->world->personal.card[slot]){
            Chart *p=calloc(1,sizeof *p);
            if(!p){last_message(g,"No room for a new map");return 0;}
            p->corner=mark;
            chart_outline(p,g->world->seed);
            g->world->personal.card[slot]=p;
        }
        i=SURVEY_STOCK;
    }else if(sells_survey(g,m)&&i>SURVEY_ROW)i--;
    memcpy(g->bag,copy,sizeof copy);
    int rank=stage(m->xp);
    m->used[i]++;m->dirty=1;
    if(m->job!=JOB_WANDERER){
        m->xp=limit(m->xp+o.xp,0,250);
        m->reputation=limit(m->reputation+2,0,25);
        xp_gain(g,4+random_u(g)%3+5*(stage(m->xp)>rank));
    }
    /* Preserve the old counter only as a hint to older game logic.
     * Stock is checked per offer and is independent of this byte. */
    if(vendor(g)->timer)vendor(g)->timer--;
    g->extra.traded++;g->auto_save=1;play_sfx(FX_CRAFT);
    char msg[64];
    if(stage(m->xp)>rank)snprintf(msg,sizeof msg,"%s is now %s",jobs[m->job].name,title[stage(m->xp)]);
    else if(o.code==SURVEY_CODE)snprintf(msg,sizeof msg,"Received Village Explorer Map");
    else snprintf(msg,sizeof msg,"Received %u x %.36s",o.out.n,item[o.out.kind].title);
    last_message(g,msg);return 1;
}
static void short_text(int x,int y,int width,const char *s,Pixel color){
    char line[80];snprintf(line,sizeof line,"%.76s",s);
    if(measure(line)>width){
        int k=strlen(line);
        do{line[--k]=0;}while(k>0&&measure(line)>width-measure("..."));
        memcpy(line+k,"...",4);
    }
    flat_text(x,y,line,color,1);
}
static void exchange_arrow(int x,int y,int out,Pixel c){
    if(out){
        for(int i=0;i<11;i++){
            hud_box(x+4+i,y-6+i,2,3,RGB(0x973010));
            hud_box(x+4+i,y+4-i,2,3,RGB(0x973010));
        }
        return;
    }
    hud_box(x,y-2,14,5,c);
    for(int i=0;i<7;i++)hud_box(x+13+i,y-6+i,1,13-2*i,c);
}
static void market_page(Game *g,int y,int h,int step){
    int hot=widget(g,143,y,10,h,step<0?ACT_PREV:ACT_NEXT,0,0);
    hud_box(144,y,8,h,hot?RGB(0xdddddd):RGB(0x777777));
    for(int i=0;i<4;i++)hud_box(147-i,y+h/2+step*(2-i),2+i*2,1,hot?INK:WHITE);
}
static void cost_title(Game *g,int y,Stack s){
    char buf[80];int have=payable(g,s.kind);
    snprintf(buf,sizeof buf,"%d/%d   %.50s",have,s.n,s.kind==QUILL?"Blank books":item[s.kind].title);
    short_text(31,y,116,buf,have<s.n?RGB(0x911b0a):INK);
}
void market_view(Game *g){
    int total=market_count(g);
    bevel(19,9,362,212);
    if(!total){
        text_center(200,86,"No offers available",INK);
        button(g,147,132,106,23,"Done",ACT_BACK,0);return;
    }
    Merchant *m=market_find(g->world,g->vendor);
    char s[96];int rank=stage(m->xp),wander=m->job==JOB_WANDERER;
    if(wander)snprintf(s,sizeof s,"Wandering Trader");
    else snprintf(s,sizeof s,"%s - %s",jobs[m->job].name,title[rank]);
    text_center(88,17,"Trades",INK);text_center(262,17,s,INK);
    int back=widget_count;
    if(!wander){
        int wide=134;
        if(rank<4)wide=134*(m->xp-threshold[rank])/(threshold[rank+1]-threshold[rank]);
        hud_box(194,29,136,6,RGB(0x141611));
        hud_box(195,30,134,4,RGB(0x38452e));
        for(int i=195;i<329;i+=6)hud_box(i,30,2,4,RGB(0x27321f));
        if(wide){
            hud_box(195,30,wide,4,RGB(0x689a29));
            hud_box(195,30,wide,2,RGB(0xb1e464));
        }
    }else text_center(262,29,"Limited stock",RGB(0x595959));
    /* Crossing another offer on the way to the result must not change
     * the agreed price. Keyboard focus, in contrast, is intentional. */
    int pages=(total+TRADES_SHOWN-1)/TRADES_SHOWN;
    g->first=limit(g->first,0,(pages-1)*TRADES_SHOWN);
    int count=limit(total-g->first,0,TRADES_SHOWN),pick=limit(g->tab,0,count-1);
    Offer row[TRADES_SHOWN];
    hud_box(26,30,128,183,WHITE);hud_box(26,30,127,182,RGB(0x373737));
    hud_box(27,31,125,180,RGB(0x8b8b8b));
    for(int k=0;k<count;k++){
        int y=32+k*25,i=g->first+k;
        if(!market_offer(g,i,row+k))return;
        if(widget(g,28,y,113,25,ACT_OFFER,i,0)&&!g->pointer)pick=k;
    }
    g->tab=pick;
    for(int k=0;k<count;k++){
        int y=32+k*25;Offer *o=row+k;
        int hot=k==pick||g->selected==k+back;
        hud_box(28,y,113,25,hot?WHITE:BLACK);
        hud_box(29,y+1,111,23,RGB(0x444444));
        hud_box(29,y+1,110,21,hot?RGB(0xececec):RGB(0xaaaaaa));
        panel_noise(30,y+2,109,20,k==pick?RGB(0x989898):RGB(0x7c7c7c),2);
        hud_item(g,35,y+4,o->cost);
        if(o->bonus.kind)hud_item(g,62,y+4,o->bonus);
        exchange_arrow(84,y+12,!o->stock,can_pay(g,o)?WHITE:RGB(0xc8c8c8));
        hud_item(g,115,y+4,o->out);
    }
    hud_box(142,31,1,180,RGB(0x393939));
    if(pages>1){
        market_page(g,32,12,-1);market_page(g,199,12,1);
        int len=152/pages,top=45+(152-len)*(g->first/TRADES_SHOWN)/(pages-1);
        hud_box(144,top,8,len,RGB(0x454545));hud_box(144,top,7,len-1,RGB(0xdddddd));
        hud_box(145,top+1,6,len-2,RGB(0xb6b6b6));
        for(int i=-1;i<=1;i++)hud_box(146,top+len/2+2*i,4,1,RGB(0x777777));
    }
    Offer *o=row+pick;
    hud_box(27,158,115,53,RGB(0xbcbcbc));hud_box(27,158,115,1,RGB(0x585858));
    cost_title(g,163,o->cost);
    if(o->bonus.kind)cost_title(g,174,o->bonus);
    else if(o->base!=o->cost.n){
        snprintf(s,sizeof s,"Usual price  %d",o->base);
        short_text(31,174,106,s,o->base>o->cost.n?RGB(0x235c22):RGB(0x812d17));
    }
    if(!o->stock)snprintf(s,sizeof s,"%s",wander?"Sold out":"Restocks at work");
    else if(wander)snprintf(s,sizeof s,"%u left",o->stock);
    else snprintf(s,sizeof s,"%u left   +%d XP",o->stock,o->xp);
    short_text(31,187,108,s,o->stock?INK:RGB(0x912008));
    if(pages>1){
        snprintf(s,sizeof s,"%d / %d",g->first/TRADES_SHOWN+1,pages);
        text_center(83,200,s,INK);
    }
    int take=widget(g,299,46,32,32,ACT_OFFER,g->first+pick,1);
    panel_slot(190,50,24,0);panel_slot(224,50,24,0);panel_slot(299,46,32,take);
    hud_item(g,194,54,o->cost);
    if(o->bonus.kind)hud_item(g,228,54,o->bonus);
    exchange_arrow(263,62,!o->stock,RGB(0x898989));
    hud_item(g,307,54,o->out);
    if(take)edge(299,46,32,32,WHITE);
    if(o->code==SURVEY_CODE)snprintf(s,sizeof s,"%s",o->out.style?"Village Explorer Map":"Map book full");
    else snprintf(s,sizeof s,"%u x %.50s",o->out.n,item[o->out.kind].title);
    if(measure(s)<198)text_center(263,82,s,INK);else short_text(162,82,201,s,INK);
    flat_text(162,96,"Inventory",INK,1);
    button(g,356,14,17,14,"x",ACT_BACK,0);
    Stack focus={0};
    for(int j=0;j<BAG;j++){
        int n=(j+9)%BAG,x=162+j%9*23,y=107+j/9*23+5*(j>=27);
        int hot=widget(g,x,y,23,23,ACT_CELL,CELL_BAG,n);
        Stack stack=g->bag[n];int preview=bag_preview(g,CELL_BAG,n,&stack);
        panel_slot(x,y,23,hot||preview);
        hud_item(g,x+3,y+3,stack);
        if(hot){focus=stack;if(!g->pointer)edge(x,y,23,23,WHITE);}
    }
    Stack held=bag_cursor(g);
    int selected=g->selected-back;
    if(!held.kind&&(take||focus.kind)){
        Stack tip=take?o->out:focus;g->focus_stack=tip;
        draw_inventory_hint(g,tip.kind);
    }
    if(!g->message_until){
        const char *note=held.kind?g->pointer?"Click to place    Right click for one":"Enter to place    Minus for one":
            !o->stock?"Sold out":!can_pay(g,o)?"More items needed":
            g->pointer?"Click the result to trade    Shift-click an offer for a quick trade":
            selected>=0&&selected<count?"Enter to trade    Right to inspect the result":"Enter to trade    Esc to close";
        if(!g->pointer&&held.kind)hud_item(g,8,222,held);
        if((!focus.kind||held.kind)&&!take){
            int width=measure(note)+8;
            shadow_box(200-width/2,224,width,14,18);hud_mid(200,227,note,WHITE,1);
        }
    }
}
