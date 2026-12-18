/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Survival controls, save continuity and resource accounting. */
#include "play.h"
#include <stdio.h>
#include <string.h>
#define CHECK(q) do{if(!(q)){fprintf(stderr,"Wither check line %d failed %s\n",__LINE__,#q);return -1;}}while(0)
static int skull_at(Game *g,int x,int y,int z){
    g->player.at=(Vec){UNIT(x)+HALF,UNIT(y+1)+EYE+64,UNIT(z)+HALF};
    g->player.pitch=-994;g->player.yaw=0;
    g->aim=ray(g);
    CHECK(g->aim.valid&&g->aim.py==y&&use_action(g,0));
    return 0;
}
static int encounter(Game *g,int axis){
    Level *w=g->world;
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    memset(g->bag,0,sizeof g->bag);memset(g->flying,0,sizeof g->flying);
    g->player.slot=0;g->player.pitch=994;
    *selected(g)=(Stack){.kind=WITHER_HEAD,.n=4};
    CHECK(use_action(g,0)&&g->armor[0].kind==WITHER_HEAD&&g->armor[0].n==1&&selected(g)->n==3);
    CHECK(place(w,64,6,64,SOUL_SAND));
    for(int i=-1;i<=1;i++)CHECK(place(w,64+(1-axis)*i,7,64+axis*i,i?SOUL_SOIL:SOUL_SAND));
    for(int i=-1;i<=1;i++){
        CHECK(!skull_at(g,64+(1-axis)*i,8,64+axis*i));
        if(i<1)CHECK(!g->mobs[0].type&&selected(g)->n==1-i);
    }
    CHECK(!selected(g)->kind&&g->extra.pack.goals&WITHERING_HEIGHTS);
    CHECK(!block(w,64,6,64)&&!block(w,64,7,64)&&!block(w,64,8,64));
    Mob *m=g->mobs;
    CHECK(wither_visible(g)==0&&m->timer==200);
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(47)+HALF};
    g->player.pitch=0;
    for(int i=0;i<78;i++)wither_ai(g,m,0);
    harm_mob(g,m,10000);
    CHECK(m->type==BEAST_WITHER&&wither_health(m)==450&&m->timer==122);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(m->timer==122&&(m->state&W_SPAWN));
    for(int i=0;i<122;i++){g->ticks++;wither_ai(g,m,0);}
    CHECK(!(m->state&W_SPAWN)&&wither_health(m)==450&&!block(w,64,5,64));
    CHECK(g->player.hp==20);
    int fired=0,blue=0;
    for(int t=0;t<82;t++){
        g->ticks++;wither_ai(g,m,0);
        for(int j=0;j<MAX_FLYING;j++)if(g->flying[j].life&&g->flying[j].state==FL_SKULL){
            fired++;blue+=g->flying[j].pad;
            if(fired==4){
                CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
                CHECK(g->flying[j].life&&g->flying[j].pad==1);
            }
            g->flying[j].life=0;
        }
    }
    CHECK(fired==4&&blue==1);
    harm_mob(g,m,223);
    CHECK(wither_health(m)==227&&!(m->state&W_SHELL));
    harm_mob(g,m,3);
    CHECK(wither_health(m)==224&&(m->state&W_SHELL));
    wither_ai(g,m,0);
    int guards=0;
    for(int i=1;i<MAX_MOBS;i++)guards+=g->mobs[i].type==BEAST_WITHERSKELETON;
    CHECK(guards==4);
    Vec p=m->at;p.y+=ONE;
    CHECK(fly_item(g,p,(Vec){0},FL_ARROW,MCL_ARROW,10,0));flights(g);
    CHECK(wither_health(m)==224);
    harm_mob(g,m,1);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(wither_health(m)==223&&(m->state&W_SHELL));
    int wind=0,dash=0;
    for(int t=0;t<135;t++){
        g->ticks++;wither_ai(g,m,0);
        wind+=!!(m->state&W_WINDUP);dash+=!!(m->state&W_DASH);
    }
    CHECK(wind&&dash);
    harm_mob(g,m,223);
    int stars=0,xp=0;
    for(int i=0;i<MAX_DROPS;i++)if(g->drops[i].stack.kind==NETHER_STAR)stars+=g->drops[i].stack.n;
    for(int i=0;i<MAX_FLYING;i++)if(g->flying[i].life&&g->flying[i].state==FL_XP)xp+=g->flying[i].kind;
    CHECK(!m->type&&stars==1&&xp==50&&(g->extra.pack.goals&STAR_FOUND));
    return 0;
}
int wither_test(Game *g){
    CHECK(!encounter(g,0)&&!encounter(g,1));
    puts("PASS two soul-block axes, wearable stack split, spawn save, 450 HP, 4 shots, shell, 4 guards, dash, one Nether Star and 50 XP");
    return 0;
}


