/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A survival route with explicit camera positions to separate reach, mining
 * and crafting from locomotion. This part starts with an empty bag and only
 * uses material earned by digging the generated test map. */
#include "hud.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define CHECK(q) do{if(!(q)){fprintf(stderr,"Journey failed %s:%d (%s)\n",__FILE__,__LINE__,#q);return -1;}}while(0)
static int choose(Game *g,Kind k){
    for(int i=0;i<BAG;i++)if(g->bag[i].kind==k){
        if(i>=HOT_COUNT){Stack a=g->bag[i];g->bag[i]=g->bag[0];g->bag[0]=a;i=0;}
        set_slot(g,i);return 1;
    }
    return 0;
}
static void above(Game *g,int x,int y,int z){
    g->player.at=(Vec){UNIT(x)+HALF,UNIT(y+1)+EYE+64,UNIT(z)+HALF};
    g->player.yaw=0;g->player.pitch=-994;g->player.vel=g->player.fall=0;
    g->aim=ray(g);
}
static int down_to(Game *g,int x,int y,int z){
    int top=(ground_at(g->world,x,z)>>16)-1;
    for(int i=top;i>=y;i--){
        if(!block(g->world,x,i,z))continue;
        above(g,x,i,z);
        CHECK(!collision(g->world,g->player.at));
        CHECK(g->aim.valid&&g->aim.y==i&&edit(g,0));
    }
    return 0;
}
static int build(Game *g,int x,int y,int z,Kind k){
    above(g,x,y,z);CHECK(choose(g,k)&&g->aim.valid);
    CHECK(edit(g,1)&&block(g->world,x,y,z)==k);return 0;
}
static int batch_smelt(Game *g,Store *s,Kind ore,Kind product,int n){
    CHECK(collect_cost(g->bag,ore,n));
    s->cells[0]=(Stack){ore,n,.wear=0};
    for(int i=0;i<200*n;i++)furnaces(g);
    CHECK(!s->cells[0].kind&&s->cells[2].kind==product&&s->cells[2].n==n);
    CHECK(add_stack(g->bag,BAG,s->cells[2]));
    s->cells[2]=(Stack){0};return 0;
}
static int first_steps(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    Level *w=g->world;
    CHECK(!g->creative&&!memcmp(g->bag,(Stack[BAG]){{0}},sizeof g->bag));
    CHECK(!down_to(g,50,6,39)&&possessions(g,WOOD)>=5);
    g->menu=BACKPACK;
    for(int i=0;i<5;i++)CHECK(base_craft(g,PLANK));
    CHECK(base_craft(g,TABLE)&&base_craft(g,STICK)&&base_craft(g,STICK)&&base_craft(g,STICK));
    CHECK(!base_craft(g,PICK_WOOD));
    g->menu=PLAY;
    CHECK(!build(g,9,6,9,TABLE));above(g,9,6,9);
    CHECK(use_action(g,0)&&g->menu==WORKBENCH&&base_craft(g,PICK_WOOD));
    go_menu(g,PLAY);CHECK(choose(g,PICK_WOOD));
    for(int i=0;i<11;i++)CHECK(!down_to(g,7,1,9+i));
    CHECK(possessions(g,COBBLE)>=11&&used(*selected(g))>=11);
    above(g,9,6,9);CHECK(use_action(g,0)&&g->menu==WORKBENCH);
    CHECK(base_craft(g,PICK_STONE)&&base_craft(g,FURNACE));go_menu(g,PLAY);
    CHECK(!build(g,9,6,10,FURNACE));CHECK(choose(g,PICK_STONE));
    for(int j=0;j<6;j++){
        CHECK(!down_to(g,11,2,10+j)&&!down_to(g,12,2,10+j));
        CHECK(!down_to(g,14,2,10+j));
    }
    int tries=0;
    while(!possessions(g,FLINT)&&possessions(g,GRAVEL)&&++tries<120){
        CHECK(!build(g,15,6,9,GRAVEL)&&!down_to(g,15,6,9));
    }
    CHECK(possessions(g,FLINT)&&possessions(g,COAL)>=2);
    above(g,9,6,10);CHECK(use_action(g,0)&&g->menu==OVEN&&g->active_store>=0);
    Store *s=&w->stores[g->active_store];
    CHECK(collect_cost(g->bag,COAL,2));s->cells[1]=(Stack){COAL,2,.wear=0};
    CHECK(!batch_smelt(g,s,RAW_IRON,IRON,6));go_menu(g,PLAY);
    above(g,9,6,9);CHECK(use_action(g,0)&&g->menu==WORKBENCH);
    CHECK(base_craft(g,PICK_IRON)&&base_craft(g,FIRESTART)&&base_craft(g,BLADE));
    go_menu(g,PLAY);CHECK(choose(g,PICK_IRON));
    for(int i=0;i<5;i++)CHECK(!down_to(g,16,2,10+i)&&!down_to(g,18,2,10+i));
    CHECK(!batch_smelt(g,s,RAW_GOLD,INGOT_GOLD,5));
    above(g,9,6,9);CHECK(use_action(g,0)&&g->menu==WORKBENCH);
    CHECK(base_craft(g,GOLD_BOOTS));CHECK(base_craft(g,PICK_DIAMOND));
    go_menu(g,PLAY);CHECK(choose(g,GOLD_BOOTS)&&use_action(g,0)&&g->armor[3].kind==GOLD_BOOTS);
    CHECK(choose(g,PICK_DIAMOND));
    for(int i=0;i<14;i++)CHECK(!down_to(g,11+i%5,3,18+i/5));
    CHECK(possessions(g,OBSIDIAN)==14);
    for(int i=0;i<4;i++)CHECK(!build(g,48+i,6,65,OBSIDIAN));
    for(int i=0;i<4;i++)for(int j=0;j<2;j++)CHECK(!build(g,48+3*j,7+i,65,OBSIDIAN));
    for(int j=0;j<2;j++)for(int y=7;y<=9;y++)CHECK(!build(g,49+j,y,65,SOIL));
    above(g,49,10,65);CHECK(!build(g,49,10,65,OBSIDIAN)&&!build(g,50,10,65,OBSIDIAN));
    for(int j=0;j<2;j++)for(int y=7;y<=9;y++){
        g->player.at=(Vec){UNIT(49+j)+HALF,UNIT(y)+HALF,UNIT(63)+HALF};g->player.pitch=g->player.yaw=0;
        CHECK(edit(g,0)&&!block(w,49+j,y,65));
    }
    CHECK(choose(g,FIRESTART));
    g->player.at=(Vec){UNIT(48)+HALF,UNIT(6)+EYE,UNIT(63)+HALF};g->player.pitch=g->player.yaw=0;
    CHECK(use_action(g,0)&&block(w,49,8,65)==PORTAL&&used(*selected(g))==1);
    CHECK(g->extra.pack.goals&NETHER_LIT);
    g->player.at.x+=ONE;
    CHECK(use_action(g,0)&&g->teleport==NETHER+1);
    CHECK(!switch_region(g,g->teleport-1)&&g->region==NETHER&&!collision(w,g->player.at));
    CHECK(possessions(g,INGOT_GOLD)==1&&possessions(g,BLADE)&&g->armor[3].kind==GOLD_BOOTS);
    CHECK(block(w,93,41,96)==PORTAL&&block(w,125,41,96)==SPAWNER);
    for(int i=96;i<123;i++){
        Vec p={UNIT(i)+HALF,UNIT(40)+EYE,UNIT(96)+HALF};
        CHECK(!collision(w,p)&&solid(block(w,i,39,96)));
    }
    printf("PASS empty bag through wood / stone / smelted iron / diamond / obsidian / lit gate, gravel_retries=%d Nether bridge=27\n",tries);
    return 0;
}
static int seek_test(Game *g){
    CHECK(!new_run(g,MAP_FRONTIER,0,123471));
    int x,y,z;gate_location(g,&x,&y,&z);
    CHECK(x+g->extra.ox==88&&z+g->extra.oz==88&&y==12);
    CHECK(gain(g,END_EYE,2)&&choose(g,END_EYE)&&use_action(g,0)&&g->gate_time==64);
    CHECK(abs(g->gate_bearing-512)<=2);
    for(int i=0;i<68;i++)adventure_tick(g);
    CHECK(!g->gate_time&&!g->flying[0].life);
    CHECK(!frontier_center(g,0,0));gate_location(g,&x,&y,&z);
    g->player.at=(Vec){UNIT(88)+HALF,UNIT(12)+EYE,UNIT(83)+HALF};
    CHECK(block(g->world,86,12,88)==END_FRAME);
    CHECK(!collision(g->world,g->player.at));
    int n=0;
    for(int i=-2;i<=2;i++)for(int j=-2;j<=2;j++)if(ring_coord(i,j)){
        CHECK(block(g->world,88+i,12,88+j)==END_FRAME);n++;
    }
    CHECK(n==12&&possessions(g,END_EYE)==1);
    return 0;
}

