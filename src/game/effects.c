/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Rare item interactions run at the 20 Hz simulation clock. No room
 * for per-node timers in the voxel array. Ice uses the existing delayed
 * growth list, whose positions are remapped on SD column evictions. */
#include "play.h"
#include <stdlib.h>
#include <string.h>
static void absorb(Game *g,int points,int ticks){
    if(g->vitals.absorption<=points){
        g->vitals.absorption=points;
        g->vitals.expires=ticks;
    }
}
int save_totem(Game *g){
    Stack *slot=selected(g)->kind==TOTEM?selected(g):&g->extra.pack.offhand;
    if(slot->kind!=TOTEM)return 0;
    take(slot,1);g->vitals=(Vitals){0};
    memset(g->extra.pack.effect,0,sizeof g->extra.pack.effect);
    g->extra.pack.regen=g->extra.pack.fire=g->extra.strength=g->extra.speed=0;
    apply_status(g,NULL,EF_REGENERATION,2,900);
    apply_status(g,NULL,EF_FIRE_RESISTANCE,1,800);
    absorb(g,8,100);
    Player *p=&g->player;
    p->hp=1;p->recovery=30;p->air=300;p->fall=0;
    g->totem=40;play_sfx(FX_CRAFT);last_message(g,"Totem of Undying");
    return 1;
}
void food_effect(Game *g,Kind k){
    switch(k){
    case GOLD_APPLE:
        apply_status(g,NULL,EF_REGENERATION,2,100);absorb(g,4,2400);break;
    case GOLD_FRUIT:
        apply_status(g,NULL,EF_REGENERATION,2,400);
        apply_status(g,NULL,EF_RESISTANCE,1,6000);
        apply_status(g,NULL,EF_FIRE_RESISTANCE,1,6000);
        absorb(g,16,2400);break;
    case PUFFER:
        apply_status(g,NULL,EF_POISON,2,1200);
        g->vitals.nausea=300;g->vitals.hunger=300;break;
    case SPIDER_EYE:apply_status(g,NULL,EF_POISON,1,100);break;
    case TUBER_TOXIC:if(random_u(g)%5<3)apply_status(g,NULL,EF_POISON,1,100);break;
    case CHORUS_FOOD:{
        Vec start=g->player.at;
        for(int t=0;t<16;t++){
            int x=(start.x>>16)+(int)(random_u(g)%17)-8,z=(start.z>>16)+(int)(random_u(g)%17)-8;
            int feet=(start.y-EYE)>>16;
            for(int y=feet+8;y>=feet-8;y--){
                if(!solid(block(g->world,x,y-1,z))||liquid(block(g->world,x,y,z)))continue;
                Vec dst={UNIT(x)+HALF,UNIT(y)+EYE,UNIT(z)+HALF};
                if(collision(g->world,dst))continue;
                g->player.at=dst;g->player.fall=g->player.vel=0;
                g->extra.riding=0;play_sfx(FX_POP);return;
            }
        }
        break;
    }
    case FLESH:if(random_u(g)%5)g->vitals.hunger=600;break;
    case CHICKEN:if(random_u(g)%10<3)g->vitals.hunger=600;break;
    }
}
int thaw(Game *g,int x,int y,int z){
    Level *w=g->world;Kind k=block(w,x,y,z);
    if(k<FROST||k>FROST+3)return 0;
    int pos=address(w,x,y,z);
    if(k==FROST+3||!plan_growth(g,pos,20+(random_u(g)&31)))return place(w,x,y,z,WATER);
    return place(w,x,y,z,k+1);
}
static void frost(Game *g,int radius){
    Player *p=&g->player;
    if(!p->ground||p->fly||g->extra.riding)return;
    int x=p->at.x>>16,y=(p->at.y-EYE-1024)>>16,z=p->at.z>>16;
    Level *w=g->world;
    int pos=within(w,x,y,z)?address(w,x,y,z):-1;
    if(pos<0||(g->frozen_at==pos+1&&(g->ticks&15)))return;
    g->frozen_at=pos+1;
    for(int k=-radius;k<=radius;k++)for(int j=-radius;j<=radius;j++){
        if(k*k+j*j>radius*radius)continue;
        int ax=x+k,az=z+j;
        if(block(w,ax,y,az)!=WATER||block(w,ax,y+1,az)!=AIR)continue;
        if(!plan_growth(g,address(w,ax,y,az),45+(random_u(g)&31)))return;
        if(place(w,ax,y,az,FROST))g->auto_save=1;
    }
}
void extra_tick(Game *g){
    Vitals *v=&g->vitals;
    if(g->totem)g->totem--;
    uint16_t *time=&g->extra.pack.haste;
    if(*time)*time=(*time&32767)<=1?0:*time-1;
    if(g->flash)g->flash--;
    if(v->expires&&!--v->expires)v->absorption=0;
    if(g->trail.delay)g->trail.delay--;
    if(g->trail.boost)g->trail.boost--;
    if(v->hunger){v->hunger--;exert(g,COST_HUNGER);}
    if(v->nausea)v->nausea--;
    if(v->jet&&!--v->jet){v->impulse=v->vertical=v->jet_yaw=0;}
    int level=bonus(g->armor[3],EN_FROST_WALKER);
    if(level)frost(g,2+level);
}
/* One small contact step, then five 20 Hz steps. The weights sum to
 * 12/32 of a block per level, preserving the previous total distance.
 * Sweep the whole body in <= 1/8-block increments. Independent axes
 * let an angled impact slide along a wall instead of crossing it. */
