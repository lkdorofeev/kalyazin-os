/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Rare interactions and locomotion for the extended mobs_mc roster.
 * Runs in world ticks. Forest, village and ocean actors share the 40 slots.
 * A spawn or a bucket exchange commits only after a location is reserved. */
#include "play.h"
#include "mob_ai.h"
#include <stdlib.h>
#include <string.h>

static const Kind buckets[MOB_TYPES]={
    [BEAST_AXOLOTL]=BUCKET_AXOLOTL,[BEAST_COD]=BUCKET_COD,[BEAST_PUFFERFISH]=BUCKET_PUFFERFISH,
    [BEAST_SALMON]=BUCKET_SALMON,[BEAST_TROPICAL_FISH]=BUCKET_TROPICAL_FISH
};
static void exchange(Game *g,Stack *s,Kind k){
    use_swing(g,s);
    if(!g->creative&&s->n==1)*s=(Stack){.kind=k,.n=!!k};
    else{
        if(!g->creative)take(s,1);
        if(k&&(!g->creative||!possessions(g,k)))award(g,k,1,g->player.at);
    }
    g->auto_save=1;
}
static void clear_mob(Game *g,int i){
    leave_school(g,i);
    g->mobs[i]=(Mob){0};g->animal[i]=(Animal){0};g->named[i]=0;
    g->condition[i]=(Condition){0};g->temper[i]=0;g->fuse[i]=g->chase[i]=0;
}
int aquarium_from(Game *g,Aim a,Stack *hand){
    Kind k=hand->kind;
    if(!a.valid)return 0;
    if(k==BUCKET&&a.kind==POWDER_SNOW){
        if(place(g->world,a.x,a.y,a.z,AIR)){exchange(g,hand,POWDER_BUCKET);play_sfx(FX_STEP);}
        return 1;
    }
    if(k==POWDER_BUCKET){
        if(!block(g->world,a.px,a.py,a.pz)&&place(g->world,a.px,a.py,a.pz,POWDER_SNOW)){
            exchange(g,hand,g->creative?AIR:BUCKET);play_sfx(FX_STEP);
        }
        return 1;
    }
    if(k<BUCKET_AXOLOTL||k>BUCKET_TROPICAL_FISH)return 0;
    int t=0;
    for(int i=1;i<MOB_TYPES;i++)if(buckets[i]==k){t=i;break;}
    if(!t)return 0;
    int x=a.px,y=a.py,z=a.pz;Level *w=g->world;
    if(!within(w,x,y,z)||address(w,x,y,z)<0)return 1;
    Kind before=block(w,x,y,z);
    if(before&&!water(before)){last_message(g,"Choose a clear space");return 1;}
    int i=summon(g,t,(Vec){UNIT(x)+HALF,UNIT(y),UNIT(z)+HALF},g->player.yaw)-1;
    if(i<0){last_message(g,"No room to release this animal");return 1;}
    if(g->region!=NETHER&&before!=WATER&&!place(w,x,y,z,WATER)){
        clear_mob(g,i);return 1;
    }
    g->animal[i].flags=PERSIST;
    g->named[i]=hand->style;
    exchange(g,hand,g->creative?AIR:BUCKET);play_sfx(FX_SWIM);
    return 1;
}
static int pet_food(int t,Kind k){
    switch(t){
    case BEAST_CAT:case BEAST_OCELOT:return k==RAW_FISH||k==RAW_SALMON;
    case BEAST_WOLF:return k==MCL_BONE;
    case BEAST_PARROT:return k==SEEDS||k==BEET_SEED||k==PUMPKIN_SEED||k==MELON_SEED;
    case BEAST_LLAMA:case BEAST_TRADER_LLAMA:return k==GRAIN||k==HAY_BALE;
    default:return 0;
    }
}
/* Values from the supplied mobs_mc wolf_food table. Catalog IDs are
 * checked against their names by the companion route. */
static int wolf_meal(Kind k){
    enum { COD_DINNER=1217, SALMON_DINNER=1222,
        RABBIT_RAW=1511, STEAK_DINNER=1487, CHICKEN_DINNER=1488,
        MUTTON_DINNER=1489, PORK_DINNER=1490, RABBIT_DINNER=1491 };
    switch(k){
    case RAW_CLOWN:case PUFFER:return 1;
    case CHICKEN:case MUTTON:case RAW_FISH:case RAW_SALMON:return 2;
    case PORK:case BEEF:case RABBIT_RAW:return 3;
    case FLESH:return 4;
    case COD_DINNER:case RABBIT_DINNER:return 5;
    case CHICKEN_DINNER:case MUTTON_DINNER:case SALMON_DINNER:return 6;
    case STEAK_DINNER:case PORK_DINNER:return 8;
    case RABBIT_STEW:return 10;
    default:return 0;
    }
}
static int fodder(int t,Kind k){
    switch(t){
    case COW:case BEAST_MOOSHROOM:case SHEEP:case BEAST_GOAT:return k==GRAIN;
    case BEAST_BEE:return bee_flower(k);
    case BEAST_FOX:return k==SWEET||k==GLOW;
    case BEAST_PANDA:return k==BAMBOO;
    case HEN:return pet_food(BEAST_PARROT,k);
    case PIG:return k==CARROT||k==POTATO||k==BEETS;
    case BEAST_LLAMA:case BEAST_TRADER_LLAMA:return k==HAY_BALE;
    case BEAST_HORSE:case BEAST_DONKEY:return k==GOLD_CARROT||k==GOLD_APPLE||k==GOLD_FRUIT;
    case BEAST_WOLF:return wolf_meal(k)>0;
    case BEAST_CAT:case BEAST_OCELOT:return pet_food(t,k);
    case BEAST_AXOLOTL:return k==BUCKET_TROPICAL_FISH;
    case BEAST_RABBIT:return k==CARROT||k==GOLD_CARROT;
    case BEAST_STRIDER:return k==WARP_FUNGUS;
    default:return 0;
    }
}
static int mates(int t,int u){
    return t==u||(t==BEAST_DONKEY&&u==BEAST_HORSE)||(t==BEAST_HORSE&&u==BEAST_DONKEY);
}
static int nursery(const Game *g,const Mob *m,const Mob *other){
    Vec a=m->at,b=other->at;
    a.y+=HALF;b.y+=HALF;
    return clear_mob_path(g->world,a,b);
}
/* A fed pair seeks one another before looking for more food. A juvenile
 * follows the nearest adult unless the player is actively leading it. */
