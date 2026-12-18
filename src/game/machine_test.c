/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "play.h"
#include <stdio.h>
#include <string.h>

#define CHECK(t) do { if(!(t)){fprintf(stderr,"Machinery test %d failed  %s\n",__LINE__,#t);return 1;} } while(0)
static void step(Game *g,int n){
    while(n--){g->ticks++;circuit_tick(g,1);}
}
static Device *at(Level *w,int x,int z){
    return device_at(w,address(w,x,6,z));
}
static Store *bin(Level *w,int x,int y,int z){
    int i=store_at(w,address(w,x,y,z),1);return i<0?NULL:w->stores+i;
}
static int signal_test(Game *g){
    Level *w=g->world;
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    memset(g->mobs,0,sizeof g->mobs);
    CHECK(place(w,8,6,9,LEVER_ON));
    for(int n=1;n<=16;n++)CHECK(place(w,8+n,6,9,WIRE));
    CHECK(place(w,23,6,10,RED_LAMP)&&place(w,25,6,9,RED_LAMP));
    circuit_tick(g,0);
    for(int n=1;n<=16;n++)CHECK(at(w,8+n,9)&&at(w,8+n,9)->signal==16-n);
    CHECK(block(w,23,6,10)==RED_LIT&&block(w,25,6,9)==RED_LAMP);
    CHECK(place(w,24,6,9,REPEATER+2));at(w,24,9)->face=1;
    circuit_tick(g,0);step(g,4);
    CHECK(at(w,24,9)->wait==2&&block(w,25,6,9)==RED_LAMP);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(at(w,24,9)&&at(w,24,9)->wait==2&&at(w,24,9)->face==1);
    step(g,1);CHECK(block(w,25,6,9)==RED_LAMP);
    step(g,1);CHECK(block(w,25,6,9)==RED_LIT&&block(w,24,6,9)==REPEATER_ON+2);
    CHECK(place(w,24,6,8,REPEATER)&&place(w,24,6,7,RED_BLOCK));
    circuit_tick(g,0);step(g,2);
    CHECK(block(w,24,6,9)==REPEATER_ON+4);
    CHECK(place(w,8,6,9,LEVER));step(g,8);
    CHECK(block(w,25,6,9)==RED_LIT&&!at(w,23,9)->signal);
    CHECK(place(w,24,6,7,AIR));circuit_tick(g,0);step(g,8);
    CHECK(block(w,25,6,9)==RED_LAMP&&block(w,24,6,9)==REPEATER+2);
    CHECK(place(w,18,6,18,CHEST)&&place(w,18,6,19,COMPARE)&&place(w,18,6,20,RED_LAMP));
    Store *s=bin(w,18,6,18);CHECK(s);
    s->cells[5]=(Stack){.kind=PLANK,.n=1};
    circuit_tick(g,0);step(g,2);
    CHECK(at(w,18,19)->signal==1&&block(w,18,6,20)==RED_LIT);
    CHECK(place(w,19,6,19,RED_BLOCK));circuit_tick(g,0);step(g,2);
    CHECK(!at(w,18,19)->signal&&block(w,18,6,20)==RED_LAMP);
    for(int i=0;i<27;i++)s->cells[i]=(Stack){.kind=PLANK,.n=64};
    step(g,6);CHECK(at(w,18,19)->signal==15);
    Aim a={.valid=1,.x=18,.y=6,.z=19,.kind=COMPARE_ON};
    CHECK(machine_use(g,a,0));step(g,2);CHECK(!at(w,18,19)->signal);
    CHECK(place(w,19,6,19,WIRE)&&place(w,20,6,19,WIRE)&&place(w,21,6,19,RED_BLOCK));
    circuit_tick(g,0);step(g,2);CHECK(at(w,18,19)->signal==1);
    CHECK(place(w,36,6,9,BUTTON_STONE)&&place(w,36,6,10,RED_LAMP));
    CHECK(machine_use(g,(Aim){.valid=1,.x=36,.y=6,.z=9,.kind=BUTTON_STONE},0));
    step(g,19);CHECK(block(w,36,6,10)==RED_LIT);
    step(g,1);CHECK(block(w,36,6,10)==RED_LAMP&&block(w,36,6,9)==BUTTON_STONE);
    CHECK(place(w,20,6,30,OBSERVER)&&place(w,20,6,31,RED_LAMP));
    CHECK(place(w,20,6,29,GRASS));step(g,2);
    CHECK(block(w,20,6,31)==RED_LIT);step(g,2);
    CHECK(block(w,20,6,31)==RED_LAMP);
    CHECK(place(w,39,6,8,RED_TORCH)&&place(w,39,6,9,RED_LAMP));
    step(g,3);CHECK(block(w,39,6,9)==RED_LIT);
    CHECK(place(w,39,5,8,RED_BLOCK));step(g,3);
    CHECK(block(w,39,6,9)==RED_LAMP&&block(w,39,6,8)==RED_TORCH-2);
    puts("PASS 15 dust levels, comparator fullness and subtraction, 6 tick delay across save, side lock, button, observer, inverter");
    return 0;
}
static int piston_test(Game *g){
    Level *w=g->world;
    CHECK(place(w,36,6,21,PISTON)&&place(w,36,6,20,LEVER_ON));
    for(int i=1;i<=13;i++)CHECK(place(w,36,6,21+i,i==1?GLASS:STONE));
    circuit_tick(g,0);CHECK(block(w,36,6,21)==PISTON&&block(w,36,6,22)==GLASS&&!block(w,36,6,35));
    CHECK(place(w,36,6,34,AIR));
    Vec back=g->player.at;
    g->player.at=(Vec){UNIT(36)+HALF,UNIT(6)+EYE,UNIT(34)+HALF};
    circuit_tick(g,0);CHECK(block(w,36,6,22)==GLASS);
    g->player.at=back;step(g,2);
    CHECK(block(w,36,6,22)==PUSHER&&block(w,36,6,23)==GLASS&&block(w,36,6,34)==STONE);
    CHECK(place(w,36,6,20,LEVER));step(g,1);
    CHECK(!block(w,36,6,22)&&block(w,36,6,23)==GLASS);
    CHECK(place(w,41,6,21,STICKY_PISTON)&&place(w,41,6,20,LEVER_ON));
    CHECK(place(w,41,6,22,WOOD)&&place(w,41,6,23,CHEST));
    Store *box=bin(w,41,6,23);CHECK(box);box->cells[8]=(Stack){.kind=APPLE,.n=5};
    step(g,1);CHECK(block(w,41,6,22)==WOOD&&box->cells[8].n==5);
    *box=(Store){0};CHECK(place(w,41,6,23,AIR));step(g,1);
    CHECK(block(w,41,6,22)==STICKY_HEAD&&block(w,41,6,23)==WOOD);
    CHECK(place(w,41,6,20,LEVER));step(g,1);
    CHECK(block(w,41,6,22)==WOOD&&!block(w,41,6,23));
    CHECK(place(w,41,6,20,LEVER_ON));step(g,1);
    CHECK(place(w,41,6,21,AIR)&&!block(w,41,6,22)&&block(w,41,6,23)==WOOD);
    CHECK(place(w,14,6,127,PISTON)&&place(w,14,6,126,RED_BLOCK));
    step(g,1);CHECK(block(w,14,6,127)==PISTON);
    puts("PASS 12 block push, 13 block jam, player and chest protection, boundary, sticky pull and removal");
    return 0;
}

