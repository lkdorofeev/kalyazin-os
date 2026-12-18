/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Store a verified sparse delta, never overwrite the supplied base maps.
 * A realm's sequence number lets the last committed transition win without
 * a second pointer file. Save format is little endian on the Smartbook. */
#include "stream_entities.h"
#include "world_info.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

enum { LEGACY=0x334c434d, PREVIOUS=0x344c434d, VERSION=0x354c434d, MAX_TAIL=2048*1024 };
static int recognized(uint32_t v){return v==LEGACY||v==PREVIOUS||v==VERSION;}
typedef struct {
    uint32_t magic,catalog,rev,count,checksum;
    uint32_t base,map,seed,region,creative,ticks,clock,rng,food,day;
    Player p;
    Vec spawn;
    Stack bag[BAG],armor[4],grid[9],held;
    Mob mobs[MAX_MOBS];
    Drop drops[MAX_DROPS];
    Store stores[MAX_STORES];
    Growth growth[MAX_GROW];
    Progress extra;
    Device devices[MAX_DEVICES];
    Flying flying[MAX_FLYING];
    uint16_t temper[MAX_MOBS];
    int8_t fuse[MAX_MOBS];
    Condition condition[MAX_MOBS];
} State;
/* MCL3 had six-byte stacks. Widen them before validation so container,
 * drop, cursor and grid items are read from their original offsets. */
typedef struct {Kind kind;uint16_t n,wear;} OldStack;
typedef struct {Vec at;OldStack stack;int age;} OldDrop;
typedef struct {int pos;OldStack cells[27];uint16_t heat,progress,recipe;} OldStore;
typedef struct {
    uint32_t magic,catalog,rev,count,checksum;
    uint32_t base,map,seed,region,creative,ticks,clock,rng,food,day;
    Player p;
    Vec spawn;
    OldStack bag[BAG],armor[4],grid[9],held;
    Mob mobs[MAX_MOBS];
    OldDrop drops[MAX_DROPS];
    OldStore stores[MAX_STORES];
    Growth growth[MAX_GROW];
} OldState;
_Static_assert(offsetof(OldState,bag)==offsetof(State,bag),"unchanged world identifiers");
_Static_assert(sizeof(OldStore)==172&&sizeof(OldDrop)==24,"MCL3 layout");
static void upgrade_stack(Stack *to,const OldStack *from,int n){
    for(int j=0;j<n;j++)to[j]=(Stack){.kind=from[j].kind,.n=from[j].n,.wear=from[j].wear};
}
static State *upgrade_state(const OldState *src){
    State *s=calloc(1,sizeof *s);
    if(!s)return NULL;
    memcpy(s,src,offsetof(OldState,bag));
    upgrade_stack(s->bag,src->bag,BAG);upgrade_stack(s->armor,src->armor,4);
    upgrade_stack(s->grid,src->grid,9);upgrade_stack(&s->held,&src->held,1);
    memcpy(s->mobs,src->mobs,sizeof s->mobs);
    memcpy(s->growth,src->growth,sizeof s->growth);
    for(int i=0;i<MAX_DROPS;i++){
        s->drops[i].at=src->drops[i].at;s->drops[i].age=src->drops[i].age;
        upgrade_stack(&s->drops[i].stack,&src->drops[i].stack,1);
    }
    for(int i=0;i<MAX_STORES;i++){
        Store *p=s->stores+i;const OldStore *c=src->stores+i;
        if(c->recipe>=ITEMS){free(s);return NULL;}
        p->pos=c->pos;p->heat=c->heat;p->progress=c->progress;p->recipe=c->recipe;
        upgrade_stack(p->cells,c->cells,27);
    }
    return s;
}
static size_t header_bytes(const State *s){return s->magic==LEGACY?sizeof(OldState):sizeof(State);}
typedef struct {uint32_t pos;Kind k;uint16_t unused;} Edit;
/* MCL5 retains the complete MCL4 layout followed by its sorted block
 * deltas and optional, checksummed records. Unsupported or duplicate
 * records fail before any resident world changes. No cargo records are
 * written for players who have never owned freight vehicles. */
typedef struct {uint32_t tag,bytes;} Section;
typedef struct {const Store *cargo[MAX_RIDES];const Stack *thrown;const Vitals *vitals;const Animal *animals;const Trail *trail;
    const Chart *cards[MAX_CHARTS];unsigned card_bytes[MAX_CHARTS];const Waypoint *links,*anchor;
    const Volume *books[LIBRARY_SIZE];
    const Plaque *labels[SIGN_COUNT];
    const Store *ender,*sealed[SEALED_LIMIT];
    const Silk *silk;unsigned silk_count;
    const Trials *trials;
    const Household *folk;unsigned households;
    const Sleeping *asleep;unsigned sleepers;
    const Stashed *stored;unsigned stacks;
    const Merchant *market;unsigned markets;
    const TagName *names;unsigned name_count;
    const uint8_t *named;
} Sections;
enum { FREIGHT=0x1000,THROWN=0x1100,VITALS=0x1101,PETS=0x1102,TRAIL=0x1103,STONES=0x1104,CARDS=0x1200, ENDER_PACK=0x1300, PORTABLE=0x1301,ANCHOR_POINT=0x1400,VOLUMES=0x1410,LABELS=0x1500,CLOTH=0x1700,CHAMBERS=0x1800,
    RESIDENTS=0x1900,FAR_MOBS=0x1901,FAR_ITEMS=0x1902,MERCHANTS=0x1903,TAG_BOOK=0x1904,NAMED_MOBS=0x1905 };