int herd_goal(Game *g,int i,Vec *destination){
    Mob *m=g->mobs+i;
    int t=m->type,fed=!!(m->state&FED),young=!!g->animal[i].growing;
    if(!fed&&!young&&!selected(g)->kind&&!g->extra.pack.offhand.kind)return 0;
    Vec p=g->player.at;
    if(!fed&&(fodder(t,selected(g)->kind)||fodder(t,g->extra.pack.offhand.kind))&&
       abs(p.x-m->at.x)<UNIT(10)&&abs(p.z-m->at.z)<UNIT(10)&&abs(p.y-EYE-m->at.y)<UNIT(4)&&sight(g,m)){
        if(t==BEAST_BEE)p.y-=HALF;
        *destination=p;return ONE+HALF;
    }
    if(!young&&!fed)return 0;
    Fx nearest=UNIT(10);int found=0;
    for(int j=0;j<MAX_MOBS;j++){
        Mob *r=g->mobs+j;
        if(j==i||!r->type||g->animal[j].growing||abs(r->at.y-m->at.y)>UNIT(3))continue;
        if(fed?(!(r->state&FED)||!mates(t,r->type)):
            (r->type!=t&&!(t==BEAST_MULE&&(r->type==BEAST_HORSE||r->type==BEAST_DONKEY))))continue;
        Fx x=abs(r->at.x-m->at.x),z=abs(r->at.z-m->at.z),d=x>z?x:z;
        if(d<nearest&&nursery(g,m,r)){
            nearest=d;*destination=r->at;found=1;
        }
    }
    return found?(fed?ONE+HALF:UNIT(2)):0;
}
static void pair_animals(Game *g,Mob *m,Animal *pet,int notify){
    int type=m->type;
    for(int i=0;i<MAX_MOBS;i++){
        Mob *mate=g->mobs+i;
        if(mate==m||!mate->type||!(mate->state&FED)||!mates(type,mate->type)||
           abs(mate->at.x-m->at.x)>UNIT(2)+HALF||abs(mate->at.y-m->at.y)>ONE||
           abs(mate->at.z-m->at.z)>UNIT(2)+HALF||!nursery(g,m,mate))continue;
        int mixed=type!=mate->type;
        int baby=mixed?BEAST_MULE:type;
        for(int d=0;d<8;d++){
            int cell=d+(d>=4);Vec point=m->at;point.x+=(cell%3-1)*ONE;point.z+=(cell/3-1)*ONE;
            int x=point.x>>16,y=point.y>>16,z=point.z>>16;
            if(!within(g->world,x,y,z)||solid(block(g->world,x,y,z)))continue;
            if(baby!=BEAST_BEE&&((traits[baby]&SWIMS)?!water(block(g->world,x,y,z)):!solid(block(g->world,x,y-1,z))))continue;
            if((!(traits[baby]&SWIMS)&&liquid(block(g->world,x,y,z)))||
               body_blocked(g->world,point,times(mob_width(baby),YOUNG_SCALE),times(mob_height(baby),YOUNG_SCALE)))continue;
            int j=summon(g,baby,point,m->yaw)-1;
            if(j<0)continue;
            Animal *child=g->animal+j;
            child->growing=24000;child->flags=PERSIST|(pet->flags&PET);
            if(baby==BEAST_WOLF)g->mobs[j].hp=creature_max_hp(g,j);
            child->fleece=random_u(g)&1?pet->fleece:g->animal[i].fleece;
            if(baby==BEAST_BEE)child->fleece=0;
            if(baby==BEAST_FOX)child->fleece|=FOX_TRUST;
            m->state&=~FED;mate->state&=~FED;pet->cooldown=g->animal[i].cooldown=6000;
            g->auto_save=1;
            if(!g->creative)summon_xp(g,m->at,1+(random_u(g)&3));
            last_message(g,mixed?"A baby mule":"A new baby");return;
        }
        if(notify)last_message(g,"The pair needs more space");
        return;
    }
}
/* Check the grove on a feeding interaction only, never during normal
 * pathfinding. Count bamboo stalk blocks, not sugar cane or young shoots. */