static int transport_test(Game *g){
    Level *w=g->world;
    int x=43,z=48;
    CHECK(place(w,x,8,z,CHEST)&&place(w,x,7,z,HOPPER)&&place(w,x,6,z,CHEST));
    Store *src=bin(w,x,8,z),*dest=bin(w,x,6,z),*hopper=bin(w,x,7,z);CHECK(src&&dest&&hopper);
    Stack special={.kind=GOLD_BOOTS,.n=1,.wear=29,.style=5};
    CHECK(add_charm(&special,EN_PROTECTION,2));
    src->cells[0]=special;src->cells[1]=(Stack){.kind=COBBLE,.n=3};
    CHECK(place(w,x+1,7,z,RED_BLOCK));step(g,20);
    CHECK(!hopper->cells[0].n&&src->cells[0].n&&block(w,x,7,z)==HOPPER+1);
    CHECK(place(w,x+1,7,z,AIR));step(g,1);
    CHECK(!src->cells[0].n&&same_item(hopper->cells[0],special));
    step(g,7);CHECK(!dest->cells[0].n);
    step(g,1);CHECK(same_item(dest->cells[0],special)&&hopper->cells[0].n==1&&src->cells[1].n==2);
    for(int i=1;i<27;i++)dest->cells[i]=(Stack){.kind=PLANK,.n=64};
    step(g,24);CHECK(hopper->cells[0].n==3&&dest->cells[1].n==64&&!src->cells[1].n);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    dest=bin(w,x,6,z);hopper=bin(w,x,7,z);
    CHECK(dest&&hopper&&same_item(dest->cells[0],special)&&hopper->cells[0].n==3);
    dest->cells[23]=(Stack){0};step(g,8);
    CHECK(dest->cells[23].kind==COBBLE&&dest->cells[23].n==1&&hopper->cells[0].n==2);
    x+=6;
    CHECK(place(w,x,7,z,FURNACE)&&place(w,x,8,z,HOPPER)&&place(w,x+1,7,z,HOPPER));
    CHECK(place(w,x,6,z,HOPPER)&&place(w,x,5,z,CHEST));
    Device *d=device_at(w,address(w,x+1,7,z));CHECK(d);d->face=0;
    bin(w,x,8,z)->cells[0]=(Stack){.kind=COBBLE,.n=1};
    bin(w,x+1,7,z)->cells[0]=(Stack){.kind=COAL,.n=1};
    for(int n=0;n<210;n++){step(g,1);furnaces(g);}
    CHECK(bin(w,x,5,z)->cells[0].kind==STONE&&bin(w,x,7,z)->heat);
    x+=6;
    CHECK(place(w,x,6,z,DISPENSER)&&place(w,x,6,z-1,LEVER_ON));
    Store *s=bin(w,x,6,z);CHECK(s);
    s->cells[0]=(Stack){.kind=MCL_ARROW,.n=5};step(g,4);
    CHECK(s->cells[0].n==4&&g->flying[0].state==FL_ARROW&&g->flying[0].vel.z>0);
    s->cells[0]=(Stack){.kind=WATER_BUCKET,.n=1};
    CHECK(place(w,x,6,z-1,LEVER));step(g,1);
    CHECK(place(w,x,6,z-1,LEVER_ON));step(g,1);
    CHECK(s->cells[0].kind==BUCKET&&block(w,x,6,z+1)==WATER);
    CHECK(place(w,x,6,z-1,LEVER));step(g,1);
    CHECK(place(w,x,6,z-1,LEVER_ON));step(g,1);
    CHECK(s->cells[0].kind==WATER_BUCKET&&!block(w,x,6,z+1));
    CHECK(place(w,x,6,z,DROPPER)&&place(w,x,6,z-1,LEVER)&&place(w,x,6,z+1,CHEST));
    step(g,1);CHECK(place(w,x,6,z-1,LEVER_ON));step(g,1);
    CHECK(!s->cells[0].kind&&bin(w,x,6,z+1)->cells[0].kind==WATER_BUCKET);
    g->active_store=store_at(w,address(w,x,6,z),0);
    g->menu=CONTAINER;g->held=(Stack){.kind=STONE,.n=1};
    CHECK(!activate_cell(g,CELL_STORE,9,0,0)&&activate_cell(g,CELL_STORE,8,0,0));
    g->active_store=store_at(w,address(w,43,7,z),0);
    g->held=(Stack){.kind=STONE,.n=1};
    CHECK(!activate_cell(g,CELL_STORE,5,0,0)&&activate_cell(g,CELL_STORE,4,0,0));
    go_menu(g,PLAY);
    puts("PASS 5 slot hopper, 8 tick lock and backpressure, SD gear tags, furnace line, one shot dispenser, buckets and dropper");
    return 0;
}
int circuits_test(Game *g){
    CHECK(!signal_test(g));CHECK(!piston_test(g));CHECK(!transport_test(g));
    return 0;
}

