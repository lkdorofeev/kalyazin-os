/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Native port of the supplied mobs_mc roster. One 32-byte cache line per mob.
 * Velocities are in Q16.16 blocks per 20 Hz simulation tick. */
#include "stream_entities.h"
#include "mob_ai.h"
#include <stdlib.h>
#include <string.h>
#include "traits.inc"
const uint8_t traits[MOB_TYPES]={
    [ZOMBIE]=ANGRY|UNDEAD,[SKELETON]=ANGRY|UNDEAD|RANGED,[SPIDER]=ANGRY|BUG,[BEAST_BEE]=WINGS_AI|BUG,
    [CREEPER]=ANGRY,[ENDERMAN]=ANGRY,[BLAZE]=ANGRY|FIREPROOF|RANGED,MORE_TRAITS};
static const uint8_t claw[MOB_TYPES]={[ENDERMAN]=7,[PIGLIN]=5,[ZOMBIE]=3,MORE_HIT};
static const uint16_t pace[MOB_TYPES]={MORE_PACE,[BEAST_FOX]=7020,[BEAST_GOAT]=5620,[BEAST_PANDA]=3850};
int egg_mob(Kind egg){
    return (unsigned)(egg-FIRST_EGG)<=LAST_EGG-FIRST_EGG?egg_type[egg-FIRST_EGG]:0;
}
static const uint8_t health[MOB_TYPES]={0,10,10,8,4,20,20,20,20,100,20,40,16,20,16,MORE_HP,[BEAST_FOX]=10,[BEAST_GOAT]=10,[BEAST_PANDA]=20,[BEAST_BEE]=10};
static const Fx ht[MOB_TYPES]={0,56689,91750,85197,45875,127795,130417,117965,127796,177602,111412,188744,126484,117965,58982,MORE_HEIGHT,[BEAST_FOX]=45875,[BEAST_GOAT]=85197,[BEAST_PANDA]=81920,[BEAST_BEE]=38912};
static const Fx radius[MOB_TYPES]={0,29491,29491,29491,13107,19661,19661,19661,19661,45875,19661,19661,19661,19661,45875,MORE_WIDTH,[BEAST_FOX]=19661,[BEAST_GOAT]=29491,[BEAST_PANDA]=42598,[BEAST_BEE]=21504};
static const Kind loot[MOB_TYPES]={0,PORK,BEEF,MUTTON,CHICKEN,FLESH,MCL_BONE,0,0,IRON,POWDER,PEARL,GOLD_NUGGET,BLAZE_ROD,THREAD,MORE_LOOT,[BEAST_PANDA]=BAMBOO};
int mob_hp(int k){return health[k];}
Fx mob_height(int k){return ht[k];}
Fx mob_width(int k){return radius[k];}
static inline int mag(int a){return a<0?-a:a;}
static inline Fx largest(Fx x,Fx z){return mag(x)>mag(z)?mag(x):mag(z);}
static inline int safe(Kind v){
    return solid(v)&&!liquid(v)&&!(item[v].flags&(LOGS|LEAF))&&
        !(connects[v]&&connects[v]<=JO_WALL)&&shape_of(v)->type!=JO_GATE;
}
/* Return the floor top in the target column, including thin snow and slabs.
 * Reject streams, unstable ledges and holes more than one block down. */
static Fx floor_top(const Level *w,int x,int y,int z){
    Kind k=block(w,x,y,z);
    /* A tree is a poor route for wandering, but its logs and leaves
     * still support a creature placed or knocked onto them. */
    if(!solid(k)||liquid(k))return 0;
    const Item *m=item+k;
    int top=0;
    for(unsigned j=0;j<m->count;j++){
        int h=boxes[m->box+j].hi[1];if(h>top)top=h;
    }
    return UNIT(y)+(top?top*4096:ONE);
}
static Fx find_floor(const Level *w,int x,int z,int y,int lo,int hi,int tall){
    if(x<=0||z<=0||x>=w->w-1||z>=w->l-1)return 0;
    int end=bound(y-lo,0,w->h-1);
    for(int j=bound(y+hi,0,w->h-1);j>=end;j--){
        Kind v=block(w,x,j,z);
        if(liquid(v))return 0;
        if(!solid(v))continue;
        if(!safe(v))return 0;
        for(int k=1;k<=tall;k++){
            Kind q=block(w,x,j+k,z);
            if(solid(q)||liquid(q))return 0;
        }
        return floor_top(w,x,j,z);
    }
    return 0;
}
/* The contact boxes are intentionally smaller than the meshes. At first
 * placement, also leave room for a muzzle and (for a fox) the plume.
 * Try another facing in a tight clearing without consuming another roll. */
static int field_room(const Level *w,Vec p,int t,int yaw){
    Fx s=sinq(yaw),c=cosq(yaw);
    Fx ahead=t==BEAST_FOX?34816:t==BEAST_GOAT?43008:53248;
    Vec face={p.x+times(s,ahead),p.y+(t==BEAST_FOX?20480:t==BEAST_GOAT?49152:38912),p.z+times(c,ahead)};
    Fx half=t==BEAST_FOX?15360:t==BEAST_GOAT?17408:25344;
    if(body_blocked(w,face,half,t==BEAST_FOX?33792:50176))return 0;
    if(t!=BEAST_FOX)return 1;
    Vec tail={p.x-times(s,45056),p.y+16384,p.z-times(c,45056)};
    return !body_blocked(w,tail,11264,24576);
}
static int field_facing(const Level *w,Vec p,int t,int yaw){
    if(body_blocked(w,p,radius[t],ht[t]))return -1;
    static const int16_t offsets[]={0,1024,-1024,2048};
    for(int i=0;i<4;i++){
        int angle=(yaw+offsets[i])&4095;
        if(field_room(w,p,t,angle))return angle;
    }
    return -1;
}
static int spawn_on_floor(Game *g,int type,int x,int z,int y,int yaw,int wild){
    if(type<1||type>=MOB_TYPES||type==FRIEND)return 0;
    int tall=1+(ht[type]>ONE)+(ht[type]>2*ONE);
    Fx f=find_floor(g->world,x,z,y,7,2,tall);
    if(!f)return 0;
    if(type>=BEAST_FOX&&type<=BEAST_PANDA){
        yaw=field_facing(g->world,(Vec){UNIT(x)+HALF,f,UNIT(z)+HALF},type,yaw);
        if(yaw<0)return 0;
    }
    if(wild&&g->world->h==LAND_TALL&&enemy(type)){
        int b=current_biome(g,x,f>>16,z);
        if(b==BIO_DEEP_DARK||b==BIO_MUSHROOM_FIELDS||b==BIO_THE_VOID)return 0;
    }
    Vec pos={UNIT(x)+HALF,f,UNIT(z)+HALF};
    return !!summon(g,type,pos,yaw);
}
int add_mob(Game *g,int type,int x,int z,int y,int yaw){
    return spawn_on_floor(g,type,x,z,y,yaw,0);
}
/* Ordinary hostile creatures leave without drops in Peaceful. Trading
 * piglins, golems, villagers, pets and the independent End fight remain. */