static int near_bamboo(const Level *w,Vec p){
    int cx=p.x>>16,cy=p.y>>16,cz=p.z>>16,n=0;
    for(int x=cx-5;x<=cx+5;x++)for(int z=cz-5;z<=cz+5;z++){
        if(!within(w,x,cy,z))continue;
        for(int y=limit(cy-2,0,w->h);y<=cy+5&&y<w->h;y++){
            Kind k=block(w,x,y,z);
            if(cane(k)&&++n==8)return 1;
        }
    }
    return 0;
}
/* Charge exactly the hand that supplied the item. A returned bowl or
 * bucket can replace its final item even with a full inventory. */
int tend_animal(Game *g,Mob *m,Stack *hand){
    Kind k=hand->kind;
    int i=m-g->mobs,t=m->type;Animal *pet=g->animal+i;
    if(k==NAMETAG){
        const char *name=name_text(g->world,hand->style);
        if(!*name){last_message(g,"Name this tag at an anvil");return 1;}
        if(g->named[i]!=hand->style){
            g->named[i]=hand->style;pet->flags|=PERSIST;g->auto_save=1;
            exchange(g,hand,0);play_sfx(FX_POP);
        }
        last_message(g,name);return 1;
    }
    /* The three fish in mobs_mc/dolphin.lua. Keep the player's fish
     * if no unopened wreck is reachable in the loaded water. */
    if(t==BEAST_DOLPHIN&&(k==RAW_FISH||k==RAW_SALMON||k==RAW_CLOWN)&&hand->n){
        if(g->dive.owner)return 1;
        if(guide_dolphin(g,i)){
            exchange(g,hand,AIR);
            g->auto_save=1;
            last_message(g,"Follow the dolphin");
        }else last_message(g,"No reachable wreck nearby");
        return 1;
    }
    int dairy=t==COW||t==BEAST_MOOSHROOM||t==BEAST_GOAT;
    if(pet->growing&&((k==BUCKET&&dairy)||
                       (k==BOWL&&t==BEAST_MOOSHROOM))){
        last_message(g,t==BEAST_GOAT?"This kid is still growing":"This calf is still growing");return 1;
    }
    if(k==BUCKET&&dairy){
        exchange(g,hand,MILK);play_sfx(FX_POP);return 1;
    }
    if((k==WATER_BUCKET||k==RIVER_BUCKET)&&buckets[t]){
        Stack caught={.kind=buckets[t],.n=1,.style=g->named[i]};
        if(!caught.style)exchange(g,hand,caught.kind);
        else{
            /* Preserve identity even when an unlabelled bucket of this
             * species is already in the bag. Reserve space before capture. */
            if(!g->creative&&hand->n==1){
                use_swing(g,hand);*hand=caught;
            }else{
                if(!add_stack(g->bag,BAG,caught)){
                    last_message(g,"Make room for the bucket");return 1;
                }
                use_swing(g,hand);
                if(!g->creative)take(hand,1);
            }
            g->auto_save=1;
        }
        clear_mob(g,i);play_sfx(FX_SWIM);return 1;
    }
    if(companion(t)&&(pet->flags&PET)&&k>=BLACK_DYE&&k<=YELLOW_DYE){
        if(pet_dye(*pet)!=k-BLACK_DYE){
            pet->fleece=k-BLACK_DYE+1;
            exchange(g,hand,0);g->auto_save=1;play_sfx(FX_POP);
        }
        return 1;
    }
    if(t==SHEEP&&k>=BLACK_DYE&&k<=YELLOW_DYE){
        if(!(m->state&SHORN)&&fleece(*pet)!=BLACK_WOOL+(k-BLACK_DYE)*2){
            pet->fleece=k-BLACK_DYE+1;exchange(g,hand,0);play_sfx(FX_POP);
        }
        return 1;
    }
    if(t==BEAST_MOOSHROOM&&k==BOWL){
        exchange(g,hand,MUSHROOM_STEW);play_sfx(FX_POP);return 1;
    }
    if(base_kind(k)==MCL_SHEARS&&!pet->growing){
        if(t==SHEEP&&!(m->state&SHORN)){
            award(g,fleece(*pet),1+random_u(g)%3,m->at);m->state|=SHORN;
        }else if(t==BEAST_MOOSHROOM){
            award(g,MUSHROOM_RED,5,m->at);m->type=COW;m->hp=limit(m->hp,1,mob_hp(COW));
        }else return 0;
        use_swing(g,hand);wear_slot(g,hand,1);g->auto_save=1;play_sfx(FX_GRASS);return 1;
    }
    if(t==BEAST_VILLAGER_ZOMBIE&&k==GOLD_APPLE&&mob_status(g,i,EF_WEAKNESS)){
        if(!pet->cooldown){exchange(g,hand,0);pet->cooldown=3600;pet->flags|=PERSIST;
            last_message(g,"Curing   Keep the villager sheltered");}
        return 1;
    }
    if(t==GOLEM&&k==IRON&&m->hp<mob_hp(t)){
        exchange(g,hand,0);m->hp=limit(m->hp+25,1,mob_hp(t));play_sfx(FX_STONE);return 1;
    }
    if((traits[t]&EQUINE)&&horse_defense(k)){
        if(!armored_horse(t)){last_message(g,"This mount cannot wear horse armor");return 1;}
        if(!(pet->flags&PET)){last_message(g,"Tame first   K with an empty hand");return 1;}
        Kind old=pet->barding;pet->barding=k;exchange(g,hand,g->creative?AIR:old);
        last_message(g,item[k].title);play_sfx(FX_STONE);return 1;
    }
    if(!(pet->flags&PET)&&pet_food(t,k)){
        exchange(g,hand,0);pet->flags|=PET|PERSIST;m->hp=creature_max_hp(g,i);g->auto_save=1;
        if(t==BEAST_WOLF)g->temper[i]=0;
        if(companion(t))pet->fleece=0;
        last_message(g,"Tamed   K with empty hand to stay or follow");play_sfx(FX_EAT);return 1;
    }
    if((pet->flags&PET)&&!k&&!(traits[t]&EQUINE)){
        pet->flags^=STAY;
        if(companion(t)&&(pet->flags&STAY)){
            m->vx=m->vz=0;m->state&=~(MOVE|PURSUE);g->chase[i]=0;
        }
        g->auto_save=1;last_message(g,pet->flags&STAY?"Staying here":"Following you");return 1;
    }
    int healing=(traits[t]&EQUINE)&&(k==GRAIN||k==SUGAR||k==APPLE||k==HAY_BALE);
    if(!healing&&!fodder(t,k))return 0;
    if(t==BEAST_BEE&&(m->state&(SHORN|PURSUE)))return 0;
    int maximum=creature_max_hp(g,i);
    Kind remains=0;
    if(companion(t)){
        if(!(pet->flags&PET))return 0;
        if(k==RABBIT_STEW&&!g->creative)remains=BOWL;
        if(m->hp<maximum){
            m->hp=limit(m->hp+(t==BEAST_WOLF?wolf_meal(k):2),1,maximum);
            exchange(g,hand,remains);play_sfx(FX_EAT);
            return 1;
        }
    }
    if(t==BEAST_PANDA&&!pet->growing&&!pet->cooldown&&!near_bamboo(g->world,m->at)){
        if(m->hp==mob_hp(t)){
            last_message(g,"Grow eight bamboo blocks nearby first");return 1;
        }
        healing=1;
    }
    if(t==BEAST_WOLF&&!pet->growing&&(pet->flags&STAY)){
        last_message(g,"Let your wolf stand first");return 1;
    }
    if(pet->growing){
        pet->growing-=limit(pet->growing/10,1,pet->growing);
    }else if(!healing&&!pet->cooldown&&(!(traits[t]&EQUINE)||(pet->flags&PET))){
        pet->flags|=PERSIST;pet->cooldown=600;m->state|=FED;
        pair_animals(g,m,pet,1);
    }
    else if(m->hp==maximum){last_message(g,"Already fed");return 1;}
    if(t==BEAST_PANDA){
        m->state=(m->state&~(MOVE|PANIC))|ADMIRE;
        m->timer=40;
    }else if(t==BEAST_FOX)m->state&=~ADMIRE;
    exchange(g,hand,k==BUCKET_TROPICAL_FISH?WATER_BUCKET:remains);m->hp=maximum;play_sfx(FX_EAT);return 1;
}
int tame(Game *g,Mob *m,Kind k){
    return selected(g)->kind==k&&tend_animal(g,m,selected(g));
}


