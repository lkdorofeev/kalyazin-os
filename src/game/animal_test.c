/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "play.h"
#include <stdio.h>
#include <string.h>
#define CHECK(e) do{if(!(e)){fprintf(stderr,"Creature test %d failed %s\n",__LINE__,#e);return -1;}}while(0)
static void hold(Game *g,Kind item_id){*selected(g)=(Stack){.kind=item_id,.n=!!item_id};}
static void clear(Game *g){
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    memset(g->drops,0,sizeof g->drops);memset(g->condition,0,sizeof g->condition);
    memset(g->bag,0,sizeof g->bag);g->player.slot=0;
}
static Aim spot(int x,int z){return (Aim){x,5,z,x,6,z,1,GRASS,3*ONE};}
static Vec feet(int x,int z){return (Vec){UNIT(x)+HALF,UNIT(6),UNIT(z)+HALF};}
int roster_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    clear(g);g->player.at=feet(64,60);g->player.at.y+=EYE;
    g->player.yaw=g->player.pitch=0;
    unsigned char seen[MOB_TYPES]={0};int maximum=0;
    for(int j=0;j<EGG_COUNT;j++){
        Kind k=spawn_eggs[j];int t=egg_mob(k);
        CHECK(t>0&&t<MOB_TYPES&&t!=FRIEND&&!seen[t]++&&mob_hp(t)>0);
        hold(g,k);CHECK(use_egg(g,spot(64,64))&&!selected(g)->kind);
        Mob *m=g->mobs;
        CHECK(m->type==t&&m->hp==mob_hp(t)&&g->animal[0].flags==PERSIST);
        hold(g,k);CHECK(use_egg(g,spot(64,64))&&selected(g)->kind==k);
        for(int a=0;a<3;a++){
            m->yaw=(2048+a*677)&4095;m->phase=1024;m->vx=2048;
            CHECK(!session_prepare(g));draw_actors(g);
            CHECK(g->drawn==1&&g->actor_spans>0&&g->actor_spans<MAX_ACTOR-1);
            if(g->actor_spans>maximum)maximum=g->actor_spans;
            for(int i=1;i<=g->actor_spans;i++){
                const ActorSpan *s=scene->spans+i;
                CHECK((s->n&4095)&&s->x+(s->n&4095)<=400&&s->next<i);
                CHECK((s->tex+((s->n>>12)<<8))<SKIN_TILES&&s->light<16);
            }
            if(!a){
                CHECK(!session_render(g));
                unsigned expected=crc32_data(view,sizeof scene->surface);
                fold_actors(g);CHECK(worker.folded>0&&!session_render(g)&&!scene->retain);
                CHECK(crc32_data(view,sizeof scene->surface)==expected);
            }
        }
        for(int n=0;n<8;n++){g->ticks++;creatures(g);}
        clear(g);
    }
    for(int j=0;j<5;j++){
        Kind armor[]={BARDING_LEATHER,BARDING_COPPER,BARDING_IRON,BARDING_GOLD,BARDING_DIAMOND};
        for(int h=0;h<3;h++){
            int species[]={BEAST_HORSE,BEAST_ZOMBIE_HORSE,BEAST_SKELETON_HORSE};
            CHECK(summon(g,species[h],feet(64,64),2380)==1);
            g->mobs[0].state|=SHORN;g->animal[0].barding=armor[j];
            draw_actors(g);CHECK(!session_render(g)&&g->drawn==1);clear(g);
        }
    }
    CHECK(!egg_mob(0)&&!egg_mob(ITEMS)&&!egg_mob(3550));
    for(int j=0;j<MAX_MOBS;j++){
        hold(g,spawn_eggs[EGG_COUNT-1-j]);
        CHECK(use_egg(g,spot(20+5*(j%8),20+5*(j/8)))&&!selected(g)->n);
    }
    hold(g,spawn_eggs[0]);CHECK(use_egg(g,spot(27,49))&&selected(g)->n==1);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    for(int j=0;j<MAX_MOBS;j++)CHECK(g->mobs[j].type==egg_mob(spawn_eggs[EGG_COUNT-1-j]));
    for(int j=0;j<MAX_MOBS;j++){
        g->mobs[j]=(Mob){.at=feet(64,61),.type=BEAST_HORSE,.hp=28,.state=SHORN,.yaw=(j*117)&4095};
        g->animal[j].barding=BARDING_COPPER;
    }
    g->player.at=feet(64,60);g->player.at.y+=ONE;
    g->player.pitch=g->player.yaw=0;
    draw_actors(g);
    CHECK(g->drawn==40&&worker.folded>MAX_ACTOR&&!session_render(g)&&!scene->retain);
    unsigned full=crc32_data(view,sizeof scene->surface);
    fold_actors(g);CHECK(!session_render(g)&&crc32_data(view,sizeof scene->surface)==full);
    printf("PASS %d actor spans in one frame, exact coverage across flushes\n",worker.folded+g->actor_spans);
    printf("PASS %d spawn eggs, three orientations, alpha span bounds, peak %d, no duplicate/overflow, 40 saved actors\n",EGG_COUNT,maximum);
    return 0;
}
int stable_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    clear(g);unsigned char keys[KEY_CNT]={0};
    CHECK(summon(g,BEAST_HORSE,feet(64,64),0)==1);
    Mob *m=g->mobs;CHECK(mount_mob(g,m)&&(g->animal[0].flags&PET));
    Kind types[]={BARDING_LEATHER,BARDING_COPPER,BARDING_IRON,BARDING_GOLD,BARDING_DIAMOND};
    int rate[]={88,86,85,60,56};
    for(int j=0;j<5;j++){
        hold(g,types[j]);CHECK(tame(g,m,types[j])&&g->animal[0].barding==types[j]);
        CHECK(selected(g)->kind==(j?types[j-1]:0));m->hp=30;
        harm_mob(g,m,20);CHECK(m->hp==30-(20*rate[j]+50)/100);
    }
    m->yaw=0;m->vy=0;m->state=0;
    hold(g,SADDLE);CHECK(mount_mob(g,m)&&!selected(g)->n&&mount_mob(g,m)&&g->extra.riding);
    g->player.yaw=m->yaw;keys[KEY_W]=1;keys[KEY_SPACE]=1;
    int top=0;for(int n=0;n<32;n++){
        transport(g,keys);keys[KEY_SPACE]=0;
        if(m->at.y>top)top=m->at.y;
    }
    printf("Horse peak y=%d landed y=%d position z=%d player z=%d\n",top,m->at.y,m->at.z,g->player.at.z);
    CHECK(top>UNIT(7)&&m->at.y==UNIT(6)&&m->at.z>UNIT(70)&&g->player.at.z==m->at.z);
    keys[KEY_LEFTSHIFT]=1;transport(g,keys);CHECK(!g->extra.riding);
    CHECK(summon(g,BEAST_DONKEY,m->at,0)==0);
    Vec beside=m->at;beside.x+=UNIT(2);CHECK(summon(g,BEAST_DONKEY,beside,0)==2);
    CHECK(mount_mob(g,m+1));hold(g,BARDING_DIAMOND);
    CHECK(tame(g,m+1,selected(g)->kind)&&selected(g)->kind==BARDING_DIAMOND&&!g->animal[1].barding);
    hold(g,GOLD_APPLE);CHECK(tame(g,m,GOLD_APPLE));hold(g,GOLD_CARROT);CHECK(tame(g,m+1,GOLD_CARROT));
    CHECK(g->mobs[2].type==BEAST_MULE&&g->animal[2].growing&&g->animal[0].cooldown>0);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(g->mobs[2].type==BEAST_MULE&&g->animal[2].growing&&g->animal[0].barding==BARDING_DIAMOND);
    harm_mob(g,g->mobs,300);
    int armor=0,saddle=0;
    for(int j=0;j<MAX_DROPS;j++){
        armor+=g->drops[j].stack.kind==BARDING_DIAMOND;
        saddle+=g->drops[j].stack.kind==SADDLE;
    }
    CHECK(armor==1&&saddle==1);
    clear(g);memset(keys,0,sizeof keys);
    for(int n=40;n<56;n++)CHECK(place(g->world,64,5,n,LAVA));
    CHECK(summon(g,BEAST_STRIDER,feet(64,40),0)==1);
    hold(g,SADDLE);CHECK(mount_mob(g,g->mobs)&&mount_mob(g,g->mobs)&&g->extra.riding);
    g->player.yaw=0;hold(g,CARROT_STICK);CHECK(!ride_use(g,(Aim){0},0,1));
    hold(g,WARP_STICK);CHECK(ride_use(g,(Aim){0},0,1)&&selected(g)->wear==1);
    for(int n=0;n<24;n++)transport(g,keys);
    CHECK(g->player.at.z>UNIT(46)&&g->mobs[0].at.y==UNIT(6));
    puts("PASS five horse armor factors, swap and return, taming, jump, foal, mule reload, strider on lava and fungus wear");
    return 0;
}
static int livestock(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));clear(g);
    g->player.at=feet(64,60);g->player.at.y+=EYE;
    CHECK(summon(g,COW,feet(64,68),2048)==1);
    Mob *m=g->mobs;
    g->extra.pack.offhand=(Stack){.kind=GRAIN,.n=1};
    for(int n=0;n<48;n++){g->ticks++;creatures(g);}
    CHECK(m->at.z>feet(64,61).z&&m->at.z<feet(64,64).z);
    g->extra.pack.offhand=(Stack){0};
    /* A solid wall separates fed adults. Opening it lets the pair find
     * each other while their existing feeding timers are still active. */
    clear(g);CHECK(summon(g,COW,feet(64,65),2048)==1&&summon(g,COW,feet(64,67),0)==2);
    CHECK(place(g->world,64,6,66,STONE)&&place(g->world,64,7,66,STONE));
    hold(g,GRAIN);CHECK(tame(g,m,GRAIN));
    hold(g,GRAIN);CHECK(tame(g,m+1,GRAIN));
    CHECK(!m[2].type&&(m[0].state&FED)&&(m[1].state&FED));
    CHECK(place(g->world,64,6,66,AIR)&&place(g->world,64,7,66,AIR));
    m[1].at.z+=UNIT(5);
    for(int i=0;i<65&&!m[2].type;i++){g->ticks++;creatures(g);}
    CHECK(m[2].type==COW&&g->animal[2].growing&&g->animal[0].cooldown>600);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(m[2].type==COW&&g->animal[2].growing&&(g->animal[2].flags&PERSIST));
    memset(g->flying,0,sizeof g->flying);
    harm_mob(g,m+2,50);
    CHECK(!m[2].type&&!g->drops[0].stack.kind&&!g->flying[0].life&&g->fallen[0].body.type==COW);
    clear(g);
    /* Use the flat grass fixture with ordinary Overworld population rules. */
    g->world_id=MAP_OAK;g->night=0;g->player.at=feet(64,64);g->player.at.y+=EYE;
    for(int i=0;i<18;i++){g->ticks=9+120*i;wildlife(g);}
    int n[HEN+1]={0};
    for(int i=0;i<MAX_MOBS;i++)if(m[i].type<=HEN)n[m[i].type]++;
    CHECK(n[PIG]==2&&n[SHEEP]==2&&n[COW]==2&&n[HEN]==2);
    puts("PASS held grain, enclosure-aware pairing, calf reload, juvenile drops and herd recovery");
    return 0;
}
int ecosystem_test(Game *g){
    CHECK(!livestock(g));
    CHECK(!new_run(g,MAP_FLAT,0,2674));clear(g);
    CHECK(summon(g,SHEEP,feet(65,62),0)==1);
    for(int k=BLACK_DYE;k<=YELLOW_DYE;k++){
        hold(g,k);CHECK(tame(g,g->mobs,k)&&!selected(g)->kind&&fleece(g->animal[0])==BLACK_WOOL+2*(k-BLACK_DYE));
    }
    hold(g,MCL_SHEARS);CHECK(tame(g,g->mobs,MCL_SHEARS)&&selected(g)->wear==1&&possessions(g,BLACK_WOOL+30));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(g->animal[0].fleece==16&&(g->mobs[0].state&SHORN));clear(g);
    Kind fish[]={BUCKET_AXOLOTL,BUCKET_COD,BUCKET_PUFFERFISH,BUCKET_TROPICAL_FISH,BUCKET_SALMON};
    for(int j=0;j<5;j++){
        hold(g,fish[j]);Aim a=spot(55+j,64);
        CHECK(place(g->world,a.px,a.py,a.pz,STONE));CHECK(aquarium(g,a)&&selected(g)->kind==fish[j]);
        CHECK(place(g->world,a.px,a.py,a.pz,AIR));CHECK(aquarium(g,a)&&selected(g)->kind==BUCKET);
        CHECK(g->mobs[0].type&&block(g->world,a.px,a.py,a.pz)==WATER);
        hold(g,WATER_BUCKET);CHECK(tame(g,g->mobs,WATER_BUCKET)&&selected(g)->kind==fish[j]&&!g->mobs[0].type);
    }
    hold(g,POWDER_BUCKET);Aim snow=spot(61,60);CHECK(aquarium(g,snow)&&selected(g)->kind==BUCKET);
    snow.kind=POWDER_SNOW;snow.y++;CHECK(aquarium(g,snow)&&selected(g)->kind==POWDER_BUCKET);
    CHECK(summon(g,BEAST_WOLF,feet(60,60),0)==1);hold(g,MCL_BONE);CHECK(tame(g,g->mobs,MCL_BONE));
    CHECK(tame(g,g->mobs,0)&&(g->animal[0].flags&STAY));clear(g);
    CHECK(summon(g,BEAST_VILLAGER_ZOMBIE,feet(60,60),0)==1);
    apply_status(g,g->mobs,EF_WEAKNESS,1,300);hold(g,GOLD_APPLE);
    CHECK(tame(g,g->mobs,GOLD_APPLE)&&g->animal[0].cooldown==3600);
    for(int j=0;j<3600;j++)wildlife(g);
    CHECK(g->mobs[0].type==VILLAGER);
    CHECK(summon(g,BEAST_WANDERING_TRADER,feet(65,66),0)==2);g->vendor=1;g->menu=TRADE;
    Offer order;
    CHECK(market_find(g->world,0)&&market_find(g->world,0)->cured);
    CHECK(market_count(g)==9&&market_offer(g,3,&order));
    memset(g->bag,0,sizeof g->bag);
    CHECK(gain(g,order.cost.kind,order.cost.n)&&market_use(g,3)&&possessions(g,order.out.kind)==order.out.n);
    CHECK(!market_use(g,3)&&g->mobs[1].timer==9);g->menu=PLAY;
    CHECK(summon(g,BEAST_MOOSHROOM,feet(64,64),0)==3);
    hold(g,BOWL);CHECK(tame(g,g->mobs+2,BOWL)&&selected(g)->kind==MUSHROOM_STEW);
    hold(g,MCL_SHEARS);CHECK(tame(g,g->mobs+2,MCL_SHEARS)&&g->mobs[2].type==COW&&possessions(g,MUSHROOM_RED)==5);
    apply_status(g,g->mobs+2,EF_OOZING,1,200);
    apply_status(g,g->mobs+2,EF_WEAVING,1,200);
    apply_status(g,g->mobs+2,EF_WIND_CHARGED,1,200);
    harm_mob(g,g->mobs+2,20);CHECK(!g->mobs[2].type&&g->mobs[3].type==BEAST_SLIME_BIG);
    int webs=0;
    for(int x=63;x<=65;x++)for(int z=63;z<=65;z++)webs+=block(g->world,x,6,z)==WEB;
    CHECK(webs>=2);
    puts("PASS all dyes, five bucket species, snow, wolf commands, curing, trader, stew and trial potion triggers");
    return 0;
}