int peaceful_excludes(int type){
    return type>0&&type<MOB_TYPES&&(enemy(type)||type==BEAST_WITHER);
}
void apply_difficulty(Game *g){
    if(g->card.difficulty!=PEACEFUL)return;
    for(int i=0;i<MAX_MOBS;i++){
        if(!peaceful_excludes(g->mobs[i].type))continue;
        market_forget(g->world,i);g->mobs[i]=(Mob){0};
        g->animal[i]=(Animal){0};g->impacts[i]=(Impact){0};g->named[i]=0;
        g->condition[i]=(Condition){0};g->temper[i]=g->fuse[i]=g->chase[i]=0;
        g->trials.owner[i]=0;
    }
}
int summon(Game *g,int type,Vec pos,int yaw){
    if(g->card.difficulty==PEACEFUL&&peaceful_excludes(type))return 0;
    if(type<1||type>=MOB_TYPES||type==FRIEND)return 0;
    int slot=-1;
    for(int i=0;i<MAX_MOBS;i++){
        Mob *m=&g->mobs[i];
        if(!m->type){if(slot<0)slot=i;continue;}
        if(largest(pos.x-m->at.x,pos.z-m->at.z)<ONE&&mag(pos.y-m->at.y)<ONE)return 0;
    }
    if(slot<0)return 0;
    leave_school(g,slot);market_forget(g->world,slot);
    for(int j=0;j<MAX_CITIZENS;j++)if(g->villagers[j].owner==slot+1)g->villagers[j]=(Citizen){0};
    g->trials.owner[slot]=0;
    g->animal[slot]=(Animal){0};g->condition[slot]=(Condition){0};
    g->impacts[slot]=(Impact){0};g->named[slot]=0;
    g->temper[slot]=0;g->fuse[slot]=0;g->chase[slot]=0;
    g->mobs[slot]=(Mob){.at=pos,.yaw=yaw&4095,.hp=health[type],.type=type,.state=MOVE,
        .timer=25+(random_u(g)&31),.phase=(uint16_t)(random_u(g)&4095)};
    if(type==BEAST_SHULKER){g->mobs[slot].state=0;g->mobs[slot].phase=0;}
    if(type==BEAST_BEE){
        g->trip[slot]=(BeeTrip){0};
        g->mobs[slot].timer=0;
    }
    if(type==BEAST_FOX){
        int b=current_biome(g,pos.x>>16,pos.y>>16,pos.z>>16);
        if(b==BIO_SNOWY_TAIGA||b==BIO_GROVE)g->animal[slot].fleece=FIELD_COAT;
    }
    if(type==BEAST_PANDA&&!(g->mobs[slot].phase&31))g->animal[slot].fleece=FIELD_COAT;
    if(type==BEAST_WITHER){g->mobs[slot].state=W_SPAWN;g->mobs[slot].timer=WITHER_TICKS;g->animal[slot].flags=PERSIST;}
    if(type==BEAST_WANDERING_TRADER){g->mobs[slot].timer=10;g->animal[slot].cooldown=12000;}
    return slot+1;
}
int from_egg(Game *g,Kind egg,int x,int y,int z,int yaw){
    int type=egg_mob(egg);if(!type)return 0;
    Level *w=g->world;
    int r=(radius[type]+HALF-1)>>16,high=(ht[type]-1)>>16;
    for(int k=-r;k<=r;k++)for(int j=-r;j<=r;j++){
        if(!within(w,x+j,y,z+k)||!within(w,x+j,y+high,z+k)||address(w,x+j,y,z+k)<0)return 0;
        for(int a=0;a<=high;a++)if(solid(block(w,x+j,y+a,z+k)))return 0;
    }
    Vec pos={UNIT(x)+HALF,UNIT(y),UNIT(z)+HALF};
    int id=summon(g,type,pos,yaw);
    if(id){g->animal[id-1].flags=PERSIST;g->auto_save=1;}
    return id;
}
int use_egg(Game *g,Aim a){
    Stack *s=selected(g);
    if(!egg_mob(s->kind))return 0;
    if(!a.valid)return 0;
    if(!from_egg(g,s->kind,a.px,a.py,a.pz,g->player.yaw+2048)){
        last_message(g,"No room for another creature here");return 1;
    }
    g->swing=6;play_sfx(FX_POP);
    if(!g->creative)take(s,1);
    return 1;
}
static void near(Game *g,int k,int dx,int dz,int yaw){
    int x=g->player.at.x>>16,z=g->player.at.z>>16,y=(g->player.at.y-EYE)>>16;
    for(int n=0;n<=2;n++)for(int j=-n;j<=n;j++)for(int i=-n;i<=n;i++){
        if(mag(i)<n&&mag(j)<n)continue;
        if(mag(dx+i)+mag(dz+j)<3)continue;
        if(spawn_on_floor(g,k,x+dx+i,z+dz+j,y,yaw,1))return;
    }
}
/* Spawn small related groups at terrain heights, in different bearings
 * and counts for every named seed. Do not put a template herd in front
 * of the camera or populate directly over the travelling player. */