/* The four trial effects either react to a hit or trigger once at death.
 * Never touch the player's terrain, inventories or slots in online mode. */
static int status(const Game *g,Mob *m,int effect){
    return m?mob_status(g,m-g->mobs,effect):benefit(g,effect);
}
void potion_end(Game *g,Mob *m,int died){
    if(!died&&!status(g,m,EF_INFESTED))return;
    if(net_online())return;
    Vec p=m?m->at:g->player.at;if(!m)p.y-=EYE;
    int x=p.x>>16,z=p.z>>16,y=p.y>>16;
    if(!died){
        if((random_u(g)%10)==0&&(!m||m->type!=BEAST_SILVERFISH)){
            int n=1+(random_u(g)&1);
            for(int i=-2;i<=2&&n;i+=2)n-=add_mob(g,BEAST_SILVERFISH,x+i,z,y,i>0?3072:1024);
        }
        return;
    }
    if(status(g,m,EF_OOZING)&&(!m||m->type!=BEAST_SLIME_BIG)){
        add_mob(g,BEAST_SLIME_BIG,x-2,z,y,1024);add_mob(g,BEAST_SLIME_BIG,x+2,z,y,3072);
    }
    if(status(g,m,EF_WEAVING)&&(!m||!(traits[m->type]&BUG))){
        int n=2+(random_u(g)%2);
        for(int j=0;j<12&&n;j++){
            int a=x+(int)(random_u(g)%3)-1,b=z+(int)(random_u(g)%3)-1;
            if(!block(g->world,a,y,b)&&solid(block(g->world,a,y-1,b))&&place(g->world,a,y,b,WEB))n--;
        }
    }
    if(status(g,m,EF_WIND_CHARGED))gust(g,p);
}
void gust(Game *g,Vec p){
    for(int i=0;i<MAX_MOBS;i++){
        Mob *v=g->mobs+i;
        if(!v->type||abs(v->at.y-p.y)>UNIT(4)||abs(v->at.x-p.x)>UNIT(4)||abs(v->at.z-p.z)>UNIT(4))continue;
        knockback(g,v,3,bearing(v->at.x-p.x,v->at.z-p.z));v->vy=23500;
    }
    Player *a=&g->player;
    if(abs(a->at.y-EYE-p.y)<UNIT(4)&&abs(a->at.x-p.x)<UNIT(4)&&abs(a->at.z-p.z)<UNIT(4)){
        a->ground=0;a->vel=UNIT(11);a->fall=0;
    }
    play_sfx(FX_SWIM);
}
static int headroom(Level *w,int x,int z,Fx y,Fx height){
    int top=(y+height-1)>>16;
    if(!within(w,x,y>>16,z)||top>=w->h||address(w,x,y>>16,z)<0)return 0;
    for(int k=y>>16;k<=top;k++)if(solid(block(w,x,k,z)))return 0;
    return 1;
}
static inline int in_water(Kind k){return water(k)||wet_plant(k);}
int soar(Game *g,int i,Fx vx,Fx vz){
    Mob *m=g->mobs+i;int t=m->type;
    Vec *p=&m->at;Level *w=g->world;
    int x=p->x>>16,z=p->z>>16,y=p->y>>16;
    int wet=in_water(block(w,x,y,z)),flying=traits[t]&WINGS_AI;
    if(t==BEAST_STRIDER){
        if(!magma(block(w,x,y-1,z))&&!magma(block(w,x,y,z)))return 0;
        if(magma(block(w,x,y,z))&&headroom(w,x,z,UNIT(y+1),mob_height(t)))p->y=UNIT(++y);
        int a=(p->x+vx)>>16,b=(p->z+vz)>>16;
        Kind under=block(w,a,y-1,b);
        if((magma(under)||solid(under))&&headroom(w,a,b,p->y,mob_height(t))){
            p->x+=vx;p->z+=vz;m->phase+=284;m->vx=vx;m->vz=vz;
        }else m->yaw=(m->yaw+1440)&4095;
        m->vy=0;return 1;
    }
    if(!flying&&!wet){
        if(t==BEAST_DROWNED||t==BEAST_AXOLOTL)return 0;
        if(!((g->ticks+i)%17))m->vy=9600;
        if(!((g->ticks+i)%40)&&!mob_status(g,i,EF_WATER_BREATHING)){
            harm_mob(g,m,1);if(!m->type)return 1;
        }
        return 0;
    }
    Fx rise=sinq((int)(g->ticks*37+i*477))>>5;
    if(flying){
        int height=t==BEAST_GHAST?5:t==BEAST_BAT?3:2;
        Fx target=g->player.at.y-EYE+UNIT(height);
        if(t==BEAST_VEX&&(m->state&PURSUE))target=g->player.at.y-HALF;
        else if(t==BEAST_PARROT&&(g->animal[i].flags&STAY))target=0;
        rise+=limit((target-p->y)>>3,-4200,4200);
    }else if(t==BEAST_DOLPHIN&&g->dolphin==i+1){
        rise=limit((g->player.at.y-HALF-p->y)/6+rise/2,-7000,7000);
    }else if(t==BEAST_DROWNED&&(m->state&PURSUE)){
        rise=limit((g->player.at.y-EYE-p->y)>>3,-3200,3200);
    }
    if(g->shoal_rank[i]&&g->shoal[i]&&!(m->state&PANIC)){
        const Mob *leader=&g->mobs[g->shoal[i]-1];
        if(leader->type==t)rise=limit((leader->at.y-p->y)/8+(rise>>1),-3200,3200);
    }
    int ax=(p->x+vx)>>16,az=(p->z+vz)>>16;Fx dy=p->y+rise;
    if(headroom(w,x,z,dy,mob_height(t))&&(flying||in_water(block(w,x,dy>>16,z))))p->y=dy;
    else rise=0;
    if(headroom(w,ax,az,p->y,mob_height(t))&&(flying||in_water(block(w,ax,p->y>>16,az)))){
        p->x+=vx;p->z+=vz;
    }else{vx=vz=0;m->yaw=(m->yaw+1283)&4095;}
    m->vx=vx;m->vz=vz;m->vy=rise;
    m->phase=(m->phase+184)&4095;return 1;
}

