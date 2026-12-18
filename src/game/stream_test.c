/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Move beyond Q16.16's integer range and cross a real save boundary.
 * Test the same slots, eviction, remapping, full tables and every tag. */
#include "stream_entities.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(q) do{if(!(q)){fprintf(stderr,"Away test line %d failed %s\n",__LINE__,#q);return -1;}}while(0)
static int count(const Game *g,int type,int *at){
    int n=0;
    for(int i=0;i<MAX_MOBS;i++)if(g->mobs[i].type==type){n++;*at=i;}
    return n;
}
static int returned(Game *g,int occupied,Stack pick,Mob horse,Condition condition){
    int h=-1,k=-1,n=0;Level *w=g->world;
    CHECK(!w->land->sleepers&&!w->land->stacks);
    if(occupied)CHECK(g->mobs[0].type==PIG&&g->drops[0].stack.kind==EMERALD);
    CHECK(count(g,BEAST_HORSE,&h)==1&&count(g,VILLAGER,&k)==1);
    CHECK(!memcmp(g->mobs+h,&horse,sizeof horse));
    CHECK(g->named[h]==1&&!strcmp(name_text(w,g->named[h]),"Bracken")&&!g->named[k]);
    if(occupied)CHECK(!g->named[0]);
    CHECK(g->animal[h].barding==BARDING_DIAMOND&&g->animal[h].flags==(PET|PERSIST));
    CHECK(g->animal[h].cooldown==419&&g->temper[h]==100);
    CHECK(!memcmp(g->condition+h,&condition,sizeof condition));
    CHECK(village_role(g,k)==LIBRARIAN&&g->mobs[k].timer==3);
    const Merchant *mkt=market_find(g->world,k);
    CHECK(mkt&&mkt->xp==157&&mkt->reputation==16&&mkt->used[1]==2&&mkt->seed==22361);
    int claims=0;
    for(int j=0;j<MAX_CITIZENS;j++){
        const Citizen *v=g->villagers+j;
        if(v->owner!=k+1)continue;
        CHECK(v->bed==address(w,83,74,79)+1&&v->work==address(w,81,74,79)+1);
        CHECK(v->stall&&v->stock==3&&!v->journey&&!v->next);
        claims++;
    }
    CHECK(claims==1);
    for(int i=0;i<MAX_DROPS;i++){
        const Drop *d=g->drops+i;if(!d->stack.kind)continue;
        if(d->stack.kind==RED_BOX){
            CHECK(d->stack.style==1&&d->age==134&&w->personal.sealed[0]);
            CHECK(!memcmp(&w->personal.sealed[0]->cells[20],&pick,sizeof pick));
            n++;
        }else if(d->stack.kind==PICK_DIAMOND){
            CHECK(d->stack.wear==691&&d->age==321&&d->at.x==UNIT(78)+34728&&d->at.z==UNIT(81)+4329);
            n+=10;
        }else CHECK(occupied&&i==0&&d->stack.kind==EMERALD);
    }
    CHECK(n==11);
    return 0;
}
int stream_test(Game *g){
    CHECK(!new_run(g,MAP_FRONTIER,0,40893));
    Level *w=g->world;
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    memset(g->bag,0,sizeof g->bag);memset(g->villagers,0,sizeof g->villagers);
    CHECK(place(w,83,74,79,BED_RED)&&place(w,81,74,79,LECTERN));
    CHECK(place(w,84,74,79,RED_BOX));
    int p=store_at(w,address(w,84,74,79),1);CHECK(p>=0);
    Stack pick={.kind=PICK_IRON,.n=1,.wear=169};
    CHECK(add_charm(&pick,EN_EFFICIENCY,4));
    w->stores[p].cells[20]=pick;
    CHECK(seal_box(g,RED_BOX,84,74,79)&&g->bag[0].style==1);
    g->drops[0]=(Drop){{UNIT(84),UNIT(74),UNIT(79)},g->bag[0],134};g->bag[0]=(Stack){0};
    g->drops[1]=(Drop){{UNIT(78)+34728,UNIT(75),UNIT(81)+4329},{.kind=PICK_DIAMOND,.n=1,.wear=691},321};
    CHECK(summon(g,BEAST_HORSE,(Vec){UNIT(76)+12345,UNIT(74),UNIT(81)+30220},1382)==1);
    CHECK(summon(g,VILLAGER,(Vec){UNIT(82),UNIT(74),UNIT(79)},0)==2);
    g->mobs[0].state|=SHORN;g->animal[0]=(Animal){.barding=BARDING_DIAMOND,.flags=PET|PERSIST,.cooldown=419};
    CHECK(!w->personal.name_count&&!w->personal.names);
    w->personal.names=calloc(1,sizeof(TagName));CHECK(w->personal.names);
    strcpy(w->personal.names->text,"Bracken");w->personal.name_count=1;g->named[0]=1;
    g->mobs[1].timer=3;
    g->villagers[4]=(Citizen){.owner=2,.stall=1,.stock=3,.profession=LIBRARIAN,.journey=4,
        .bed=address(w,83,74,79)+1,.work=address(w,81,74,79)+1};
    g->menu=TRADE;g->vendor=1;CHECK(market_count(g)==3);
    Merchant *shop=market_find(w,1);
    shop->seed=22361;shop->xp=157;shop->reputation=16;shop->used[1]=2;shop->dirty=1;g->menu=PLAY;
    apply_status(g,g->mobs,EF_REGENERATION,2,97);
    g->temper[0]=100;Mob m=g->mobs[0];Condition status=g->condition[0];
    CHECK(status.mask);
    CHECK(!frontier_center(g,1000000,-1000000));
    Land *l=w->land;
    CHECK(l->sleepers==2&&l->stacks==2&&!g->drops[0].stack.kind&&!g->mobs[0].type);
    CHECK(!save_active(g));
    /* A malformed cold tag must neither overwrite the live save nor be
     * treated as a request to create a fresh world. */
    CHECK(!g->named[0]&&l->asleep[0].name==1);
    puts("Testing rejection of nine deliberately invalid record sets");
    l->asleep[0].name=2;CHECK(save_active(g)<0);l->asleep[0].name=1;
    w->personal.names->text[0]=' ';CHECK(save_active(g)<0);w->personal.names->text[0]='B';
    g->bag[0]=(Stack){.kind=NAMETAG,.style=2,.n=1};CHECK(save_active(g)<0);g->bag[0]=(Stack){0};
    shop=market_find(w,MAX_MOBS+1);CHECK(shop);
    shop->used[1]=99;CHECK(save_active(g)<0);shop->used[1]=2;
    shop->owner=MAX_MOBS+2;CHECK(save_active(g)<0);shop->owner=MAX_MOBS+1;
    shop->job=JOB_CLERIC;CHECK(save_active(g)<0);shop->job=LIBRARIAN;
    Sleeping original=l->asleep[0];
    l->asleep[0].m.at.x=ONE;CHECK(save_active(g)<0);l->asleep[0]=original;
    l->asleep[0].trial=1;CHECK(save_active(g)<0);l->asleep[0]=original;
    l->stored[0].item.stack.kind=ITEMS;CHECK(save_active(g)<0);
    CHECK(!load_or_create(g,MAP_FRONTIER,0,40893));
    puts("PASS all malformed records rejected, last good save reopened");
    l=w->land;CHECK(l->ox==1000000&&l->oz==-1000000&&l->stacks==2&&l->sleepers==2);
    CHECK(l->created==(unsigned)(4*l->radius*l->radius)&&!l->evictions);
    printf("PASS distant reload generated only %u visible columns, no spawn detour\n",l->created);
    CHECK(!frontier_center(g,-32,-80));
    /* Simulate a full nearby farm. A thaw may never replace a live slot. */
    for(int i=0;i<MAX_MOBS;i++)g->mobs[i]=(Mob){.type=PIG,.hp=9,.at={UNIT(60),UNIT(75),UNIT(79)}};
    for(int i=0;i<MAX_DROPS;i++)g->drops[i]=(Drop){{UNIT(62),UNIT(75),UNIT(86)},{.kind=EMERALD,.n=1},93};
    CHECK(!frontier_return(g)&&l->ox==-80&&l->oz==-80);
    CHECK(l->sleepers==2&&l->stacks==2&&l->retry_wake);
    for(int i=1;i<MAX_MOBS;i++)g->mobs[i]=(Mob){0};
    for(int i=1;i<MAX_DROPS;i++)g->drops[i]=(Drop){0};
    resume_entities(g);resume_entities(g);
    CHECK(!returned(g,1,pick,m,status));
    g->player.at=(Vec){UNIT(80),UNIT(36)+EYE,UNIT(80)};
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,40893));
    CHECK(!returned(g,1,pick,m,status));
    for(int j=0;j<6;j++){
        CHECK(!frontier_center(g,-16,-80)&&!frontier_center(g,-80,-80));
        CHECK(!returned(g,1,pick,m,status));
    }
    printf("PASS million-block travel, %u-byte creature state, full slots, stable claims, armored horse and dropped tools across reloads\n",(unsigned)sizeof(Sleeping));
    /* Force the sealed box and enchanted tool to wait behind fresh drops.
     * Neither a death nor reopening the full window may retire the box. */
    for(int i=0;i<MAX_DROPS;i++)if(!g->drops[i].stack.kind)
        g->drops[i]=(Drop){g->player.at,{.kind=STONE,.n=64},1};
    g->bag[0]=(Stack){.kind=APPLE,.n=5};
    g->bag[1]=(Stack){.kind=BLADE,.n=1,.wear=2};
    magic_damage(g,200);
    CHECK(g->menu==DEAD&&w->land->stacks==2&&w->land->retry_wake);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,40893));
    CHECK(g->menu==DEAD&&w->land->stacks==2&&w->land->retry_wake&&w->personal.sealed[0]);
    respawn_player(g);
    for(int i=1;i<MAX_DROPS;i++){
        Drop *d=g->drops+i;
        if(d->stack.kind!=STONE)CHECK(pickup_stack(g,&d->stack));
        *d=(Drop){0};
    }
    resume_entities(g);resume_entities(g);
    CHECK(possessions(g,APPLE)==5&&possessions(g,BLADE)==1&&!w->land->retry_wake);
    CHECK(!returned(g,1,pick,m,status));
    puts("PASS full Frontier pile, suspended sealed box and worn pick across death, reload and recovery");
    return 0;
}