static void herds(Game *g){
    static const uint8_t kinds[4][6]={
        {PIG,COW,SHEEP,HEN,BEAST_HORSE,BEAST_DONKEY},
        {BEAST_RABBIT,BEAST_LLAMA,BEAST_RABBIT,BEAST_DONKEY,BEAST_RABBIT,BEAST_LLAMA},
        {BEAST_RABBIT,BEAST_WOLF,SHEEP,BEAST_WOLF,BEAST_POLAR_BEAR,BEAST_RABBIT},
        {SHEEP,BEAST_LLAMA,SHEEP,BEAST_RABBIT,BEAST_LLAMA,BEAST_DONKEY}
    };
    int ox=g->extra.ox,oz=g->extra.oz;
    if(g->world->land->natural==LAND_VOID||g->world->land->natural==LAND_LEVEL)return;
    int expanded=g->world->h==LAND_TALL,structures=generated_structures(g->world->land);
    unsigned v=dice(g->seed+0xb3058bcdu);
    for(int i=0;i<4;i++){
        v=dice(v+851);int a=v&4095,r=5+(v>>12)%12;
        int X=(g->player.at.x+r*sinq(a))>>16,Z=(g->player.at.z+r*cosq(a))>>16;
        int pick=(v>>17)%6;
        int t=expanded?0:kinds[habitat(g->seed,X+ox,Z+oz)][pick];
        int n=1+(v>>21)%3;
        for(int j=0;j<n;j++){
            v=dice(v+197);
            int x=X+(int)(v%5)-2,z=Z+(int)((v>>9)%5)-2;
            int y=1+(expanded?climate_height(g->seed,x+ox,z+oz,structures):natural_height(g->seed,x+ox,z+oz));
            if(abs(x-(g->player.at.x>>16))+abs(z-(g->player.at.z>>16))<4)continue;
            if(expanded)biome_spawn(g,x,y,z,(v>>15)&4095,pick,1);
            else if(y>32)add_mob(g,t,x,z,y,(v>>15)&4095);
        }
    }
}
void spawn_mobs(Game *g){
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);memset(g->named,0,sizeof g->named);
    g->dolphin=g->dive.owner=0;
    memset(g->shoal,0,sizeof g->shoal);memset(g->shoal_rank,0,sizeof g->shoal_rank);
    if(g->region){realm_spawn(g);return;}
    if(g->world->land&&g->world->land->natural){herds(g);return;}
    if(g->world_id==MAP_DEPOT){
        add_mob(g,SHEEP,69,59,37,1850);add_mob(g,PIG,66,61,37,3270);
        add_mob(g,HEN,56,56,36,1920);add_mob(g,HEN,57,53,36,1730);
        add_mob(g,COW,46,52,36,912);add_mob(g,PIG,46,50,36,1211);
        add_mob(g,SHEEP,72,45,36,2510);add_mob(g,COW,73,44,36,2475);
        return;
    }
    int a=g->player.yaw;
    static const int8_t spots[][4]={
        {SHEEP,5,-2,0},{PIG,4,2,1},{HEN,3,-1,-1},{COW,8,1,2},
        {HEN,7,4,1},{PIG,11,-6,-2},{SHEEP,1,-8,-1},{COW,-5,-5,3},
        {HEN,-6,0,2},{PIG,-7,4,0},{SHEEP,1,8,2},{COW,10,-8,1}};
    for(unsigned i=0;i<sizeof spots/sizeof spots[0];i++){
        int d=spots[i][1],r=spots[i][2];
        int x=(sinq(a)*d+cosq(a)*r+HALF)>>16;
        int z=(cosq(a)*d-sinq(a)*r+HALF)>>16;
        near(g,spots[i][0],x,z,a+2048+spots[i][3]*408);
    }
}
void benchmark_mobs(Game *g){
    /* Keep all six species active for the entire daylight benchmark.
     * Only the diagnostic scene bypasses damage from the sun. */
    g->mode=RUN_BENCH;
    near(g,ZOMBIE,-3,6,1570);near(g,SKELETON,6,-4,2620);
}
static int ground_stack(Game *g,Vec pos,Stack s,int replace,uint8_t *kept){
    if(!valid_stack(s)||!s.kind)return 0;
    if(pos.y<0&&wide_land(g->world))return 1; /* Already below the item retirement plane. */
    Drop *slot=NULL,*old=NULL;
    int limit=stack_limit(s.kind);
    for(int i=0;i<MAX_DROPS;i++){
        Drop *d=g->drops+i;
        if(!d->stack.kind){
            if(!slot)slot=d;
            if(s.n==limit)break;
            continue;
        }
        if(s.n+d->stack.n<=limit&&same_item(d->stack,s)&&
           largest(pos.x-d->at.x,pos.z-d->at.z)<ONE&&mag(pos.y-d->at.y)<ONE){
            d->stack.n+=s.n;d->age=0;
            if(kept)kept[i]=1;
            return 1;
        }
        if(!slot&&replace&&(!kept||!kept[i])&&(!old||d->age>old->age))old=d;
    }
    if(!slot){
        slot=old;
        if(!slot)return 0;
        if(!kept||!defer_drop(g,slot))retire_drop(g,slot);
    }
    *slot=(Drop){pos,s,0};
    if(kept)kept[slot-g->drops]=1;
    return 1;
}
void spawn_drop(Game *g,Vec pos,Stack s){ground_stack(g,pos,s,1,NULL);}
int drop_if_room(Game *g,Vec pos,Stack s){return ground_stack(g,pos,s,0,NULL);}
void drop_possessions(Game *g){
    /* Several stacks can be dropped in one tick. Age alone cannot tell
     * the player's newly dropped tools from the pile they landed on. */
    uint8_t kept[MAX_DROPS]={0};
    Stack *const sets[]={&g->held,g->bag,g->armor,&g->extra.pack.offhand,g->grid};
    const int count[]={1,BAG,4,1,9};
    _Static_assert(BAG+4+2+9<=MAX_DROPS,"room for every carried stack");
    for(unsigned set=0;set<sizeof sets/sizeof *sets;set++)for(int i=0;i<count[set];i++){
        Stack *s=sets[set]+i;
        if(!s->kind)continue;
        if(!bonus(*s,EN_CURSE_OF_VANISHING))ground_stack(g,g->player.at,*s,1,kept);
        *s=(Stack){0};
    }
    g->result=(Stack){0};g->recipe=-1;
}
static void collect_drops(Game *g){
    DropFlow cache[8]={0};
    for(int i=0;i<MAX_DROPS;i++){
        Drop *d=&g->drops[i];if(!d->stack.kind)continue;
        if(++d->age>=6000||d->at.y<0){retire_drop(g,d);continue;}
        drift_drop(g->world,&d->at,cache);
        if(!g->player.hp||d->age<=13||largest(d->at.x-g->player.at.x,d->at.z-g->player.at.z)>ONE+HALF||
            mag(d->at.y-g->player.at.y+ONE)>ONE+HALF)continue;
        if(pickup_stack(g,&d->stack)){
            sound_event(g,FX_POP,SUB_PICKUP,&d->at);
            if(!d->stack.kind)*d=(Drop){0};
            g->auto_save=1;
        }
    }
}
static void spend_perch(Game *g,Mob *m){
    Level *w=g->world;
    if(g->region!=END||!w->land)return;
    int x=m->at.x>>16,y=m->at.y>>16,z=m->at.z>>16;
    if(!within(w,x,y,z))return;
    int p=address(w,x,y,z);
    if(p<0)return;
    int posts[24],n=spire_posts(w,m->at,posts,24);
    for(int k=0;k<n;k++)if(p==posts[k]){
        w->changed[p>>3]|=1u<<(p&7);
        mark_column(w,p);g->auto_save=1;
        break;
    }
}
static int shell_space(const Level *w,int x,int y,int z){
    if(!within(w,x,y,z))return 0;
    int p=address(w,x,y,z);
    return p>=0&&w->blocks[p]==AIR;
}
/* Try the current attachment first so the lid stays still if the player
 * places another valid mounting block. Never inspect unloaded columns. */
int shell_perch(const Level *w,int x,int y,int z,int face){
    if(!shell_space(w,x,y,z))return -1;
    for(int i=0;i<6;i++){
        int f=face+i;if(f>=6)f-=6;
        Vec d=shell_axis(f);
        int a=x-d.x,b=y-d.y,c=z-d.z;
        if(!within(w,a,b,c))continue;
        int p=address(w,a,b,c);
        if(p>=0&&opaque(w->blocks[p])&&shell_space(w,x+d.x,y+d.y,z+d.z))return f;
    }
    return -1;
}
static int shell_warp(Game *g,Mob *m){
    int x=m->at.x>>16,y=m->at.y>>16,z=m->at.z>>16;
    for(int j=0;j<5;j++){
        int a=x+(int)(random_u(g)%17)-8;
        int b=y+(int)(random_u(g)%17)-8;
        int c=z+(int)(random_u(g)%17)-8;
        if(a==x&&b==y&&c==z)continue;
        int face=shell_perch(g->world,a,b,c,random_u(g)%6);
        if(face<0)continue;
        Vec to={UNIT(a)+HALF,UNIT(b),UNIT(c)+HALF};
        if(largest(to.x-g->player.at.x,to.z-g->player.at.z)<ONE&&
            mag(to.y-g->player.at.y+EYE-g->eye_drop)<UNIT(2))continue;
        int busy=0;
        for(int k=0;k<MAX_MOBS;k++){
            Mob *other=g->mobs+k;
            if(!other->type||other==m)continue;
            BodyBox box=mob_box(g,k,other->at);
            if(box.lo.x<to.x+HALF&&box.hi.x>to.x-HALF&&
               box.lo.z<to.z+HALF&&box.hi.z>to.z-HALF&&
               box.lo.y<to.y+ONE&&box.hi.y>to.y){busy=1;break;}
        }
        if(busy)continue;
        spend_perch(g,m);
        m->at=to;m->state&=~PURSUE;m->timer=0;
        shell_set(m,face,0);g->auto_save=1;
        return 1;
    }
    return 0;
}
static void slay(Game *g,Mob *m){
    if(m->type==BEAST_SHULKER)spend_perch(g,m);
    if(!mob_status(g,m-g->mobs,EF_INVISIBILITY)){
        Fallen *f=g->fallen;
        for(int j=0;j<MAX_FALLEN;j++){
            if(!g->fallen[j].body.type){f=g->fallen+j;break;}
            if(g->fallen[j].age>f->age)f=g->fallen+j;
        }
        *f=(Fallen){.body=*m,.coat=g->animal[m-g->mobs]};
        f->body.at=body_position(g,m-g->mobs);
        if(m->type==VILLAGER)f->role=village_role(g,m-g->mobs);
        f->body.vx=f->body.vz=0;
    }
    leave_school(g,m-g->mobs);g->impacts[m-g->mobs]=(Impact){0};g->named[m-g->mobs]=0;
    if(g->trials.owner[m-g->mobs])trial_kill(g,m-g->mobs);
    int t=m->type;
    Animal *pet=g->animal+(m-g->mobs);
    if(!g->creative){
        if(steed(t)&&(m->state&SHORN))spawn_drop(g,m->at,(Stack){.kind=SADDLE,.n=1});
        if(pet->barding)spawn_drop(g,m->at,(Stack){.kind=pet->barding,.n=1});
    }
    potion_end(g,m,1);
    if(!g->creative&&!pet->growing){
        unsigned v=random_u(g);
        int n=t==PIGLIN?1+(int)(v&3):t==ENDERMAN||t==BLAZE?(int)(v&1):1+(int)(v&1);
        int extra_roll=bonus(*selected(g),EN_LOOTING);
        if(extra_roll)n+=random_u(g)%(extra_roll+1);
        if(t==BEAST_WITHERSKELETON&&random_u(g)%1000<25+10u*extra_roll)
            spawn_drop(g,m->at,(Stack){.kind=WITHER_HEAD,.n=1});
        if(t==BEAST_WITHER)n=1;
        if(t==BEAST_SHULKER)n=(v&15u)<8u+(unsigned)extra_roll;
        Kind food=loot[t];
        if(g->condition[m-g->mobs].burning&&item[food].smelt&&(item[food].flags&FOOD))food=item[food].smelt;
        if(n&&food)spawn_drop(g,m->at,(Stack){food,n,.wear=0});
        if(t==PIGLIN&&(m->state&ADMIRE))spawn_drop(g,m->at,(Stack){INGOT_GOLD,1,.wear=0});
        Kind extra=t==COW?MCL_LEATHER:t==HEN?MCL_FEATHER:t==SHEEP&&!(m->state&SHORN)?fleece(*pet):t==SKELETON?MCL_ARROW:0;
        if(extra)spawn_drop(g,m->at,(Stack){extra,1,.wear=0});
        summon_xp(g,m->at,t==BEAST_WITHER?50:t==BLAZE?10:enemy(t)?5:1);
        if(t==BEAST_WITHER)attain(g,STAR_FOUND);
    }
    market_forget(g->world,m-g->mobs);
    *pet=(Animal){0};m->type=m->hp=0;g->auto_save=1;
}
int mob_in_cell(const Game *g,int x,int y,int z){
    for(int i=0;i<MAX_MOBS;i++){
        const Mob *m=g->mobs+i;if(!m->type)continue;
        BodyBox b=mob_box(g,i,m->at);
        if(b.hi.x>UNIT(x)&&b.lo.x<UNIT(x+1)&&b.hi.z>UNIT(z)&&b.lo.z<UNIT(z+1)&&
           b.hi.y>UNIT(y)&&b.lo.y<UNIT(y+1))return 1;
    }
    return 0;
}
/* Compare ray distances as fractions to avoid reciprocal rounding and
 * software division. The first solid surface clips the ray. Compare the
 * actual box entry distances, never a projected sphere around its centre. */