static int index_of(Game *g,int type){
    for(int i=0;i<MAX_MOBS;i++)if(g->mobs[i].type==type)return i;
    return -1;
}
#ifdef GENERATED_JOURNEY
static int journey_reopen(Game *g);
#else
#define journey_reopen(g) load_or_create(g,MAP_FLAT,0,2674)
#endif
static int barter_test(Game *g){
    int i=index_of(g,PIGLIN);CHECK(i>=0&&gold_worn(g)&&choose(g,INGOT_GOLD));
    Mob *pig=g->mobs+i;
    g->player.yaw=bearing(pig->at.x-g->player.at.x,pig->at.z-g->player.at.z);
    g->player.pitch=-112;g->aim=ray(g);
    CHECK(use_action(g,0)&&(pig->state&ADMIRE)&&pig->timer==120&&!possessions(g,INGOT_GOLD));
    for(int j=0;j<40;j++)tick(g,keys_now());
    CHECK(pig->timer==80&&!g->extra.traded&&g->player.hp==20);
    CHECK(!save_active(g)&&!journey_reopen(g)&&g->region==NETHER);
    CHECK(pig->timer==80&&(pig->state&ADMIRE)&&!possessions(g,INGOT_GOLD));
    for(int j=0;j<79;j++)tick(g,keys_now());
    CHECK(!g->extra.traded);tick(g,keys_now());
    CHECK(g->extra.traded==1&&(g->extra.pack.goals&BARTERED));
    int n=0,total=0;
    for(int j=0;j<MAX_DROPS;j++)if(g->drops[j].stack.kind){
        CHECK(valid_stack(g->drops[j].stack));n++;total+=g->drops[j].stack.n;
    }
    CHECK(n==1&&total);
#ifdef GENERATED_JOURNEY
    if(g->world_id==MAP_FRONTIER)return 0;
#endif
    uint8_t seen[ITEMS]={0};n=0;
    for(int j=0;j<3500;j++){
        Stack s=barter_reward(g);CHECK(valid_stack(s));
        if(!seen[s.kind]){seen[s.kind]=1;n++;}
    }
    CHECK(n==18&&seen[PEARL]&&seen[FIRE_PROOF]&&seen[BOOK_MAGIC]);
    int st=store_at(g->world,address(g->world,99,40,90),0);
    CHECK(st>=0);
    Stack *chest=g->world->stores[st].cells;int slot=0;
    while(slot<27&&chest[slot].kind!=INGOT_GOLD)slot++;
    CHECK(slot<27&&take(chest+slot,1)&&gain(g,INGOT_GOLD,1)&&choose(g,INGOT_GOLD));
    CHECK(barter(g,pig));harm_mob(g,pig,2);
    CHECK(!(pig->state&ADMIRE)&&g->temper[i]>0);
    int refunded=0;
    for(int j=0;j<MAX_DROPS;j++)if(g->drops[j].stack.kind==INGOT_GOLD)refunded+=g->drops[j].stack.n;
    CHECK(refunded==1&&g->extra.traded==1);
    printf("PASS piglin gold armor, 120 ticks, saved at tick 40, single payout, interrupted offer and %d barter outcomes\n",n);
    return 0;
}
/* Isolate drop tables from chase behavior. Use generated spawners and real
 * collected drops. The harness places the camera by each defeated mob. */
