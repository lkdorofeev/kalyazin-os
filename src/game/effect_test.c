/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "play.h"
#include <stdio.h>
#include <string.h>
#define CHECK(expr) do{ if(!(expr)){fprintf(stderr,"Test failed %s:%d (%s)\n",__FILE__,__LINE__,#expr);return -1;} }while(0)
static Stack one(Kind k){return (Stack){.kind=k,.n=1};}
int defenses_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    memset(g->mobs,0,sizeof g->mobs);
    Stack *boots=&g->armor[3];
    *boots=one(IRON_BOOTS);
    int damage=effective_armor(g,16);
    CHECK(add_charm(boots,EN_BLAST_PROTECTION,4));
    CHECK(armor_damage(g,16,ATTACK_BURST,NULL)<damage&&effective_armor(g,16)==damage);
    CHECK(boots->wear==12);
    CHECK(add_charm(boots,EN_FEATHER_FALLING,4));
    CHECK(armor_damage(g,16,ATTACK_FALL,NULL)==8&&boots->wear==12);
    *boots=one(IRON_BOOTS);
    CHECK(add_charm(boots,EN_FIRE_PROTECTION,4));
    CHECK(armor_damage(g,16,ATTACK_FIRE,NULL)<damage);
    *boots=one(IRON_BOOTS);
    CHECK(add_charm(boots,EN_PROJECTILE_PROTECTION,4));
    CHECK(armor_damage(g,16,ATTACK_RANGED,NULL)<damage);
    CHECK(add_charm(boots,EN_THORNS,3));
    Mob *m=g->mobs;
    *m=(Mob){.type=ZOMBIE,.at=g->player.at,.hp=20};
    int n=0;
    for(;m->hp==20&&n<32;n++)armor_damage(g,2,ATTACK_HIT,m);
    CHECK(m->hp>=16&&m->hp<20&&boots->wear==4+n+2);
    *boots=(Stack){0};
    g->extra.pack.offhand=one(TOTEM);
    *selected(g)=one(APPLE);
    apply_status(g,NULL,EF_POISON,1,120);
    hurt(g,40);
    CHECK(g->player.hp==1&&g->menu==PLAY&&selected(g)->kind==APPLE&&!g->extra.pack.offhand.kind);
    CHECK(!benefit(g,EF_POISON)&&benefit(g,EF_REGENERATION)==2&&benefit(g,EF_FIRE_RESISTANCE)==1);
    CHECK(g->vitals.absorption==8&&g->vitals.expires==100);
    g->player.recovery=0;hurt(g,3);CHECK(g->player.hp==1&&g->vitals.absorption==5);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&g->vitals.absorption==5);
    CHECK(!switch_region(g,NETHER)&&g->vitals.absorption==5);
    CHECK(!switch_region(g,OVERWORLD)&&g->vitals.absorption==5);
    *selected(g)=one(MILK);
    CHECK(use_elixir(g,MILK)&&!benefit(g,EF_FIRE_RESISTANCE)&&!g->vitals.absorption);
    *selected(g)=one(GOLD_FRUIT);
    CHECK(use_action(g,1)&&g->meal.left==32&&!g->vitals.absorption);
    for(int i=0;i<32;i++)meal_tick(g);
    CHECK(g->vitals.absorption==16&&benefit(g,EF_RESISTANCE));
    puts("PASS blast, fire, fall and projectile protection, Thorns, totem offhand, absorption in both realms, milk");
    return 0;
}
int strike_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,1,2674));
    memset(g->mobs,0,sizeof g->mobs);
    g->player.yaw=0;g->player.pitch=-120;
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    CHECK(add_mob(g,COW,64,67,6,2048));
    *selected(g)=(Stack){0};
    int life=g->mobs[0].hp;
    hit_mob(g,g->mobs);CHECK(g->mobs[0].hp==life-1&&g->attack_wait);
    hit_mob(g,g->mobs);CHECK(g->mobs[0].hp==life-1);
    unsigned char k[768]={0};
    for(int i=0;i<10;i++)gear_tick(g,k);
    *selected(g)=one(BLADE);hit_mob(g,g->mobs);
    CHECK(g->mobs[0].hp==life-1-item[BLADE].damage&&!selected(g)->wear);
    harm_mob(g,g->mobs,40);CHECK(!g->mobs[0].type&&g->fallen[0].body.type==COW);
    draw_actors(g);CHECK(g->actor_spans>0);
    for(int i=0;i<FALL_TIME;i++)gear_tick(g,k);
    CHECK(!g->fallen[0].body.type);
    puts("PASS creative health, invulnerability window, recovery, knockback, protected tools, timed death");

    CHECK(!new_run(g,MAP_FLAT,0,2674));
    memset(g->mobs,0,sizeof g->mobs);
    g->player.yaw=0;g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    CHECK(add_mob(g,ZOMBIE,64,67,6,2048));
    Stack *s=selected(g);Mob *m=g->mobs;
    *s=one(BLADE);CHECK(add_charm(s,EN_SMITE,4)&&add_charm(s,EN_KNOCKBACK,2)&&add_charm(s,EN_FIRE_ASPECT,2));
    Fx z=m->at.z;hit_mob(g,m);
    CHECK(m->type&&m->at.z>z&&m->hp==10-item[BLADE].damage&&g->condition[0].burning==160);
    CHECK(s->wear==1);
    m->hp=16;m->type=SPIDER;*s=one(BLADE);
    CHECK(add_charm(s,EN_BANE_OF_ARTHROPODS,2));g->attack_wait=0;hit_mob(g,m);
    CHECK(g->condition[0].slow>=20&&m->hp==11-item[BLADE].damage);
    *s=one(MACE);CHECK(add_charm(s,EN_WIND_BURST,2)&&add_charm(s,EN_BREACH,3));
    g->player.fall=UNIT(4);g->attack_wait=0;
    CHECK(gear_damage(g,5)>21&&g->player.vel>UNIT(12)&&!g->player.fall);
    *s=one(ROD);
    CHECK(add_charm(s,EN_LUCK_OF_THE_SEA,3));
    int pools[3]={0};
    for(int j=0;j<1000;j++){
        pools[fishing_pool(3,j)]++;
        Stack fish=fishing_reward(g);
        CHECK(fish.kind&&valid_stack(fish));
    }
    CHECK(pools[0]==845&&pools[1]==42&&pools[2]==113);
    puts("PASS Smite, Knockback, Fire Aspect, Bane, Wind Burst, Breach, 1000 fishing rolls, Luck III");
    return 0;
}