static size_t emit(uint8_t *out,size_t bytes,uint32_t id,const void *payload,size_t n){
    Section tag={id,n};
    if(out){
        memcpy(out+bytes,&tag,sizeof tag);
        memcpy(out+bytes+sizeof tag,payload,n);
    }
    return bytes+sizeof tag+n;
}
static size_t emit_sections(const Game *g,uint8_t *out){
    size_t bytes=0;
    for(int j=0;j<MAX_RIDES;j++){
        const Store *c=g->cargo+j;
        if(!g->extra.rides[j].kind||!memcmp(c,&(Store){0},sizeof *c))continue;
        bytes=emit(out,bytes,FREIGHT+j,c,sizeof *c);
    }
    if(memcmp(g->animal,(Animal[MAX_MOBS]){{0}},sizeof g->animal))
        bytes=emit(out,bytes,PETS,g->animal,sizeof g->animal);
    Household people[MAX_CITIZENS];
    unsigned n=resident_claims(g,people);
    if(n)bytes=emit(out,bytes,RESIDENTS,people,n*sizeof *people);
    const Land *l=g->world->land;
    if(g->world->markets)bytes=emit(out,bytes,MERCHANTS,g->world->market,g->world->markets*sizeof(Merchant));
    if(l&&l->sleepers)bytes=emit(out,bytes,FAR_MOBS,l->asleep,l->sleepers*sizeof(Sleeping));
    if(l&&l->stacks)bytes=emit(out,bytes,FAR_ITEMS,l->stored,l->stacks*sizeof(Stashed));
    const TravelItems *c=&g->world->personal;
    if(c->name_count){
        bytes=emit(out,bytes,TAG_BOOK,c->names,sizeof(TagName)*c->name_count);
        uint8_t named[(MAX_MOBS+3)&~3]={0};int any=0;
        for(int i=0;i<MAX_MOBS;i++)if(g->mobs[i].type&&g->named[i]){
            named[i]=g->named[i];any=1;
        }
        if(any)bytes=emit(out,bytes,NAMED_MOBS,named,sizeof named);
    }
    for(int i=0;i<LIBRARY_SIZE;i++)if(c->volumes[i]){
        Volume *v=c->volumes[i];
        bytes=emit(out,bytes,VOLUMES+i,v,book_bytes(v->len));
    }
    for(int i=0;i<SIGN_COUNT;i++)if(c->signs[i])bytes=emit(out,bytes,LABELS+i,c->signs[i],sizeof(Plaque));
    if(c->fabric.n)bytes=emit(out,bytes,CLOTH,c->fabric.v,c->fabric.n*sizeof(Silk));
    if(c->anchor.active)bytes=emit(out,bytes,ANCHOR_POINT,&c->anchor,sizeof(Waypoint));
    if(memcmp(c->link,(Waypoint[MAX_STONES]){{0}},sizeof c->link))
        bytes=emit(out,bytes,STONES,c->link,sizeof c->link);
    for(int j=0;j<MAX_CHARTS;j++)if(c->card[j])
        bytes=emit(out,bytes,CARDS+j,c->card[j],chart_bytes(c->card[j]));
    if(memcmp(&c->ender,&(Store){0},sizeof(Store)))bytes=emit(out,bytes,ENDER_PACK,&c->ender,sizeof(Store));
    for(int i=0;i<SEALED_LIMIT;i++)if(c->sealed[i])bytes=emit(out,bytes,PORTABLE+i,c->sealed[i],sizeof(Store));
    if(g->trials.count||g->trials.vault.n||g->trials.omen)
        bytes=emit(out,bytes,CHAMBERS,&g->trials,sizeof g->trials);
    if(g->trail.grave.active||g->trail.boost||g->trail.delay)
        bytes=emit(out,bytes,TRAIL,&g->trail,sizeof g->trail);
    if(g->thrown.kind)bytes=emit(out,bytes,THROWN,&g->thrown,sizeof g->thrown);
    if(memcmp(&g->vitals,&(Vitals){0},sizeof g->vitals))
        bytes=emit(out,bytes,VITALS,&g->vitals,sizeof g->vitals);
    return bytes;
}
/* Waypoints travel between dimensions. A high Overworld lodestone
 * must survive a Nether save even when that realm is shorter. */
static int mark_height(const Level *w,const Waypoint *p){
    return wide_land(w)&&p->realm==OVERWORLD?LAND_TALL:MAX_WORLD;
}
static int plausible(const Level *w,const Waypoint *p){
    int bound=absolute_bound(w);
    return p->active<=1&&p->realm<REGIONS&&
        p->x>=-bound&&p->x<=bound&&p->z>=-bound&&p->z<=bound;
}
/* Read the old fixed-size prefix first. Do not examine any pin beyond
 * the verified section. A sheet may hold vertically stacked banners. */
static int chart_ok(const Level *w,const Chart *p,size_t bytes){
    if(bytes<CHART_BASE||bytes>sizeof *p||(bytes-CHART_BASE)%sizeof(MapPin)||
       !p->corner.active||(unsigned)p->corner.y>CHART_VILLAGE+CHART_LOCK+CHART_MAX_SCALE||
       chart_scale(p)>CHART_MAX_SCALE||!plausible(w,&p->corner))return 0;
    if(chart_village(p)){
        if(!wide_land(w)||p->corner.realm!=OVERWORLD||chart_scale(p)<3||
           abs(p->corner.x+64)>WORLD_EDGE-40||abs(p->corner.z+64)>WORLD_EDGE-40||
           ((p->corner.x|p->corner.z)&15))return 0;
        if(w->region==OVERWORLD){
            int dx,dz;
            settlement(w->seed,p->corner.x+64,p->corner.z+64,&dx,&dz);
            if(dx||dz)return 0;
        }
    }
    int radius=64<<chart_scale(p);
    unsigned n=(bytes-CHART_BASE)/sizeof(MapPin);
    for(unsigned i=0;i<n;i++){
        const MapPin *pin=p->pins+i;
        if(!pin->dye||pin->dye>16||pin->pad||pin->y>=mark_height(w,&p->corner)||
           pin->x < -radius||pin->x>=radius||pin->z < -radius||pin->z>=radius)return 0;
        for(unsigned j=0;j<i;j++){
            const MapPin *q=p->pins+j;
            if(q->x==pin->x&&q->z==pin->z&&q->y==pin->y)return 0;
        }
    }
    return 1;
}
static int book_ok(const Volume *v,uint32_t size){
    if(size<sizeof *v||v->len>MAX_PAGES_TEXT||size!=book_bytes(v->len)||v->signed_text>1||
       !memchr(v->author,0,sizeof v->author)||!memchr(v->title,0,sizeof v->title)||
       (v->signed_text&&(!v->title[0]||!v->author[0]))||v->text[v->len])return 0;
    for(const char *p=v->title;*p;p++)if(*p<32||*p>126)return 0;
    for(const char *p=v->author;*p;p++)if(*p<32||*p>126)return 0;
    for(int i=0;i<v->len;i++)if(v->text[i]!='\n'&&(v->text[i]<32||v->text[i]>126))return 0;
    return 1;
}
static int tag_refs(const Stack *a,int count,unsigned names){
    for(int i=0;i<count;i++)if(a[i].style>names&&carries_name(a[i].kind))return 0;
    return 1;
}
/* The dictionary is optional, and records may arrive in any order. Check
 * every reference after the last section, before accepting the save. */