typedef struct {Fx n,d;} RayDistance;
static int earlier(RayDistance a,RayDistance b){
    return (int64_t)a.n*b.d<(int64_t)b.n*a.d;
}
static int cross_axis(Fx lo,Fx hi,Fx dir,RayDistance *enter,RayDistance *leave){
    if(!dir)return lo<=0&&hi>0;
    if(dir<0){Fx t=lo;lo=-hi;hi=-t;dir=-dir;}
    if(hi<=0)return 0;
    RayDistance a={lo,dir},b={hi,dir};
    if(earlier(*enter,a))*enter=a;
    if(earlier(b,*leave))*leave=b;
    return earlier(*enter,*leave);
}
static Mob *target_mob(Game *g,Fx reach){
    const Player *p=&g->player;
    Fx cp=cosq(p->pitch);
    Vec origin=eye_at(g),d={times(sinq(p->yaw),cp),sinq(p->pitch),times(cosq(p->yaw),cp)};
    RayDistance nearest={reach,ONE};
    if(g->aim.valid&&g->aim.distance<nearest.n)nearest.n=g->aim.distance;
    if(nearest.n<=0)return NULL;
    int found=-1;
    for(int i=0;i<MAX_MOBS;i++){
        const Mob *m=g->mobs+i;
        int t=m->type;if(!t)continue;
        if(g->extra.riding){
            Ride *r=g->extra.rides+g->extra.riding-1;
            if(r->kind==SADDLE&&r->pad==i+1)continue;
        }
        BodyBox b=mob_box(g,i,body_position(g,i));
        if(b.lo.x>origin.x+reach||b.hi.x<origin.x-reach||
           b.lo.z>origin.z+reach||b.hi.z<origin.z-reach)continue;
        RayDistance enter={0,ONE},leave=nearest;
        if(!cross_axis(b.lo.x-origin.x,b.hi.x-origin.x,d.x,&enter,&leave))continue;
        if(!cross_axis(b.lo.z-origin.z,b.hi.z-origin.z,d.z,&enter,&leave))continue;
        if(!cross_axis(b.lo.y-origin.y,b.hi.y-origin.y,d.y,&enter,&leave))continue;
        nearest=enter;found=i;
    }
    return found<0?NULL:g->mobs+found;
}
/* One texture texel of reach tolerance keeps a three-block strike
 * registered when the nearest face is low on a juvenile's hit box. */
Mob *aimed_mob(Game *g){return target_mob(g,g->creative?UNIT(5):UNIT(3)+ONE/16);}
int interact_mob(Game *g,int use){
    if(!use&&g->region==END&&end_melee(g))return 1;
    /* Keep the original four-block use radius for trade and animal care. */
    Mob *m=use&&!g->creative?target_mob(g,UNIT(4)):aimed_mob(g);if(!m)return 0;
    if(use){
        if(net_online())return 0;
        Stack *main=selected(g),*other=&g->extra.pack.offhand;
        /* An empty hand is also the sit command. Give a held dye or meal
         * a chance first. Never spend both hands on one interaction. */
        int secondary_first=!main->kind&&other->kind&&companion(m->type);
        if(secondary_first&&tend_animal(g,m,other))return 1;
        if(tend_animal(g,m,main))return 1;
        if(!secondary_first&&other->kind&&tend_animal(g,m,other))return 1;
        if(steed(m->type)&&mount_mob(g,m))return 1;
        if(m->type==PIGLIN&&barter(g,m))return 1;
        if(m->type==VILLAGER||m->type==BEAST_WANDERING_TRADER){
            if(m->state&SLEEPING){last_message(g,"Sleeping until morning");return 1;}
            g->vendor=m-g->mobs;go_menu(g,TRADE);return 1;
        }
        return 0;
    }
    int hp=m->hp;Vec at=m->at;hit_mob(g,m);
    g->swing=6;if(hp!=m->hp)sound_event(g,FX_HURT,SUB_STRUCK,&at);return 1;
}
void harm_mob(Game *g,Mob *m,int power){
    if(!m->type||!m->hp||power<=0)return;
    Animal *pet=g->animal+(m-g->mobs);
    if(m->type==BEAST_SHULKER&&!(m->state&PURSUE))power=(power+4)/5;
    int trial=g->trials.owner[m-g->mobs];
    if(trial&&g->trials.record[trial-1].ominous)power-=power>>2;
    unsigned armor=horse_defense(pet->barding);
    if(armor)power=(power*armor+50)/100;
    int resistance=mob_status(g,m-g->mobs,EF_RESISTANCE);
    if(resistance)power=limit((power*(5-resistance)+2)/5,0,1000);
    if(!power)return;
    if(m->type==BEAST_WITHER){
        if(wither_hurt(g,m,power))slay(g,m);
        return;
    }
    if(m->type==BEAST_BEE){
        if(!(m->state&SHORN))disturb_bees(g,m->at);
    }else if(m->type>=CREEPER)mob_alert(g,m);
    if(power>=m->hp)slay(g,m);
    else{
        potion_end(g,m,0);
        /* Villagers, mounted animals and several special AIs do not
         * advance the ordinary steering timer. Keep colour independent. */
        g->impacts[m-g->mobs].flash=4;
        if(m->type==BEAST_FOX||m->type==BEAST_PANDA)m->state&=~ADMIRE;
        m->hp-=power;
        if(m->type==BEAST_SHULKER){
            if(m->hp<15&&!(random_u(g)&3))shell_warp(g,m);
            return;
        }
        if(m->type==BEAST_BEE)return;
        m->state|=PANIC|FLASH|MOVE;m->timer=40;
        m->yaw=g->player.yaw;m->vy=9000;
    }
}