static int gather(Game *g,int type,Kind k,int want){
    int kills=0;
    while(possessions(g,k)<want&&kills<90){
        int i=index_of(g,type);
        if(i<0){
            g->ticks=2240*(kills+1);
            g->player.at=(Vec){UNIT(121-g->extra.ox)+HALF,UNIT(40)+EYE,UNIT(96-g->extra.oz)+HALF};
            realm_tick(g);i=index_of(g,type);
        }
        CHECK(i>=0);
        Mob *m=&g->mobs[i];
        g->player.at=m->at;g->player.at.y+=EYE;
        CHECK(choose(g,BLADE));
        while(m->type){
            g->attack_wait=0;
            harm_mob(g,m,gear_damage(g,item[selected(g)->kind].damage));
        }
        kills++;g->player.recovery=100;
        for(int t=0;t<16;t++){g->ticks++;creatures(g);}
    }
    CHECK(possessions(g,k)>=want);
    printf("PASS %s from %d simulated defeats, count=%d\n",item[k].title,kills,possessions(g,k));
    return 0;
}
static int sockets(Game *g){
    int x,y,z;gate_location(g,&x,&y,&z);Level *w=g->world;
    int n=0;
    for(int i=-2;i<=2;i++)for(int j=-2;j<=2;j++)if(ring_coord(i,j)){
        CHECK(choose(g,END_EYE));
        above(g,x+i,y,z+j);
        CHECK(g->aim.kind==END_FRAME&&use_action(g,0));
        CHECK(block(w,x+i,y,z+j)==EYE_FRAME);
        if(++n<12){
            CHECK(!block(w,x,y,z)&&!g->teleport);
            CHECK(choose(g,PICK_IRON));above(g,x+i,y,z+j);
            CHECK(!use_action(g,0)&&!g->teleport);
        }
        if(n==8){
            CHECK(!save_active(g)&&!journey_reopen(g));
            CHECK(possessions(g,END_EYE)==4&&block(w,x+i,y,z+j)==EYE_FRAME);
        }
    }
    CHECK(n==12&&!possessions(g,END_EYE)&&(g->extra.pack.goals&END_LIT));
    for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++)CHECK(block(w,x+i,y,z+j)==END_PORTAL);
    g->player.at=(Vec){UNIT(x)+HALF,UNIT(y)+EYE,UNIT(z)+HALF};g->portal=0;
    tick(g,keys_now());CHECK(g->teleport==END+1);
    CHECK(!switch_region(g,g->teleport-1)&&g->region==END);
    CHECK(!collision(w,g->player.at)&&g->extra.dragon.hp==200);
    puts("PASS twelve earned eyes, saved 8/12, no single socket bypass, 3x3 portal, End landing");return 0;
}
static int end_test(Game *g){
    Dragon *d=&g->extra.dragon;
    CHECK(d->hp==200&&d->crystals==1023);
    /* The 96-block resident square must contain the whole arena. */
    if(g->world->land)CHECK(!frontier_center(g,16,16));
    int ox=g->extra.ox,oz=g->extra.oz;
    for(int i=0;i<SPIRES;i++)CHECK(block(g->world,spire[i][0]-ox,spire[i][1],spire[i][2]-oz)==BEDROCK);
    end_tick(g);CHECK(d->beam>=1&&d->beam<=SPIRES);
    CHECK(end_strike(g,end_local(g,dragon_head(d)),18,1)&&d->hp==182);
    for(int i=0;i<9;i++)end_tick(g);
    CHECK(d->hp==183);
    int first=d->beam-1;
    CHECK(end_strike(g,end_local(g,crystal_pos(first)),1,1)&&d->hp==173&&!d->beam);
    CHECK(!(d->crystals&(1u<<first)));
    CHECK(!save_active(g));Dragon before=*d;
    CHECK(!journey_reopen(g)&&g->region==END&&!memcmp(d,&before,sizeof before));
    for(int i=0;i<SPIRES;i++)if(i!=first)CHECK(end_strike(g,end_local(g,crystal_pos(i)),1,1));
    CHECK(!d->crystals&&d->hp==173);
    unsigned stages=0;
    for(int j=0;j<440;j++){
        end_tick(g);stages|=1u<<d->phase;
        if(d->phase==D_PERCH){
            int hp=d->hp;
            CHECK(end_strike(g,end_local(g,dragon_head(d)),10,1)&&d->hp==hp);
        }
    }
    CHECK((stages&126)==126&&d->hp==173&&!d->beam);
    for(int i=0;i<60&&d->hp;i++){
        if(d->phase!=D_PERCH)CHECK(end_strike(g,end_local(g,dragon_head(d)),9,1));
        for(int j=0;j<6;j++)end_tick(g);
    }
    CHECK(!d->hp&&d->phase==D_DYING);
    for(int i=0;i<165;i++){end_tick(g);flights(g);}
    CHECK(!save_active(g)&&!journey_reopen(g));
    CHECK(d->phase==D_CLEAR&&(g->extra.pack.goals&VICTORY));
    CHECK(block(g->world,96-ox,76,96-oz)==DRAGON_EGG&&block(g->world,97-ox,72,96-oz)==END_PORTAL);
    unsigned xp=0;
    for(int i=0;i<MAX_FLYING;i++)if(g->flying[i].life&&g->flying[i].state==FL_XP)xp+=g->flying[i].kind;
    CHECK(xp==12000);
    g->player.at=(Vec){UNIT(97-ox)+HALF,UNIT(72)+EYE,UNIT(96-oz)+HALF};g->portal=0;
    tick(g,keys_now());CHECK(g->teleport==OVERWORLD+1);
    CHECK(!switch_region(g,OVERWORLD)&&g->region==OVERWORLD&&(g->extra.pack.goals&HOME_AGAIN));
    CHECK(!journey_reopen(g)&&g->region==OVERWORLD);
#ifdef GENERATED_JOURNEY
    if(g->world_id==MAP_FRONTIER)return 0;
#endif
    CHECK(!switch_region(g,END)&&d->phase==D_CLEAR&&!d->hp&&!d->crystals);
    xp=0;
    for(int i=0;i<MAX_FLYING;i++)if(g->flying[i].life&&g->flying[i].state==FL_XP)xp+=g->flying[i].kind;
    CHECK(xp==12000);
    CHECK(gain(g,CRYSTAL,4)&&choose(g,CRYSTAL));
    for(int j=0;j<4;j++){
        int x=96+(j==0?-3:j==1?3:0),z=96+(j==2?-3:j==3?3:0);
        above(g,x,72,z);CHECK(g->aim.kind==BEDROCK&&revive(g,g->aim));
    }
    CHECK(d->hp==200&&d->cycles==1&&d->crystals==1023&&!possessions(g,CRYSTAL));
    CHECK(!block(g->world,97,72,96));
    puts("PASS dragon phases, crystal link, 10 damage, healing, save/reload, perch, egg, 12000 XP, fountain, return and rematch");
    return 0;
}