void push_tick(Game *g,int i){
    static const uint8_t weight[]={1,3,3,2,2,1};
    Mob *m=g->mobs+i;Impact *h=g->impacts+i;
    if(!m->type||h->step>=sizeof weight){h->step=0;h->turn=0;return;}
    if(g->extra.riding){
        const Ride *r=g->extra.rides+g->extra.riding-1;
        if(r->kind==SADDLE&&r->pad==i+1){h->step=0;h->turn=0;return;}
    }
    /* Drop the visual turn before replacing the previous contact point. */
    if(h->turn&&(h->step>=5||h->kind!=m->type||h->heading!=m->yaw||!same_push(m->at,h)))h->turn=0;
    Fx length=h->strength*(ONE/32);
    Fx dx=times(sinq(h->heading),length),dz=times(cosq(h->heading),length);
    Fx r=body_scale(g,i,mob_width(m->type)),height=body_scale(g,i,mob_height(m->type));
    h->before=m->at;
    for(int n=weight[h->step++];n>0;n--){
        if(dx){
            Vec p=m->at;p.x+=dx;
            if(body_blocked(g->world,p,r,height))dx=0;else m->at.x=p.x;
        }
        if(dz){
            Vec p=m->at;p.z+=dz;
            if(body_blocked(g->world,p,r,height))dz=0;else m->at.z=p.z;
        }
        if(!dx&&!dz)break;
    }
}
void knockback(Game *g,Mob *m,int n,int yaw){
    if(m->type==BEAST_SHULKER)return;
    if(n<=0||!m->type||m->type==BEAST_WITHER)return;
    int i=m-g->mobs;
    Impact *h=g->impacts+i;
    h->heading=yaw&4095;h->strength=limit(n,1,4);h->step=0;h->turn=0;
    push_tick(g,i);
    m->vy=limit(m->vy+4096*h->strength,0,24000);
}
/* Charged, grounded sword attacks can catch other hostiles beside the
 * original target. This is one swing, with one durability and recovery
 * charge. Never extend it through a wall or onto a pet or farm animal. */