/* The initial herd can be lost to predators or travel. Give the scarcest
 * food animals a turn before the extended roster fills its separate cap.
 * Never create livestock inside a building or over a cultivated field. */
static int graze(Game *g,int x,int y,int z,int yaw){
    int counts[HEN+1]={0},adults=0,free_slots=0;
    for(int i=0;i<MAX_MOBS;i++){
        int t=g->mobs[i].type;
        if(!t)free_slots++;
        else if(t<=HEN&&!g->animal[i].growing){counts[t]++;adults++;}
    }
    if(free_slots<6||adults>=12)return 0;
    int kind=PIG;
    for(int j=PIG+1;j<=HEN;j++)if(counts[j]<counts[kind])kind=j;
    if(counts[kind]>=2)return 0;
    Level *w=g->world;
    for(int b=limit(y+5,1,w->h-3);b>y-7&&b>0;b--){
        Kind surface=block(w,x,b,z);
        if(liquid(surface))return 0;
        if(!solid(surface)||surface==SNOW_DUST)continue;
        if(surface!=GRASS||!outside_sky(w,(Vec){UNIT(x),UNIT(b),UNIT(z)}))return 0;
        if(w->h==LAND_TALL){
            int zone=current_biome(g,x,b+1,z);
            if(zone==BIO_MUSHROOM_FIELDS||zone==BIO_PALE_GARDEN||zone==BIO_THE_VOID||
               zone==BIO_DEEP_DARK||zone==BIO_LUSH_CAVES)return 0;
        }
        return add_mob(g,kind,x,z,b+1,yaw);
    }
    return 0;
}
/* The supplied mobs_mc spawn lists distinguish swimming species even
 * where their surface climates overlap. Always sample the water cell. */