int quest_test(Game *g){
    CHECK(!first_steps(g));
    CHECK(!barter_test(g));
    CHECK(!gather(g,BLAZE,BLAZE_ROD,6));
    CHECK(!gather(g,ENDERMAN,PEARL,12));
    go_menu(g,BACKPACK);
    for(int n=0;n<6;n++)CHECK(base_craft(g,BLAZE_DUST));
    for(int n=0;n<12;n++)CHECK(base_craft(g,END_EYE));
    go_menu(g,PLAY);
    CHECK(!switch_region(g,OVERWORLD));
    CHECK(choose(g,PICK_DIAMOND));
    g->player.at=(Vec){UNIT(48)+HALF,UNIT(6)+EYE,UNIT(63)+HALF};g->player.pitch=g->player.yaw=0;
    CHECK(edit(g,0)&&!block(g->world,49,8,65)&&!block(g->world,50,9,65));
    CHECK(!sockets(g));CHECK(!end_test(g));
    CHECK(!seek_test(g));
    puts("PASS dismantled portal, thrown eye bearing and streamed stronghold");
    return 0;
}


static void press_use(Game *g,int n){
    g->action_cd=0;g->aim=ray(g);
    game_input(g,EV_KEY,KEY_K,1);
    for(int i=1;i<n;i++)gear_tick(g,keys_now());
    game_input(g,EV_KEY,KEY_K,0);
}
static int flying(Game *g,int type){
    for(int i=0;i<MAX_FLYING;i++)if(g->flying[i].life&&g->flying[i].state==type)return i+1;
    return 0;
}
int combat_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    memset(g->mobs,0,sizeof g->mobs);
    Player *p=&g->player;Level *w=g->world;
    p->at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};p->pitch=p->yaw=0;
    CHECK(gain(g,BOW,1)&&choose(g,BOW)&&gain(g,MCL_ARROW,5)&&gain(g,CROSSBOW,1));
    press_use(g,1);CHECK(!used(*selected(g))&&possessions(g,MCL_ARROW)==5&&!flying(g,FL_ARROW));
    CHECK(add_mob(g,ZOMBIE,64,73,6,2048));
    Mob *mob=&g->mobs[0];
    CHECK(place(w,64,7,68,STONE));
    press_use(g,21);
    CHECK(flying(g,FL_ARROW)&&possessions(g,MCL_ARROW)==4&&used(*selected(g))==1);
    for(int j=0;j<6;j++)flights(g);
    CHECK(mob->hp==20&&!flying(g,FL_ARROW)&&g->drops[0].stack.kind==MCL_ARROW);
    CHECK(place(w,64,7,68,AIR));
    press_use(g,21);int id=flying(g,FL_ARROW);CHECK(id);
    Flying *a=&g->flying[id-1];
    flights(g);Fx h=a->at.y;
    flights(g);CHECK(a->at.y<h);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&flying(g,FL_ARROW)==id);
    for(int j=0;j<4;j++)flights(g);
    CHECK(mob->hp==11&&possessions(g,MCL_ARROW)==3&&used(*selected(g))==2);
    CHECK(choose(g,CROSSBOW));press_use(g,15);CHECK(selected(g)->kind==CROSSBOW);
    press_use(g,25);
    CHECK(selected(g)->kind==CROSS_LOADED&&possessions(g,MCL_ARROW)==2&&!used(*selected(g)));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    press_use(g,1);CHECK(selected(g)->kind==CROSSBOW&&used(*selected(g))==1);
    for(int j=0;j<4;j++)flights(g);
    CHECK(mob->hp==1&&possessions(g,MCL_ARROW)==2);
    g->extra.pack.offhand=(Stack){MCL_ARROW,1,.wear=0};
    CHECK(choose(g,BOW));press_use(g,20);
    for(int j=0;j<5;j++)flights(g);
    CHECK(!mob->type&&flying(g,FL_XP)&&!g->extra.pack.offhand.kind&&possessions(g,MCL_ARROW)==2);
    p->at.z+=UNIT(9);
    for(int j=0;j<32;j++)flights(g);
    CHECK(!flying(g,FL_XP)&&p->xp==5);
    puts("PASS held K, short tap, arrows in offhand, arc, blocked shot, save mid-flight, loaded crossbow, wear, XP attraction");
    memset(g->drops,0,sizeof g->drops);
    p->at.z=UNIT(64)+HALF;
    CHECK(add_mob(g,ENDERMAN,64,72,6,2048));
    Vec was=mob->at;
    press_use(g,20);
    for(int i=0;i<5;i++)flights(g);
    CHECK(mob->hp==40&&g->temper[0]&&memcmp(&mob->at,&was,sizeof was));
    CHECK(!solid(block(w,mob->at.x>>16,mob->at.y>>16,mob->at.z>>16)));
    memset(g->mobs,0,sizeof g->mobs);
    CHECK(add_mob(g,CREEPER,64,66,6,2048));
    CHECK(place(w,65,6,66,STONE)&&place(w,63,6,66,OBSIDIAN));
    int hostile=1;
    for(int i=0;i<9;i++)new_behavior(g,mob,0,UNIT(2),&hostile);
    CHECK(g->fuse[0]==9);p->at.z-=UNIT(9);
    for(int i=0;i<10;i++)new_behavior(g,mob,0,UNIT(11),&hostile);
    CHECK(!g->fuse[0]&&mob->type);p->at.z+=UNIT(9);
    for(int i=0;i<29;i++)new_behavior(g,mob,0,UNIT(2),&hostile);
    CHECK(g->fuse[0]==29&&block(w,65,6,66)==STONE);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&g->fuse[0]==29);
    new_behavior(g,mob,0,UNIT(2),&hostile);
    CHECK(!mob->type&&p->hp>0&&p->hp<20&&!block(w,65,6,66)&&block(w,63,6,66)==OBSIDIAN);
    Vec spawn=g->spawn[OVERWORLD];
    CHECK(!switch_region(g,NETHER));
    p->recovery=0;hurt(g,50);CHECK(g->menu==DEAD&&!possessions(g,BOW));
    respawn_player(g);CHECK(g->menu==PLAY&&!g->region&&p->hp==20&&!memcmp(&p->at,&spawn,sizeof spawn));
    CHECK(!switch_region(g,NETHER)&&!possessions(g,BOW)&&g->menu==PLAY);
    int bow=0;for(int i=0;i<MAX_DROPS;i++)if(g->drops[i].stack.kind==BOW)bow++;
    CHECK(bow==1);
    puts("PASS Enderman evasion, Creeper abort, saved fuse, blast resistance, Nether death, overworld respawn, retained drops");
    return 0;
}

#ifdef GENERATED_JOURNEY
#include "generated_journey.h"
#endif