int throw_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    memset(g->mobs,0,sizeof g->mobs);
    Player *p=&g->player;
    p->yaw=p->pitch=0;p->at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    Stack *s=selected(g);*s=one(TRIDENT);s->wear=13;
    CHECK(add_charm(s,EN_LOYALTY,3)&&add_charm(s,EN_CHANNELING,1)&&add_charm(s,EN_IMPALING,4));
    CHECK(!add_charm(s,EN_RIPTIDE,3));
    CHECK(place(g->world,64,7,73,STONE));
    CHECK(ranged_use(g));g->extra.bow_ticks=14;release_charge(g);
    CHECK(!s->kind&&g->thrown.kind&&g->thrown.wear==14);
    Stack saved=g->thrown;
    flights(g);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&same_item(saved,g->thrown));
    for(int j=0;j<28;j++)flights(g);
    CHECK(same_item(saved,*s)&&!g->thrown.kind&&!g->flying[0].life&&!g->drops[0].stack.kind);
    CHECK(ranged_use(g));g->extra.bow_ticks=20;release_charge(g);
    for(int j=0;j<BAG;j++)g->bag[j]=one(COBBLE);
    for(int j=0;j<28;j++)flights(g);
    CHECK(!g->thrown.kind&&g->drops[0].stack.wear==15&&bonus(g->drops[0].stack,EN_LOYALTY)==3);
    *s=saved;
    /* Simulate an older profile with the original item still in hand. */
    CHECK(fly_item(g,p->at,(Vec){0,0,ONE},FL_TRIDENT,TRIDENT,9,0));
    for(int j=0;j<16;j++)flights(g);
    CHECK(!g->drops[1].stack.kind&&same_item(saved,*s));
    *s=one(TRIDENT);CHECK(add_charm(s,EN_RIPTIDE,3));
    g->day_mode=1;
    CHECK(ranged_use(g));g->extra.bow_ticks=16;release_charge(g);
    CHECK(!g->vitals.jet&&!s->wear);
    CHECK(place(g->world,64,6,64,WATER));
    CHECK(ranged_use(g));g->extra.bow_ticks=16;release_charge(g);
    CHECK(g->vitals.jet==7&&s->wear==1);
    Fx z=p->at.z;
    move_player(g,(unsigned char[KEY_CNT]){0},3277);
    CHECK(p->at.z>z+ONE);
    puts("PASS thrown gear, mid-flight save, Loyalty III, full inventory, old flight record, wet/dry Riptide");
    return 0;
}
int frost_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    Player *p=&g->player;p->at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};p->ground=1;
    g->armor[3]=one(IRON_BOOTS);CHECK(add_charm(g->armor+3,EN_FROST_WALKER,2));
    Level *w=g->world;
    for(int x=65;x<=69;x++)CHECK(place(w,x,5,64,WATER));
    CHECK(place(w,66,6,64,STONE));
    extra_tick(g);
    CHECK(block(w,65,5,64)==FROST&&block(w,66,5,64)==WATER);
    CHECK(block(w,68,5,64)==FROST&&block(w,69,5,64)==WATER);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(block(w,65,5,64)==FROST);
    g->armor[3]=(Stack){0};
    for(int j=0;j<280;j++)tick(g,(unsigned char[KEY_CNT]){0});
    CHECK(block(w,65,5,64)==WATER);
    puts("PASS Frost Walker II span, roof check and natural thaw after SD reload");
    return 0;
}