/* Eight-way target headings, continuous smooth steering. */
static int mob_heading(Fx x,Fx z){
    int ax=mag(x),az=mag(z);
    int a=ax*5<az*2?0:az*5<ax*2?1024:512;
    if(z<0)a=2048-a;
    return (x<0?-a:a)&4095;
}
/* Use the actual segment rather than half-block samples. At steep angles the
 * old horizontal sample count could be zero, even through a whole floor.
 * Compare boundary times as fractions. A tie crosses both axes at once. */
static int sight_cell(const Level *w,Vec a,Vec d,int x,int y,int z){
    Kind k=block(w,x,y,z);
    if(!solid(k))return 1;
    Shape shape;
    const Box *parts=boxes+item[k].box;
    int count=item[k].count;
    if(shaped(k)){
        form_at(w,x,y,z,k,&shape);count=shape.n;parts=shape.box;
    }else if(!count)return 0;
    for(int i=0;i<count;i++){
        RayDistance l={0,1},r={1,1};
        Box part=parts[i];
        if(component[k]==SW_HOPPER||(k>=PISTON&&k<=STICKY_ON))
            part=rotate_box(part,machine_face((Level*)w,x,y,z));
        if(cross_axis(UNIT(x)+4096*part.lo[0]-a.x,UNIT(x)+4096*part.hi[0]-a.x,d.x,&l,&r)&&
           cross_axis(UNIT(y)+4096*part.lo[1]-a.y,UNIT(y)+4096*part.hi[1]-a.y,d.y,&l,&r)&&
           cross_axis(UNIT(z)+4096*part.lo[2]-a.z,UNIT(z)+4096*part.hi[2]-a.z,d.z,&l,&r))return 0;
    }
    return 1;
}
int clear_mob_path(const Level *w,Vec a,Vec b){
    Vec d={b.x-a.x,b.y-a.y,b.z-a.z};
    int pos[3]={a.x>>16,a.y>>16,a.z>>16};
    const int end[3]={b.x>>16,b.y>>16,b.z>>16};
    const int dir[3]={d.x>0?1:-1,d.y>0?1:-1,d.z>0?1:-1};
    Fx start[3]={a.x,a.y,a.z};
    RayDistance next[3]={{0,mag(d.x)},{0,mag(d.y)},{0,mag(d.z)}};
    for(int i=0;i<3;i++)next[i].n=mag(UNIT(pos[i]+(dir[i]>0))-start[i]);
    for(;;){
        if(!sight_cell(w,a,d,pos[0],pos[1],pos[2]))return 0;
        int first=-1;
        for(int i=0;i<3;i++)if(pos[i]!=end[i]&&(first<0||earlier(next[i],next[first])))first=i;
        if(first<0)return 1;
        RayDistance edge=next[first];
        for(int i=0;i<3;i++)if(pos[i]!=end[i]&&!earlier(edge,next[i])){
            pos[i]+=dir[i];next[i].n+=ONE;
        }
    }
}
int sight(const Game *g,const Mob *m){
    Vec a=m->at,b=g->player.at;
    a.y+=ht[m->type]*3/4;b.y-=g->eye_drop;
    return clear_mob_path(g->world,a,b);
}
/* A direct chase is cheap on open ground. Upon hitting an obstacle,
 * search at most a 7x7 patch for the first useful step around it. A
 * cached heading and its remaining duration fit the existing chase byte.
 * Skip the search entirely between turns, and after a failed search. */
static int sidestep(const Level *w,Vec a,Vec target,Fx r,Fx height,int speed){
    enum { SEARCH_WIDTH=7,COUNT=SEARCH_WIDTH*SEARCH_WIDTH,MIDDLE=COUNT/2 };
    static const int8_t delta[]={SEARCH_WIDTH,1,-SEARCH_WIDTH,-1};
    int x0=(a.x>>16)-3,z0=(a.z>>16)-3,y0=a.y>>16;
    int gx=(target.x>>16)-x0,gz=(target.z>>16)-z0;
    uint8_t queue[COUNT],first[COUNT]={0};
    int8_t rise[COUNT];
    int best=(gx-3)*(gx-3)+(gz-3)*(gz-3),route=0,used=1;
    int tall=1+(height>ONE)+(height>2*ONE);
    queue[0]=MIDDLE;first[MIDDLE]=255;rise[MIDDLE]=0;
    for(int head=0;head<used&&head<26;head++){
        int here=queue[head],y=y0+rise[here];
        for(int j=0;j<4;j++){
            int v=here+delta[j];
            if((unsigned)v>=COUNT||(j==1&&v%SEARCH_WIDTH==0)||(j==3&&here%SEARCH_WIDTH==0)||first[v])continue;
            first[v]=255;
            int x=v%SEARCH_WIDTH,z=v/SEARCH_WIDTH;
            Fx f=find_floor(w,x0+x,z0+z,y,2,0,tall);
            if(!f||mag(f-UNIT(y))>ONE+HALF)continue;
            Vec step={UNIT(x0+x)+HALF,f,UNIT(z0+z)+HALF};
            if(body_blocked(w,step,r,height))continue;
            first[v]=here==MIDDLE?1+j:first[here];rise[v]=(f>>16)-y0;
            queue[used++]=v;
            int score=(gx-x)*(gx-x)+(gz-z)*(gz-z);
            if(score<best){best=score;route=first[v];}
        }
    }
    if(!route||!speed)return -8;
    return ((route-1)<<5)|limit((ONE+speed/2)/speed,4,24);
}
static int fox_den(const Level *w,Vec a){
    int x=a.x>>16,y=a.y>>16,z=a.z>>16;
    for(int i=y+1;i<=y+8&&i<w->h;i++){
        Kind k=block(w,x,i,z);
        if((item[k].flags&LEAF)||opaque(k))return 1;
    }
    return 0;
}
/* Only following companions may catch up. Look for an open, dry
 * two-block space on a known walkable floor close to the player. Never
 * replace blocks, dislodge a second pet or advance world randomness. */