static void sweep_hostiles(Game *g,Mob *primary,Vec center){
    const Player *p=&g->player;
    Fx sn=sinq(p->yaw),cs=cosq(p->yaw);
    for(int i=0;i<MAX_MOBS;i++){
        Mob *m=g->mobs+i;
        if(m==primary||!m->type||!enemy(m->type)||g->impacts[i].wait||
           (g->animal[i].flags&PET)||abs(m->at.y-center.y)>ONE||
           abs(m->at.x-center.x)>ONE+HALF||abs(m->at.z-center.z)>ONE+HALF)continue;
        Fx x=m->at.x-p->at.x,z=m->at.z-p->at.z;
        if(times(x,sn)+times(z,cs)<=0||(int64_t)x*x+(int64_t)z*z>(int64_t)UNIT(3)*UNIT(3)||
           !sight(g,m))continue;
        int hp=m->hp;
        harm_mob(g,m,1);
        if(!m->type||hp<=m->hp)continue;
        g->impacts[i]=(Impact){.kind=m->type,.wait=10,.damage=1,.flash=4};
        knockback(g,m,1,bearing(x,z));
    }
}
void hit_mob(Game *g,Mob *m){
    Stack s=*selected(g);int type=m->type;
    if(!type)return;
    Impact *hit=&g->impacts[m-g->mobs];
    if(hit->wait&&hit->kind==type&&g->attack_wait)return;
    int sprint=g->run&&charged_attack(g)&&!g->player.fly&&!g->extra.riding;
    int sweep=item[s.kind].dig==DIG_SWORD&&(item[s.kind].flags&TOOL)&&
        charged_attack(g)&&g->player.ground&&!g->run&&!g->player.fly&&
        !g->extra.riding&&!g->gliding&&!g->underwater;
    Vec center=m->at;
    int power=strike_power(g,bound(item[s.kind].damage,1,24));
    if(traits[type]&UNDEAD)power+=5*bonus(s,EN_SMITE)/2;
    int bane=(traits[type]&BUG)?bonus(s,EN_BANE_OF_ARTHROPODS):0;
    if(bane)power+=5*bane/2;
    if(base_kind(s.kind)==TRIDENT&&water(block(g->world,m->at.x>>16,m->at.y>>16,m->at.z>>16)))
        power+=5*bonus(s,EN_IMPALING)/2;
    if(hit->wait&&hit->kind==type){
        if(power<=hit->damage)return;
        int previous=hit->damage;hit->damage=power;power-=previous;
    }else *hit=(Impact){.kind=type,.wait=10,.damage=power,.flash=hit->flash};
    Condition *c=&g->condition[m-g->mobs];
    if(bane)c->slow=20+random_u(g)%(11*bane);
    int burn=bonus(s,EN_FIRE_ASPECT);
    if(burn&&!(traits[type]&FIREPROOF)&&!c->status[EF_FIRE_RESISTANCE].time)c->burning=80*burn;
    int hp=m->hp,yaw=m->yaw;
    harm_mob(g,m,power);
    if(hp>m->hp){
        if(m->type)pet_threat(g,m);
        if(sweep)sweep_hostiles(g,m,center);
        if(m->type){
            knockback(g,m,1+sprint+bonus(s,EN_KNOCKBACK),g->player.yaw);
            /* AI faces away immediately. Only ease the visible turn on
             * the four common animals after a nonlethal melee hit. */
            if(type<=HEN&&hit->step)hit->turn=((yaw-m->yaw+2048)&4095)-2048;
        }
        if(sprint){
            g->run=g->sprint_latch=0;
            g->motion_x=times(g->motion_x,39322);g->motion_z=times(g->motion_z,39322);
        }
    }
    /* Looting on the last use applies to the main target and the whole
     * sweep. Then commit one durability charge for the accepted swing. */
    finish_strike(g);
}

/* The fishing tables are defined in the supplied mcl_fishing/init.lua.
 * Store the four proportions as integer tenths of a percent. */
int fishing_pool(int luck,int roll){
    static const uint16_t fish[]={850,848,847,845},junk[]={100,81,61,42};
    if(luck<0)return roll<850?0:roll<985?1:2;
    int n=limit(luck,0,3);
    return roll<fish[n]?0:roll<fish[n]+junk[n]?1:2;
}
Stack fishing_reward(Game *g){
    int luck=bonus(*selected(g),EN_LUCK_OF_THE_SEA)+benefit(g,EF_LUCK)-benefit(g,EF_BAD_LUCK);
    int pool=fishing_pool(luck,random_u(g)%1000);
    unsigned v=random_u(g);
    if(!pool){
        v%=100;
        return (Stack){.kind=v<60?RAW_FISH:v<85?RAW_SALMON:v<87?RAW_CLOWN:PUFFER,.n=1};
    }
    Stack s={.n=1};
    if(pool==1){
        static const struct {uint16_t k;unsigned weight;} list[]={
            {BOWL,10},{ROD,2},{MCL_LEATHER,10},{FISH_BOOT,10},{FLESH,10},{STICK,5},{THREAD,15},
            {WATER_FLASK,10},{MCL_BONE,10},{INK_SAC,1}};
        /* Bamboo joins the junk pool only at a jungle bobber. All
         * waters retain the same fish proportions and RNG schedule. */
        int b=g->casting?current_biome(g,g->cast_at.x>>16,(g->cast_at.y>>16)-1,g->cast_at.z>>16):-1;
        int jungle=b==BIO_JUNGLE||b==BIO_SPARSE_JUNGLE||b==BIO_BAMBOO_JUNGLE;
        v%=jungle?93:83;
        if(v>=83)return (Stack){.kind=BAMBOO,.n=1};
        for(unsigned i=0;i<sizeof list/sizeof *list;i++){
            if(v<list[i].weight){s.kind=list[i].k;break;}
            v-=list[i].weight;
        }
        if(s.kind==INK_SAC)s.n=10;
    }else{
        static const Kind loot[]={BOW,BOOK,ROD,NAMETAG,SADDLE,WATERLILY,NAUTILUS};
        s.kind=loot[v%7];
        if(s.kind==BOOK||s.kind==BOW||s.kind==ROD){
            int j=1+random_u(g)%(EN_COUNT-1);
            for(int i=1;i<EN_COUNT;i++,j=j+1==EN_COUNT?1:j+1){
                if(!(spells[j].flags&CURSE)&&add_charm(&s,j,spells[j].cap))break;
            }
        }
    }
    int cap=item[s.kind].uses;
    if(cap){
        int base=pool==1?cap/10:cap*3/4;
        s.wear=base+random_u(g)%(cap-base);
    }
    return s;
}
int storm(const Game *g){
    /* Derive weather from world time so sleeping or restoring a save
     * cannot consume simulation RNG, and leave diagnostics repeatable. */
    return !g->region&&g->mode!=RUN_BENCH&&!g->day_mode&&
        (g->clock+(dice(g->seed)%24000))%24000<1200;
}
/* A single weather front crosses the world. Precipitation depends on
 * the spot receiving it. Use the local biome, then absolute elevation
 * for the snow line. Old generation rules retain their global storms. */