static int school(int b,int pick,int night){
    switch(b){
    case BIO_DEEP_DARK:case BIO_THE_VOID:case BIO_MUSHROOM_FIELDS:return 0;
    case BIO_LUSH_CAVES:return pick<3?BEAST_AXOLOTL:pick<5?BEAST_TROPICAL_FISH:BEAST_GLOW_SQUID;
    case BIO_DRIPSTONE_CAVES:return night?BEAST_DROWNED:BEAST_GLOW_SQUID;
    case BIO_ICE_CAVES:case BIO_SULFUR_CAVES:return BEAST_GLOW_SQUID;
    case BIO_MANGROVE_SWAMP:return BEAST_TROPICAL_FISH;
    case BIO_WARM_OCEAN:
        return night?BEAST_DROWNED:pick<3?BEAST_TROPICAL_FISH:pick<5?BEAST_PUFFERFISH:BEAST_DOLPHIN;
    case BIO_LUKEWARM_OCEAN:case BIO_DEEP_LUKEWARM_OCEAN:
        return night?BEAST_DROWNED:pick<2?BEAST_COD:pick<4?BEAST_TROPICAL_FISH:
            pick==4?BEAST_PUFFERFISH:BEAST_DOLPHIN;
    case BIO_COLD_OCEAN:case BIO_DEEP_COLD_OCEAN:
        return night?BEAST_DROWNED:pick<3?BEAST_COD:pick<5?BEAST_SALMON:BEAST_SQUID;
    case BIO_RIVER:case BIO_FROZEN_RIVER:case BIO_FROZEN_OCEAN:case BIO_DEEP_FROZEN_OCEAN:
        return night?BEAST_DROWNED:pick<5?BEAST_SALMON:BEAST_SQUID;
    case BIO_OCEAN:case BIO_DEEP_OCEAN:
        return night?BEAST_DROWNED:pick<3?BEAST_COD:pick<5?BEAST_SQUID:BEAST_DOLPHIN;
    default:return 0;
    }
}
/* Initial groups and one-second replenishment use the same local
 * biome. Grazing livestock keep their own cap after initial placement. */