static int regroup_pet(Game *g,int i){
    const Level *w=g->world;Mob *m=g->mobs+i;
    int y=(g->player.at.y-EYE)>>16;
    if(y<2||y>=w->h-2)return 0;
    static const int8_t places[][2]={
        {-2,0},{2,0},{0,2},{0,-2},{-2,-1},{2,1},{1,2},{-1,-2},
        {-2,1},{2,-1},{-1,2},{1,-2},{-2,-2},{2,2},{2,-2},{-2,2}
    };
    for(int j=0;j<16;j++){
        const int8_t *offset=places[(i+j)&15];
        int x=(g->player.at.x>>16)+offset[0],z=(g->player.at.z>>16)+offset[1];
        Fx top=find_floor(w,x,z,y,2,0,2);
        if(!top||(top&65535)||mag(top-(g->player.at.y-EYE))>ONE)continue;
        int h=top>>16;
        Kind ground=block(w,x,h-1,z);
        if(ground!=GRASS&&ground!=SOIL&&ground!=STONE&&ground!=SAND&&ground!=SNOW&&
           ground!=COBBLE&&ground!=PLANK&&ground!=GRAVEL)continue;
        if(block(w,x,h,z)!=AIR||block(w,x,h+1,z)!=AIR)continue;
        Vec p={UNIT(x)+HALF,top,UNIT(z)+HALF};
        if(body_blocked(w,p,radius[m->type],ht[m->type]))continue;
        int occupied=0;
        for(int k=0;k<MAX_MOBS;k++)if(k!=i&&g->mobs[k].type){
            const Mob *other=g->mobs+k;
            if(largest(p.x-other->at.x,p.z-other->at.z)<radius[other->type]+radius[m->type]+8192&&
               other->at.y<top+ht[m->type]&&other->at.y+ht[other->type]>top){occupied=1;break;}
        }
        if(occupied)continue;
        m->at=p;m->vx=m->vy=m->vz=0;g->chase[i]=0;
        m->state&=~(JUMPING|PURSUE|MOVE);m->yaw=mob_heading(g->player.at.x-p.x,g->player.at.z-p.z);
        return 1;
    }
    return 0;
}
/* Store the alert with the mob, never a borrowed pointer. Removing or
 * streaming it clears the same transient record as the hit animation. */
static int opponent(const Game *g,int i){
    const Mob *m=g->mobs+i;
    int t=m->type;
    if(!t||!m->hp||t==CREEPER||t==BEAST_GHAST||t==BEAST_WITHER||
       (g->animal[i].flags&PET))return 0;
    return enemy(t)||((t==BEAST_WOLF||t==BEAST_POLAR_BEAR||t==BEAST_ZOMBIFIED_PIGLIN||
                       t==PIGLIN||t==ENDERMAN||t==SPIDER)&&g->temper[i]);
}
void pet_threat(Game *g,const Mob *m){
    if(g->creative||!g->player.hp)return;
    for(int i=0;i<MAX_MOBS;i++)if(m==g->mobs+i){
        if(opponent(g,i))g->impacts[i].defend=120;
        return;
    }
}
static int defend_owner(Game *g,int i){
    Mob *wolf=g->mobs+i;
    Fx best=UNIT(144);
    int slot=-1;
    for(int j=0;j<MAX_MOBS;j++){
        if(!g->impacts[j].defend||!opponent(g,j))continue;
        Vec a=wolf->at,b=g->mobs[j].at;
        Fx dx=b.x-a.x,dz=b.z-a.z,dy=b.y-a.y;
        if(mag(dy)>UNIT(3)||largest(dx,dz)>=UNIT(12)||
           largest(b.x-g->player.at.x,b.z-g->player.at.z)>=UNIT(12))continue;
        Fx d=times(dx,dx)+times(dz,dz)+times(dy,dy);
        if(d>=best)continue;
        a.y+=HALF;b.y+=HALF;
        if(!clear_mob_path(g->world,a,b))continue;
        best=d;slot=j;
    }
    if(slot<0)return 0;
    Mob *target=g->mobs+slot;
    wolf->yaw=mob_heading(target->at.x-wolf->at.x,target->at.z-wolf->at.z);
    wolf->state&=~(MOVE|PURSUE);
    if(best>UNIT(4))wolf->state|=MOVE;
    else if(!g->impacts[i].rest&&!g->impacts[slot].wait){
        g->impacts[i].rest=20;
        harm_mob(g,target,4);
    }
    return 1;
}
/* Only roaming creepers seek an escape route. They must see the cat
 * first. The existing movement integrator still tests edges and headroom. */