int precipitation_at(const Game *g,Vec at){
    if(!storm(g))return SKY_DRY;
    int y=at.y>>16,b=current_biome(g,at.x>>16,y,at.z>>16);
    switch(b){
    case BIO_DESERT:case BIO_BADLANDS:case BIO_ERODED_BADLANDS:case BIO_WOODED_BADLANDS:
    case BIO_SAVANNA:case BIO_SAVANNA_PLATEAU:case BIO_WINDSWEPT_SAVANNA:case BIO_THE_VOID:
    case BIO_DEEP_DARK:case BIO_DRIPSTONE_CAVES:case BIO_ICE_CAVES:case BIO_LUSH_CAVES:
    case BIO_SULFUR_CAVES:return SKY_DRY;
    case BIO_SNOWY_PLAINS:case BIO_SNOWY_TAIGA:case BIO_SNOWY_BEACH:case BIO_SNOWY_SLOPES:
    case BIO_GROVE:case BIO_ICE_SPIKES:case BIO_FROZEN_RIVER:case BIO_FROZEN_OCEAN:
    case BIO_DEEP_FROZEN_OCEAN:case BIO_JAGGED_PEAKS:case BIO_FROZEN_PEAKS:return SKY_SNOW;
    case BIO_STONY_SHORE:case BIO_WINDSWEPT_HILLS:case BIO_WINDSWEPT_FOREST:
    case BIO_WINDSWEPT_GRAVELLY_HILLS:return y+WORLD_FLOOR>120?SKY_SNOW:SKY_RAIN;
    case BIO_TAIGA:case BIO_OLD_GROWTH_SPRUCE_TAIGA:return y+WORLD_FLOOR>160?SKY_SNOW:SKY_RAIN;
    case BIO_OLD_GROWTH_PINE_TAIGA:return y+WORLD_FLOOR>200?SKY_SNOW:SKY_RAIN;
    default:return SKY_RAIN;
    }
}
/* Visual opacity and weather protection differ. Windows and tree
 * canopies shed water too. Never decide simulation from an FX toggle. */
int wet_sky(const Game *g,Vec p){
    int sky=precipitation_at(g,p);
    if(sky==SKY_DRY)return SKY_DRY;
    const Level *w=g->world;
    int x=p.x>>16,z=p.z>>16;
    for(int y=(p.y>>16)+1;y<w->h;y++){
        Kind k=block(w,x,y,z);
        if(k&&(solid(k)||liquid(k)||(item[k].flags&LEAF)))return SKY_DRY;
    }
    return sky;
}
/* Presentation follows local climate and the same weather front as
 * simulation. Changing the effects toggle cannot affect world state. */
int local_weather(const Game *g){
    if(!(g->visuals&WEATHER_FX))return SKY_DRY;
    const Level *w=g->world;
    if(w->land&&w->land->natural>=LAND_CLIMATE){
        Vec feet=g->player.at;feet.y-=EYE;
        return precipitation_at(g,feet);
    }
    if(!storm(g))return SKY_DRY;
    int x=g->player.at.x>>16,z=g->player.at.z>>16;
    int b=w->land?(w->land->natural?habitat:biome_at)(w->seed,w->land->ox+x,w->land->oz+z):
        g->world_id==MAP_WINTER||g->world_id==MAP_PINE||g->world_id==MAP_VILLAGE?TAIGA:
        g->world_id==MAP_SAVANNA?DESERT:PLAINS;
    if(b==DESERT)return SKY_DRY;
    int high=(g->player.at.y-EYE)>>16;
    return b==TAIGA||(b==MOUNTAINS&&high>=49)?SKY_SNOW:SKY_RAIN;
}
int outside_sky(Level *w,Vec p){
    int x=p.x>>16,z=p.z>>16;
    for(int y=(p.y>>16)+1;y<w->h;y++)if(opaque(block(w,x,y,z)))return 0;
    return 1;
}