void biome_spawn(Game *g,int x,int y,int z,int yaw,int pick,int herd){
    Level *w=g->world;
    if(herd&&y<=SURFACE_SEA)y=SURFACE_SEA+1;
    if(!within(w,x,y,z)||address(w,x,y,z)<0)return;
    /* Sample at spawn height rather than the player's elevation. A
     * hillside may pass through several different cave systems. */
    int j=solid(block(w,x,y,z))?limit(y+4,0,w->h-1):y;
    for(;j>y-7&&j>0;j--){
        Kind k=block(w,x,j,z);
        if(solid(k)||liquid(k))break;
    }
    if(j<=y-7||j<=0)return;
    Kind floor=block(w,x,j,z);
    int feet=j+(!liquid(floor)&&floor!=SNOW_DUST);
    int b=current_biome(g,x,feet,z);
    if(b==BIO_THE_VOID||b==BIO_DEEP_DARK)return;
    int cave=b==BIO_LUSH_CAVES||b==BIO_ICE_CAVES||b==BIO_DRIPSTONE_CAVES||b==BIO_SULFUR_CAVES;
    int ice=b==BIO_FROZEN_OCEAN||b==BIO_DEEP_FROZEN_OCEAN||b==BIO_FROZEN_RIVER;
    int night=!herd&&g->night;
    /* Fish beneath an ice cap, with occasional bears on the surface. */
    if(ice&&pick<5&&!water(floor)){
        int depth=j;
        while(depth>j-6&&depth>1&&!water(block(w,x,depth,z)))depth--;
        if(water(block(w,x,depth,z)))j=depth;
    }
    if(water(block(w,x,j,z))){
        int t=school(b,pick,night);
        if(t&&headroom(w,x,z,UNIT(j),mob_height(t)))
            summon(g,t,(Vec){UNIT(x)+HALF,UNIT(j),UNIT(z)+HALF},yaw);
        return;
    }
    if(!cave&&feet<SURFACE_SEA-4&&!outside_sky(w,(Vec){UNIT(x),UNIT(feet),UNIT(z)}))return;
    /* Settlements are grassland. Give cats and trader llamas a local
     * source without scattering either across uninhabited plains. */
    if(!night&&!herd&&b==BIO_PLAINS&&(pick==3||pick==4)){
        int owner=pick==3?VILLAGER:BEAST_WANDERING_TRADER;
        for(int i=0;i<MAX_MOBS;i++){
            const Mob *m=g->mobs+i;
            if(m->type==owner&&abs((m->at.x>>16)-x)<13&&abs((m->at.z>>16)-z)<13&&
               abs((m->at.y>>16)-feet)<4){
                add_mob(g,pick==3?BEAST_CAT:BEAST_TRADER_LLAMA,x,z,j-2,yaw);
                return;
            }
        }
    }
    int t;
    if(b==BIO_MUSHROOM_FIELDS)t=BEAST_MOOSHROOM;
    else if(cave){
        static const uint8_t underground[]={BEAST_BAT,BEAST_SLIME_BIG,BEAST_CAVE_SPIDER,
            BEAST_BAT,BEAST_SILVERFISH,BEAST_BAT};
        t=underground[pick];
    }else if(night){
        static const uint8_t dark[]={BEAST_PILLAGER,BEAST_VILLAGER_ZOMBIE,BEAST_WITCH,
            BEAST_VILLAGER_ZOMBIE,BEAST_PILLAGER,BEAST_VINDICATOR};
        t=dark[pick];
        if(pick==0||pick==4){
            if(b==BIO_DESERT)t=BEAST_HUSK;
            else if(ice||b==BIO_SNOWY_PLAINS||b==BIO_ICE_SPIKES)t=BEAST_STRAY;
            else if(b==BIO_SWAMP||b==BIO_MANGROVE_SWAMP)t=BEAST_SLIME_BIG;
        }
    }else if(b==BIO_SNOWY_SLOPES||b==BIO_JAGGED_PEAKS||b==BIO_FROZEN_PEAKS)
        t=pick<4?BEAST_GOAT:BEAST_RABBIT;
    else if(ice||b==BIO_SNOWY_PLAINS||b==BIO_ICE_SPIKES)t=ice||pick>=4?BEAST_POLAR_BEAR:BEAST_RABBIT;
    else if(b==BIO_DESERT)t=BEAST_RABBIT;
    else if(b==BIO_BADLANDS||b==BIO_ERODED_BADLANDS||b==BIO_WOODED_BADLANDS)t=BEAST_WOLF;
    else if(b==BIO_PALE_GARDEN)return;
    else if(b==BIO_JUNGLE||b==BIO_BAMBOO_JUNGLE||b==BIO_SPARSE_JUNGLE)
        t=b==BIO_BAMBOO_JUNGLE&&(pick==0||pick==4||pick==5)?BEAST_PANDA:
          b==BIO_JUNGLE&&pick==5?BEAST_PANDA:
          pick<3?BEAST_PARROT:b==BIO_SPARSE_JUNGLE?BEAST_WOLF:BEAST_OCELOT;
    else if(b==BIO_TAIGA||b==BIO_SNOWY_TAIGA||b==BIO_OLD_GROWTH_SPRUCE_TAIGA||
            b==BIO_OLD_GROWTH_PINE_TAIGA||b==BIO_GROVE)
        t=pick<2?BEAST_WOLF:pick<4?BEAST_FOX:BEAST_RABBIT;
    else if(herd&&pick<4)t=PIG+pick;
    else if(b==BIO_FOREST||b==BIO_DARK_FOREST||b==BIO_DAPPLED_FOREST||b==BIO_WINDSWEPT_FOREST||
            b==BIO_BIRCH_FOREST||b==BIO_OLD_GROWTH_BIRCH_FOREST||b==BIO_FLOWER_FOREST)
        t=pick<3?BEAST_WOLF:BEAST_RABBIT;
    else if(b==BIO_WINDSWEPT_HILLS||b==BIO_WINDSWEPT_GRAVELLY_HILLS||b==BIO_STONY_PEAKS||
            b==BIO_MEADOW)t=pick<3?BEAST_LLAMA:BEAST_DONKEY;
    else if(b==BIO_SAVANNA||b==BIO_SAVANNA_PLATEAU||b==BIO_WINDSWEPT_SAVANNA)
        t=pick<3?BEAST_HORSE:pick<5?BEAST_DONKEY:BEAST_LLAMA;
    else if(b==BIO_PLAINS||b==BIO_SUNFLOWER_PLAINS)
        t=pick<3?BEAST_HORSE:pick<5?BEAST_DONKEY:BEAST_WANDERING_TRADER;
    else return;
    add_mob(g,t,x,z,j-2,yaw);
}
/* One candidate each second, selected using world seed and time, so the
 * new biomes never change benchmark RNG. Bound wild populations separately
 * from the total limit to leave room for citizens and player animals. */