static int feline_escape(const Game *g,const Mob *m){
    Fx best=UNIT(36);
    int yaw=-1;
    for(int j=0;j<MAX_MOBS;j++){
        const Mob *other=g->mobs+j;
        if((other->type!=BEAST_CAT&&other->type!=BEAST_OCELOT)||!other->hp)continue;
        Vec a=m->at,b=other->at;
        Fx dx=a.x-b.x,dz=a.z-b.z,dy=mag(a.y-b.y);
        if(dy>=UNIT(6)||largest(dx,dz)>=UNIT(6))continue;
        Fx d=times(dx,dx)+times(dz,dz)+times(dy,dy);
        if(d>=best)continue;
        a.y+=ONE;b.y+=HALF;
        if(!clear_mob_path(g->world,a,b))continue;
        yaw=(dx||dz)?mob_heading(dx,dz):m->yaw;
        best=d;
    }
    return yaw;
}
#include "shoal.h"
#include "shipcourse.h"
static __attribute__((noinline)) void shell_steer(Game *g,Mob *m,int i){
    Vec *a=&m->at;
    Fx x=g->player.at.x-a->x,z=g->player.at.z-a->z;
    Fx far=largest(x,z);
    m->vx=m->vy=m->vz=0;
    m->state&=~(MOVE|PANIC|JUMPING);
    int old=shell_face(m);
    int face=shell_perch(g->world,a->x>>16,a->y>>16,a->z>>16,old);
    if(face<0){
        /* Try five nearby positions on a tick, matching the supplied
         * behavior. Stagger retry work only for distant shulkers. */
        m->state&=~PURSUE;m->timer=0;shell_set(m,old,0);
        if(far<=UNIT(16)||!((g->ticks+i)&3))shell_warp(g,m);
        return;
    }
    int step=old==face?shell_step(m):0;
    if(old!=face){m->state&=~PURSUE;m->timer=0;}
    if(g->creative||!g->player.hp||far>UNIT(16)||mag(g->player.at.y-a->y)>UNIT(16)||
       (benefit(g,EF_INVISIBILITY)&&!g->temper[i]&&far>UNIT(3))||!sight(g,m)){
        m->state&=~PURSUE;m->timer=0;
        if(step)step--;
    }else{
        if(step<8)step++;
        /* Project the target onto the local floor before aiming. */
        Fx dy=g->player.at.y-g->eye_drop-a->y-HALF;
        Fx u=face==SHELL_EAST?-dy:face==SHELL_WEST?dy:x;
        Fx v=face==SHELL_DOWN?-z:face==SHELL_SOUTH?-dy:face==SHELL_NORTH?dy:z;
        if(u||v)m->yaw=mob_heading(u,v);
        if(!(m->state&PURSUE)){m->state|=PURSUE;m->timer=20;}
        else if(m->timer)m->timer--;
        else{
            Vec d=shell_axis(face),start=*a;
            start.x+=d.x*(3*ONE/16);start.y+=HALF+d.y*(3*ONE/16);start.z+=d.z*(3*ONE/16);
            fly_item(g,start,(Vec){0},FL_LIFT,0,4,i+1);
            m->timer=30+10*(random_u(g)%9);
        }
    }
    shell_set(m,face,step);
}
static void steer(Game *g,Mob *m,int i){
    Vec *a=&m->at;int type=m->type;
    Fx x=g->player.at.x-a->x,z=g->player.at.z-a->z;
    Fx far=largest(x,z);
    if(type==BEAST_WITHER){wither_ai(g,m,i);return;}
    if(type==BEAST_SHULKER){shell_steer(g,m,i);return;}
    int hostile=enemy(type);
    if(far>UNIT(48)&&((g->ticks+i)&7))return;
    if(type==BEAST_BEE){bee_ai(g,i);return;}
    int avoid=type==CREEPER&&!g->fuse[i]?feline_escape(g,m):-1;
    if(avoid>=0)hostile=0;
    else if(type>=CREEPER&&new_behavior(g,m,i,far,&hostile))return;
    /* Daylight governs burning. A sheltered hostile still sees the player. */
    if(g->mode==RUN_BENCH&&(type==ZOMBIE||type==SKELETON))hostile=g->night||g->trials.owner[i];
    Animal *pet=g->animal+i;
    if(type==BEAST_WOLF||type==BEAST_POLAR_BEAR||type==BEAST_ZOMBIFIED_PIGLIN)
        hostile=g->temper[i]>0&&!(pet->flags&PET);
    if(type==BEAST_VILLAGER_ZOMBIE&&pet->cooldown)hostile=0;
    int tame=companion(type)&&(pet->flags&PET);
    if(tame&&!(pet->flags&(STAY|LEASHED))&&!(m->state&(PANIC|FLASH|FED))&&
       !g->impacts[i].step&&!g->temper[i]&&!g->condition[i].burning&&g->player.hp&&
       (far>=UNIT(12)||mag(g->player.at.y-EYE-a->y)>=UNIT(12))&&
       !((g->ticks+i)&15)&&regroup_pet(g,i))return;
    if(type==BEAST_PUFFERFISH&&!g->creative&&far<ONE+HALF&&mag(a->y+ONE-g->player.at.y)<ONE&&
       !((g->ticks+i)%25))apply_status(g,NULL,EF_POISON,1,60);
    if(type==BEAST_WANDERING_TRADER){
        if(!((g->ticks+i)&63))m->yaw=(m->yaw+871)&4095;
        m->state=MOVE;
    }else if(m->timer)m->timer--;
    if(m->timer<37)m->state&=~FLASH;
    if(avoid>=0){
        m->state=(m->state&~(PANIC|PURSUE))|MOVE;
        m->yaw=avoid;m->timer=6;
    }else if(tame&&(pet->flags&STAY)){
        m->state&=~(MOVE|PURSUE);g->chase[i]=0;
        if(far<UNIT(6)&&far>ONE/3){
            int da=((mob_heading(x,z)-m->yaw+2048)&4095)-2048;
            m->yaw=(m->yaw+limit(da,-82,82))&4095;
        }
    }else if(!m->timer&&type!=BEAST_WANDERING_TRADER){
        unsigned r=random_u(g);
        m->state&=(JUMPING|FED|SHORN);
        if((r&3)||hostile||type==ZOMBIE||type==SKELETON)m->state|=MOVE;
        m->yaw=(m->yaw+((r>>2)&2047)-1024)&4095;
        m->timer=20+(r>>14&63);
    }
    if(benefit(g,EF_INVISIBILITY)&&!g->temper[i]&&far>UNIT(3))hostile=0;
    if(hostile&&!g->creative&&far<UNIT(17)){
        int da=((mob_heading(x,z)-m->yaw+2048)&4095)-2048;
        m->yaw=(m->yaw+limit(da,-214,214))&4095;
        m->state|=PURSUE|MOVE;
        int ranged=traits[type]&RANGED;
        int range=ranged?(type==BEAST_GHAST?15:9):1;
        if(far<=UNIT(range)+ONE/4&&mag(a->y+EYE-g->player.at.y)<UNIT(ranged&&type>SPIDER?9:3)&&
           sight(g,m)){
            m->state&=~MOVE;
            if(type!=CREEPER&&!((g->ticks+i)%(ranged?44:19))){
                if(ranged){
                    Vec source=m->at;source.y+=type==SKELETON?EYE:ht[type]*3/4;
                    if(type==BEAST_EVOKER){
                        if((g->ticks+i)%88)summon(g,BEAST_VEX,(Vec){source.x+ONE,source.y,source.z},m->yaw);
                        else guard_hit(g,source,4,ATTACK_RANGED,m);
                    }else if(type==BEAST_GUARDIAN||type==BEAST_GUARDIAN_ELDER){
                        guard_hit(g,source,claw[type],ATTACK_RANGED,m);
                    }else{
                        int fire=type==BEAST_GHAST;
                        int id=lob(g,source,g->player.at,fire?FL_FIRE:FL_ARROW,fire?6:3,i+1);
                        if(id>0&&type==BEAST_WITCH){
                            Flying *f=g->flying+id-1;f->state=FL_POTION;
                            f->kind=POISON_SPLASH;f->value=0;
                        }
                    }
                }else{
                    int damage=claw[type]?claw[type]:2;
                    damage+=3*mob_status(g,i,EF_STRENGTH)-4*mob_status(g,i,EF_WEAKNESS);
                    int hp=g->player.hp;
                    int blocked=guard_hit(g,m->at,limit(damage,1,40),ATTACK_HIT,m);
                    if(!blocked&&g->player.hp>0&&g->player.hp<hp){
                        if(type==BEAST_CAVE_SPIDER)apply_status(g,NULL,EF_POISON,1,140);
                        if(type==BEAST_WITHERSKELETON)apply_status(g,NULL,EF_WITHERING,1,200);
                        if(type==BEAST_HUSK)g->vitals.hunger=400;
                    }
                    if(!m->type)return;
                }
            }
        }
    }else m->state&=~PURSUE;
    if((type==SKELETON||type==ZOMBIE||type==BEAST_STRAY||type==BEAST_VILLAGER_ZOMBIE||
        type==BEAST_DROWNED)&&!g->night&&g->mode!=RUN_BENCH&&!g->region&&!((g->ticks+i)%30)&&
        !precipitation_at(g,*a)&&!water(block(g->world,a->x>>16,a->y>>16,a->z>>16))&&outside_sky(g->world,*a)){
        g->condition[i].burning=39;
    }
    int leading=avoid>=0;
    if(type==BEAST_WOLF&&tame&&!g->creative&&g->player.hp&&far<UNIT(12)&&
       !(pet->flags&(STAY|LEASHED))&&!pet->growing&&!g->condition[i].burning&&
       !(m->state&(PANIC|FED))&&!g->impacts[i].step)leading=defend_owner(g,i);
    if(!leading&&!hostile&&g->mode!=RUN_BENCH&&!(m->state&PANIC)&&!(pet->flags&STAY)){
        Vec goal;
        int stop=herd_goal(g,i,&goal);
        if(stop){
            Fx dx=goal.x-a->x,dz=goal.z-a->z;
            int da=((mob_heading(dx,dz)-m->yaw+2048)&4095)-2048;
            m->yaw=(m->yaw+limit(da,-228,228))&4095;
            leading=1;m->state&=~MOVE;
            if(largest(dx,dz)>stop&&mag(da)<768)m->state|=MOVE;
        }
    }
    if(!leading&&(pet->flags&PET)&&!(traits[type]&EQUINE)&&!hostile){
        if((pet->flags&STAY)||far<UNIT(3))m->state&=~(MOVE|PURSUE);
        else{m->yaw=mob_heading(x,z);m->state|=MOVE|PURSUE;}
    }
    if(type==BEAST_FOX){
        /* Youngsters and fed pairs use the herd target first. A fox born
         * here trusts the player, but does not become a following pet. */
        int sheltered=!(m->state&(FED|PANIC|JUMPING))&&!leading&&!g->night&&!pet->growing;
        int wary=!(pet->fleece&FOX_TRUST)&&!g->crouched&&far<UNIT(7)&&
            mag(a->y+EYE-g->player.at.y)<UNIT(4);
        if(!leading&&wary&&!(m->state&(FED|PANIC))&&sight(g,m)){
            m->yaw=mob_heading(-x,-z);m->timer=16;
            m->state=(m->state&~ADMIRE)|MOVE|PANIC;
        }else if(sheltered&&!(m->state&MOVE)&&
                 ((m->state&ADMIRE)||!((g->ticks+i)&7))&&fox_den(g->world,*a)){
            m->state|=ADMIRE;
            m->timer=80;
        }else m->state&=~ADMIRE;
    }
    if(type==BEAST_PANDA&&(m->state&ADMIRE))m->state&=~MOVE;
    if(type==BEAST_DOLPHIN&&g->dive.owner==i+1&&lead_swimmer(g,i))return;
    Fx speed=(m->state&PANIC)?10814:(m->state&PURSUE)?7516:type==HEN?2970:2460;
    if(type>SPIDER&&!(m->state&PANIC))speed=(m->state&PURSUE)?pace[type]:pace[type]*3/5;
    if(type==BEAST_DOLPHIN&&g->dolphin==i+1)speed=dolphin_step(m,x,z);
    else if(leading)speed=7668;
    else if(g->shoal_rank[i]&&!(m->state&(PANIC|PURSUE))&&!g->impacts[i].step)
        speed=swim_with_school(g,i,speed);
    if(g->condition[i].mask){
        int n=20+4*mob_status(g,i,EF_SWIFTNESS)-3*mob_status(g,i,EF_SLOWNESS);
        speed=speed*limit(n,1,36)/20;
    }
    if(g->condition[i].slow)speed>>=2;
    int path=g->mode!=RUN_BENCH&&(m->state&PURSUE)&&(m->state&MOVE)&&
        !(m->state&PANIC)&&!(traits[type]&(SWIMS|WINGS_AI))&&type!=BEAST_DROWNED&&
        type!=BEAST_STRIDER;
    if(!path)g->chase[i]=0;
    else if(g->chase[i]>0){
        m->yaw=(g->chase[i]>>5)*1024;
        if(!((--g->chase[i])&31))g->chase[i]=0;
    }else if(g->chase[i]<0)g->chase[i]++;
    Fx vx=0,vz=0;
    if((m->state&MOVE)&&!g->impacts[i].step){
        vx=times(sinq(m->yaw),speed);vz=times(cosq(m->yaw),speed);
        if(far<52000&&!(m->state&PANIC)&&mag(g->player.at.y-a->y-EYE)<ONE){
            m->yaw=(m->yaw+1106)&4095;vx=vz=0;
        }
    }
    if(type>SPIDER&&((traits[type]&(WINGS_AI|SWIMS))||type==BEAST_DROWNED||type==BEAST_STRIDER)&&
       soar(g,i,vx,vz))return;
    if((type==BEAST_SLIME_BIG||type==BEAST_MAGMA_CUBE_BIG||type==BEAST_RABBIT)&&!(m->state&JUMPING)){
        if(!((g->ticks+i)%21)){m->vy=type==BEAST_RABBIT?14300:20300;m->state|=JUMPING;}
        else vx=vz=0;
    }
    int xx=a->x>>16,zz=a->z>>16,y=a->y>>16;
    int tall=1+(ht[type]>ONE)+(ht[type]>2*ONE);
    Kind body=block(g->world,xx,y,zz);
    if(magma(body)&&!(traits[type]&FIREPROOF)&&!mob_status(g,i,EF_FIRE_RESISTANCE))g->condition[i].burning=120;
    int blocked=0;
    Fx width=body_scale(g,i,radius[type]),height=body_scale(g,i,ht[type]);
    if(vx||vz){
        int nx=(a->x+vx+times(sinq(m->yaw),width))>>16;
        int nz=(a->z+vz+times(cosq(m->yaw),width))>>16;
        if(nx!=xx||nz!=zz){
            int goat=type==BEAST_GOAT&&!pet->growing;
            Fx next=find_floor(g->world,nx,nz,y,3,goat,tall);
            Fx diff=next-a->y;
            /* An adult goat can reach a two-block shelf. Check the full
             * takeoff column and landing headroom before leaving ground. */
            if(goat&&next&&diff>ONE+4096&&diff<=UNIT(2)&&!(m->state&JUMPING)){
                Vec land={UNIT(nx)+HALF,next,UNIT(nz)+HALF};
                if(body_blocked(g->world,*a,width,height+173056)||
                   body_blocked(g->world,land,width,height+173056-diff))blocked=1;
                else{m->vy=30000;m->state|=JUMPING;vx=vz=0;}
            }else if(!next||diff>(goat?UNIT(2):ONE+4096)||(diff< -ONE-16384&&!(m->state&JUMPING))){
                blocked=1;
            }else if(diff>ONE/4){
                if(!(m->state&JUMPING)){m->vy=20808;m->state|=JUMPING;}
                if(diff>0)vx=vz=0;
            }
        }
    }
    Fx px=a->x+vx,pz=a->z+vz;
    if(!blocked&&(vx||vz)&&(path||leading)&&!(m->state&JUMPING)&&
       body_blocked(g->world,(Vec){px,a->y,pz},width,height))blocked=1;
    if(blocked){
        px=a->x;pz=a->z;vx=vz=0;
        if(path){
            if(!g->chase[i])g->chase[i]=sidestep(g->world,*a,g->player.at,width,height,speed);
        }else{
            m->yaw=(m->yaw+1279+(random_u(g)&511))&4095;
            m->timer=18;
        }
    }
    if(!solid(block(g->world,px>>16,(a->y+ONE/4)>>16,pz>>16))){
        a->x=px;a->z=pz;
        if(vx||vz)m->phase=(m->phase+(speed>>4))&4095;
    }
    m->vx=vx;m->vz=vz;
    m->vy=limit(m->vy-2440,-32768,type==BEAST_GOAT?30000:24000);
    Fx lift=a->y+m->vy;
    if(m->vy>0&&solid(block(g->world,a->x>>16,(lift+ht[type])>>16,a->z>>16))){
        m->vy=0;lift=a->y;
    }
    Fx f=floor_top(g->world,a->x>>16,(lift-1)>>16,a->z>>16);
    if(!f)f=floor_top(g->world,a->x>>16,((lift-1)>>16)-1,a->z>>16);
    if(f&&lift<=f){lift=f;m->vy=0;m->state&=~JUMPING;}
    a->y=lift;
    if(a->y<0){market_forget(g->world,i);m->type=0;g->trials.owner[i]=0;g->named[i]=0;}
    if(type==SHEEP&&(m->state&SHORN)&&!(g->ticks&1023)&&block(g->world,xx,y-1,zz)==GRASS)m->state&=~SHORN;
}
void creatures(Game *g){
    int64_t t=ns();
    if(g->card.difficulty==PEACEFUL)apply_difficulty(g);
    else if(g->night&&!g->region&&((g->ticks&127)==1||g->ticks==2)){
        int active=0;
        for(int i=0;i<MAX_MOBS;i++)active+=enemy(g->mobs[i].type);
        int cap=g->card.difficulty==EASY_GAME?4:g->card.difficulty==HARD_GAME?9:6;
        if(active<cap){
            int angle=random_u(g)&4095;
            static const uint8_t hostile_set[]={ZOMBIE,SKELETON,SPIDER,CREEPER,ENDERMAN,ZOMBIE};
            near(g,hostile_set[active%6],(int)(sinq(angle)*11)>>16,(int)(cosq(angle)*11)>>16,angle+2048);
        }
    }
    if(g->mode!=RUN_BENCH){wildlife(g);conditions(g);village_tick(g);realm_tick(g);flights(g);}
    if(g->mode!=RUN_BENCH&&!(g->ticks%10))school_fish(g);
    if(g->mode!=RUN_BENCH)swim_partner(g);
    for(int i=0;i<MAX_MOBS;i++){
        int t0=g->mobs[i].type;
        if(steed(t0)&&g->extra.riding){
            Ride *r=g->extra.rides+g->extra.riding-1;
            if(r->kind==SADDLE&&r->pad==i+1)continue;
        }
        if(t0&&t0!=VILLAGER&&t0!=GOLEM)steer(g,g->mobs+i,i);
    }
    collect_drops(g);
    g->ai_ns+=ns()-t;g->ai_ticks++;
}