int beacon_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    Level *w=g->world;
    memset(g->bag,0,sizeof g->bag);memset(g->mobs,0,sizeof g->mobs);
    g->player.slot=0;
    const Kind recipe[]={GLASS,GLASS,GLASS,GLASS,NETHER_STAR,GLASS,OBSIDIAN,OBSIDIAN,OBSIDIAN};
    for(int i=0;i<9;i++)g->grid[i]=(Stack){.kind=recipe[i],.n=1};
    go_menu(g,WORKBENCH);
    CHECK(match_grid(g,3)>=0&&g->result.kind==BEACON&&craft(g,1));
    CHECK(g->bag[0].kind==BEACON);
    go_menu(g,PLAY);
    for(int tier=4;tier>=1;tier--)for(int x=-tier;x<=tier;x++)for(int z=-tier;z<=tier;z++){
        Kind metal=beacon_base[(x+z+10)%5];
        CHECK(place(w,64+x,10-tier,64+z,metal));
    }
    CHECK(!skull_at(g,64,10,64)&&block(w,64,10,64)==BEACON);
    int idx=address(w,64,10,64),slot=store_at(w,idx,0);
    CHECK(slot>=0&&pyramid(w,64,10,64)==4);
    for(int i=0;i<5;i++)g->bag[i]=(Stack){.kind=beacon_cost[i],.n=4};
    CHECK(use_action(g,0)&&g->menu==BEACON_MENU&&g->beacon.height==4);
    g->beacon.first=3;g->beacon.second=1;
    CHECK(place(w,64,12,64,STONE)&&!beacon_apply(g)&&g->beacon.height==-4);
    CHECK(g->bag[0].n==4&&place(w,64,12,64,GLASS+3)&&pyramid(w,64,10,64)==4);
    for(int i=4;i>=1;i--){
        CHECK(place(w,64-i,10-i,64,AIR));
        CHECK(pyramid(w,64,10,64)==i-1);
        if(i==4)CHECK(!beacon_apply(g)&&g->bag[0].n==4);
    }
    for(int i=1;i<=4;i++){
        CHECK(place(w,64-i,10-i,64,beacon_base[i-1]));
        CHECK(pyramid(w,64,10,64)==i);
    }
    for(int i=1;i<=5;i++){
        if(i>1)CHECK(beacon_open(g));
        g->beacon.first=i;g->beacon.second=i==3?2:1;g->beacon.payment=i-1;
        CHECK(beacon_apply(g)&&g->bag[i-1].n==3);
        if(i==2)CHECK(haste_level(g)==2);
        else CHECK(benefit(g,beacon_power[i-1])==(i==3?1:2));
        if(i==3)CHECK(benefit(g,EF_REGENERATION)==1);
    }
    CHECK(w->stores[slot].recipe==5&&w->stores[slot].progress==1&&g->extra.pack.goals&BEACON_LIT);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(haste_level(g)==2&&benefit(g,EF_STRENGTH)==2);
    CHECK(w->stores[slot].recipe==5&&w->stores[slot].progress==1);
    g->bag[0]=(Stack){MILK,1,.wear=0};g->player.slot=0;
    CHECK(use_elixir(g,MILK)&&!haste_level(g)&&!benefit(g,EF_STRENGTH));
    g->player.at.x=UNIT(4);
    g->ticks=120;furnaces(g);CHECK(!benefit(g,EF_STRENGTH));
    g->player.at.x=UNIT(64);
    furnaces(g);CHECK(benefit(g,EF_STRENGTH)==2&&w->light_at[slot]==4);
    CHECK(place(w,64,11,64,STONE));furnaces(g);CHECK(!w->light_at[slot]);
    for(int i=0;i<320;i++)conditions(g);
    CHECK(!benefit(g,EF_STRENGTH));
    puts("PASS beacon recipe, mixed 164-block base, all 4 tiers and 6 effects, 5 payments, blocked sky, glass, range, milk, save and decay");
    return 0;
}