static void populate(Game *g){
    if((g->ticks%20)!=9||g->mode==RUN_BENCH||g->world_id==MAP_FLAT)return;
    int active=0;
    for(int i=0;i<MAX_MOBS;i++){
        Mob *m=g->mobs+i;if(m->type<=SPIDER)continue;
        if(!g->animal[i].flags&&!g->animal[i].barding&&!(m->state&SHORN)&&
           (abs(m->at.x-g->player.at.x)>UNIT(48)||abs(m->at.z-g->player.at.z)>UNIT(48))){
            clear_mob(g,i);continue;
        }
        active++;
    }
    if(g->region==END&&g->world->land&&g->world->land->cities){
        if(g->extra.dragon.phase!=D_CLEAR||g->card.difficulty==PEACEFUL)return;
        int posts[24],n=spire_posts(g->world,g->player.at,posts,24);
        for(int j=0;j<n&&active<10;j++){
            int a,b,c;
            if(!located(g->world,posts[j],&a,&b,&c))continue;
            Vec pt={UNIT(a)+HALF,UNIT(b),UNIT(c)+HALF};
            if(abs(g->player.at.x-pt.x)<ONE&&abs(g->player.at.z-pt.z)<ONE&&
               abs(g->player.at.y-pt.y-EYE)<UNIT(2))continue;
            if(shell_perch(g->world,a,b,c,0)>=0&&summon(g,BEAST_SHULKER,pt,0))active++;
        }
        return;
    }
    uint32_t r=dice(g->seed+g->ticks/20);
    int a=r&4095,d=9+((r>>16)%10);
    int x=(g->player.at.x+d*sinq(a))>>16,z=(g->player.at.z+d*cosq(a))>>16;
    int y=(g->player.at.y-EYE)>>16;Level *w=g->world;
    if(!within(w,x,y,z)||address(w,x,y,z)<0)return;
    if(!g->region&&!g->night&&(g->ticks/20)%6==0&&graze(g,x,y,z,a+2048))return;
    if(active>=9)return;
    if(!g->region&&w->h==LAND_TALL){
        biome_spawn(g,x,y,z,a+2048,(r>>8)%6,0);
        return;
    }
    int biome=w->land?(w->land->natural?habitat:biome_at)(w->seed,w->land->ox+x,w->land->oz+z):
        g->world_id==MAP_WINTER||g->world_id==MAP_PINE||g->world_id==MAP_VILLAGE?TAIGA:PLAINS;
    static const uint8_t fauna[4][6]={
        {BEAST_HORSE,BEAST_RABBIT,BEAST_DONKEY,BEAST_CAT,BEAST_PARROT,BEAST_WANDERING_TRADER},
        {BEAST_RABBIT,BEAST_LLAMA,BEAST_RABBIT,BEAST_HUSK,BEAST_TRADER_LLAMA,BEAST_WANDERING_TRADER},
        {BEAST_WOLF,BEAST_RABBIT,BEAST_POLAR_BEAR,BEAST_RABBIT,BEAST_CAT,BEAST_WOLF},
        {BEAST_LLAMA,BEAST_DONKEY,BEAST_RABBIT,BEAST_WOLF,BEAST_LLAMA,BEAST_HORSE}
    };
    static const uint8_t night[]={BEAST_STRAY,BEAST_PILLAGER,BEAST_WITCH,BEAST_VILLAGER_ZOMBIE,BEAST_HUSK,BEAST_VINDICATOR};
    static const uint8_t cave[]={BEAST_BAT,BEAST_SLIME_BIG,BEAST_CAVE_SPIDER,BEAST_BAT,BEAST_SILVERFISH,BEAST_GLOW_SQUID};
    static const uint8_t pool[]={BEAST_COD,BEAST_SALMON,BEAST_TROPICAL_FISH,BEAST_SQUID,BEAST_AXOLOTL,BEAST_PUFFERFISH};
    static const uint8_t fiery[]={BEAST_PIGLIN_BRUTE,BEAST_MAGMA_CUBE_BIG,BEAST_HOGLIN,BEAST_GHAST,BEAST_WITHERSKELETON,BEAST_ZOMBIFIED_PIGLIN};
    int choice=(r>>8)%6;
    int t=g->region==NETHER?fiery[choice]:g->region==END?BEAST_ENDERMITE:
        g->night?night[choice]:fauna[biome][choice];
    if(g->region==END){if(g->extra.dragon.phase!=D_CLEAR||choice)return;t=BEAST_SHULKER;}
    if(!g->region&&!outside_sky(w,g->player.at)&&w->land&&y<25)t=cave[choice];
    for(int b=limit(y+4,0,w->h-1);b>y-6&&b>0;b--){
        Kind k=block(w,x,b,z);
        if(water(k)&&!g->region){
            if(t!=BEAST_GLOW_SQUID)t=g->night?BEAST_DROWNED:pool[choice];
            if(headroom(w,x,z,UNIT(b),mob_height(t)))summon(g,t,(Vec){UNIT(x)+HALF,UNIT(b),UNIT(z)+HALF},a+2048);
            return;
        }
        if(magma(k)&&g->region==NETHER){
            if(headroom(w,x,z,UNIT(b+1),mob_height(BEAST_STRIDER)))summon(g,BEAST_STRIDER,(Vec){UNIT(x)+HALF,UNIT(b+1),UNIT(z)+HALF},a);
            return;
        }
        if(solid(k))break;
    }
    if(t!=BEAST_GLOW_SQUID)add_mob(g,t,x,z,y+2,a+2048);
}
void wildlife(Game *g){
    populate(g);
    nearby_nests(g);
    for(int i=0;i<MAX_MOBS;i++){
        Mob *m=g->mobs+i;Animal *p=g->animal+i;
        if(!m->type||m->type==BEAST_WITHER)continue;
        if(p->growing)p->growing--;
        if(p->cooldown&&!--p->cooldown){
            if(m->type==BEAST_VILLAGER_ZOMBIE){
                m->type=VILLAGER;m->hp=mob_hp(VILLAGER);m->timer=8;m->state=0;
                market_cured(g,i);
                g->condition[i]=(Condition){0};g->auto_save=1;play_sfx(FX_POP);
            }else if(m->type==BEAST_WANDERING_TRADER){
                market_forget(g->world,i);
                m->timer=10;p->cooldown=12000;
            }else if(m->state&FED)m->state&=~FED;
        }
        if((m->state&FED)&&p->cooldown&&!((g->ticks+i)&7))pair_animals(g,m,p,0);
        if(m->type==HEN&&!(p->growing)&&!((g->ticks+341u*i)%7200))
            spawn_drop(g,m->at,(Stack){.kind=HEN_EGG,.n=1});
        if(m->type==BEAST_SNOWMAN&&!((g->ticks+i)&7)){
            int x=m->at.x>>16,y=m->at.y>>16,z=m->at.z>>16;
            if(!block(g->world,x,y,z)&&solid(block(g->world,x,y-1,z)))place(g->world,x,y,z,SNOW_DUST);
        }
    }
}