static int tag_library(const State *s,const Sections *sections){
    const unsigned n=sections->name_count;
    if(!tag_refs(s->bag,BAG,n)||!tag_refs(s->grid,9,n)||
       !tag_refs(&s->held,1,n)||!tag_refs(&s->extra.pack.offhand,1,n))return 0;
    for(int i=0;i<MAX_DROPS;i++)if(!tag_refs(&s->drops[i].stack,1,n))return 0;
    for(unsigned i=0;i<sections->stacks;i++)if(!tag_refs(&sections->stored[i].item.stack,1,n))return 0;
    for(int i=0;i<MAX_STORES;i++)if(s->stores[i].pos&&!tag_refs(s->stores[i].cells,27,n))return 0;
    for(int i=0;i<MAX_RIDES;i++)if(sections->cargo[i]&&!tag_refs(sections->cargo[i]->cells,27,n))return 0;
    if(sections->ender&&!tag_refs(sections->ender->cells,27,n))return 0;
    for(int i=0;i<SEALED_LIMIT;i++)if(sections->sealed[i]&&!tag_refs(sections->sealed[i]->cells,27,n))return 0;
    return 1;
}
static int parse_sections(const Level *w,const State *s,size_t n,Sections *extra){
    size_t base=header_bytes(s)+s->count*sizeof(Edit);
    if(base>n||n-base>MAX_TAIL)return 0;
    if(s->magic!=VERSION)return base==n;
    const uint8_t *ptr=(const uint8_t*)s;
    while(base<n){
        if(n-base<sizeof(Section))return 0;
        Section tag;memcpy(&tag,ptr+base,sizeof tag);base+=sizeof tag;
        if(n-base<tag.bytes||(tag.bytes&3))return 0;
        if(tag.tag>=FREIGHT&&tag.tag<FREIGHT+MAX_RIDES){
            int j=tag.tag-FREIGHT;
            if(extra->cargo[j]||tag.bytes!=sizeof(Store))return 0;
            const Store *c=(const Store*)(ptr+base);
            Kind k=s->extra.rides[j].kind;int slots=cargo_slots(k);
            if(!k||c->pos||c->recipe_word||c->progress||c->heat>32000)return 0;
            for(int t=0;t<27;t++)if(!valid_stack(c->cells[t])||(t>=slots&&c->cells[t].kind))return 0;
            extra->cargo[j]=c;
        }else if(tag.tag==RESIDENTS){
            if(!tag.bytes||extra->folk||tag.bytes%sizeof(Household)||tag.bytes>MAX_CITIZENS*sizeof(Household))return 0;
            extra->folk=(const Household*)(ptr+base);extra->households=tag.bytes/sizeof(Household);
            uint8_t claimed[MAX_MOBS]={0};
            for(unsigned i=0;i<extra->households;i++){
                const Household *h=extra->folk+i;
                if(!valid_house(w,h)||s->mobs[h->owner-1].type!=VILLAGER||claimed[h->owner-1]++)return 0;
            }
        }else if(tag.tag==MERCHANTS){
            if(!tag.bytes||extra->market||tag.bytes%sizeof(Merchant)||
               tag.bytes>(MAX_MOBS+MAX_SLEEPING)*sizeof(Merchant))return 0;
            extra->market=(const Merchant*)(ptr+base);extra->markets=tag.bytes/sizeof(Merchant);
        }else if(tag.tag==FAR_MOBS){
            if(!tag.bytes||extra->asleep||!w->land||s->map!=MAP_FRONTIER||(s->region&&!wide_land(w))||
               tag.bytes%sizeof(Sleeping)||tag.bytes>MAX_SLEEPING*sizeof(Sleeping))return 0;
            extra->asleep=(const Sleeping*)(ptr+base);extra->sleepers=tag.bytes/sizeof(Sleeping);
        }else if(tag.tag==FAR_ITEMS){
            if(!tag.bytes||extra->stored||!w->land||s->map!=MAP_FRONTIER||(s->region&&!wide_land(w))||
               tag.bytes%sizeof(Stashed)||tag.bytes>MAX_STASHED*sizeof(Stashed))return 0;
            extra->stored=(const Stashed*)(ptr+base);extra->stacks=tag.bytes/sizeof(Stashed);
            for(unsigned i=0;i<extra->stacks;i++)if(!valid_stash(w,extra->stored+i))return 0;
        }else if(tag.tag==CLOTH){
            if(!tag.bytes||tag.bytes%sizeof(Silk)||tag.bytes>sizeof(Silk)*SILK_LIMIT||extra->silk)return 0;
            extra->silk=(const Silk*)(ptr+base);extra->silk_count=tag.bytes/sizeof(Silk);
            for(unsigned i=0;i<extra->silk_count;i++)if(!silk_valid(extra->silk+i))return 0;
        }else if(tag.tag==TAG_BOOK){
            if(extra->names||!tag.bytes||tag.bytes%sizeof(TagName)||tag.bytes>TAG_NAMES*sizeof(TagName))return 0;
            extra->name_count=tag.bytes/sizeof(TagName);extra->names=(const TagName*)(ptr+base);
            for(unsigned i=0;i<extra->name_count;i++){
                const char *name=extra->names[i].text;
                if(!*name||name[TAG_CHARS]||name[0]==' ')return 0;
                unsigned j=0;
                for(;name[j];j++)if(name[j]<' '||name[j]>'~')return 0;
                if(name[j-1]==' ')return 0;
                for(;j<=TAG_CHARS;j++)if(name[j])return 0;
            }
        }else if(tag.tag==NAMED_MOBS){
            if(extra->named||tag.bytes!=((MAX_MOBS+3)&~3))return 0;
            extra->named=ptr+base;
        }else if(tag.tag==PETS){
            if(extra->animals||tag.bytes!=MAX_MOBS*sizeof(Animal))return 0;
            const Animal *set=(const Animal*)(ptr+base);
            for(int j=0;j<MAX_MOBS;j++)
                if((set[j].flags&~(PET|STAY|PERSIST|LEASHED))||set[j].fleece>16||
                   (set[j].barding&&!horse_defense(set[j].barding)))return 0;
            extra->animals=set;
        }else if(tag.tag>=VOLUMES&&tag.tag<VOLUMES+LIBRARY_SIZE){
            int i=tag.tag-VOLUMES;
            const Volume *v=(const Volume*)(ptr+base);
            if(extra->books[i]||!book_ok(v,tag.bytes))return 0;
            extra->books[i]=v;
        }else if(tag.tag>=LABELS&&tag.tag<LABELS+SIGN_COUNT){
            int i=tag.tag-LABELS;const Plaque *p=(const Plaque*)(ptr+base);
            if(extra->labels[i]||tag.bytes!=sizeof *p||p->wax>1)return 0;
            for(int j=0;j<2;j++){
                const Lettering *side=p->side+j;
                if(side->glow>1||side->tint>15)return 0;
                for(int l=0;l<SIGN_LINES;l++){
                    const char *row=side->line[l];
                    if(row[SIGN_CHARS])return 0;
                    for(int a=0;row[a];a++)if(row[a]<32||row[a]>126)return 0;
                }
            }
            extra->labels[i]=p;
        }else if(tag.tag==ANCHOR_POINT){
            const Waypoint *p=(const Waypoint*)(ptr+base);
            if(extra->anchor||tag.bytes!=sizeof *p||!plausible(w,p)||!p->active||p->realm!=NETHER||
               (!wide_land(w)&&((unsigned)p->x>=MAX_WORLD||(unsigned)p->z>=MAX_WORLD))||
               (unsigned)p->y>=MAX_WORLD)return 0;
            extra->anchor=p;
        }else if(tag.tag==STONES){
            const Waypoint *links=(const Waypoint*)(ptr+base);
            if(extra->links||tag.bytes!=MAX_STONES*sizeof *links)return 0;
            for(int j=0;j<MAX_STONES;j++){
                const Waypoint *p=links+j;
                if(!plausible(w,p)||(p->active&&(unsigned)p->y>=(unsigned)mark_height(w,p)))return 0;
            }
            extra->links=links;
        }else if(tag.tag>=CARDS&&tag.tag<CARDS+MAX_CHARTS){
            int j=tag.tag-CARDS;
            const Chart *card=(const Chart*)(ptr+base);
            if(extra->cards[j]||!chart_ok(w,card,tag.bytes))return 0;
            extra->card_bytes[j]=tag.bytes;
            extra->cards[j]=card;
        }else if(tag.tag>=ENDER_PACK&&tag.tag<PORTABLE+SEALED_LIMIT){
            int ender=tag.tag==ENDER_PACK;
            const Store **to=ender?&extra->ender:extra->sealed+(tag.tag-PORTABLE);
            const Store *shelf=(const Store*)(ptr+base);
            if(*to||tag.bytes!=sizeof(Store)||shelf->pos||shelf->heat||shelf->progress||shelf->recipe_word)return 0;
            for(int j=0;j<27;j++)if(!valid_stack(shelf->cells[j])||(!ender&&crate_base[shelf->cells[j].kind]))return 0;
            *to=shelf;
        }else if(tag.tag==CHAMBERS){
            const Trials *t=(const Trials*)(ptr+base);
            if(extra->trials||tag.bytes!=sizeof *t||!trial_valid_for(t,s->mobs,absolute_bound(w)))return 0;
            extra->trials=t;
        }else if(tag.tag==TRAIL){
            const Trail *t=(const Trail*)(ptr+base);
            if(extra->trail||tag.bytes!=sizeof *t||t->boost>120||t->delay>20||
               !plausible(w,&t->grave)||t->grave.y< -(wide_land(w)?VOID_LIMIT:8)||t->grave.y>mark_height(w,&t->grave)+12)return 0;
            extra->trail=t;
        }else if(tag.tag==THROWN){
            const Stack *p=(const Stack*)(ptr+base);
            if(extra->thrown||tag.bytes!=sizeof *p||!valid_stack(*p)||base_kind(p->kind)!=TRIDENT||p->n!=1)return 0;
            int found=0;
            for(int i=0;i<MAX_FLYING;i++)if(s->flying[i].state==FL_TRIDENT&&s->flying[i].life)found++;
            if(found!=1)return 0;
            extra->thrown=p;
        }else if(tag.tag==VITALS){
            const Vitals *v=(const Vitals*)(ptr+base);
            if(extra->vitals||tag.bytes!=sizeof *v||v->absorption>20||v->jet>80||
               v->meal_timer>=80||v->no_air>=20||
               v->jet_yaw>=4096||v->impulse<0||v->impulse>UNIT(48)||
               v->vertical< -UNIT(32)||v->vertical>UNIT(32))return 0;
            extra->vitals=v;
        }else return 0;
        base+=tag.bytes;
    }
    if(!tag_library(s,extra))return 0;
    if(extra->named)for(int i=0;i<MAX_MOBS;i++){
        unsigned id=extra->named[i];
        if(id&&(id>extra->name_count||!s->mobs[i].type))return 0;
    }
    unsigned living[TRIAL_LIMIT]={0};
    if(extra->trials)for(unsigned k=0;k<MAX_MOBS;k++){
        unsigned r=extra->trials->owner[k];
        if(r&&s->mobs[k].type)living[r-1]++;
    }
    for(unsigned i=0;i<extra->sleepers;i++){
        const Sleeping *v=extra->asleep+i;
        if(v->name>extra->name_count||!valid_sleep(w,v,extra->trials)||(v->trial&&++living[v->trial-1]>MAX_MOBS))return 0;
    }
    for(unsigned i=0;i<extra->markets;i++){
        const Merchant *m=extra->market+i;
        unsigned k=m->owner;
        if(k>=MAX_MOBS+extra->sleepers||(i&&m[-1].owner>=k))return 0;
        const Mob *person=k<MAX_MOBS?s->mobs+k:&extra->asleep[k-MAX_MOBS].m;
        if(!valid_market(m,person->type))return 0;
        if(k>=MAX_MOBS){
            const Household *h=&extra->asleep[k-MAX_MOBS].house;
            if(h->owner&&h->job!=m->job)return 0;
        }else for(unsigned j=0;j<extra->households;j++){
            const Household *h=extra->folk+j;
            if(h->owner==k+1&&h->job!=m->job)return 0;
        }
    }
    return 1;
}
static uint32_t checksum(State *s,size_t size){
    uint32_t a=crc32_data(s,offsetof(State,checksum));
    size_t start=offsetof(State,base);
    return dice(a)^crc32_data((const char*)s+start,size-start);
}
static int usable_pos(const Level *w,Vec v){
    return v.x>=0&&v.z>=0&&v.y>=-UNIT(4)&&v.x<=UNIT(MAX_WORLD)&&
        v.z<=UNIT(MAX_WORLD)&&v.y<=UNIT(local_ceiling(w)+12);
}
static int usable_player(const Level *w,const Player *p){
    Vec v=p->at;
    /* Leave spawns, movers, drops and all old worlds at their old bounds. */
    if(v.y<0&&wide_land(w)&&!p->ground&&v.y>=EYE-UNIT(VOID_LIMIT))v.y=0;
    return usable_pos(w,v);
}
static int validate(const Game *g,const State *s,const Edit *e){
    const Player *p=&s->p;
    const Level *w=g->world;
    if(w->land&&(s->magic==LEGACY||s->count))return 0;
    if(s->magic!=LEGACY){
        const Progress *a=&s->extra;
        const int origin[]={a->ox,a->oz,a->home_x,a->home_z};
        int edge=wide_land(w)?WORLD_PAD:16000000;
        for(int j=0;j<4;j++)if(origin[j]<-edge||origin[j]>edge||
           (origin[j]&15)||(!w->land&&origin[j]))return 0;
        if(wide_land(w)){
            for(int j=0;j<4;j++)if(origin[j]>WORLD_EDGE-8*LAND_WIDTH)return 0;
            if((unsigned)(a->ox+(p->at.x>>16)+WORLD_EDGE)>=2u*WORLD_EDGE||
               (unsigned)(a->oz+(p->at.z>>16)+WORLD_EDGE)>=2u*WORLD_EDGE)return 0;
        }
        if(!valid_stack(a->pack.offhand)||a->pack.sat10>9||a->dragon.hp>200||a->dragon.crystals>=1u<<SPIRES)return 0;
        const Dragon *boss=&a->dragon;
        if(boss->phase>D_CLEAR||boss->yaw>=4096||boss->beam>SPIRES||boss->summon>15||
            !usable_pos(w,boss->pos)||!usable_pos(w,boss->target)||(boss->phase&&s->region!=END)||
            ((boss->phase==D_DYING||boss->phase==D_CLEAR)&&boss->hp))return 0;
        if(a->riding>MAX_RIDES||(a->riding&&!a->rides[a->riding-1].kind))return 0;
        for(int j=0;j<MAX_RIDES;j++){
            const Ride *r=a->rides+j;if(!r->kind)continue;
            if((!is_cart(r->kind)&&!is_boat(r->kind)&&r->kind!=SADDLE)||
               (r->kind==SADDLE&&(!r->pad||r->pad>MAX_MOBS))||
               !usable_pos(w,r->at)||r->yaw>=4096||r->speed< -ONE||r->speed>ONE||
               r->origin_x< -edge||r->origin_x>edge||r->origin_z< -edge||r->origin_z>edge||
               (wide_land(w)&&((r->origin_x|r->origin_z)&15))||
               r->dx< -1||r->dx>1||r->dz< -1||r->dz>1)return 0;
        }
        for(int j=0;j<MAX_FLYING;j++){
            const Flying *f=s->flying+j;if(!f->life)continue;
            if(f->state==FL_SKULL&&(f->kind!=WITHER_HEAD||f->pad>1||!f->owner||f->owner>MAX_MOBS))return 0;
            if(f->state==FL_LIFT&&(f->kind||f->value!=4||!f->owner||f->owner>MAX_MOBS||f->life>125))return 0;
            if(f->life>2000||!f->state||f->state>FL_LIFT||
               (f->state!=FL_XP&&f->kind>=ITEMS)||(f->owner>MAX_MOBS+2&&(f->owner<128||f->owner>=128+MAX_MOBS)))return 0;
            if(f->state==FL_TOSS&&!throwable(f->kind))return 0;
            if((f->state==FL_POTION||f->state==FL_MIST)&&(!potion(f->kind).id||f->pad>2))return 0;
            const Fx values[]={f->vel.x,f->vel.y,f->vel.z,f->at.x,f->at.y,f->at.z};
            for(int i=0;i<6;i++){
                int n=i<3?UNIT(10):UNIT((i==4?local_ceiling(w):MAX_WORLD)+32);
                if(values[i]<-n||values[i]>n)return 0;
            }
        }
        for(int j=-1;j<MAX_MOBS;j++){
            if(j>=0&&(s->fuse[j]<0||s->fuse[j]>=30||(s->condition[j].mask>>EF_COUNT)))return 0;
            const Status *list=j<0?a->pack.effect:s->condition[j].status;
            for(int i=0;i<EF_COUNT;i++)
                if(list[i].rank>8||!!list[i].time!=!!list[i].rank)return 0;
        }
        for(int j=0;j<MAX_DEVICES;j++){
            const Device *d=s->devices+j;
            if((unsigned)d->pos>(unsigned)w->count||d->face>5||d->signal>15)return 0;
        }
    }
    if(s->base!=w->base_crc||s->region!=(unsigned)g->region||s->map!=(unsigned)g->world_id||
       s->creative!=(unsigned)g->creative||s->seed!=g->seed||s->clock>=24000||s->day>1||
       (unsigned)p->slot>=9||!usable_player(w,p)||!usable_pos(w,s->spawn)||s->food>1000000||
       (unsigned)p->yaw>=4096||p->pitch>1024||p->pitch< -1024||(unsigned)p->hp>20||
       (unsigned)p->hunger>20||(unsigned)p->saturation>20||(unsigned)p->air>300||
       p->vel<PLAYER_MIN_VY||p->vel>PLAYER_MAX_VY||(unsigned)p->fall>UNIT(1024)||
       (unsigned)p->distance>UNIT(5)||(unsigned)p->xp>1000000000||
       (unsigned)p->ground>1||(unsigned)p->fly>s->creative||(unsigned)p->recovery>500)return 0;
    for(int i=0;i<BAG;i++)if(!valid_stack(s->bag[i]))return 0;
    for(int i=0;i<4;i++)if(!valid_stack(s->armor[i])||
        (s->armor[i].kind&&item[s->armor[i].kind].slot!=i+1))return 0;
    for(int i=0;i<9;i++)if(!valid_stack(s->grid[i]))return 0;
    if(!valid_stack(s->held))return 0;
    for(int i=0;i<MAX_MOBS;i++){
        const Mob *m=s->mobs+i;
        if(!m->type)continue;
        if(m->type==BEAST_WITHER&&(wither_health(m)>WITHER_HP||m->timer>WITHER_TICKS))return 0;
        if(m->type==FRIEND||m->type>=MOB_TYPES||!m->hp||m->yaw>=4096||!usable_pos(w,m->at)||
           m->vx< -ONE||m->vx>ONE||m->vy< -ONE||m->vy>ONE||m->vz< -ONE||m->vz>ONE)return 0;
    }
    for(int i=0;i<MAX_DROPS;i++){
        const Drop *d=s->drops+i;
        if(!valid_stack(d->stack)||!usable_pos(w,d->at)||(unsigned)d->age>10000)return 0;
    }
    for(int i=0;i<MAX_STORES;i++){
        const Store *c=s->stores+i;
        if((unsigned)c->pos>(unsigned)w->count||c->recipe>=ITEMS||c->progress>=200||
           (c->has_xp&&(!c->pos||!c->xp_twentieths||c->xp_twentieths>MAX_FURNACE_CREDIT)))return 0;
        for(int j=0;j<27;j++)if(!valid_stack(c->cells[j]))return 0;
    }
    for(int i=0;i<MAX_GROW;i++)if((unsigned)s->growth[i].pos>(unsigned)w->count)return 0;
    for(unsigned i=0;i<s->count;i++)
        if(e[i].pos>=(unsigned)w->count||(i&&e[i].pos<=e[i-1].pos)||
           !legal_shape(e[i].k))return 0;
    return 1;
}
int atomic_file(const char *path,const void *ptr,size_t n){
    char tmp[PATH_MAX],dir[PATH_MAX];
    if(snprintf(tmp,sizeof tmp,"%s.tmp.XXXXXX",path)>=(int)sizeof tmp)return -1;
    int fd=mkstemp(tmp);
    if(fd<0)return -1;
    size_t off=0;
    while(off<n){
        ssize_t got=write(fd,(const char*)ptr+off,n-off);
        if(got<0&&errno==EINTR)continue;
        if(got<=0)break;
        off+=got;
    }
    int bad=off!=n||fsync(fd)<0;
    if(close(fd)<0||bad||rename(tmp,path)){unlink(tmp);return -1;}
    snprintf(dir,sizeof dir,"%s",path);
    char *s=strrchr(dir,'/');
    if(s)*s=0;
    fd=open(s?dir:".",O_DIRECTORY|O_CLOEXEC|O_RDONLY);
    if(fd>=0){int r=fsync(fd);close(fd);return r;}
    return -1;
}
int save_game(Game *g,const char *path){
    if(!g->world_ready||!g->save_ok||net_online()||!path||!*path)return -1;
    Level *w=g->world;
    size_t bytes=w->land?0:(w->count+7)>>3;
    unsigned count=0;
    for(size_t i=0;i<bytes;i++){
        unsigned bits=w->changed[i];while(bits){count++;bits&=bits-1;}
    }
    size_t size=sizeof(State)+sizeof(Edit)*count+emit_sections(g,NULL);
    State *s=calloc(1,size);
    if(!s)return -1;
    s->magic=VERSION;s->catalog=CATALOG_ID;s->base=w->base_crc;s->count=count;s->map=g->world_id;
    s->seed=g->seed;s->region=g->region;s->creative=g->creative;s->ticks=g->ticks;s->clock=g->clock;
    s->rng=g->rng;s->food=g->food_tick;s->p=g->player;s->spawn=g->spawn[g->region];s->day=g->day_mode;
    s->rev=g->revision+1;
#define SAVE(field) memcpy(s->field,g->field,sizeof s->field)
    SAVE(temper);SAVE(fuse);SAVE(condition);
    SAVE(bag);SAVE(armor);SAVE(grid);s->held=g->held;SAVE(mobs);SAVE(drops);
#undef SAVE
    for(int i=0;i<MAX_FLYING;i++)if(g->flying[i].life&&g->flying[i].state!=FL_SPARK)
        s->flying[i]=g->flying[i];
    s->extra=g->extra;
    if(!w->land){
        memcpy(s->stores,w->stores,sizeof s->stores);memcpy(s->growth,w->growth,sizeof s->growth);
        memcpy(s->devices,w->devices,sizeof s->devices);
    }
    Edit *e=(Edit*)(s+1);
    for(size_t i=0;i<bytes;i++){
        unsigned bits=w->changed[i];
        while(bits){
            unsigned idx=i*8+__builtin_ctz(bits);
            *e++=(Edit){idx,packed_node(w,idx),0};bits&=bits-1;
        }
    }
    int status=-1;
    emit_sections(g,(uint8_t*)e);
    Sections sections={0};
    if(validate(g,s,(const Edit*)(s+1))&&parse_sections(w,s,size,&sections)){
        s->checksum=checksum(s,size);
        if(!frontier_store(g))status=atomic_file(path,s,size);
        if(!status){g->auto_save=w->edited=0;g->revision=s->rev;}
    }else fprintf(stderr,"Save validation failed\n");
    free(s);return status;
}
int load_game(Game *g,const char *path){
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return errno==ENOENT?1:-1;
    /* Streamed terrain stores edits in the column files, never here. */
    size_t edits=g->world->land?0:(size_t)g->world->count*sizeof(Edit);
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<(off_t)sizeof(OldState)||
       st.st_size>(off_t)(sizeof(State)+MAX_TAIL+edits)){close(fd);return -1;}
    size_t n=st.st_size;
    State *s=mmap(NULL,n,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
    if(s==MAP_FAILED)return -1;
    int status=-1;
    Level *w=g->world;
    State *raw=s,*converted=NULL;
    TravelItems restored={0};Orient turns={0};
    Sleeping *asleep=NULL;Stashed *stored=NULL;Merchant *market=NULL;
    Sections sections={0};
    if(!recognized(s->magic)||s->catalog!=CATALOG_ID||s->count>(unsigned)w->count||
       checksum(s,n)!=s->checksum||!parse_sections(w,s,n,&sections))goto end;
    const Edit *e=(const Edit*)((const uint8_t*)s+header_bytes(s));
    if(s->magic==LEGACY){
        s=converted=upgrade_state((const OldState*)raw);
        if(!s)goto end;
    }
    if(!validate(g,s,e))goto end;
    if(sections.name_count){
        size_t size=sections.name_count*sizeof(TagName);
        restored.names=malloc(size);
        if(!restored.names)goto end;
        memcpy(restored.names,sections.names,size);restored.name_count=sections.name_count;
    }
    if(sections.markets){
        market=malloc(sections.markets*sizeof *market);if(!market)goto end;
        memcpy(market,sections.market,sections.markets*sizeof *market);
    }
    if(sections.sleepers){
        asleep=malloc(sections.sleepers*sizeof *asleep);if(!asleep)goto end;
        memcpy(asleep,sections.asleep,sections.sleepers*sizeof *asleep);
    }
    if(sections.stacks){
        stored=malloc(sections.stacks*sizeof *stored);if(!stored)goto end;
        memcpy(stored,sections.stored,sections.stacks*sizeof *stored);
    }
    for(int i=0;i<LIBRARY_SIZE;i++)if(sections.books[i]){
        unsigned size=book_bytes(sections.books[i]->len);
        Volume *v=malloc(size);if(!v)goto end;
        memcpy(v,sections.books[i],size);restored.volumes[i]=v;
    }
    for(int i=0;i<SIGN_COUNT;i++)if(sections.labels[i]){
        Plaque *p=malloc(sizeof *p);if(!p)goto end;
        *p=*sections.labels[i];restored.signs[i]=p;
    }
    if(sections.silk_count){
        restored.fabric.v=malloc(sizeof(Silk)*sections.silk_count);if(!restored.fabric.v)goto end;
        restored.fabric.n=restored.fabric.cap=sections.silk_count;
        memcpy(restored.fabric.v,sections.silk,sizeof(Silk)*sections.silk_count);
    }
    if(sections.anchor)restored.anchor=*sections.anchor;
    if(sections.links)memcpy(restored.link,sections.links,sizeof restored.link);
    for(int j=0;j<MAX_CHARTS;j++)if(sections.cards[j]){
        restored.card[j]=calloc(1,sizeof(Chart));if(!restored.card[j])goto end;
        memcpy(restored.card[j],sections.cards[j],sections.card_bytes[j]);
    }
    if(sections.ender)restored.ender=*sections.ender;
    for(int j=0;j<SEALED_LIMIT;j++)if(sections.sealed[j]){
        restored.sealed[j]=malloc(sizeof(Store));if(!restored.sealed[j])goto end;
        *restored.sealed[j]=*sections.sealed[j];
    }
    /* Two sorted streams. Player edits override even a nonzero generated
       rotation, including changes back to the default facing or to air. */
    if(!w->land){
        const Orient *base=&w->orient;unsigned next=0;
        for(unsigned i=0;i<=s->count;i++){
            unsigned p=i<s->count?e[i].pos:(unsigned)w->count;
            while(next<base->n&&(base->v[next]>>4)<p){
                uint32_t v=base->v[next++];
                if(!set_heading(&turns,v>>4,v&15))goto end;
            }
            if(next<base->n&&(base->v[next]>>4)==p)next++;
            if(i<s->count&&e[i].k>>12&&!set_heading(&turns,p,e[i].k>>12))goto end;
        }
        free(w->orient.v);w->orient=turns;turns=(Orient){0};
    }
    for(unsigned i=0;i<s->count;i++){
        unsigned pos=e[i].pos;
        w->blocks[pos]=e[i].k&KIND_MASK;w->changed[pos>>3]|=1u<<(pos&7);
        if(liquid(w->blocks[pos]))flow_restore(w,pos);
    }
    if(w->land&&frontier_center(g,s->extra.ox,s->extra.oz))goto end;
    free_travel_items(&w->personal);w->personal=restored;restored=(TravelItems){0};
    g->extra=s->magic!=LEGACY?s->extra:(Progress){0};
    g->extra.bow_ticks=0;
    memset(g->trip,0,sizeof g->trip);
    g->dolphin=g->dive.owner=0;
    memset(g->shoal,0,sizeof g->shoal);memset(g->shoal_rank,0,sizeof g->shoal_rank);
    if(sections.named)memcpy(g->named,sections.named,sizeof g->named);
    else memset(g->named,0,sizeof g->named);
    if(sections.animals)memcpy(g->animal,sections.animals,sizeof g->animal);
    else memset(g->animal,0,sizeof g->animal);
    g->thrown=sections.thrown?*sections.thrown:(Stack){0};
    g->trials=sections.trials?*sections.trials:(Trials){0};
    g->trail=sections.trail?*sections.trail:(Trail){0};
    g->vitals=sections.vitals?*sections.vitals:(Vitals){0};
    for(int j=0;j<MAX_RIDES;j++)g->cargo[j]=sections.cargo[j]?*sections.cargo[j]:(Store){0};
    g->player=s->p;g->spawn[g->region]=s->spawn;g->ticks=s->ticks;g->clock=s->clock;
    g->rng=s->rng;g->food_tick=s->food;g->revision=s->rev;g->day_mode=s->day;
#define LOAD(field) memcpy(g->field,s->field,sizeof s->field)
    if(s->magic!=LEGACY){LOAD(flying);LOAD(temper);LOAD(fuse);LOAD(condition);}
    LOAD(bag);LOAD(armor);LOAD(grid);g->held=s->held;LOAD(mobs);LOAD(drops);
#undef LOAD
    if(!w->land){
        memcpy(w->stores,s->stores,sizeof w->stores);memcpy(w->growth,s->growth,sizeof w->growth);
        for(int i=0;i<MAX_STORES;i++)if(!w->stores[i].has_xp)w->stores[i].xp_twentieths=0;
        if(s->magic!=LEGACY)memcpy(w->devices,s->devices,sizeof w->devices);
    }
    free(w->market);w->market=market;market=NULL;
    w->markets=w->market_cap=sections.markets;
    rebind_residents(g,sections.folk,sections.households);
    if(w->land){
        Land *l=w->land;
        free(l->asleep);free(l->stored);l->asleep=asleep;l->stored=stored;
        l->sleepers=l->rooms=sections.sleepers;l->stacks=l->bins=sections.stacks;
        asleep=NULL;stored=NULL;
        resume_entities(g);
    }
    w->wiring.topology=1;w->stamp++;invalidate_all(w);g->dirty=1;
    status=0;
end:free(market);free(asleep);free(stored);free(turns.v);free_travel_items(&restored);free(converted);munmap(raw,n);return status;
}

