/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Real gameplay inputs and throwaway saves. Keep the resolver tests
 * independent of the frame rate and of visual benchmark fly-throughs. */
#include "play.h"
#include "mob_ai.h"
#include <stdio.h>
#include <string.h>
#define CHECK(e) do{if(!(e)){fprintf(stderr,"Contact test %d: %s\n",__LINE__,#e);return -1;}}while(0)
static void tap(Game *g,unsigned code){
    game_input(g,EV_KEY,code,1);game_input(g,EV_KEY,code,0);
}
static int field(Game *g,int kind){
    controls_reset();CHECK(!new_run(g,MAP_FLAT,0,2674));
    memset(g->mobs,0,sizeof g->mobs);
    memset(g->bag,0,sizeof g->bag);
    g->menu=PLAY;g->clock=7000;g->day_mode=1;g->visuals=0;
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(63)+HALF};
    g->player.yaw=0;g->player.pitch=-130;g->player.ground=1;
    CHECK(add_mob(g,kind,64,66,6,2048));
    return 0;
}
static int corner(Game *g){
    CHECK(!field(g,ZOMBIE));
    g->player.yaw=512;g->player.pitch=0;
    Mob *m=g->mobs;
    Fx r=mob_width(ZOMBIE);
    m->at.x=g->player.at.x+ONE;
    m->at.z=g->player.at.z+ONE+2*r+1;
    CHECK(!interact_mob(g,0));
    /* Two Q16 units separate a miss from a ray grazing the corner.
     * Move the occluding plane by just one more to expose the same hit. */
    m->at.z-=2;
    g->aim=(Aim){.valid=1,.distance=ratio(ONE+r-1,cosq(512))};
    CHECK(!aimed_mob(g)&&!interact_mob(g,0));
    g->aim.distance++;
    CHECK(aimed_mob(g)==m&&interact_mob(g,0)&&m->hp==mob_hp(ZOMBIE)-1);
    CHECK(!field(g,COW));
    g->animal[0].growing=1000;
    tap(g,BTN_LEFT);CHECK(m->hp==mob_hp(COW));
    g->player.pitch=-270;
    *selected(g)=(Stack){.kind=BUCKET,.n=1};
    tap(g,BTN_RIGHT);CHECK(selected(g)->kind==BUCKET&&!possessions(g,MILK));
    *selected(g)=(Stack){0};
    tap(g,KEY_J);CHECK(m->hp==mob_hp(COW)-1);
    /* Slot order must not decide who is closest. */
    CHECK(!field(g,COW));
    CHECK(add_mob(g,PIG,64,65,6,2048));
    g->player.pitch=-222;
    tap(g,BTN_LEFT);
    CHECK(m->hp==mob_hp(COW)&&m[1].hp==mob_hp(PIG)-1);
    return 0;
}
static int shove(Game *g,int sprint){
    CHECK(!field(g,COW));Mob *m=g->mobs;
    Fx start=m->at.z;
    if(sprint){
        game_input(g,EV_KEY,KEY_W,1);game_input(g,EV_KEY,KEY_LEFTCTRL,1);
        move_player(g,keys_now(),3277);CHECK(g->run&&g->motion_z>0);
    }
    Fx speed=g->motion_z;
    game_input(g,EV_KEY,BTN_LEFT,1);
    CHECK(g->attack==2&&m->hp==mob_hp(COW)-1&&g->impacts[0].flash);
    CHECK(!g->run&&(!sprint||g->motion_z<speed));
    CHECK(m->at.z-start==(1+sprint)*ONE/32);
    for(int i=0;i<5;i++){
        Fx from=m->at.z;
        tick(g,keys_now());
        CHECK(m->at.z>from&&m->at.z-from<=3*(1+sprint)*ONE/32);
        g->subtick=0;CHECK(body_position(g,0).z==from);
        uint32_t pixels=0;
        if(!i){
            CHECK(!session_prepare(g));draw_actors(g);
            CHECK(g->actor_spans&&!session_render(g));narrow_all();
            pixels=crc32_data(view,sizeof scene->surface);
        }
        g->subtick=HALF;CHECK(body_position(g,0).z==from+(m->at.z-from)/2);
        if(!i){
            draw_actors(g);
            CHECK(g->actor_spans&&!session_render(g));narrow_all();
            CHECK(pixels!=crc32_data(view,sizeof scene->surface));
        }
    }
    CHECK(m->at.z-start==(1+sprint)*3*ONE/8);
    for(int i=0;i<10;i++){
        game_input(g,EV_KEY,BTN_LEFT,2);tick(g,keys_now());
    }
    CHECK(!g->impacts[0].step&&!g->impacts[0].flash&&m->hp==mob_hp(COW)-1);
    game_input(g,EV_KEY,BTN_LEFT,0);
    CHECK(!g->attack);
    return 0;
}
static int turn_after_contact(Game *g){
    CHECK(!field(g,COW));
    Mob *m=g->mobs;
    m->yaw=1024;g->player.pitch=-200;g->subtick=HALF;
    tap(g,BTN_LEFT);
    CHECK(m->hp==mob_hp(COW)-1&&m->yaw==0&&g->impacts[0].turn==1024);
    /* At contact the actor must still draw broadside. Compare against the
     * same flash and position with the original facing set explicitly. */
    CHECK(!session_prepare(g));draw_actors(g);
    int n=g->actor_spans;CHECK(n>0);
    uint32_t pose=crc32_data(scene->spans+1,n*sizeof(ActorSpan));
    m->yaw=1024;draw_actors(g);m->yaw=0;
    CHECK(n==g->actor_spans&&pose==crc32_data(scene->spans+1,n*sizeof(ActorSpan)));
    static const int expected[]={1024,864,512,160,0};
    for(int i=0;i<5;i++){
        gear_tick(g,keys_now());g->subtick=0;
        int yaw=m->yaw;
        Vec at=body_pose(g,0,&yaw);
        CHECK(!m->yaw&&yaw==expected[i]&&at.z==body_position(g,0).z);
        if(i<4){
            g->subtick=HALF;yaw=m->yaw;
            at=body_pose(g,0,&yaw);
            CHECK(yaw<expected[i]&&yaw>expected[i+1]&&at.z==body_position(g,0).z);
        }
    }
    CHECK(!g->impacts[0].turn);
    /* A turn across zero takes the short arc. A relocation cancels it. */
    for(int i=0;i<5;i++)gear_tick(g,keys_now());
    m->yaw=4080;g->player.yaw=16;hit_mob(g,m);
    CHECK(m->yaw==16&&g->impacts[0].turn==-32);
    for(int i=0;i<3;i++)gear_tick(g,keys_now());
    int yaw=m->yaw;body_pose(g,0,&yaw);CHECK(!yaw);
    m->at.x+=UNIT(3);yaw=m->yaw;
    CHECK(body_pose(g,0,&yaw).x==m->at.x&&yaw==16);
    gear_tick(g,keys_now());CHECK(!g->impacts[0].turn);
    return 0;
}
static int obstruction(Game *g){
    CHECK(!field(g,COW));
    Mob *m=g->mobs;Vec start=m->at;
    CHECK(place(g->world,64,6,67,STONE));
    *selected(g)=(Stack){.kind=STONE,.n=2};
    Aim a=ray(g);CHECK(a.valid&&a.kind==STONE&&a.pz==66&&a.py==6);
    tap(g,BTN_RIGHT);
    CHECK(!block(g->world,64,6,66)&&selected(g)->n==2);
    /* The old single corner probe at +X,+Z missed this left wall. */
    m->at.x=UNIT(64)+ONE*3/4;
    knockback(g,m,3,0);
    for(int i=0;i<6;i++)gear_tick(g,keys_now());
    CHECK(m->at.z+mob_width(COW)<=UNIT(67));
    CHECK(m->at.z>=start.z&&!g->impacts[0].step);
    CHECK(place(g->world,65,6,67,STONE));
    knockback(g,m,3,512);
    for(int i=0;i<6;i++)gear_tick(g,keys_now());
    CHECK(m->at.z+mob_width(COW)<=UNIT(67)&&m->at.x>start.x+ONE/2);
    CHECK(place(g->world,64,6,67,AIR)&&place(g->world,65,6,67,AIR));
    knockback(g,m,2,0);
    Vec saved=m->at;
    CHECK(g->impacts[0].step&&!save_active(g));
    CHECK(!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(m->type==COW&&m->at.z==saved.z&&!g->impacts[0].step);
    return 0;
}
static int falling(Game *g){
    CHECK(!field(g,COW));
    Level *w=g->world;
    /* The face is clear above our head, but its landing is occupied. */
    g->player.pitch=1024;
    *selected(g)=(Stack){.kind=SAND,.n=2};
    CHECK(place(w,64,9,63,STONE));
    Aim a=ray(g);CHECK(a.valid&&a.kind==STONE&&a.py==8);
    CHECK(!edit(g,1)&&selected(g)->n==2&&!collision(w,g->player.at));
    CHECK(place(w,64,10,63,SAND)&&place(w,64,11,63,GRAVEL));
    CHECK(edit(g,0)&&!collision(w,g->player.at));
    CHECK(g->drops[0].stack.kind==SAND&&g->drops[1].stack.kind==GRAVEL);
    CHECK(!block(w,64,10,63)&&!block(w,64,11,63));
    /* A side click above a cow or rail must not bypass the same checks. */
    g->player.pitch=120;
    CHECK(place(w,64,8,67,STONE));
    a=ray(g);CHECK(a.valid&&a.kind==STONE&&a.py==8&&a.pz==66);
    CHECK(!edit(g,1)&&selected(g)->n==2&&!block(w,64,6,66));
    g->mobs[0].at.x+=UNIT(2);
    CHECK(place(w,64,6,66,RAIL));
    CHECK(!edit(g,1)&&block(w,64,6,66)==RAIL&&selected(g)->n==2);
    CHECK(place(w,64,6,66,AIR));
    CHECK(edit(g,1)&&block(w,64,6,66)==SAND&&selected(g)->n==1);
    return 0;
}
static int landing(Game *g){
    const Kind floor[]={STONE,WOOD,LEAVES};
    for(unsigned i=0;i<sizeof floor/sizeof *floor;i++){
        CHECK(!field(g,COW));
        Mob *m=g->mobs;
        m->at.y+=ONE;g->player.at.y+=ONE;
        for(int x=60;x<69;x++)for(int z=61;z<72;z++)CHECK(place(g->world,x,6,z,floor[i]));
        tap(g,KEY_J);
        CHECK(m->hp==mob_hp(COW)-1);
        for(int t=0;t<18;t++){
            tick(g,keys_now());
            CHECK(m->type==COW&&m->at.y>=UNIT(7));
        }
        CHECK(m->at.y==UNIT(7));
    }
    return 0;
}
static int shelter(Game *g){
    CHECK(!field(g,ZOMBIE));
    Mob *m=g->mobs;
    Level *w=g->world;
    m->at.z=g->player.at.z;m->at.y=UNIT(9);
    CHECK(sight(g,m)&&place(w,64,8,63,STONE)&&!sight(g,m));
    CHECK(place(w,64,8,63,AIR)&&sight(g,m));
    /* The segment crosses just the corner of a full block between two
     * sample points. Reversing the ray must also detect that short chord. */
    Vec a={UNIT(63)+HALF,UNIT(7)+HALF,UNIT(63)+HALF};
    Vec b={UNIT(65)+HALF,UNIT(7)+HALF,UNIT(65)+HALF-1};
    CHECK(place(w,64,7,63,STONE));
    CHECK(!clear_mob_path(w,a,b)&&!clear_mob_path(w,b,a));
    b.z++;CHECK(clear_mob_path(w,a,b)&&clear_mob_path(w,b,a));
    CHECK(!field(g,SKELETON));w=g->world;
    CHECK(place(w,64,8,66,STONE)&&place(w,64,7,65,STONE));
    g->ticks=44;creatures(g);CHECK(!g->flying[0].life&&!g->night);
    CHECK(place(w,64,7,65,AIR));
    g->ticks=88;creatures(g);
    CHECK(g->flying[0].life&&g->flying[0].state==FL_ARROW);
    CHECK(!field(g,COW));
    m->at.z=g->player.at.z+UNIT(4);
    CHECK(!aimed_mob(g));g->creative=1;CHECK(aimed_mob(g)==m);
    m->at.z+=UNIT(2);CHECK(!aimed_mob(g));
    puts("PASS floor shelter, exact corner visibility, shaded daylight archers and separate reach limits");
    return 0;
}
static int pursuit(Game *g){
    CHECK(!field(g,ZOMBIE));
    Mob *m=g->mobs;
    g->night=1;g->player.at.z-=UNIT(3);
    for(int x=63;x<=65;x++)for(int y=6;y<=7;y++)CHECK(place(g->world,x,y,65,STONE));
    CHECK(!sight(g,m));
    int around=0,hp=g->player.hp;
    for(int step=0;step<122;step++){
        g->ticks=260+step;creatures(g);
        CHECK(m->type==ZOMBIE&&!body_blocked(g->world,m->at,mob_width(ZOMBIE),mob_height(ZOMBIE)));
        if((m->at.z>>16)==65&&((m->at.x>>16)<63||(m->at.x>>16)>65))around=1;
    }
    CHECK(around&&m->at.z<UNIT(63)&&g->player.hp<hp);
    puts("PASS zombie routes around a two-block wall before making contact");
    return 0;
}
static int guard_input(Game *g){
    CHECK(!field(g,ZOMBIE));
    *selected(g)=(Stack){.kind=BLADE,.n=1};
    g->extra.pack.offhand=(Stack){.kind=SHIELD,.n=1};
    tap(g,BTN_LEFT);
    int wait=g->attack_wait;
    CHECK(wait&&selected(g)->wear==1);
    game_input(g,EV_KEY,KEY_K,1);
    CHECK(g->blocking==GUARD_USE&&g->attack_wait==wait);
    Vec from=g->player.at;from.z+=ONE;
    CHECK(defend(g,from,5)&&g->player.hp==20&&g->extra.pack.offhand.wear==6);
    /* Switching between the two Use keys must not delay a new guard. */
    game_input(g,EV_KEY,KEY_K,0);CHECK(!g->blocking);
    game_input(g,EV_KEY,BTN_RIGHT,1);CHECK(g->blocking==GUARD_USE);
    game_input(g,EV_KEY,BTN_RIGHT,0);
    CHECK(!field(g,COW));int hp=g->mobs[0].hp;
    g->extra.pack.offhand=(Stack){.kind=SHIELD,.n=1};
    game_input(g,EV_KEY,BTN_RIGHT,1);
    tap(g,KEY_J);
    CHECK(g->blocking==GUARD_USE&&g->mobs[0].hp==hp&&!g->attack_wait);
    game_input(g,EV_KEY,BTN_RIGHT,0);
    tap(g,KEY_J);CHECK(g->mobs[0].hp==hp-1);
    CHECK(!field(g,COW));
    g->extra.pack.offhand=(Stack){.kind=SHIELD,.n=1};
    CHECK(place(g->world,64,7,65,STONE));
    *selected(g)=(Stack){.kind=PICK_IRON,.n=1};
    game_input(g,EV_KEY,KEY_J,1);tick(g,keys_now());
    CHECK(g->dig_time==1);
    game_input(g,EV_KEY,BTN_RIGHT,1);
    CHECK(g->blocking==GUARD_USE&&!g->attack&&!g->dig_time);
    game_input(g,EV_KEY,BTN_RIGHT,0);
    for(int i=0;i<8;i++)tick(g,keys_now());
    CHECK(!g->dig_time&&block(g->world,64,7,65)==STONE);
    game_input(g,EV_KEY,KEY_J,0);game_input(g,EV_KEY,KEY_J,1);
    tick(g,keys_now());CHECK(g->dig_time==1);
    game_input(g,EV_KEY,KEY_J,0);
    puts("PASS immediate shield after a strike, retained recovery, guard release and interrupted mining");
    memset(g->mobs,0,sizeof g->mobs);g->player.pitch=0;
    CHECK(place(g->world,64,7,66,STONE));
    game_input(g,EV_KEY,KEY_J,1);
    for(int i=0;i<50&&block(g->world,64,7,65);i++)tick(g,keys_now());
    CHECK(g->dig_repeat==5&&!block(g->world,64,7,65));
    game_input(g,EV_KEY,BTN_RIGHT,1);
    CHECK(g->blocking==GUARD_USE&&!g->attack&&g->dig_repeat==5);
    game_input(g,EV_KEY,BTN_RIGHT,0);game_input(g,EV_KEY,KEY_J,0);
    CHECK(place(g->world,64,7,67,TABLE));
    game_input(g,EV_KEY,BTN_LEFT,1);
    for(int i=0;i<50&&block(g->world,64,7,66);i++)tick(g,keys_now());
    for(int i=0;i<4;i++)tick(g,keys_now());
    CHECK(g->attack==1&&g->dig_repeat==1&&!g->dig_time);
    game_input(g,EV_KEY,BTN_LEFT,0);tap(g,KEY_K);
    CHECK(g->menu==WORKBENCH&&!g->blocking&&block(g->world,64,7,67)==TABLE);
    puts("PASS immediate guard and station after mining, unchanged held break delay");
    return 0;
}
static int quick_interactions(Game *g){
    CHECK(!field(g,COW));memset(g->mobs,0,sizeof g->mobs);
    CHECK(place(g->world,64,10,63,STONE));
    g->player.at.y=UNIT(11)+EYE;g->player.at.z=UNIT(64)+RADIUS-128;
    /* Both releases can precede the next frame. The initial step still
     * fits, but its momentum would carry the body over the edge. */
    game_input(g,EV_KEY,KEY_RIGHTSHIFT,1);tap(g,KEY_W);game_input(g,EV_KEY,KEY_RIGHTSHIFT,0);
    for(int i=0;i<30;i++)move_player(g,keys_now(),ONE/30);
    CHECK(g->player.at.y==UNIT(11)+EYE&&g->player.hp==20&&!g->tap_guard&&!g->crouched);
    CHECK(g->player.at.z>UNIT(64)+RADIUS-128&&g->player.at.z<UNIT(64)+RADIUS);
    CHECK(!field(g,COW));memset(g->mobs,0,sizeof g->mobs);
    g->player.pitch=0;
    Kind hands[]={PICK_WOOD,SHIELD,ZOOM_GLASS,BOW};
    Kind stations[]={TABLE,CHEST,FURNACE};
    int menus[]={WORKBENCH,CONTAINER,OVEN};
    for(int j=0;j<3;j++){
        CHECK(place(g->world,64,7,65,stations[j]));
        for(int i=0;i<4;i++){
            *selected(g)=(Stack){.kind=hands[i],.n=1};
            tap(g,KEY_K);CHECK(g->menu==menus[j]);tap(g,KEY_ESC);
            tap(g,BTN_RIGHT);CHECK(g->menu==menus[j]&&!g->extra.bow_ticks&&!g->telescope);
            tap(g,KEY_E);CHECK(g->menu==PLAY&&!g->blocking&&!g->action_cd);
        }
    }
    *selected(g)=(Stack){.kind=SHIELD,.n=1};
    game_input(g,EV_KEY,KEY_LEFTSHIFT,1);game_input(g,EV_KEY,BTN_RIGHT,1);
    CHECK(g->menu==PLAY&&g->blocking==GUARD_USE);
    game_input(g,EV_KEY,BTN_RIGHT,0);game_input(g,EV_KEY,KEY_LEFTSHIFT,0);
    puts("PASS released sneak nudge at a ledge, rapid station reopen, held item and sneak override");
    return 0;
}
static int offhand_actions(Game *g){
    const Kind goods[]={TORCH,STONE,GRAIN,MCL_SHEARS,BUCKET};
    for(int j=0;j<5;j++){
        CHECK(!field(g,j==3?SHEEP:COW));
        if(j<2)memset(g->mobs,0,sizeof g->mobs);
        g->player.pitch=j<2?-460:-204;
        g->bag[0]=(Stack){.kind=goods[j],.n=1};
        g->bag[1]=(Stack){.kind=PICK_IRON,.n=1,.wear=3};
        tap(g,KEY_1);tap(g,KEY_F);tap(g,KEY_2);
        Stack *other=&g->extra.pack.offhand;
        CHECK(other->kind==goods[j]&&selected(g)->kind==PICK_IRON);
        if(j==4)for(int i=0;i<BAG;i++)if(i!=1)g->bag[i]=(Stack){.kind=STONE,.n=64};
        Aim a=ray(g);
        tap(g,j&1?KEY_K:BTN_RIGHT);
        CHECK(selected(g)->kind==PICK_IRON&&selected(g)->wear==3&&!g->swing);
        CHECK(g->left_swing==6&&shown_left(g).kind==goods[j]);
        if(j<2)CHECK(a.valid&&!other->kind&&block(g->world,a.px,a.py,a.pz)==goods[j]);
        if(j==2)CHECK(!other->kind&&g->animal[0].cooldown&&(g->mobs[0].state&FED));
        if(j==3)CHECK(other->kind==MCL_SHEARS&&other->wear==1&&(g->mobs[0].state&SHORN));
        if(j==4){
            CHECK(other->kind==MILK&&other->n==1&&possessions(g,STONE)==64*(BAG-1));
            CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
            CHECK(other->kind==MILK&&other->n==1&&g->bag[1].kind==PICK_IRON&&g->bag[1].wear==3);
        }
    }
    CHECK(!field(g,COW));memset(g->mobs,0,sizeof g->mobs);
    g->player.pitch=-460;
    *selected(g)=(Stack){.kind=PLANK,.n=1};
    g->extra.pack.offhand=(Stack){.kind=TORCH,.n=2};
    Aim a=ray(g);tap(g,KEY_K);
    CHECK(block(g->world,a.px,a.py,a.pz)==PLANK&&!selected(g)->kind&&g->extra.pack.offhand.n==2);
    CHECK(g->swing==6&&!g->left_swing);
    puts("PASS offhand torch and stone, feeding, shearing, full-bag milk through save and main-hand priority");
    return 0;
}
static int sword_arc(Game *g){
    for(int sprint=0;sprint<=1;sprint++){
        CHECK(!field(g,ZOMBIE));
        Mob *m=g->mobs;
        g->player.at.z+=HALF;g->run=sprint;
        CHECK(add_mob(g,SKELETON,65,66,6,2048));
        CHECK(add_mob(g,ZOMBIE,63,66,6,2048)&&place(g->world,63,7,65,STONE));
        CHECK(add_mob(g,COW,65,65,6,2048));
        CHECK(sight(g,m+1)&&!sight(g,m+2));
        *selected(g)=(Stack){.kind=BLADE,.n=1};
        tap(g,BTN_LEFT);
        CHECK(m[0].hp==mob_hp(ZOMBIE)-item[BLADE].damage);
        CHECK(m[1].hp==mob_hp(SKELETON)-!sprint&&!!g->impacts[1].step==!sprint);
        CHECK(m[2].hp==mob_hp(ZOMBIE)&&m[3].hp==mob_hp(COW));
        CHECK(selected(g)->wear==1&&g->attack_wait);
        tap(g,BTN_LEFT);
        CHECK(selected(g)->wear==1&&m[1].hp==mob_hp(SKELETON)-!sprint);
    }
    puts("PASS charged sword arc, blocked target, safe livestock, sprint exclusion and single wear");
    return 0;
}
int contact_test(Game *g){
    CHECK(!quick_interactions(g)&&!offhand_actions(g));
    CHECK(!corner(g)&&!guard_input(g)&&!shove(g,0)&&!shove(g,1)&&!turn_after_contact(g));
    CHECK(!obstruction(g)&&!falling(g)&&!landing(g)&&!shelter(g)&&!pursuit(g)&&!sword_arc(g));
    puts("PASS near corners, juvenile aim, nearest mob, held attack, sprint impact, wall slide, interpolation, reload, falling blocks and tree landings, visible turns");
    return 0;
}
