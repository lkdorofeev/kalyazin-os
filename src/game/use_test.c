/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Input-level tests use a new local world in the suite's private directory. */
#include "display.h"
#include <stdio.h>
#include <string.h>
#define VERIFY(e) do{if(!(e)){fprintf(stderr,"Held action %d: %s\n",__LINE__,#e);return -1;}}while(0)
static void key(Game *g,unsigned code,int value){game_input(g,EV_KEY,code,value);}
static void steps(Game *g,int n){for(int i=0;i<n;i++)tick(g,keys_now());}
static void give(Game *g,Kind k,int n){
    *selected(g)=(Stack){.kind=k,.n=n};
    g->action_cd=0;
}
static int count(Game *g,Kind k){
    int n=0;
    for(int i=0;i<BAG;i++)if(g->bag[i].kind==k)n+=g->bag[i].n;
    return n;
}
/* A block's preferred digging tool must never grant that tool's actions
 * or harvesting tier to a player holding the block. */
static int held_blocks(Game *g){
    Level *w=g->world;
    g->menu=PLAY;g->player.slot=0;
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(63)+HALF};
    g->player.pitch=g->player.yaw=0;
    memset(g->mobs,0,sizeof g->mobs);memset(g->bag,0,sizeof g->bag);
    Kind hay=0;
    for(Kind k=1;k<ITEMS;k++)if(!strcmp(item[k].id,"mcl_farming:hay_block")){hay=k;break;}
    VERIFY(hay&&item[WOOD].strip);
    const struct {Kind held,tool,target,result;} pairs[]={
        {SOIL,SHOVEL,GRASS,PATH_BLOCK},{PLANK,AXE_WOOD,WOOD,item[WOOD].strip},{hay,HOE,GRASS,FARM}
    };
    for(unsigned i=0;i<sizeof pairs/sizeof *pairs;i++){
        VERIFY(place(w,64,7,66,pairs[i].target));
        give(g,pairs[i].held,2);
        key(g,BTN_RIGHT,1);key(g,BTN_RIGHT,0);
        VERIFY(block(w,64,7,66)==pairs[i].target&&block(w,64,7,65)==pairs[i].held&&selected(g)->n==1);
        VERIFY(place(w,64,7,65,AIR));
        give(g,pairs[i].tool,1);
        key(g,BTN_RIGHT,1);key(g,BTN_RIGHT,0);
        VERIFY(block(w,64,7,66)==pairs[i].result&&selected(g)->wear==1);
    }
    VERIFY(place(w,64,7,66,STONE));
    give(g,AIR,0);key(g,BTN_LEFT,1);
    int bare=g->dig_goal;key(g,BTN_LEFT,0);
    give(g,COBBLE,2);key(g,BTN_LEFT,1);
    VERIFY(g->attack==1&&bare>1&&bare<=900&&g->dig_goal==bare);
    steps(g,bare);key(g,BTN_LEFT,0);
    VERIFY(!block(w,64,7,66)&&count(g,COBBLE)==2);
    VERIFY(place(w,64,7,66,STONE));
    give(g,PICK_WOOD,1);key(g,BTN_LEFT,1);
    VERIFY(g->dig_goal>1&&g->dig_goal<bare);
    steps(g,g->dig_goal);key(g,BTN_LEFT,0);
    VERIFY(!block(w,64,7,66)&&count(g,COBBLE)==1&&selected(g)->wear==1);
    give(g,AIR,0);
    VERIFY(place(w,64,7,66,WOOD)&&edit(g,0)&&count(g,WOOD)==1);
    puts("PASS block placement, shovel, axe, hoe, bare-hand drops and pickaxe eligibility");
    return 0;
}
static int meal_targets(Game *g){
    static const Kind targets[]={TABLE,CHEST,FURNACE};
    static const int menus[]={WORKBENCH,CONTAINER,OVEN};
    Player *p=&g->player;
    p->at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(63)+HALF};
    p->pitch=p->yaw=0;
    for(int i=0;i<3;i++){
        p->at.x=UNIT(64+i)+HALF;
        VERIFY(place(g->world,64+i,7,66,targets[i]));
        for(int hunger=12;hunger<=20;hunger+=8){
            p->hunger=hunger;give(g,APPLE,2);
            key(g,BTN_RIGHT,1);key(g,BTN_RIGHT,0);
            VERIFY(g->menu==menus[i]&&!g->meal.left&&p->hunger==hunger&&selected(g)->n==2);
            key(g,KEY_ESC,1);key(g,KEY_ESC,0);
            VERIFY(g->menu==PLAY);
        }
    }
    /* Holding Shift still uses the food. An ordinary block needs no Shift. */
    for(int sneak=1;sneak>=0;sneak--){
        p->at.x=UNIT(sneak?64:67)+HALF;
        if(!sneak)VERIFY(place(g->world,67,7,66,SOIL));
        p->hunger=12;g->food_tick=0;give(g,APPLE,2);
        if(sneak)key(g,KEY_LEFTSHIFT,1);
        key(g,BTN_RIGHT,1);VERIFY(g->menu==PLAY&&g->meal.left==32);
        steps(g,32);key(g,BTN_RIGHT,0);
        if(sneak)key(g,KEY_LEFTSHIFT,0);
        VERIFY(!g->meal.left&&p->hunger==16&&selected(g)->n==1);
    }
    puts("PASS table, chest and furnace before eating, Shift-use and ordinary eating");
    return 0;
}
static int left_meals(Game *g){
    VERIFY(!new_run(g,MAP_FLAT,0,2674));
    g->menu=PLAY;g->world_ready=1;g->player.pitch=370;
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    memset(g->mobs,0,sizeof g->mobs);
    memset(g->bag,0,sizeof g->bag);g->player.slot=0;
    controls_reset();
    g->player.hunger=8;g->player.saturation=0;g->extra.pack.sat10=0;
    give(g,PICK_IRON,1);selected(g)->wear=7;
    Stack pick=*selected(g),*left=&g->extra.pack.offhand;
    *left=(Stack){.kind=APPLE,.n=2};
    key(g,BTN_RIGHT,1);steps(g,31);
    VERIFY(g->meal.off&&g->meal.left==1&&g->player.hunger==8&&left->n==2);
    key(g,BTN_RIGHT,0);steps(g,4);
    VERIFY(!g->meal.left&&left->n==2&&g->player.hunger==8);
    key(g,KEY_K,1);steps(g,16);key(g,KEY_F,1);key(g,KEY_F,0);key(g,KEY_K,0);
    VERIFY(!g->meal.left&&left->kind==PICK_IRON&&selected(g)->n==2);
    key(g,KEY_F,1);key(g,KEY_F,0);
    VERIFY(!memcmp(selected(g),&pick,sizeof pick)&&left->n==2);
    key(g,KEY_K,1);steps(g,32);
    VERIFY(left->n==1&&g->player.hunger==12);
    steps(g,32);key(g,KEY_K,0);
    VERIFY(!left->kind&&g->player.hunger==16&&!memcmp(selected(g),&pick,sizeof pick));
    for(int i=1;i<BAG;++i)g->bag[i]=(Stack){.kind=STONE,.n=64};
    const Kind before[]={MUSHROOM_STEW,HONEY,MILK,WATER_FLASK};
    const Kind after[]={BOWL,BOTTLE,BUCKET,BOTTLE};
    for(unsigned i=0;i<sizeof before/sizeof before[0];i++){
        *left=(Stack){.kind=before[i],.n=1};
        g->player.hunger=10;g->action_cd=0;
        if(before[i]==HONEY)apply_status(g,NULL,EF_POISON,1,500);
        if(before[i]==MILK)apply_status(g,NULL,EF_SWIFTNESS,1,500);
        key(g,BTN_RIGHT,1);steps(g,31);
        VERIFY(g->meal.left==1&&g->meal.off&&left->kind==before[i]);
        steps(g,1);key(g,BTN_RIGHT,0);
        VERIFY(!g->meal.left&&left->kind==after[i]&&left->n==1);
        VERIFY(!memcmp(selected(g),&pick,sizeof pick)&&count(g,STONE)==64*(BAG-1));
        if(before[i]==HONEY)VERIFY(!benefit(g,EF_POISON));
        if(before[i]==MILK)VERIFY(!benefit(g,EF_SWIFTNESS));
    }
    give(g,APPLE,1);*left=(Stack){.kind=DRIED_KELP,.n=1};
    g->player.hunger=8;
    key(g,KEY_K,1);steps(g,32);key(g,KEY_K,0);
    VERIFY(!selected(g)->kind&&g->player.hunger==12&&left->kind==DRIED_KELP);
    g->action_cd=0;key(g,KEY_K,1);steps(g,15);
    VERIFY(g->meal.left==1&&g->meal.off);
    VERIFY(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    controls_reset();
    VERIFY(!g->meal.left&&g->player.hunger==12&&left->kind==DRIED_KELP);
    puts("PASS left-hand meals, interrupted input, both swaps, exact tool wear, container returns with full inventory, hand order and saving mid-bite");
    return 0;
}
int held_use_test(Game *g){
    VERIFY(!new_run(g,MAP_FLAT,0,2674));
    g->menu=PLAY;g->world_ready=1;g->player.pitch=370;
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    memset(g->mobs,0,sizeof g->mobs);
    memset(g->bag,0,sizeof g->bag);g->player.slot=0;
    controls_reset();
    g->player.hunger=12;g->player.saturation=0;g->extra.pack.sat10=0;
    give(g,APPLE,3);
    key(g,KEY_K,1);VERIFY(g->meal.left==32&&g->player.hunger==12);
    steps(g,31);VERIFY(g->meal.left==1&&g->player.hunger==12&&selected(g)->n==3);
    key(g,KEY_K,0);steps(g,2);VERIFY(!g->meal.left&&selected(g)->n==3);
    key(g,KEY_K,1);steps(g,12);key(g,KEY_2,1);key(g,KEY_2,0);
    steps(g,25);key(g,KEY_K,0);
    VERIFY(!g->meal.left&&g->player.slot==1&&count(g,APPLE)==3);
    set_slot(g,0);key(g,BTN_RIGHT,1);steps(g,5);key(g,KEY_ESC,1);key(g,KEY_ESC,0);
    VERIFY(g->menu==BREAK_MENU&&!g->meal.left&&!g->using_item);
    key(g,BTN_RIGHT,0);key(g,KEY_ESC,1);key(g,KEY_ESC,0);
    VERIFY(g->menu==PLAY&&selected(g)->n==3);
    key(g,KEY_K,1);steps(g,17);game_input(g,EV_SYN,SYN_DROPPED,0);
    steps(g,21);VERIFY(!g->meal.left&&selected(g)->n==3);
    key(g,KEY_K,1);steps(g,12);key(g,BTN_RIGHT,1);key(g,KEY_K,0);
    steps(g,20);VERIFY(g->player.hunger==16&&selected(g)->n==2);
    steps(g,32);VERIFY(g->player.hunger==20&&selected(g)->n==1);
    steps(g,40);key(g,BTN_RIGHT,0);VERIFY(selected(g)->n==1&&!g->meal.left);
    g->player.hunger=12;
    give(g,DRIED_KELP,2);key(g,KEY_K,1);steps(g,15);
    VERIFY(g->meal.left==1&&g->player.hunger==12);
    steps(g,1);key(g,KEY_K,0);VERIFY(g->player.hunger==13&&selected(g)->n==1);
    give(g,MUSHROOM_STEW,1);key(g,KEY_K,1);steps(g,32);key(g,KEY_K,0);
    VERIFY(count(g,BOWL)==1&&!count(g,MUSHROOM_STEW));
    give(g,MILK,1);apply_status(g,NULL,EF_SWIFTNESS,1,500);
    key(g,KEY_K,1);steps(g,31);VERIFY(benefit(g,EF_SWIFTNESS)&&count(g,MILK)==1);
    steps(g,1);key(g,KEY_K,0);
    VERIFY(!benefit(g,EF_SWIFTNESS)&&!count(g,MILK)&&count(g,BUCKET)==1);
    give(g,WATER_FLASK,1);key(g,KEY_K,1);steps(g,31);
    VERIFY(count(g,WATER_FLASK)==1&&!count(g,BOTTLE));steps(g,1);key(g,KEY_K,0);
    VERIFY(count(g,BOTTLE)==1&&!count(g,WATER_FLASK));
    give(g,HONEY,1);apply_status(g,NULL,EF_POISON,1,500);
    key(g,KEY_K,1);steps(g,31);VERIFY(benefit(g,EF_POISON));steps(g,1);key(g,KEY_K,0);
    VERIFY(!benefit(g,EF_POISON)&&!count(g,HONEY)&&count(g,BOTTLE)==1);
    give(g,APPLE,2);g->player.hunger=10;key(g,KEY_K,1);steps(g,27);
    VERIFY(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    VERIFY(!g->meal.left&&g->player.hunger==10&&selected(g)->n==2);
    controls_reset();
    VERIFY(!held_blocks(g)&&!meal_targets(g)&&!left_meals(g));
    puts("PASS held eating, early release, slot change, pause, dropped input, simultaneous keys, kelp, milk, honey, flask and reload");
    return 0;
}