static int filename(const Game *g,char *p,int map,int creative_mode,uint32_t seed,int realm){
    return !*g->profile||snprintf(p,PATH_MAX,"%s/%smap-%d-%08x-%c.%d.mcs",g->profile,g->slot_prefix,map,
        map>=MAP_SEEDED?seed:0u,creative_mode?'c':'s',realm)>=PATH_MAX?-1:0;
}
static int newest(const Game *g,int map,int creative_mode,uint32_t seed){
    int chosen=-1;uint32_t rev=0;
    for(int r=0;r<REGIONS;r++){
        char p[PATH_MAX];
        if(filename(g,p,map,creative_mode,seed,r))return -1;
        int fd=open(p,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        if(fd<0){if(errno!=ENOENT)return -2;continue;}
        uint32_t h[3];int ok=read(fd,h,sizeof h)==sizeof h&&recognized(h[0])&&h[1]==CATALOG_ID;
        close(fd);
        if(!ok)return -2;
        if(h[2]>=rev){rev=h[2];chosen=r;}
    }
    return chosen;
}
int save_exists(const Game *g,int id,int creative_mode,uint32_t seed){
    return newest(g,id,creative_mode,seed)!=-1;
}
int save_active(Game *g){
    if(!g->world_ready||net_online())return 0;
    /* Off-screen gallery worlds have no save target by design. Live and
     * regression sessions must still propagate every storage failure. */
    if(g->mode==RUN_PREVIEW&&!*g->profile&&g->save_ok)return 0;
    if(!g->save_ok||!*g->profile){
        last_message(g,"Cannot save. Previous save protected.");return -1;
    }
    char path[PATH_MAX];
    if(filename(g,path,g->world_id,g->creative,g->seed,g->region)||save_game(g,path)){
        last_message(g,"Cannot save. Check free space.");return -1;
    }
    return 0;
}
int keep_world(Game *g){
    if(net_online()){net_end(g);g->world_ready=0;return 0;}
    if(g->world_ready&&!g->save_ok){
        /* A failed column read must not be saved. Unlike a transient disk
         * full error there is no retryable live world to commit here. */
        g->world_ready=0;return 0;
    }
    if(save_active(g))return -1;
    card_save(g);
    g->world_ready=0;
    return 0;
}
void clear_play(Game *g){
    Level *w=g->world;free_world(w);
    char profile[PATH_MAX],name[20],prefix[sizeof g->slot_prefix];
    memcpy(prefix,g->slot_prefix,sizeof prefix);int fov=g->fov;unsigned visuals=g->visuals;
    memcpy(profile,g->profile,sizeof profile);memcpy(name,g->player_name,20);
    int speed=g->look_speed,snd=g->sound,dist=g->range,info=g->info;
    KeyLayout layout=g->layout;
    int pref=g->preferred,pm=g->preferred_map,mode=g->mode;uint32_t ws=g->world_seed;
    setup(g,w);memcpy(g->slot_prefix,prefix,sizeof prefix);g->fov=fov;g->visuals=visuals;memcpy(g->profile,profile,sizeof profile);memcpy(g->player_name,name,20);
    g->layout=layout;
    g->preferred=pref;g->preferred_map=pm;g->mode=mode;g->world_seed=ws;g->look_speed=speed;g->sound=snd;g->range=dist;g->info=info;
}
static int enter_world(Game *g,int map,int creative_mode,uint32_t seed,int realm,int tryload){
    clear_play(g);
    if(map<MAP_SEEDED)seed=2674;
    g->creative=creative_mode;
    g->seed=seed;
    if(realm&&map_files[map]){
        /* The primary region carries the seed for a fixed map. */
        int fd=asset_open(map_files[map]);uint32_t header[8];
        if(fd<0)return -1;
        int valid=read(fd,header,sizeof header)==sizeof header;
        close(fd);if(!valid)return -1;
        g->seed=header[6];
    }
    char path[PATH_MAX];int status=1;
    int open_existing=tryload&&!filename(g,path,map,creative_mode,seed,realm);
    struct stat file;
    /* SDW1-SDW4 used fixed maps for their other realms. Only a named
     * streaming generation can defer those columns to its checkpoint. */
    if(open_existing&&map==MAP_FRONTIER&&(realm==OVERWORLD||
       (*g->slot_prefix&&world_generation(g,seed)>=LAND_CLIMATE))){
        if(lstat(path,&file)==0)g->resume_land=1;
        else if(errno!=ENOENT)return -1;
    }
    int generated=generate(g,map,realm,seed);
    int deferred=g->resume_land;g->resume_land=0;
    if(generated)return -1;
    start_inventory(g,creative_mode);
    if(open_existing)status=load_game(g,path);
    if(deferred&&status==1)status=-1; /* raced a removal, never start empty */
    if(status==1){
        spawn_mobs(g);
        if(map==MAP_DEPOT&&!realm)open_depot(g);
    }
    if(status<0){
        g->save_ok=0;g->world_ready=0;
        last_message(g,"Damaged save protected. Open a different world.");return -1;
    }
    if(!g->extra.realm_ready)realm_welcome(g);
    if(!g->player.hp)g->menu=DEAD;
    else if(g->held.kind||memcmp(g->grid,(Stack[9]){{0}},sizeof g->grid)){
        if(!tidy(g)){g->menu=WORKBENCH;match_grid(g,3);}
    }
    g->portal=40;g->night=g->clock<4500||g->clock>=19500;
    return 0;
}
int new_run(Game *g,int map,int creative_mode,uint32_t seed){
    if((unsigned)map>=MAP_COUNT)return -1;
    return enter_world(g,map,creative_mode,seed,OVERWORLD,0);
}
int load_or_create(Game *g,int map,int creative_mode,uint32_t seed){
    if((unsigned)map>=MAP_COUNT)return -1;
    int r=newest(g,map,creative_mode,seed);
    if(r< -1){last_message(g,"Incompatible save. File left untouched.");return -1;}
    return enter_world(g,map,creative_mode,seed,r<0?0:r,1);
}
int switch_region(Game *g,int region){
    g->teleport=0;
    if((unsigned)region>=REGIONS||region==g->region||net_online()||!tidy(g)||save_active(g))return -1;
    int old=g->region,id=g->world_id,c=g->creative;
    uint32_t seed=g->seed,rev=g->revision,ticks=g->ticks,clock=g->clock;
    WorldCard card=g->card;int card_dirty=g->card_dirty;
    int food=g->food_tick,day=g->day_mode;
    int bed_x=g->extra.home_x,bed_z=g->extra.home_z;
    Vec bed_spawn=g->spawn[OVERWORLD];
    Traveler carry=g->extra.pack;
    Vitals status=g->vitals;Trail trail=g->trail;
    unsigned bad=g->trials.bad,omen=g->trials.omen;
    uint16_t strength=g->extra.strength,speed=g->extra.speed;
    Player p=g->player;
    Stack bag[BAG],armor[4];
    memcpy(bag,g->bag,sizeof bag);memcpy(armor,g->armor,sizeof armor);
    /* Map pages belong to the traveller, even when the new realm itself
     * was last saved before an expedition filled a map. Move ownership. */
    TravelItems carried=g->world->personal;g->world->personal=(TravelItems){0};
    if(enter_world(g,id,c,seed,region,1)){
        free_travel_items(&carried);
        if(enter_world(g,id,c,seed,old,1))g->world_ready=0;
        g->card=card;g->card_dirty=card_dirty;
        last_message(g,"Could not travel. Check the realm file.");return -1;
    }
    g->card=card;g->card_dirty=card_dirty;apply_difficulty(g);
    free_travel_items(&g->world->personal);g->world->personal=carried;
    /* An earlier death save may still record this realm mid-fall. */
    if(wide_land(g->world)&&g->player.at.y<EYE){
        if(frontier_return(g))return -1;
        g->player.at=return_spawn(g);
    }
    p.at=g->player.at;p.pitch=g->player.pitch;p.yaw=g->player.yaw;p.vel=p.fall=0;
    g->player=p;g->revision=rev;g->ticks=ticks;g->clock=clock;g->food_tick=food;g->day_mode=day;
    memcpy(g->bag,bag,sizeof bag);memcpy(g->armor,armor,sizeof armor);
    g->trials.bad=bad;g->trials.omen=omen;
    g->vitals=status;g->trail=trail;g->trail.boost=0;
    g->extra.pack=carry;g->extra.strength=strength;g->extra.speed=speed;
    if(region&&wide_land(g->world)){
        g->extra.home_x=bed_x;g->extra.home_z=bed_z;g->spawn[OVERWORLD]=bed_spawn;
    }
    if(region==NETHER)attain(g,ENTER_HELL);
    if(region==END)attain(g,ENTER_END);
    if(region==OVERWORLD&&old==END&&(carry.goals&VICTORY)){
        if(frontier_return(g))return -1;
        g->player.at=g->spawn[OVERWORLD];attain(g,HOME_AGAIN);
    }
    g->extra.riding=0;g->portal=100;g->auto_save=1;g->menu=PLAY;
    for(int i=0;i<4&&collision(g->world,g->player.at);i++)g->player.at.y+=ONE;
    last_message(g,region==END?"The End":region==NETHER?"The Nether":"Overworld");
    return save_active(g);
}

/* Exercise the historical layout as bytes on the same filesystem. This is
 * only called from an isolated --self-test profile. */
int legacy_test(Game *g){
    if(g->mode!=RUN_TEST||new_run(g,MAP_FLAT,0,2674))return -1;
    char path[PATH_MAX];
    if(snprintf(path,sizeof path,"%s/old.mcs",g->profile)>=(int)sizeof path)return -1;
    Level *w=g->world;
    size_t bytes=sizeof(OldState)+sizeof(Edit)*2;
    OldState *s=calloc(1,bytes);if(!s)return -1;
    s->magic=LEGACY;s->catalog=CATALOG_ID;s->base=w->base_crc;s->count=2;
    s->map=g->world_id;s->seed=g->seed;s->ticks=456;s->rev=17;
    s->clock=7300;s->rng=g->rng;s->p=g->player;s->spawn=g->spawn[0];
    s->bag[8]=(OldStack){PICK_IRON,1,127};s->armor[3]=(OldStack){GOLD_BOOTS,1,54};
    s->grid[8]=(OldStack){DIAMOND,2,0};s->held=(OldStack){MCL_ARROW,17,0};
    s->drops[17]=(OldDrop){s->spawn,{APPLE,3,0},432};
    int x=address(w,61,9,60);
    OldStore *st=s->stores+57;st->pos=x+1;st->cells[26]=(OldStack){SUGAR,16,0};
    s->growth[53]=(Growth){x+2,952};
    Edit *a=(Edit*)(s+1);a[0]=(Edit){x,CHEST,0};a[1]=(Edit){x+1,GRASS,0};
    s->checksum=checksum((State*)s,bytes);
    int err=atomic_file(path,s,bytes);free(s);
    if(err||load_game(g,path)||g->ticks!=456||g->revision!=17||g->bag[8].kind!=PICK_IRON||
       used(g->bag[8])!=127||g->armor[3].wear!=54||g->grid[8].kind!=DIAMOND||g->held.n!=17||
       g->drops[17].stack.kind!=APPLE||g->drops[17].age!=432||w->stores[57].cells[26].n!=16||
       w->growth[53].due!=952||w->blocks[x]!=CHEST||w->blocks[x+1]!=GRASS||!tidy(g))return -1;
    if(save_active(g)||load_or_create(g,MAP_FLAT,0,2674)||g->revision!=18||
       w->blocks[x]!=CHEST||w->stores[57].cells[26].kind!=SUGAR||g->armor[3].wear!=54||
       possessions(g,DIAMOND)!=2||possessions(g,MCL_ARROW)!=17)return -1;
    if(save_game(g,path))return -1;
    int fd=open(path,O_RDONLY);if(fd<0)return -1;
    struct stat st4;
    if(fstat(fd,&st4)||st4.st_size<(off_t)sizeof(State)){close(fd);return -1;}
    State *v4=mmap(NULL,st4.st_size,PROT_READ|PROT_WRITE,MAP_PRIVATE,fd,0);close(fd);
    if(v4==MAP_FAILED)return -1;
    v4->magic=PREVIOUS;v4->checksum=checksum(v4,st4.st_size);
    err=atomic_file(path,v4,st4.st_size);
    munmap(v4,st4.st_size);
    if(err||load_game(g,path)||g->armor[3].wear!=54||w->stores[57].cells[26].n!=16)return -1;
    printf("PASS MCL4 fixture %u bytes, original region records preserved\n",(unsigned)st4.st_size);
    printf("PASS MCL3 fixture %u bytes to expanded format with wear, armor, chest, cursor, drops, grid and terrain edits\n",(unsigned)bytes);
    return 0;
}