static int driver_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    Level *w=g->world;
    memset(g->mobs,0,sizeof g->mobs);
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(59)+HALF};g->player.yaw=0;
    for(int z=61;z<=78;z++)CHECK(place(w,64,6,z,z==68?SENSOR_RAIL:z>=62&&z<=67?BOOST_RAIL:RAIL));
    for(int x=65;x<=84;x++)CHECK(place(w,x,6,78,RAIL));
    for(int z=64;z<78;z++)CHECK(place(w,84,6,z,RAIL));
    CHECK(place(w,63,6,62,RED_BLOCK)&&place(w,65,6,68,RED_LAMP));
    CHECK(rail_edges(w,64,6,78)==6&&rail_edges(w,84,6,78)==5);
    CHECK(place(w,64,6,70,ACT_RAIL)&&place(w,64,6,71,BOOST_RAIL));
    CHECK(place(w,65,6,71,LEVER_ON));
    circuit_tick(g,0);
    CHECK(block(w,64,6,67)==BOOST_ON&&block(w,64,6,71)==BOOST_ON);
    CHECK(block(w,64,6,70)==ACT_RAIL);
    *selected(g)=(Stack){.kind=CART,.n=1};
    g->player.pitch=-410;
    CHECK(use_action(g,0)&&g->extra.riding&&!selected(g)->kind);
    g->player.pitch=0;
    Ride *r=g->extra.rides+g->extra.riding-1;
    unsigned char keys[KEY_CNT]={0};keys[KEY_W]=1;
    int peak=0,light=0,corner=0;
    for(int i=0;i<155;i++){
        tick(g,keys);move_player(g,keys,3277);
        CHECK(g->extra.riding&&g->player.at.x==r->at.x&&g->player.at.z==r->at.z);
        if(r->speed>peak)peak=r->speed;
        light+=block(w,65,6,68)==RED_LIT;
        corner|=(r->dx==1)|(r->dz==-1?2:0);
        if(i==19){
            Ride before=*r;
            CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
            CHECK(g->extra.riding&&!memcmp(&before,r,sizeof before));
        }
    }
    CHECK(corner==3&&peak==26214&&light>0&&light<7&&block(w,65,6,68)==RED_LAMP);
    CHECK((r->at.x>>16)==84&&r->at.z<UNIT(77));
    keys[KEY_W]=0;keys[KEY_S]=1;step(g,1);transport(g,keys);
    int prior=r->speed;transport(g,keys);CHECK(r->speed<prior);
    keys[KEY_LEFTSHIFT]=1;transport(g,keys);CHECK(!g->extra.riding&&!collision(w,g->player.at));
    memset(keys,0,sizeof keys);
    r->at=(Vec){UNIT(64)+HALF,UNIT(6)+4096,UNIT(70)+HALF};r->speed=0;r->dx=0;r->dz=1;r->yaw=0;
    g->extra.riding=1;CHECK(place(w,65,6,70,RED_BLOCK));
    step(g,1);CHECK(block(w,64,6,70)==ACT_ON);transport(g,keys);CHECK(!g->extra.riding);
    CHECK(place(w,64,6,65,BOOST_RAIL)&&place(w,63,6,62,AIR));
    step(g,2);CHECK(block(w,64,6,65)==BOOST_RAIL);
    r->at.z=UNIT(65)+HALF;r->speed=16000;
    transport(g,keys);CHECK(r->speed==8000);
    printf("PASS moving cart reload, 2 corners, 8 blocks/sec, sensor %d ticks, brakes and activator ejection\n",light);
    return 0;
}
static int port_test(Game *g){
    CHECK(!new_run(g,MAP_FRONTIER,0,8567));
    Level *w=g->world;memset(g->mobs,0,sizeof g->mobs);
    int y=79;
    for(int x=77;x<=83;x++)for(int z=78;z<=120;z++){
        place(w,x,y-1,z,STONE);place(w,x,y,z,x==77||x==83?PLANK:WATER);
    }
    Player *p=&g->player;p->at=(Vec){UNIT(80)+HALF,UNIT(y+1)+EYE,UNIT(77)+HALF};
    p->yaw=0;p->pitch=-360;
    *selected(g)=(Stack){.kind=BOAT+1,.n=1};
    CHECK(use_action(g,0)&&g->extra.riding==1&&!selected(g)->n);
    CHECK(ride_use(g,(Aim){0},0,1)&&g->menu==CONTAINER);
    g->held=(Stack){.kind=PICK_DIAMOND,.wear=123,.n=1};
    CHECK(add_charm(&g->held,EN_EFFICIENCY,4)&&activate_cell(g,CELL_STORE,26,0,0));
    go_menu(g,PLAY);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,8567));
    unsigned char keys[KEY_CNT]={0};keys[KEY_W]=1;
    for(int j=0;j<83;j++){
        transport(g,keys);CHECK(!frontier_step(g,1));
        CHECK(g->extra.riding==1&&g->extra.rides[0].at.z==p->at.z&&g->extra.rides[0].origin_z==g->extra.oz);
    }
    int world_z=g->extra.oz+(p->at.z>>16);
    CHECK(world_z>=22&&g->extra.oz>=-64);
    keys[KEY_D]=1;transport(g,keys);CHECK(g->extra.rides[0].yaw==86);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,8567));
    Stack tool=g->cargo[0].cells[26];
    CHECK(base_kind(tool.kind)==PICK_DIAMOND&&tool.wear==123&&bonus(tool,EN_EFFICIENCY)==4);
    CHECK(g->extra.oz+(p->at.z>>16)==world_z);
    keys[KEY_LEFTSHIFT]=1;transport(g,keys);CHECK(!g->extra.riding);
    printf("PASS water travel across SD boundaries to z=%d, steering and chest boat with worn Efficiency IV tool\n",world_z);
    return 0;
}
static int animal_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    memset(g->mobs,0,sizeof g->mobs);
    g->mobs[0]=(Mob){.at={UNIT(64)+HALF,UNIT(6),UNIT(66)+HALF},.type=PIG,.hp=10};
    *selected(g)=(Stack){.kind=SADDLE,.n=1};
    CHECK(mount_mob(g,g->mobs)&&!selected(g)->n&&mount_mob(g,g->mobs)&&g->extra.riding);
    *selected(g)=(Stack){.kind=CARROT_STICK,.n=1};
    CHECK(ride_use(g,(Aim){0},0,1)&&selected(g)->wear==7);
    for(int i=0;i<20;i++)tick(g,keys_now());
    CHECK(g->mobs[0].at.z>UNIT(71)&&g->mobs[0].at.z==g->player.at.z);
    g->extra.rides[0].speed=10000;selected(g)->wear=item[CARROT_STICK].uses-2;
    CHECK(ride_use(g,(Aim){0},0,1)&&selected(g)->kind==ROD);
    unsigned char keys[KEY_CNT]={0};keys[KEY_LEFTSHIFT]=1;
    transport(g,keys);CHECK(!g->extra.riding&&(g->mobs[0].state&SHORN)&&!g->extra.rides[0].kind);
    puts("PASS saddle, controlled pig, carrot boost, steering tool wear and fishing rod return");
    return 0;
}
int transit_test(Game *g){
    CHECK(!driver_test(g));CHECK(!port_test(g));CHECK(!animal_test(g));
    return 0;
}
