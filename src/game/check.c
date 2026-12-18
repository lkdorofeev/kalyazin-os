/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* On-device smoke tests. Use only disposable saves in an empty directory. */
#include "display.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#define CHECK(expr) do{if(!(expr)){fprintf(stderr,"Error at %s:%d (%s)\n",__FILE__,__LINE__,#expr);return -1;}}while(0)
static void key(Game *g,unsigned code){
    game_input(g,EV_KEY,code,1);game_input(g,EV_KEY,code,0);
}
static void mouse_at(Game *g,int x,int y){
    game_input(g,EV_REL,REL_X,x-g->mouse_x);
    game_input(g,EV_REL,REL_Y,y-g->mouse_y);
}
static int world_frame(Game *g){
    draw_actors(g);CHECK(!session_render(g));CHECK(!scene->overflow);overlay(g);return 0;
}
int controls_test(Game *g){
    show_title(g);CHECK(!g->errors&&g->menu==HOME_MENU);
    paint_menu(g);key(g,KEY_ENTER);CHECK(g->menu==WORLDS);
    paint_menu(g);key(g,KEY_P);CHECK(g->menu==TEMPLATES);
    paint_menu(g);CHECK(!g->preferred);
    key(g,KEY_TAB);CHECK(g->preferred);
    key(g,KEY_TAB);CHECK(!g->preferred);
    key(g,KEY_TAB);CHECK(g->preferred);
    mouse_at(g,250,110);paint_menu(g);key(g,BTN_LEFT);CHECK(g->pending==MAP_FLAT+1);
    CHECK(!start_loaded(g,MAP_FLAT,1));CHECK(g->menu==PLAY&&g->creative&&g->world_ready);
    CHECK(!world_frame(g));
    CHECK(help_check());
    key(g,KEY_H);paint_menu(g);CHECK(g->menu==HELP&&!g->tab);
    key(g,KEY_PAGEUP);CHECK(g->tab==HELP_PAGES-1);
    mouse_at(g,333,210);paint_menu(g);key(g,BTN_LEFT);CHECK(!g->tab);
    key(g,KEY_PAGEDOWN);paint_menu(g);CHECK(g->tab==1);
    key(g,KEY_H);CHECK(g->menu==PLAY);
    key(g,KEY_E);paint_menu(g);CHECK(g->menu==CONTENT&&g->match_count==PALETTE_SIZE);
    key(g,KEY_PAGEDOWN);CHECK(g->first>0);
    key(g,KEY_SLASH);key(g,KEY_G);key(g,KEY_L);key(g,KEY_A);key(g,KEY_S);key(g,KEY_S);
    paint_menu(g);key(g,KEY_ENTER);paint_menu(g);
    CHECK(g->match_count>0&&g->selected==7);
    key(g,KEY_3);CHECK(g->player.slot==2&&selected(g)->kind==g->matches[0]);
    key(g,KEY_ENTER);CHECK(g->menu==PLAY);
    key(g,KEY_B);paint_menu(g);CHECK(g->menu==BACKPACK);
    mouse_at(g,118,198);paint_menu(g);key(g,BTN_LEFT);CHECK(g->held.kind==GRASS);
    key(g,KEY_ESC);CHECK(g->menu==PLAY&&!g->held.kind);
    key(g,KEY_P);paint_menu(g);CHECK(g->menu==BREAK_MENU);key(g,KEY_ESC);CHECK(g->menu==PLAY);
    game_input(g,EV_KEY,KEY_W,1);game_input(g,EV_SYN,SYN_DROPPED,0);CHECK(!keys_now()[KEY_W]);
    key(g,KEY_ESC);CHECK(g->menu==BREAK_MENU&&!g->quit);key(g,KEY_ESC);CHECK(g->menu==PLAY);
    Kind k=selected(g)->kind;CHECK(k);
    key(g,KEY_F);CHECK(!g->player.fly&&g->extra.pack.offhand.kind==k&&!selected(g)->kind);
    key(g,KEY_F);CHECK(selected(g)->kind==k&&!g->extra.pack.offhand.kind);
    key(g,KEY_SPACE);CHECK(!g->player.fly);key(g,KEY_SPACE);CHECK(g->player.fly);
    key(g,KEY_SPACE);key(g,KEY_SPACE);CHECK(!g->player.fly);
    key(g,KEY_W);game_input(g,EV_KEY,KEY_W,1);CHECK(g->sprint_latch);
    game_input(g,EV_KEY,KEY_W,0);CHECK(!g->sprint_latch);
    key(g,KEY_B);paint_menu(g);g->bag[0]=(Stack){.kind=PICK_DIAMOND,.n=1,.wear=380};
    CHECK(add_charm(&g->bag[0],EN_MENDING,1));
    Stack pickaxe=g->bag[0];Kind origin=g->bag[1].kind;
    mouse_at(g,118,198);paint_menu(g);key(g,KEY_2);
    CHECK(g->bag[0].kind==origin&&!memcmp(&g->bag[1],&pickaxe,sizeof pickaxe));
    key(g,KEY_F);CHECK(g->extra.pack.offhand.kind==origin&&!g->bag[0].kind);
    key(g,KEY_2);CHECK(!memcmp(&g->bag[0],&pickaxe,sizeof pickaxe));
    key(g,KEY_ESC);g->creative=0;key(g,KEY_E);CHECK(g->menu==BACKPACK);
    CHECK(!shortcut(g,CELL_ARMOR,1,0)&&!g->armor[1].kind);
    key(g,KEY_ESC);key(g,KEY_SPACE);key(g,KEY_SPACE);CHECK(!g->player.fly);
    g->bag[1]=(Stack){.kind=PLANK,.n=9};key(g,KEY_2);key(g,KEY_Q);CHECK(g->bag[1].n==8);
    game_input(g,EV_KEY,KEY_LEFTCTRL,1);key(g,KEY_Q);game_input(g,EV_KEY,KEY_LEFTCTRL,0);
    CHECK(!g->bag[1].kind&&g->drops[0].stack.kind==PLANK&&g->drops[0].stack.n==9);
    g->creative=1;
    key(g,KEY_F2);CHECK(!strncmp(g->message,"Screenshot_",11));
    key(g,KEY_F2);CHECK(!strncmp(g->message,"Screenshot_",11));
    key(g,KEY_F3);CHECK(g->info);key(g,KEY_F3);
    puts("PASS Esc pause, F swap, E inventory, double Space, sprint tap, Q stack, slot integrity, H and screen capture");
    return 0;
}
int physics_test(Game *g){
    Level *w=g->world;
    CHECK(!new_run(g,MAP_FLAT,1,2674));
    memset(g->mobs,0,sizeof g->mobs);
    Player *p=&g->player;
    p->at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(65)+HALF};p->yaw=p->pitch=0;
    int x=64,y=7,z=68;
    CHECK(place(w,x,y,z,STONE));
    Aim a=ray(g);CHECK(a.valid&&a.x==x&&a.y==y&&a.z==z&&a.pz==z-1);
    Player origin=*p;
    for(int i=1;i<=3;i++){
        key(g,KEY_F5);CHECK(g->perspective==i%3);
        CHECK(!render_play(g)&&g->view_active==i%3&&!memcmp(&origin,p,sizeof origin));
        CHECK(g->aim.valid&&g->aim.z==z);
    }
    CHECK(place(w,64,7,64,STONE));key(g,KEY_F5);
    CHECK(!render_play(g)&&!g->view_active&&!memcmp(&origin,p,sizeof origin));
    CHECK(place(w,64,7,64,AIR));key(g,KEY_F5);key(g,KEY_F5);
    /* Walls at the x=64,z=64 corner invalidate several batches. Test
     * steady-state reuse only once every queued remesh has completed. */
    key(g,BTN_RIGHT);CHECK(block(w,x,y,z-1)==GRASS);
    key(g,BTN_LEFT);CHECK(!block(w,x,y,z-1));
    CHECK(!world_frame(g));
    for(int i=0;w->pending_count&&i<16;i++)CHECK(!world_frame(g));
    CHECK(!w->pending_count);
    Face *before=w->chunks[index3(w,x>>4,y>>4,z>>4)].faces;
    int cost=worker.mesh_us;CHECK(!world_frame(g));CHECK(cost==worker.mesh_us);
    CHECK(w->chunks[index3(w,x>>4,y>>4,z>>4)].faces==before);
    CHECK(place(w,x,y,z,LEVER)&&place(w,x+1,y,z,WIRE)&&place(w,x+2,y,z,RED_LAMP));
    CHECK(use_action(g,0)&&block(w,x+2,y,z)==RED_LIT);
    CHECK(use_action(g,0)&&block(w,x+2,y,z)==RED_LAMP);
    CHECK(place(w,x,y,z,STONE)&&place(w,x,y-1,z,STONE));
    unsigned char keys[KEY_CNT]={0};keys[KEY_W]=1;
    for(int n=0;n<22;n++)move_player(g,keys,3277);
    CHECK(p->at.z<=UNIT(68)-RADIUS&&p->at.z>UNIT(67)&&!collision(w,p->at));
    keys[KEY_W]=0;keys[KEY_SPACE]=1;move_player(g,keys,3277);
    CHECK(p->at.y>EYE+UNIT(6));
    keys[KEY_SPACE]=0;
    for(int n=0;n<26;n++)move_player(g,keys,3277);
    CHECK(p->ground&&abs(p->at.y-(UNIT(6)+EYE))<1024);
    puts("PASS fixed-point movement, collision, picking, edit, cached meshes and redstone lever");
    return 0;
}
/* A busy frame can deliver both halves of a key tap before movement.
 * Exercise the actual evdev path, including remapping and interruption. */
static int jump_input_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    controls_reset();
    Player *p=&g->player;
    Vec base={UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    KeyLayout original=g->layout;
    g->layout=(KeyLayout){0};
    g->menu=PLAY;p->at=base;p->ground=1;
    key(g,KEY_SPACE);
    CHECK(!keys_now()[KEY_SPACE]);
    move_player(g,keys_now(),127);
    CHECK(p->at.y==base.y);
    move_player(g,keys_now(),385);
    CHECK(!p->ground&&p->at.y>base.y&&p->vel>0);
    Fx before=p->vel;
    key(g,KEY_SPACE);move_player(g,keys_now(),512);
    CHECK(p->vel<before);
    for(int i=0;i<24;i++)move_player(g,keys_now(),ONE/20);
    CHECK(p->ground&&p->at.y==base.y);
    key(g,KEY_SPACE);game_input(g,EV_SYN,SYN_DROPPED,0);
    move_player(g,keys_now(),ONE/20);CHECK(p->ground);
    key(g,KEY_SPACE);key(g,KEY_ESC);key(g,KEY_ESC);
    move_player(g,keys_now(),ONE/20);CHECK(g->menu==PLAY&&p->ground);
    g->layout.code[4]=KEY_Z;CHECK(valid_layout(&g->layout));
    key(g,KEY_SPACE);move_player(g,keys_now(),ONE/20);CHECK(p->ground);
    key(g,KEY_Z);move_player(g,keys_now(),ONE/20);CHECK(!p->ground&&p->vel>0);
    g->layout=(KeyLayout){0};g->creative=1;controls_reset();
    p->at=base;p->ground=1;p->vel=0;
    key(g,KEY_SPACE);key(g,KEY_SPACE);CHECK(p->fly);
    move_player(g,keys_now(),ONE/20);CHECK(!p->vel&&p->at.y==base.y);
    g->layout=original;controls_reset();
    puts("PASS short jump taps, remapped jump, no midair jump, pause, input loss and flight");
    return 0;
}
static void start_route(Game *g,Player start){
    g->player=start;
    g->travel_cost=0;
    g->microtime=g->motion_x=g->motion_z=g->turn_frac[0]=g->turn_frac[1]=0;
    g->jump_delay=g->jump_pending=g->sprint_latch=g->walk=g->eye_drop=0;
    g->hand_weight=g->step_lift=g->zoom_shift=0;
    g->eye_dx=g->eye_dy=g->eye_dz=g->eye_bob=0;
}
/* Submit the same evdev reports at regular and uneven frame boundaries.
 * Check the camera every frame as well as the final body position. */
static int short_inputs(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    KeyLayout layout=g->layout;unsigned visuals=g->visuals;
    g->layout=(KeyLayout){0};g->menu=PLAY;g->visuals=0;
    Player *p=&g->player,start=*p;
    start.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    start.ground=1;start.vel=start.pitch=start.yaw=start.distance=0;
    const int rates[]={128,10,20,24,30,60,90,0};
    const int mixed[]={9,71,16,22,23,48,61};
    for(int route=0;route<3;route++){
        Fx ref[8];
        for(unsigned i=0;i<sizeof rates/sizeof *rates;i++){
            controls_reset();start_route(g,start);
            if(!route){key(g,KEY_W);key(g,KEY_RIGHT);}
            else if(route==1)game_input(g,EV_KEY,KEY_W,1);
            else{
                p->at.y+=UNIT(8);p->ground=0;p->vel=-ONE;
                g->trail.boost=20;g->armor[1]=(Stack){.kind=WINGS,.n=1};
                game_input(g,EV_KEY,KEY_SPACE,1);game_input(g,EV_KEY,KEY_UP,1);
            }
            int carry=0;int64_t last=0;
            for(int j=0;last<2000000000LL;j++){
                int64_t t=rates[i]?1000000000LL*(j+1)/rates[i]:last+1000000LL*mixed[j%7];
                Fx dt=movement_time(t-last,&carry);Vec prev=eye_at(g);
                move_player(g,keys_now(),dt);
                if(route==1&&last>=1000000000LL){
                    Fx expected=(g->motion_z/128)*dt/512;
                    CHECK(abs(eye_at(g).z-prev.z-expected)<=1);
                }
                last=t;
            }
            CHECK(!carry&&!g->microtime);
            if(!route)CHECK(p->yaw==9&&p->at.z>start.at.z+ONE/32&&p->at.z<start.at.z+ONE/24);
            if(route==2)CHECK(p->pitch==1024&&p->at.y>start.at.y+UNIT(40));
            Fx state[]={p->at.x,p->at.y,p->at.z,p->yaw,p->pitch,p->vel,g->motion_x,g->motion_z};
            if(!i)memcpy(ref,state,sizeof ref);
            else CHECK(!memcmp(ref,state,sizeof ref));
        }
    }
    controls_reset();start_route(g,start);g->armor[1]=(Stack){0};g->trail.boost=0;
    g->layout.code[0]=KEY_Z;CHECK(valid_layout(&g->layout));
    key(g,KEY_Z);move_player(g,keys_now(),100);CHECK(p->at.z==start.at.z);
    move_player(g,keys_now(),412);CHECK(p->at.z>start.at.z);
    start_route(g,start);key(g,KEY_Z);key(g,KEY_UP);game_input(g,EV_SYN,SYN_DROPPED,0);
    move_player(g,keys_now(),512);CHECK(!p->pitch&&p->at.z==start.at.z);
    key(g,KEY_Z);key(g,KEY_E);key(g,KEY_E);move_player(g,keys_now(),512);
    CHECK(g->menu==PLAY&&p->at.z==start.at.z);
    game_input(g,EV_KEY,KEY_LEFTALT,1);key(g,KEY_LEFT);game_input(g,EV_KEY,KEY_LEFTALT,0);
    move_player(g,keys_now(),512);CHECK(p->yaw==4094);
    /* Compare the precise slab hit to a body placed directly at the
     * displayed eye, then walk against the same obstacle for a second. */
    start_route(g,start);p->pitch=-130;
    CHECK(place(g->world,64,7,66,OAK_HALF));
    game_input(g,EV_KEY,KEY_Z,1);move_player(g,keys_now(),ONE/20);
    CHECK(g->eye_dz>0);
    Aim seen=ray(g);Fx offset=g->eye_dz;p->at.z+=offset;g->eye_dz=0;
    Aim direct=ray(g);p->at.z-=offset;g->eye_dz=offset;
    CHECK(seen.kind==OAK_HALF&&seen.distance==direct.distance);
    for(int i=0;i<60;i++){
        move_player(g,keys_now(),ONE/60);
        CHECK(eye_at(g).z<=UNIT(66)-RADIUS);
    }
    CHECK(!g->eye_dz&&!g->motion_z);
    controls_reset();g->layout=layout;g->visuals=visuals;
    puts("PASS short movement and aim taps, fractional ground camera, precise slab hit and flight pitch at seven rates plus jitter");
    return 0;
}
static int movement_routes(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    KeyLayout layout=g->layout;unsigned visuals=g->visuals;
    g->layout=(KeyLayout){0};g->visuals=MOTION_DEFAULT;
    Level *w=g->world;
    Player *p=&g->player,start=*p;
    start.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    start.ground=1;start.vel=start.distance=start.fall=start.pitch=start.yaw=0;
    const int rates[]={128,10,20,24,30,60,90};
    unsigned char keys[KEY_CNT];
    /* Use real nanosecond frame boundaries. Endpoints, inertia, camera
     * and stride must match the single-step reference exactly. */
    for(int route=0;route<6;route++){
        memset(keys,0,sizeof keys);
        keys[KEY_W]=route!=3;keys[KEY_RIGHT]=route<2;
        keys[KEY_SPACE]=route==1;keys[KEY_LEFTCTRL]=route==1||route==5;
        keys[KEY_LEFT]=keys[KEY_LEFTALT]=keys[KEY_D]=route==2;
        if(route==3)CHECK(place(w,64,6,64,WATER));
        if(route==4)CHECK(place(w,64,7,65,shape_of(OAK_HALF)->part[1]));
        Fx ref[14]={0};
        for(unsigned i=0;i<sizeof rates/sizeof rates[0];i++){
            start_route(g,start);
            g->food_tick=0;
            if(route==3){p->at.y+=UNIT(14);p->ground=0;}
            if(route>=4){
                /* Release Shift under the last sliver of an upper slab.
                 * Clear it and finish one crouched footstep on the first
                 * microstep, before Ctrl can start a sprint. */
                p->at.z=UNIT(66)+RADIUS-1;
                p->distance=UNIT(2)-1;
                g->eye_drop=UNIT(35)/100;
                CHECK(collision(w,p->at));
            }
            int hz=rates[i],carry=0;
            int64_t last=0;
            for(int j=1;j<=hz*(route==3?2:1);j++){
                int64_t t=1000000000LL*j/hz;
                move_player(g,keys,movement_time(t-last,&carry));last=t;
            }
            CHECK(!carry&&!g->microtime);
            if(route==3)CHECK(p->hp==20&&p->ground&&p->at.y==start.at.y);
            else if(route>=4)CHECK(p->ground&&!g->crouched&&!g->eye_drop&&
                    p->at.z>UNIT(69)&&g->run==(route==5));
            else CHECK(p->yaw&&p->at.x!=start.at.x&&p->at.z!=start.at.z);
            Fx state[]={p->at.x,p->at.y,p->at.z,p->yaw,p->vel,p->distance,g->motion_x,g->motion_z,
                        g->walk,g->eye_bob,g->hand_weight,g->step_lift,g->zoom_shift,g->food_tick};
            _Static_assert(sizeof ref==sizeof state,"motion reference length");
            if(!i)memcpy(ref,state,sizeof state);
            else CHECK(!memcmp(ref,state,sizeof state));
        }
    }
    CHECK(place(w,64,6,64,AIR)&&place(w,64,7,65,AIR));
    puts("PASS exact steering, sprint jump, diagonal turn, bob, water landing and low-ceiling exits at 10/20/24/30/60/90/128 Hz");
    Kind carpet=0;
    for(Kind k=1;k<ITEMS;k++)if(!strcmp(item[k].id,"mcl_wool:white_carpet")){carpet=k;break;}
    CHECK(carpet&&place(w,64,8,65,STONE)&&place(w,64,6,65,carpet));
    start_route(g,start);memset(keys,0,sizeof keys);keys[KEY_W]=1;
    for(int j=0;j<6;j++)move_player(g,keys,ONE/20);
    CHECK(p->at.z>UNIT(65)&&p->at.y==start.at.y+ONE/16&&!collision(w,p->at));
    CHECK(place(w,64,6,65,OAK_HALF));
    start_route(g,start);keys[KEY_LEFTSHIFT]=1;
    for(int j=0;j<20;j++)move_player(g,keys,ONE/20);
    CHECK(p->at.z>UNIT(65)&&p->at.y==start.at.y+HALF&&g->crouched);
    start_route(g,start);keys[KEY_LEFTSHIFT]=0;g->sprint_latch=1;
    for(int j=0;j<10;j++)move_player(g,keys,ONE/20);
    CHECK(p->at.z<=UNIT(65)-RADIUS&&p->at.y==start.at.y&&!g->run&&!g->sprint_latch&&!g->zoom_shift);
    keys[KEY_LEFTCTRL]=keys[KEY_D]=1;
    move_player(g,keys,ONE/20);
    CHECK(g->run&&g->zoom_shift&&p->at.x>start.at.x);
    memset(keys,0,sizeof keys);
    for(int smooth=0;smooth<2;smooth++){
        start_route(g,start);g->visuals=smooth?SOFT_STEPS:0;
        p->ground=0;p->at.y+=UNIT(3)+HALF;
        for(int j=0;j<128&&!p->ground;j++)move_player(g,keys,512);
        CHECK(p->ground&&p->at.y==start.at.y&&p->hp==19&&!p->fall);
        CHECK(!!g->step_lift==smooth&&g->step_lift<=ONE/8);
        for(int j=0;j<24;j++)move_player(g,keys,512);
        CHECK(!g->step_lift&&p->at.y==start.at.y&&p->hp==19);
    }
    g->visuals=visuals;g->layout=layout;
    puts("PASS carpet clearance, crouched slab, sprint stop, wall slide and optional landing response");
    return 0;
}
/* Charge jumps and footsteps on the 128 Hz physics clock. A delayed
 * frame can contain both an earlier footstep and a later wall impact. */
static int stride_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));controls_reset();g->menu=PLAY;
    Player *p=&g->player,start=*p;
    start.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    start.ground=1;start.vel=start.distance=start.fall=start.pitch=start.yaw=0;
    unsigned char keys[KEY_CNT]={0};keys[KEY_W]=1;
    CHECK(place(g->world,64,6,65,STONE));
    for(int n=1;n<=12;n*=12){
        start_route(g,start);g->food_tick=0;g->sprint_latch=1;
        p->at.z=UNIT(65)-RADIUS-2048;p->distance=UNIT(2)-1;
        Fx before=p->at.z;
        for(int i=0;i<n;i++)move_player(g,keys,12*512/n);
        CHECK(!g->run&&!g->sprint_latch&&p->at.z<=UNIT(65)-RADIUS&&p->at.z>before);
        if(g->food_tick*ONE+g->travel_cost!=100*(p->at.z-before))
            printf("sprint frame count=%d moved=%d work=%d + %d/65536\n",
                   n,p->at.z-before,g->food_tick,g->travel_cost);
        CHECK(g->food_tick*ONE+g->travel_cost==100*(p->at.z-before));
    }
    CHECK(place(g->world,64,6,65,AIR)&&place(g->world,64,8,64,STONE));
    keys[KEY_W]=0;keys[KEY_SPACE]=1;
    for(int creative_mode=0;creative_mode<=1;creative_mode++){
        start_route(g,start);g->food_tick=0;g->creative=creative_mode;
        for(int n=0;n<42;n++){
            move_player(g,keys,512);
            CHECK(!collision(g->world,p->at)&&p->at.y-start.at.y<=UNIT(2)-BODY);
        }
        CHECK(p->ground&&p->at.y==start.at.y&&g->food_tick==(creative_mode?0:50));
    }
    g->creative=0;CHECK(place(g->world,64,8,64,AIR));
    /* Space cannot release a crouched edge guard through a solid roof.
     * This perch has just eight Q16 units of heel still over the block. */
    Kind upper=shape_of(OAK_HALF)->part[1];
    CHECK(place(g->world,64,10,63,STONE)&&place(g->world,64,12,63,upper)&&place(g->world,64,12,64,upper));
    start_route(g,start);g->food_tick=0;
    p->at.y=UNIT(11)+EYE;p->at.z=UNIT(64)+RADIUS-8;
    keys[KEY_W]=keys[KEY_LEFTSHIFT]=1;
    for(int n=0;n<128;n++){
        move_player(g,keys,512);
        CHECK(p->ground&&p->at.y==UNIT(11)+EYE&&p->at.z<UNIT(64)+RADIUS&&!g->food_tick);
    }
    CHECK(place(g->world,64,12,63,AIR)&&place(g->world,64,12,64,AIR));
    move_player(g,keys,512);CHECK(!p->ground&&p->vel>0&&g->food_tick==50);
    keys[KEY_LEFTSHIFT]=0;
    keys[KEY_W]=keys[KEY_LEFTCTRL]=1;
    start_route(g,start);g->food_tick=0;g->motion_z=367788;
    move_player(g,keys,512);
    CHECK(g->motion_z==367788+UNIT(4)&&!p->ground&&g->food_tick==200);
    const int rates[]={128,60,30,24,20,10,0},jitter[]={13,16,95,12,71,21,34,11,74};
    Fx ref[6];
    for(unsigned i=0;i<sizeof rates/sizeof *rates;i++){
        start_route(g,start);g->food_tick=0;
        int hz=rates[i],carry=0;int64_t elapsed=0;
        for(int n=0;elapsed<4000000000LL;n++){
            int64_t end=hz?1000000000LL*(n+1)/hz:elapsed+jitter[n%9]*1000000;
            if(end>4000000000LL)end=4000000000LL;
            move_player(g,keys,movement_time(end-elapsed,&carry));elapsed=end;
            CHECK(g->motion_z<=367788+UNIT(4));
        }
        Fx state[]={p->at.y,p->at.z,p->vel,p->distance,g->motion_z,g->food_tick};
        CHECK(!carry&&p->at.z>start.at.z+UNIT(25)&&g->food_tick>=7*200);
        if(!i)memcpy(ref,state,sizeof state);
        else CHECK(!memcmp(ref,state,sizeof state));
    }
    puts("PASS sprint stride before impact, low roof ledge guard, ceiling jump cost, single impulse and repeated takeoffs at six rates plus jitter");
    return 0;
}

static int motion_test(Game *g){
    CHECK(!jump_input_test(g)&&!short_inputs(g)&&!movement_routes(g));
    CHECK(!stride_test(g));
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    Player *p=&g->player;unsigned char keys[KEY_CNT]={0};
    Vec base={UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    int rates[]={20,24,30,60,90};
    Fx distance=0,peak=0;
    for(unsigned i=0;i<sizeof rates/sizeof rates[0];i++){
        int hz=rates[i];
        p->at=base;p->vel=0;p->yaw=p->pitch=0;p->ground=1;
        g->microtime=g->motion_x=g->motion_z=0;
        keys[KEY_W]=1;
        for(int j=0;j<hz;j++)move_player(g,keys,UNIT(j+1)/hz-UNIT(j)/hz);
        if(i)CHECK(p->at.z-base.z==distance);
        distance=p->at.z-base.z;
        CHECK(distance>UNIT(3)+HALF&&distance<UNIT(4)+HALF&&g->motion_z>UNIT(4));
        keys[KEY_W]=0;
        for(int j=0;j<hz;j++)move_player(g,keys,UNIT(j+1)/hz-UNIT(j)/hz);
        CHECK(p->at.z-base.z>distance&&p->at.z-base.z-distance<HALF&&!g->motion_z);
        keys[KEY_SPACE]=1;Fx high=0;int landed=0;
        for(int j=0;j<hz;j++){
            move_player(g,keys,UNIT(j+1)/hz-UNIT(j)/hz);keys[KEY_SPACE]=0;
            if(p->at.y-base.y>high)high=p->at.y-base.y;
            if(p->ground&&!landed)landed=j+1;
        }
        CHECK(high>ONE+ONE/5&&high<ONE+ONE/3&&p->ground&&2*landed>=hz&&3*landed<2*hz);
        if(high>peak)peak=high;
    }
    unsigned visual=g->visuals;g->visuals=MOTION_DEFAULT;
    keys[KEY_LEFTCTRL]=keys[KEY_S]=1;move_player(g,keys,ONE/20);CHECK(!g->run);
    keys[KEY_S]=0;keys[KEY_W]=1;move_player(g,keys,ONE/20);CHECK(g->run);
    CHECK(g->zoom_shift>0);
    keys[KEY_LEFTSHIFT]=1;move_player(g,keys,ONE/10);CHECK(!g->run&&g->eye_drop>ONE/4&&!g->zoom_shift);
    keys[KEY_LEFTSHIFT]=0;move_player(g,keys,ONE/10);CHECK(!g->eye_drop);
    /* Enter a 1.5 block gap, release Shift, then return to full height
     * automatically. Standing must not pass through the upper slab. */
    Kind upper=0;
    for(Kind k=1;k<ITEMS;k++)if(shape_of(k)->type==JO_SLAB&&shape_of(k)->part[1]==k){upper=k;break;}
    CHECK(upper&&place(g->world,64,7,65,upper));
    p->at=base;p->ground=1;p->vel=0;g->motion_x=g->motion_z=0;
    keys[KEY_LEFTCTRL]=0;keys[KEY_W]=1;
    for(int i=0;i<6;i++)move_player(g,keys,ONE/20);
    CHECK(!g->crouched&&p->at.z<UNIT(65));
    keys[KEY_LEFTSHIFT]=1;
    for(int i=0;i<12;i++)move_player(g,keys,ONE/20);
    CHECK(g->crouched&&p->at.z>UNIT(65)&&collision(g->world,p->at));
    keys[KEY_LEFTSHIFT]=0;move_player(g,keys,ONE/20);
    CHECK(g->crouched&&g->eye_drop>ONE/4);
    for(int i=0;i<24;i++)move_player(g,keys,ONE/20);
    CHECK(!g->crouched&&!g->eye_drop&&p->at.z>UNIT(66));
    g->visuals=0;keys[KEY_LEFTCTRL]=1;
    for(int i=0;i<4;i++)move_player(g,keys,ONE/20);
    CHECK(g->run&&!g->eye_bob&&!g->zoom_shift);g->visuals=visual;
    puts("PASS head clearance, automatic stance, motion and lens toggles");
    printf("PASS 20/24/30/60/90 Hz movement: 1s walk %d mm, peak %d mm, inertia, sprint, crouch\n",
           (distance*1000)>>16,(peak*1000)>>16);
    return 0;
}
static int crowded_drops(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    controls_reset();g->menu=PLAY;
    memset(g->mobs,0,sizeof g->mobs);
    Vec at=g->player.at;
    for(int i=0;i<BAG;i++)g->bag[i]=(Stack){.kind=STONE,.n=64};
    g->bag[0]=(Stack){.kind=APPLE,.n=63};
    g->drops[0]=(Drop){at,{.kind=APPLE,.n=4},13};
    /* Recipes still require room for the complete batch. Walking over
     * a stack should take only what fits and preserve the remainder. */
    CHECK(!add_stack(g->bag,BAG,g->drops[0].stack)&&g->bag[0].n==63);
    tick(g,keys_now());
    CHECK(g->bag[0].n==64&&g->drops[0].stack.n==3&&g->drops[0].age==14);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(g->bag[0].n==64&&g->drops[0].stack.n==3);
    CHECK(take(g->bag,3));tick(g,keys_now());
    CHECK(g->bag[0].n==64&&!g->drops[0].stack.kind);
    for(int i=0;i<MAX_DROPS;i++)g->drops[i]=(Drop){at,{.kind=STONE,.n=64},0};
    CHECK(!drop_from(g,g->bag,0)&&g->bag[0].n==64);
    Vec ahead=at;ahead.z+=UNIT(2);ahead.y-=HALF;g->player.yaw=0;
    g->drops[MAX_DROPS-1]=(Drop){ahead,{.kind=APPLE,.n=60},30};
    CHECK(drop_from(g,g->bag,0)&&g->bag[0].n==63&&g->drops[MAX_DROPS-1].stack.n==61);
    /* Simulate a full pile created during this tick. The first slot is
     * empty, several others have identical age and none can be merged. */
    g->drops[0]=(Drop){0};
    for(int i=0;i<BAG;i++)g->bag[i]=(Stack){.kind=PICK_IRON,.n=1,.wear=i+1};
    g->armor[1]=(Stack){.kind=WINGS,.n=1,.wear=19};
    g->extra.pack.offhand=(Stack){.kind=SHIELD,.n=1};
    g->held=(Stack){.kind=DIAMOND,.n=3};
    magic_damage(g,200);
    CHECK(g->menu==DEAD&&!g->held.kind&&!g->bag[0].kind&&!g->armor[1].kind&&!g->extra.pack.offhand.kind);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&g->menu==DEAD);
    respawn_player(g);
    int seen[BAG]={0},shields=0,wings=0,gems=0;
    for(int i=0;i<MAX_DROPS;i++){
        Stack s=g->drops[i].stack;
        if(s.kind==PICK_IRON){CHECK(s.wear&&s.wear<=BAG);seen[s.wear-1]++;}
        if(s.kind==SHIELD)shields++;
        if(s.kind==WINGS&&s.wear==19)wings++;
        if(s.kind==DIAMOND)gems+=s.n;
    }
    for(int i=0;i<BAG;i++)CHECK(seen[i]==1);
    CHECK(shields==1&&wings==1&&gems==3);
    puts("PASS partial pickup, full-pile merge, unique worn tools, armor, offhand and cursor through death and reload");
    return 0;
}
#include "ore_check.h"
int survival_test(Game *g){
    CHECK(!ore_harvest_test(g));
    CHECK(!crowded_drops(g));
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    Level *w=g->world;go_menu(g,BACKPACK);
    g->grid[4]=(Stack){WOOD,3,.wear=0};
    CHECK(match_grid(g,2)>=0&&g->result.kind==PLANK);
    CHECK(craft(g,64)==3&&g->bag[0].n==12);
    CHECK(activate_cell(g,CELL_BAG,0,1,0)&&g->held.n==6);
    CHECK(activate_cell(g,CELL_GRID,1,1,0)&&g->grid[1].n==1&&g->held.n==5);
    CHECK(tidy(g)&&g->bag[0].n==12);
    catalog_search(g);int i=0;
    while(i<g->match_count&&recipes[g->matches[i]].product!=TABLE)i++;
    CHECK(i<g->match_count&&guided_craft(g,g->matches[i]));
    go_menu(g,PLAY);
    CHECK(place(w,32,6,32,FURNACE));
    int st=store_at(w,address(w,32,6,32),1);CHECK(st>=0);
    Stack *s=w->stores[st].cells;s[0]=(Stack){RAW_IRON,1,.wear=0};s[1]=(Stack){COAL,1,.wear=0};
    for(i=0;i<200;i++)furnaces(g);
    CHECK(s[2].kind==IRON&&!g->player.xp&&w->stores[st].has_xp&&w->stores[st].xp_twentieths==14);
    CHECK(open_box(g,32,6,32,block(w,32,6,32))&&activate_cell(g,CELL_STORE,2,0,1));
    CHECK(!w->stores[st].has_xp&&!w->stores[st].xp_twentieths&&g->player.xp<=1);
    go_menu(g,PLAY);
    int life=g->player.hp;hurt(g,3);CHECK(g->player.hp==life-3);
    g->player.recovery=0;hurt(g,50);CHECK(g->menu==DEAD);respawn_player(g);
    CHECK(g->menu==PLAY&&g->player.hp==20);
    puts("PASS craft, recipe book, split and combine, furnace, health and respawn");
    return 0;
}
/* Exercise the same relative reports and hit regions as a USB mouse, not
 * just the stack arithmetic. All edits stay inside this disposable world. */
static void point_slot(Game *g,int x,int y){
    mouse_at(g,x,y);game_input(g,EV_SYN,SYN_REPORT,0);
}
/* Exercise the four physical directional keys from every selectable
 * control. Both the inventory and the book must be reachable without a
 * mouse, including short result pages and the bottom row of a chest. */
int check_arrow_routes(Game *g,int focus_check){
    g->pointer=g->selected=g->searching=0;
    paint_menu(g);int n=widget_count;
    CHECK(n>0&&n<=MAX_WIDGETS);
    Rect focus=widgets[0].r;
    if(focus_check)CHECK(focus.x>0&&focus.y>0&&view[(focus.y-1)*400+focus.x-1]==WHITE);
    uint8_t links[MAX_WIDGETS][4];
    static const int arrows[]={KEY_UP,KEY_RIGHT,KEY_DOWN,KEY_LEFT};
    for(int i=0;i<n;i++)for(int j=0;j<4;j++){
        g->selected=i;key(g,arrows[j]);
        CHECK(!g->pointer&&(unsigned)g->selected<(unsigned)n);
        links[i][j]=g->selected;
    }
    for(int i=0;i<n;i++){
        uint8_t queue[MAX_WIDGETS],seen[MAX_WIDGETS]={0};
        queue[0]=i;seen[i]=1;int first=0,end=1;
        while(first<end){
            int from=queue[first++];
            for(int j=0;j<4;j++){
                int next=links[from][j];
                if(!seen[next]){seen[next]=1;queue[end++]=next;}
            }
        }
        CHECK(end==n);
    }
    g->selected=0;return 0;
}
static int inventory_routes(Game *g){return check_arrow_routes(g,1);}
static void book_key_pair(Game *g,unsigned mod,unsigned code){
    game_input(g,EV_KEY,mod,1);key(g,code);game_input(g,EV_KEY,mod,0);
}
static int inventory_widget(int act,int value,int data){
    for(int i=0;i<widget_count;i++){
        Widget w=widgets[i];
        if(w.act==act&&w.value==value&&w.data==data)return i;
    }
    return -1;
}
static int click_widget(Game *g,int act,int value,int data,int all){
    int i=inventory_widget(act,value,data);CHECK(i>=0);
    Rect r=widgets[i].r;
    point_slot(g,r.x+r.w/2,r.y+r.h/2);
    if(all)book_key_pair(g,KEY_LEFTSHIFT,BTN_LEFT);
    else key(g,BTN_LEFT);
    paint_menu(g);return 0;
}
static void find_pickaxe(Game *g){
    key(g,KEY_SLASH);key(g,KEY_P);key(g,KEY_I);key(g,KEY_C);key(g,KEY_K);
    key(g,KEY_A);key(g,KEY_X);key(g,KEY_E);key(g,KEY_ENTER);paint_menu(g);
}
/* Start empty handed. Apart from setting up a line of logs and stone,
 * drive the controller exactly as a player does, without inventory edits. */
static int first_tools_test(Game *g){
    for(int pointer=0;pointer<=1;pointer++){
        CHECK(!new_run(g,MAP_FLAT,0,2674));
        controls_reset();g->menu=PLAY;memset(g->mobs,0,sizeof g->mobs);
        g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
        g->player.yaw=g->player.pitch=0;
        for(int z=66;z<=68;z++)CHECK(place(g->world,64,7,z,WOOD));
        int mine=pointer?BTN_LEFT:KEY_J,use=pointer?BTN_RIGHT:KEY_K;
        game_input(g,EV_KEY,mine,1);
        for(int i=0;i<300&&possessions(g,WOOD)<3;i++)tick(g,keys_now());
        game_input(g,EV_KEY,mine,0);CHECK(possessions(g,WOOD)==3);
        key(g,KEY_E);paint_menu(g);find_pickaxe(g);
        CHECK(g->guide&&g->craftable==BOOK_PLANS&&g->match_count>=2&&
              g->guide_focus==g->matches[0]&&recipes[g->guide_focus].product==PICK_WOOD);
        if(pointer){
            CHECK(!click_widget(g,ACT_FILTER,0,0,0));
            CHECK(g->craftable==BOOK_READY_ONLY&&!g->match_count);
            CHECK(!click_widget(g,ACT_FILTER,0,0,0));
            CHECK(g->craftable==BOOK_SHOW_ALL&&g->match_count>=2);
            CHECK(!click_widget(g,ACT_RECIPE,GUIDE_TABLE,0,0));
        }else key(g,KEY_ENTER);
        CHECK(g->guide_focus>=0&&recipes[g->guide_focus].product==TABLE);
        /* Submit the keyboard path as a burst without an intervening
         * redraw. Enter and R must act on the new page, not a stale cell. */
        if(pointer)CHECK(!click_widget(g,ACT_RECIPE,g->guide_focus,2,0));
        else{key(g,KEY_R);key(g,KEY_ENTER);}
        CHECK(!strcmp(g->query,"#planks")&&g->guide_focus>=0&&recipes[g->guide_focus].product==PLANK);
        if(pointer){
            CHECK(!click_widget(g,ACT_RECIPE,g->guide_focus,0,1));
            CHECK(!click_widget(g,ACT_RECIPE,GUIDE_BACK,0,0));
        }else{
            book_key_pair(g,KEY_LEFTSHIFT,KEY_ENTER);
            book_key_pair(g,KEY_LEFTSHIFT,KEY_ENTER);key(g,KEY_BACKSPACE);
        }
        CHECK(!possessions(g,WOOD)&&possessions(g,PLANK)==12&&
              g->guide_focus>=0&&recipes[g->guide_focus].product==TABLE);
        if(pointer){
            CHECK(!click_widget(g,ACT_RECIPE,g->guide_focus,0,0));
            CHECK(!click_widget(g,ACT_RECIPE,GUIDE_BACK,0,0));
        }else{
            key(g,KEY_ENTER);key(g,KEY_2);key(g,KEY_BACKSPACE);paint_menu(g);
        }
        CHECK(g->bag[1].kind==TABLE&&possessions(g,PLANK)==8&&!strcmp(g->query,"pickaxe"));
        CHECK(inventory_widget(ACT_RECIPE,GUIDE_TABLE,0)<0);
        key(g,KEY_SLASH);key(g,KEY_S);key(g,KEY_T);key(g,KEY_I);key(g,KEY_C);key(g,KEY_K);
        key(g,KEY_ENTER);
        if(pointer){
            paint_menu(g);
            CHECK(g->guide_focus>=0&&recipes[g->guide_focus].product==STICK);
            CHECK(!click_widget(g,ACT_RECIPE,g->guide_focus,0,0));
        }else{key(g,KEY_ENTER);key(g,KEY_3);}
        CHECK(possessions(g,STICK)==4&&possessions(g,PLANK)==6);
        key(g,KEY_ESC);CHECK(g->menu==PLAY);key(g,KEY_2);
        game_input(g,EV_KEY,KEY_DOWN,1);
        for(int i=0;i<160&&g->player.pitch>-470;i++)move_player(g,keys_now(),ONE/128);
        game_input(g,EV_KEY,KEY_DOWN,0);
        for(int i=0;i<10;i++)tick(g,keys_now());
        CHECK(ray(g).kind==GRASS);
        key(g,use);CHECK(ray(g).kind==TABLE&&!possessions(g,TABLE));
        for(int i=0;i<6;i++)tick(g,keys_now());
        key(g,use);CHECK(g->menu==WORKBENCH);paint_menu(g);find_pickaxe(g);
        CHECK(g->match_count==1&&recipes[g->matches[0]].product==PICK_WOOD);
        if(pointer)CHECK(!click_widget(g,ACT_RECIPE,g->guide_focus,0,0));
        else{key(g,KEY_ENTER);paint_menu(g);key(g,KEY_2);}
        CHECK(possessions(g,PICK_WOOD)==1&&possessions(g,PLANK)==3&&possessions(g,STICK)==2);
        key(g,KEY_ESC);CHECK(g->menu==PLAY&&selected(g)->kind==PICK_WOOD);
        game_input(g,EV_KEY,KEY_UP,1);
        for(int i=0;i<160&&g->player.pitch<0;i++)move_player(g,keys_now(),ONE/128);
        game_input(g,EV_KEY,KEY_UP,0);
        for(int i=0;i<10;i++)tick(g,keys_now());
        CHECK(place(g->world,64,7,66,STONE)&&ray(g).kind==STONE);
        game_input(g,EV_KEY,mine,1);
        for(int i=0;i<70&&!possessions(g,COBBLE);i++)tick(g,keys_now());
        game_input(g,EV_KEY,mine,0);CHECK(possessions(g,COBBLE)==1&&selected(g)->wear==1);
    }
    puts("PASS first pickaxe by keyboard and pointer, three logs to the first cobblestone");
    return 0;
}
static int book_controls_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    g->bag[0]=(Stack){.kind=PLANK,.n=21};
    go_menu(g,BACKPACK);CHECK(!inventory_routes(g));
    key(g,KEY_G);CHECK(g->guide&&!inventory_routes(g));
    book_key_pair(g,KEY_LEFTCTRL,KEY_F);CHECK(g->searching);
    key(g,KEY_T);key(g,KEY_A);key(g,KEY_B);key(g,KEY_E);
    key(g,KEY_LEFT);key(g,KEY_L);key(g,KEY_HOME);CHECK(g->query_cursor==0&&!g->quit);
    key(g,KEY_END);key(g,KEY_DOWN);paint_menu(g);
    CHECK(!strcmp(g->query,"table")&&!g->searching&&g->match_count==1);
    int table=g->matches[0];CHECK(recipes[table].product==TABLE);
    CHECK(g->selected==inventory_widget(ACT_RECIPE,table,1));
    key(g,KEY_R);paint_menu(g);CHECK(g->selected==inventory_widget(ACT_RECIPE,table,2));
    key(g,KEY_ENTER);paint_menu(g);
    CHECK(!strcmp(g->query,"#planks")&&g->match_count>4&&!g->grid[0].kind&&g->bag[0].n==21);
    key(g,KEY_BACKSPACE);paint_menu(g);
    CHECK(!strcmp(g->query,"table")&&g->selected==inventory_widget(ACT_RECIPE,table,1));
    key(g,KEY_ENTER);paint_menu(g);
    CHECK(g->grid[0].n==1&&g->grid[1].n==1&&g->grid[3].n==1&&g->grid[4].n==1&&
          g->bag[0].n==17&&g->result.kind==TABLE&&!g->held.kind);
    CHECK(g->selected==inventory_widget(ACT_CELL,CELL_OUTPUT,0));
    key(g,KEY_ENTER);CHECK(g->held.kind==TABLE&&g->held.n==1&&!g->result.kind);
    g->selected=inventory_widget(ACT_CELL,CELL_BAG,9);CHECK(g->selected>=0);
    key(g,KEY_ENTER);CHECK(!g->held.kind&&g->bag[9].kind==TABLE);
    paint_menu(g);g->selected=inventory_widget(ACT_RECIPE,table,1);CHECK(g->selected>=0);
    book_key_pair(g,KEY_LEFTSHIFT,KEY_ENTER);paint_menu(g);
    CHECK(g->grid[0].n==4&&g->grid[4].n==4&&g->bag[0].n==1);
    key(g,KEY_1);CHECK(g->grid[0].n==4&&g->bag[0].kind==PLANK);
    key(g,KEY_6);CHECK(g->bag[5].kind==TABLE&&g->grid[0].n==3);
    key(g,KEY_F);CHECK(g->extra.pack.offhand.kind==TABLE&&g->grid[0].n==2);
    book_key_pair(g,KEY_LEFTSHIFT,KEY_ENTER);
    CHECK(!g->result.kind&&!g->grid[0].n&&g->bag[5].n==3&&g->bag[9].n==1);
    g->craftable=0;catalog_search(g);paint_menu(g);
    g->selected=inventory_widget(ACT_RECIPE,table,1);CHECK(g->selected>=0);key(g,KEY_ENTER);
    CHECK(g->ghost_recipe==table+1&&!g->grid[0].kind);
    g->bag[0].n=3;g->grid[8]=(Stack){.kind=SP_WOOD,.n=1};
    CHECK(!recipe_place(g,table,0,0)&&g->grid[8].n==1&&g->bag[0].n==3);
    g->bag[1]=g->grid[8];g->grid[8]=(Stack){0};
    CHECK(recipe_place(g,table,0,0)&&g->grid[4].kind==SP_WOOD);
    CHECK(!recipe_place(g,table,0,0)&&g->grid[0].n==1&&g->grid[4].n==1);
    CHECK(recipe_place(g,table,0,1)&&!g->result.kind);
    /* Verify that the temporary placement cannot evict unrelated goods. */
    for(int i=0;i<BAG;i++)g->bag[i]=(Stack){.kind=PLANK,.n=64};
    g->grid[0]=(Stack){.kind=COAL,.n=1};
    CHECK(!recipe_place(g,table,0,0)&&g->grid[0].kind==COAL&&g->bag[0].n==64);
    CHECK(recipe_place(g,table,1,0)&&g->grid[0].n==64&&g->bag[0].kind==COAL);
    memset(g->bag,0,sizeof g->bag);memset(g->grid,0,sizeof g->grid);
    g->bag[0]=(Stack){.kind=PLANK,.n=18};
    book_key_pair(g,KEY_LEFTCTRL,KEY_F);key(g,KEY_S);key(g,KEY_T);key(g,KEY_I);key(g,KEY_C);key(g,KEY_K);
    key(g,KEY_ENTER);paint_menu(g);
    int group=-1;
    for(int i=0;i<g->match_count;i++)if(recipes[g->matches[i]].product==STICK){CHECK(group<0);group=i;}
    CHECK(group>=0);int variant=g->matches[group];
    g->selected=inventory_widget(ACT_RECIPE,variant,1);CHECK(g->selected>=0);
    key(g,KEY_MINUS);paint_menu(g);
    CHECK(g->matches[group]!=variant&&recipes[g->matches[group]].product==STICK&&!g->grid[0].kind);
    key(g,KEY_MINUS);paint_menu(g);CHECK(g->matches[group]==variant);
    CHECK(!inventory_routes(g));
    g->selected=inventory_widget(ACT_CELL,CELL_BAG,0);CHECK(g->selected>=0);
    key(g,KEY_ENTER);key(g,KEY_RIGHT);game_input(g,EV_KEY,KEY_ENTER,1);
    key(g,KEY_RIGHT);key(g,KEY_RIGHT);paint_menu(g);
    CHECK(bag_dragging(g)==3&&!bag_cursor(g).n&&g->held.n==18);
    game_input(g,EV_KEY,KEY_ENTER,0);CHECK(g->bag[1].n==6&&g->bag[2].n==6&&g->bag[3].n==6);
    key(g,KEY_ENTER);key(g,KEY_RIGHT);game_input(g,EV_KEY,KEY_MINUS,1);key(g,KEY_RIGHT);
    game_input(g,EV_KEY,KEY_MINUS,0);CHECK(g->held.n==4&&g->bag[4].n==1&&g->bag[5].n==1);
    key(g,KEY_ESC);CHECK(g->menu==PLAY&&!g->held.kind);
    go_menu(g,WORKBENCH);CHECK(!inventory_routes(g));
    key(g,KEY_G);CHECK(!inventory_routes(g));g->craftable=0;catalog_search(g);CHECK(!inventory_routes(g));
    g->creative=1;go_menu(g,CONTENT);CHECK(!inventory_routes(g));
    key(g,KEY_SLASH);book_key_pair(g,KEY_LEFTSHIFT,KEY_3);
    key(g,KEY_P);key(g,KEY_L);key(g,KEY_A);key(g,KEY_N);key(g,KEY_K);key(g,KEY_S);key(g,KEY_SPACE);
    key(g,KEY_S);key(g,KEY_P);key(g,KEY_R);key(g,KEY_U);key(g,KEY_C);key(g,KEY_E);
    key(g,KEY_ENTER);paint_menu(g);
    CHECK(!strcmp(g->query,"#planks spruce")&&g->match_count==1&&g->matches[0]==SP_WOOD);
    key(g,KEY_I);CHECK(selected(g)->kind==SP_WOOD&&selected(g)->n==stack_limit(SP_WOOD));
    book_key_pair(g,KEY_LEFTCTRL,KEY_F);book_key_pair(g,KEY_LEFTCTRL,KEY_A);key(g,KEY_BACKSPACE);
    CHECK(!g->query_len&&g->match_count==PALETTE_SIZE);
    key(g,KEY_ESC);key(g,KEY_ESC);
    const Kind bins[]={CHEST,ARMOR_STAND,FURNACE,BREWER,HOPPER,DISPENSER};
    for(int i=0;i<6;i++){
        CHECK(place(g->world,33+i,6,32,bins[i]));
        g->active_store=store_at(g->world,address(g->world,33+i,6,32),1);
        go_menu(g,i==2?OVEN:i==3?BREW:CONTAINER);CHECK(!inventory_routes(g));go_menu(g,PLAY);
    }
    puts("PASS inventory arrows, key-held splitting, grouped recipes, safe grid staging, batch crafting, cursor, offhand, hotbar and search");
    return 0;
}
static int inventory_input_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    go_menu(g,BACKPACK);paint_menu(g);
    Stack plank={.kind=PLANK,.n=1};
    g->bag[0]=plank;g->bag[0].n=10;
    g->bag[10]=plank;g->bag[10].n=63;
    g->bag[11]=(Stack){.kind=STONE,.n=2};
    g->bag[13]=plank;g->bag[13].n=64;
    point_slot(g,120,200);key(g,BTN_LEFT);
    CHECK(g->held.n==10&&!g->bag[0].kind);
    point_slot(g,120,125);game_input(g,EV_KEY,BTN_LEFT,1);
    point_slot(g,200,125);point_slot(g,120,125);paint_menu(g);
    Stack preview={0};
    CHECK(bag_preview(g,CELL_BAG,9,&preview)&&preview.n==3);
    CHECK(bag_preview(g,CELL_BAG,10,&preview)&&preview.n==64);
    CHECK(!bag_preview(g,CELL_BAG,11,&preview)&&!bag_preview(g,CELL_BAG,13,&preview));
    CHECK(g->held.n==10&&bag_cursor(g).n==3&&!g->bag[9].kind&&g->bag[10].n==63);
    game_input(g,EV_KEY,BTN_LEFT,0);
    CHECK(!bag_dragging(g)&&g->held.n==3&&g->bag[9].n==3&&g->bag[10].n==64&&
          g->bag[11].kind==STONE&&g->bag[12].n==3&&g->bag[13].n==64);
    point_slot(g,120,145);game_input(g,EV_KEY,BTN_RIGHT,1);
    point_slot(g,220,145);point_slot(g,120,145);
    CHECK(!bag_cursor(g).n&&g->held.n==3);
    game_input(g,EV_KEY,BTN_RIGHT,0);
    CHECK(!g->held.kind&&g->bag[18].n==1&&g->bag[19].n==1&&g->bag[20].n==1&&!g->bag[21].kind);
    point_slot(g,140,145);key(g,KEY_4); /* no intermediate repaint */
    CHECK(!g->bag[19].n&&g->bag[18].n==1&&g->bag[3].n==1);

    /* A reported diagonal is one line, not all cells along two edges. */
    g->held=plank;g->held.n=6;
    int origin=inventory_widget(ACT_CELL,CELL_BAG,15);
    int end=inventory_widget(ACT_CELL,CELL_BAG,35);
    CHECK(origin>=0&&end>=0);
    Rect from=widgets[origin].r,to=widgets[end].r;
    CHECK(to.x-from.x==40&&to.y-from.y==40);
    point_slot(g,from.x+10,from.y+10);game_input(g,EV_KEY,BTN_LEFT,1);
    point_slot(g,to.x+10,to.y+10);
    CHECK(bag_preview(g,CELL_BAG,25,&preview)&&preview.n==2);
    CHECK(!bag_preview(g,CELL_BAG,16,&preview)&&!bag_cursor(g).n);
    game_input(g,EV_SYN,SYN_DROPPED,0);game_input(g,EV_KEY,BTN_LEFT,0);
    CHECK(!bag_dragging(g)&&g->held.n==6&&!g->bag[15].kind&&!g->bag[25].kind&&!g->bag[35].kind);
    point_slot(g,186,61);game_input(g,EV_KEY,BTN_RIGHT,1);point_slot(g,206,61);
    point_slot(g,206,81);point_slot(g,186,81);game_input(g,EV_KEY,BTN_RIGHT,0);
    CHECK(g->held.n==2&&g->result.kind==TABLE&&g->grid[0].n&&g->grid[1].n&&g->grid[3].n&&g->grid[4].n);
    memset(g->bag,0,sizeof g->bag);g->held=(Stack){0};
    g->bag[9]=plank;g->bag[9].n=3;g->bag[10]=plank;g->bag[10].n=64;
    g->bag[11]=plank;g->bag[11].n=5;
    point_slot(g,120,125);key(g,BTN_LEFT);key(g,BTN_LEFT);
    CHECK(g->held.n==64&&g->bag[10].n==12&&!g->bag[11].kind&&!g->result.kind);
    CHECK(!g->grid[0].kind&&!g->grid[1].kind&&!g->grid[3].kind&&!g->grid[4].kind);
    /* Assemble a full stack without an input timing requirement. */
    g->held=(Stack){0};g->bag[9]=plank;g->bag[9].n=10;
    g->bag[10].n=64;g->bag[11]=plank;g->bag[11].n=2;
    g->grid[2]=plank;g->pointer=0;
    g->selected=inventory_widget(ACT_CELL,CELL_BAG,9);CHECK(g->selected>=0);
    book_key_pair(g,KEY_LEFTCTRL,KEY_ENTER);
    CHECK(g->held.n==64&&!g->bag[9].n&&g->bag[10].n==12&&!g->bag[11].n);
    CHECK(g->grid[2].n==1&&!bag_matching(g,CELL_GRID,2,0));g->grid[2]=(Stack){0};

    Level *w=g->world;
    CHECK(place(w,34,6,32,CHEST+1)&&place(w,35,6,32,CHEST+2));
    go_menu(g,CONTAINER);
    g->active_store=store_at(w,address(w,34,6,32),1);
    g->other_store=store_at(w,address(w,35,6,32),1)+1;
    Store *a=active_container(g),*b=second_container(g,a);
    CHECK(a&&b&&!inventory_routes(g));paint_menu(g);
    point_slot(g,128,71);game_input(g,EV_KEY,BTN_LEFT,1);point_slot(g,128,89);
    CHECK(!bag_cursor(g).kind&&bag_preview(g,CELL_STORE,27,&preview)&&preview.n==32);
    b->cells[0]=plank; /* a simulated hopper transfer invalidates this drag */
    game_input(g,EV_KEY,BTN_LEFT,0);
    CHECK(g->held.n==64&&!a->cells[18].kind&&b->cells[0].n==1);
    game_input(g,EV_KEY,BTN_LEFT,1);point_slot(g,128,71);w->wiring.dirty=0;
    game_input(g,EV_KEY,BTN_LEFT,0);
    CHECK(!g->held.kind&&a->cells[18].n==32&&b->cells[0].n==33&&w->wiring.dirty);
    game_input(g,EV_KEY,KEY_LEFTSHIFT,1);key(g,BTN_LEFT);key(g,BTN_LEFT);
    game_input(g,EV_KEY,KEY_LEFTSHIFT,0);
    CHECK(!a->cells[18].kind&&!b->cells[0].kind&&g->bag[10].n==64&&g->bag[0].n==13);
    g->pointer=0;g->selected=inventory_widget(ACT_CELL,CELL_BAG,0);CHECK(g->selected>=0);
    game_input(g,EV_KEY,KEY_RIGHTCTRL,1);book_key_pair(g,KEY_LEFTSHIFT,KEY_ENTER);
    CHECK(!g->bag[0].kind&&!g->bag[10].kind&&a->cells[0].n==64&&a->cells[1].n==13);
    g->selected=inventory_widget(ACT_CELL,CELL_STORE,1);CHECK(g->selected>=0);
    book_key_pair(g,KEY_RIGHTSHIFT,KEY_ENTER);game_input(g,EV_KEY,KEY_RIGHTCTRL,0);
    CHECK(!a->cells[0].kind&&!a->cells[1].kind&&g->bag[0].n==64&&g->bag[1].n==13);
    g->bag[10]=g->bag[0];g->bag[0]=g->bag[1];g->bag[1]=(Stack){0};
    point_slot(g,128,216);key(g,BTN_MIDDLE);CHECK(!g->held.kind);
    g->creative=1;key(g,BTN_MIDDLE);CHECK(g->held.n==64&&g->bag[0].n==13);
    point_slot(g,128,35);game_input(g,EV_KEY,BTN_MIDDLE,1);point_slot(g,164,35);
    game_input(g,EV_KEY,BTN_MIDDLE,0);
    CHECK(g->held.n==64&&a->cells[0].n==64&&a->cells[1].n==64&&a->cells[2].n==64);
    go_menu(g,PLAY);
    puts("PASS stack distribution, rollback, double-click, Ctrl+Enter gather, two-way chest transfer and creative fill");
    return 0;
}
static int airborne_save_test(Game *g){
    controls_reset();
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    Player *p=&g->player;
    g->menu=PLAY;
    p->at=(Vec){UNIT(64)+HALF,UNIT(24)+EYE,UNIT(64)+HALF};
    p->ground=0;
    for(int i=0;i<128;i++)move_player(g,keys_now(),512);
    CHECK(p->vel< -UNIT(24)&&p->fall>UNIT(14)&&!p->ground);
    Player falling=*p;
    key(g,KEY_HOME);CHECK(g->quit&&!g->world_ready);g->quit=0;
    CHECK(!load_or_create(g,MAP_FLAT,0,2674)&&!memcmp(p,&falling,sizeof *p));
    /* Resuming an 18-block fall must neither reset nor double its damage. */
    for(int i=0;i<64&&!p->ground;i++)move_player(g,keys_now(),512);
    CHECK(p->ground&&p->at.y==UNIT(6)+EYE&&!p->fall&&p->hp==5);
    unsigned char keys[KEY_CNT]={0};keys[KEY_SPACE]=1;
    g->armor[1]=(Stack){.kind=WINGS,.n=1};
    *selected(g)=(Stack){.kind=ROCKET_FIRST,.n=1};
    p->ground=0;p->at.y=UNIT(16);p->vel=-ONE;p->pitch=1024;
    move_player(g,keys,512);
    CHECK(g->gliding&&use_action(g,0)&&g->trail.boost&&!selected(g)->kind);
    move_player(g,keys,512);
    CHECK(p->vel>UNIT(24)&&!save_active(g));
    Player rising=*p;
    CHECK(!load_or_create(g,MAP_FLAT,0,2674)&&!memcmp(p,&rising,sizeof *p));
    move_player(g,keys,512);
    CHECK(g->gliding&&p->at.y>rising.at.y&&p->vel==rising.vel&&!selected(g)->kind);
    puts("PASS Home in free fall, landing damage and upward rocket boost across saves");
    return 0;
}
int storage_test(Game *g){
    CHECK(!airborne_save_test(g));
    Level *w=g->world;
    CHECK(!new_run(g,MAP_SEEDED,1,9125));
    CHECK(place(w,14,68,13,GLASS));g->player.slot=5;
    g->world_seed=9125;g->look_speed=6;profile_save(g);g->look_speed=3;profile_read(g);
    CHECK(g->look_speed==6&&g->world_seed==9125);
    CHECK(!save_active(g)&&save_exists(g,MAP_SEEDED,1,9125));
    CHECK(!load_or_create(g,MAP_SEEDED,1,9125)&&block(w,14,68,13)==GLASS&&g->player.slot==5);
    CHECK(!switch_region(g,NETHER)&&g->region==NETHER&&g->player.slot==5);
    CHECK(!switch_region(g,OVERWORLD)&&block(w,14,68,13)==GLASS);
    CHECK(!switch_region(g,END)&&g->region==END);
    CHECK(!load_or_create(g,MAP_SEEDED,1,9125)&&g->region==END);
    CHECK(!switch_region(g,OVERWORLD)&&block(w,14,68,13)==GLASS);
    char path[PATH_MAX];CHECK(snprintf(path,sizeof path,"%s/broken",g->profile)<PATH_MAX);
    CHECK(!save_game(g,path));
    int fd=open(path,O_WRONLY);CHECK(fd>=0);
    uint32_t invalid=0;CHECK(write(fd,&invalid,4)==4);close(fd);
    CHECK(load_game(g,path)<0&&g->player.slot==5&&block(w,14,68,13)==GLASS);
    key(g,KEY_HOME);CHECK(g->quit&&!g->world_ready);g->quit=0;
    puts("PASS sparse SD saves, checksum rejection, Nether / End travel, Home handoff");
    return 0;
}
static int all_worlds(Game *g){
    for(int i=0;i<MAP_COUNT;i++){
        CHECK(!new_run(g,i,1,4301));CHECK(!world_frame(g));
        CHECK(!collision(g->world,g->player.at));
        if(i<2){
            g->range=22;benchmark_mobs(g);int mask=0;
            for(int n=0;n<MAX_MOBS;n++)if(g->mobs[n].type&&g->mobs[n].type<31)mask|=1<<g->mobs[n].type;
            CHECK(mask==126);
            for(int k=0;k<50;k++)tick(g,keys_now());
            CHECK(!world_frame(g));CHECK(g->drawn>0);
        }
        printf("World %s, %d active faces, %d submitted, %d actors\n",
               map_names[i],scene->nfaces,g->stats.faces,g->drawn);
    }
    puts("PASS all spawn points and six-species 20 Hz replay");return 0;
}
/* Independent per-channel reference for the packed ARM composite. */
static unsigned average_rgb(unsigned a,unsigned b,unsigned n){
    unsigned p=0;
    for(int i=0;i<3;i++){
        unsigned shift=i==0?0:i==1?5:11,mask=i==1?63:31;
        unsigned v=((a>>shift)&mask)*(32-n)+((b>>shift)&mask)*n;
        p|=((v+16)>>5)<<shift;
    }
    return p;
}
static int windows_test(Game *g){
    #include "glass.inc"
    CHECK(!new_run(g,MAP_FLAT,1,2674));
    if(!(scene->detail&1))return 0;
    Level *w=g->world;
    g->player.at=(Vec){UNIT(67)+HALF,UNIT(9)+HALF,UNIT(64)+HALF};
    g->player.yaw=g->player.pitch=0;g->light=15;
    memset(g->mobs,0,sizeof g->mobs);
    draw_actors(g);
    int middle=120*400+200;
    CHECK(!session_render(g)&&!scene->panes);
    Pixel sky=view[middle];
    CHECK(coverage[136]==13&&coverage[0]==24);
    for(int c=0;c<16;c++){
        int pane=1956+2*c+2*(c>=9);
        for(int k=0;k<3;k++){
            CHECK(place(w,67,9,68,k?pane+k-1:GLASS+1+c));
            draw_actors(g);CHECK(!session_render(g)&&!scene->overflow&&scene->panes);
            CHECK(!scene->retain&&!worker.cached&&g->aim.valid);
            unsigned color=average_rgb(filter[c],0x0823,4);
            CHECK(view[middle]==average_rgb(sky,color,13));
        }
    }
    CHECK(place(w,67,9,68,GLASS+4)&&place(w,67,9,70,GLASS+13));
    draw_actors(g);CHECK(!session_render(g)&&scene->panes&&!scene->overflow);
    Pixel front=average_rgb(filter[3],0x0823,4),behind=average_rgb(filter[12],0x0823,4);
    CHECK(view[middle]==average_rgb(average_rgb(sky,behind,13),front,13));
    unsigned tile=node_tile(STONE,3)-1;
    Pixel source=scene->ready.light[6][scene->textures[tile][0]];
    CHECK(source!=0);
    for(int i=0;i<3;i++){
        draw_actors(g);
        scene->actor_row[120]=1;scene->actor_mask[120]=cover16(200,201);
        scene->spans[1]=(ActorSpan){.x=200,.n=1|((tile>>8)<<12),.tex=tile,.light=128|6,
            .iz=UNIT(i==0?107:i==1?48:29)};
        if(i==2){g->actor_spans=1;fold_actors(g);}
        CHECK(!session_render(g)&&!scene->overflow);
        unsigned expected=i==2?average_rgb(source,behind,13):source;
        CHECK(view[middle]==(i?average_rgb(expected,front,13):source));
    }
    CHECK(place(w,67,9,68,0)&&place(w,67,9,70,0));
    draw_actors(g);
    for(int i=0;i<4;i++)CHECK(!session_render(g)&&!scene->panes&&view[middle]==sky);
    CHECK(scene->retain==2||worker.disabled);
    puts("PASS 16 stained blocks, 32 pane types, exact two-tint order, actors before, between and behind, clear cache return");
    return 0;
}
/* Each suite gets a separate disposable profile. In particular, the dragon
 * save has a higher revision than a newly created flat overworld. */
/* Exhaustively cycle the placeable / wieldable catalogue over a known
 * backdrop. A missed 16-pixel span leaves residue on the next retained
 * view, especially around hand swings, item counts and the aim outline. */
/* The cutout and shadow compositor consumes the worker's final depths.
 * Test independent transitions with the same camera and reuse enabled. */
static int decal_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    if(!(scene->detail&1))return 0;
    memset(g->mobs,0,sizeof g->mobs);
    g->hud=g->info=g->creative=g->attack=0;g->menu=PLAY;
    g->light=15;g->visuals=0;g->clock=7000;g->day_mode=1;
    g->player.at=(Vec){UNIT(63)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    g->player.pitch=-208;g->player.yaw=280;
    CHECK(place(g->world,64,6,66,STONE));
    g->dig_index=address(g->world,64,6,66);g->dig_goal=100;
    int budget=12;
    do{CHECK(!world_frame(g)&&budget-->0);}while(g->world->pending_count);
    for(int k=0;k<2;k++){
        g->fov=k?LENS_COUNT-1:NORMAL_LENS;
        uint32_t crc[3]={0};
        static const int steps[]={0,2,1,2,0,1,0};
        for(unsigned j=0;j<sizeof steps/sizeof *steps;j++){
            int n=steps[j];g->attack=n!=0;g->dig_time=n==1?25:n==2?92:0;
            CHECK(!world_frame(g));
            uint32_t sum=crc32_data(view,sizeof scene->surface);
            CHECK(!crc[n]||crc[n]==sum);crc[n]=sum;
        }
        CHECK(crc[0]!=crc[1]&&crc[1]!=crc[2]&&crc[0]!=crc[2]);
    }
    /* The nearer block fully obscures the one being worked on. */
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+HALF,UNIT(63)+HALF};
    g->player.pitch=g->player.yaw=0;g->fov=NORMAL_LENS;
    CHECK(place(g->world,64,6,65,STONE));budget=12;
    do{CHECK(!world_frame(g)&&budget-->0);}while(g->world->pending_count);
    CHECK(!world_frame(g));
    uint32_t covered=crc32_data(view,sizeof scene->surface);
    g->attack=1;g->dig_time=95;
    CHECK(!world_frame(g)&&crc32_data(view,sizeof scene->surface)==covered);
    g->attack=0;g->player.at=(Vec){UNIT(56)+HALF,UNIT(6)+EYE,UNIT(56)+HALF};
    g->player.pitch=-233;
    CHECK(!world_frame(g));uint32_t bare=crc32_data(view,sizeof scene->surface);
    CHECK(add_mob(g,COW,56,59,6,2048)&&!world_frame(g));
    uint32_t shadow=crc32_data(view,sizeof scene->surface);
    CHECK(bare!=shadow&&!world_frame(g)&&crc32_data(view,sizeof scene->surface)==shadow);
    memset(g->mobs,0,sizeof g->mobs);
    CHECK(!world_frame(g)&&crc32_data(view,sizeof scene->surface)==bare);
    puts("PASS mining stages at 70 and 110 degrees, opaque occlusion and retained shadow cleanup");
    return 0;
}
static int overlay_test(Game *g){
    CHECK(!new_run(g,MAP_WINTER,1,1337));
    draw_actors(g);CHECK(!session_render(g));
    g->hud=1;g->message_until=0;g->advance_time=0;
    g->attack=1;g->dig_goal=8;g->dig_time=6;
    scene->retain=2;
    memset(view,0xa5,sizeof scene->surface);
    uint32_t marks=0;
    for(int i=0;i<PALETTE_SIZE;i++){
        Kind k=creative[i];
        g->creative=i&1;g->info=(i%19)==0;g->swing=i%12;g->walk=i*37;
        g->player.slot=i%9;g->totem=i%41;g->gate_time=i%7==2;
        g->flash=i%67?0:6;g->damage=i%27?0:12;
        g->extra.bow_ticks=i%21;g->charge_slot=k;g->blocking=!!(i&8);
        g->previous_hp=20;g->player.hp=i%20+1;
        g->player.air=134;g->vitals.absorption=(i&16)?12:0;
        if(!(i%77))last_message(g,item[k].title);else g->message_until=0;
        *selected(g)=(Stack){.kind=k,.n=item[k].stack,.wear=item[k].uses/2};
        memset(scene->dirty,0,sizeof scene->dirty);
        overlay(g);
        for(int y=0;y<240;y++){
            unsigned bits=scene->dirty[y];
            while(bits){
                int x,n=take16(&bits,&x);
                memset(view+y*400+x,0xa5,n*2);
            }
            for(int x=0;x<400;x++)if(view[y*400+x]!=0xa5a5){
                fprintf(stderr,"HUD %s left pixel %d,%d = %04x out of damage mask %08x\n",
                        item[k].id,x,y,view[y*400+x],scene->dirty[y]);
                return -1;
            }
            marks|=scene->dirty[y];
        }
    }
    CHECK(marks&&!(marks&127u));
    worker.cached=0;worker.last.rev=0;scene->retain=0;
    printf("PASS %d handheld items with stack counts, wear, swings, hotbar and HUD damage bounds\n",PALETTE_SIZE);
    return 0;
}
#include "wilderness_check.h"
int stream_test(Game *g);
static int suite(Game *g,const char *root,int (*test)(Game *),int id){
    if(snprintf(g->profile,sizeof g->profile,"%s/%d",root,id)>=(int)sizeof g->profile||
       mkdir(g->profile,0700))return 1;
    g->mode=RUN_TEST;
    int status=test(g);
    if(status)fprintf(stderr,"Regression suite %d failed\n",id);
    DIR *dir=opendir(g->profile);
    if(!dir)return 1;
    struct dirent *e;
    while((e=readdir(dir)))if(e->d_name[0]!='.'&&unlinkat(dirfd(dir),e->d_name,0))status=1;
    closedir(dir);
    return rmdir(g->profile)||status;
}
static int private_checks(int (*only)(Game *)){
    static Level level;static Game g;Display d;
    setup(&g,&level);g.mode=RUN_TEST;
    char root[PATH_MAX];
    const char *tmp=getenv("MCL_TESTDIR");if(!tmp||tmp[0]!='/')tmp="/tmp";
    if(snprintf(root,sizeof root,"%s/mcl-test-XXXXXX",tmp)>=(int)sizeof root)return 1;
    if(!mkdtemp(root))return 1;
    strcpy(g.profile,root);setvbuf(stdout,NULL,_IOLBF,0);
    int status=open_display(&d,-1,0);
    if(!status){
        int (*const suites[])(Game *)={controls_test,key_layout_test,held_use_test,physics_test,motion_test,survival_test,storage_test,all_worlds,
            inventory_input_test,first_tools_test,book_controls_test,legacy_test,frontier_test,flow_test,village_test,gear_test,quest_test,combat_test,station_test,brew_test,potion_test,circuits_test,transit_test,
            defenses_test,strike_test,throw_test,frost_test,roster_test,stable_test,ecosystem_test,throwables_test,navigation_test,garden_test,joinery_test,display_test,freight_test,home_test,library_test,lettering_test,paintings_test,coffer_test,silk_test,pottery_test,jukebox_test,wither_test,beacon_test,windows_test,trial_test,decal_test,overlay_test,stream_test,market_test,named_world_test,wilderness_test,feedback_test,contact_test};
        if(only)status=suite(&g,root,only,0);
        else for(unsigned i=0;!status&&i<sizeof suites/sizeof *suites;i++)status=suite(&g,root,suites[i],i);
        free_world(&level);close_display(&d);
    }
    DIR *dir=opendir(root);
    if(dir){
        struct dirent *e;while((e=readdir(dir)))if(e->d_name[0]!='.')unlinkat(dirfd(dir),e->d_name,0);
        closedir(dir);
    }
    rmdir(root);return !!status;
}
int game_test(void){return private_checks(NULL);}
#ifdef GENERATED_JOURNEY
int generated_journey(Game *g);
int run_generated_journey(void){return private_checks(generated_journey);}
#endif
static int snap(Game *g,const char *root,int id){
    char path[PATH_MAX];
    CHECK(snprintf(path,sizeof path,"%s/%d.raw",root,id)<PATH_MAX);
    if(g->menu==PLAY){CHECK(!world_frame(g));}else paint_menu(g);
    CHECK(!dump_bytes(path,view,sizeof scene->surface));return 0;
}
/* One geometry and camera sequence for bytewise comparisons between
 * a full-span worker, the release worker and a ray-per-texel worker. */
static int lens_probe(Game *g,const char *dir){
    CHECK(!new_run(g,MAP_FLAT,1,2674));
    memset(g->mobs,0,sizeof g->mobs);g->range=22;
    Level *w=g->world;
    int grazing=!!getenv("MCL_GRAZING_TEST");
    if(grazing){
        /* At yaw zero, x=65 is almost edge-on. With the eye half a
         * block off the plane, the first 16 pixels span metres of wall. */
        for(int z=64;z<=71;z++)for(int y=6;y<=10;y++){
            CHECK(place(w,65,y,z,PLANK));
            CHECK(place(w,63,y,z,PLANK));
        }
        g->player.at=(Vec){UNIT(64)+32768,UNIT(6)+EYE,UNIT(63)};
    }else{
        for(int x=40;x<88;x++)for(int y=6;y<=12;y++)CHECK(place(w,x,y,68,PLANK));
        g->player.at=(Vec){UNIT(64)+12576,UNIT(8)+9465,UNIT(65)+3822};
    }
    static const int angles[][3]={
        {0,0,0},{192,0,0},{375,-87,0},{554,0,0},{769,68,0},
        {264,0,NORMAL_LENS},{487,93,NORMAL_LENS},{720,-121,NORMAL_LENS},
        {328,0,7},{612,-96,7},{410,0,11},{850,97,11}
    };
    for(unsigned i=0;i<sizeof angles/sizeof angles[0];i++){
        g->player.yaw=angles[i][0];g->player.pitch=angles[i][1];g->fov=angles[i][2];
        if(grazing){
            static const int yaw[]={0,16,-36,114,0,0,-64,56,0,88,0,-122};
            g->player.yaw=yaw[i]&4095;
        }
        CHECK(!render_play(g));narrow_all();
        char p[PATH_MAX];
        CHECK(snprintf(p,sizeof p,"%s/%02u.raw",dir,i)<PATH_MAX);
        CHECK(!dump_bytes(p,view,sizeof scene->surface));
        printf("%u yaw %d pitch %d lens %d deg\n",i,g->player.yaw,g->player.pitch,lens_degrees(g));
    }
    return 0;
}
static int show_probe(Display *d,int frame){
    if(!d)return 0;
    CHECK(!present(d)&&!verify_page(d,frame));
    printf("Panel %d checked 384000 pixels, no mismatches\n",frame);
    usleep(720000);return 0;
}
static int survey(Game *g,const char *dir,Display *d){
    /* Same startup path as a named world, with no descriptors or user
     * save files. Seed zero is an explicit seed, not the random button. */
    static const uint32_t seeds[]={0,1,24,42,1234,8505,65537,UINT32_MAX,96413,44493,99992,729317};
    g->fov=NORMAL_LENS;g->range=24;g->visuals=MOTION_DEFAULT;
    show_title(g);CHECK(!snap(g,dir,0));
    go_menu(g,WORLDS);CHECK(!snap(g,dir,1));
    go_menu(g,CREATE_WORLD);CHECK(!snap(g,dir,2));
    go_menu(g,OPTIONS);CHECK(!snap(g,dir,3));
    if(!d){
        go_menu(g,KEYSET_MENU);
        for(int p=0;p<4;p++){key_page(g,p);CHECK(!snap(g,dir,63+p));}
        go_menu(g,OPTIONS);
    }
    for(unsigned i=0;i<sizeof seeds/sizeof seeds[0];i++){
        strcpy(g->slot_prefix,"wf00dbabe-");
        CHECK(!new_run(g,MAP_FRONTIER,1,seeds[i]));
        int x=(g->player.at.x>>16),z=(g->player.at.z>>16),y=(g->player.at.y-EYE)>>16;
        CHECK(y>16&&y<90&&!collision(g->world,g->player.at)&&!magma(block(g->world,x,y-1,z)));
        g->menu=PLAY;g->message_until=0;g->info=0;
        CHECK(!render_play(g)&&!scene->overflow);narrow_all();
        char p[PATH_MAX];
        CHECK(snprintf(p,sizeof p,"%s/%u.raw",dir,10+i)<PATH_MAX);
        CHECK(!dump_bytes(p,view,sizeof scene->surface));
        CHECK(!show_probe(d,i));
        x+=g->extra.ox;z+=g->extra.oz;
        printf("Seed %u  %d %d %d  %s  %08x  %d actors\n",seeds[i],x,y,z,
            landscape(seeds[i],x,z),crc32_data(view,sizeof scene->surface),g->drawn);
    }
    for(int realm=1;realm<=2;realm++){
        for(int j=0;j<3;j++){
            free_world(g->world);
            CHECK(!generate(g,MAP_FRONTIER,realm,seeds[2+j]));
            spawn_mobs(g);g->extra.realm_ready=0;realm_welcome(g);
            CHECK(!collision(g->world,g->player.at));
            CHECK(!render_play(g)&&!scene->overflow);narrow_all();
            char p[PATH_MAX];
            CHECK(!show_probe(d,20+10*realm+j));
            CHECK(snprintf(p,sizeof p,"%s/%d.raw",dir,20+10*realm+j)<PATH_MAX);
            CHECK(!dump_bytes(p,view,sizeof scene->surface));
        }
    }
    CHECK(!new_run(g,MAP_FLAT,1,2674));
    memset(g->mobs,0,sizeof g->mobs);
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    g->menu=PLAY;g->hud=0;g->day_mode=1;g->player.pitch=230;g->player.yaw=1000;
    g->clock=7000;g->light=15;
    CHECK(!snap(g,dir,55)&&!show_probe(d,55));
    g->clock=19000;g->light=2;g->player.yaw=1000;
    CHECK(!snap(g,dir,56)&&!show_probe(d,56));
    g->clock=5500;g->light=9;g->player.yaw=1000;g->player.pitch=0;
    CHECK(!snap(g,dir,57)&&!show_probe(d,57));
    g->day_mode=0;g->clock=8200;
    unsigned seed=g->seed;
    while(!storm(g))g->seed++;
    g->player.pitch=60;g->light=14;
    CHECK(local_weather(g)==SKY_RAIN&&!snap(g,dir,58)&&!show_probe(d,58));
    g->world_id=MAP_WINTER;
    CHECK(local_weather(g)==SKY_SNOW&&!snap(g,dir,59)&&!show_probe(d,59));
    g->world_id=MAP_SAVANNA;CHECK(!local_weather(g));
    g->world_id=MAP_FLAT;g->visuals&=~WEATHER_FX;CHECK(!local_weather(g));
    g->visuals|=WEATHER_FX;g->day_mode=1;g->seed=seed;
    g->hud=1;g->clock=7000;g->light=15;
    g->menu=PLAY;g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    g->player.pitch=-125;g->player.yaw=0;
    CHECK(add_mob(g,COW,64,67,6,2048));*selected(g)=(Stack){0};
    for(int n=0;n<5;n++){
        if(n==1)hit_mob(g,g->mobs);
        if(n==2)harm_mob(g,g->mobs,30);
        if(n>=2)g->fallen[0].age=n==2?5:n==3?12:17;
        CHECK(!snap(g,dir,50+n)&&!show_probe(d,50+n));
    }
    memset(g->mobs,0,sizeof g->mobs);memset(g->fallen,0,sizeof g->fallen);
    g->creative=0;g->hud=0;g->player.at=(Vec){UNIT(63)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};
    g->player.pitch=-208;g->player.yaw=280;
    CHECK(place(g->world,64,6,66,STONE));
    g->dig_index=address(g->world,64,6,66);g->dig_goal=100;
    /* Give both sides of the edited chunk boundary a rebuild. */
    int budget=12;
    do{CHECK(!world_frame(g)&&budget-->0);}while(g->world->pending_count);
    for(int k=0;k<3;k++){
        g->attack=k!=0;g->dig_time=k==1?25:k==2?92:0;
        CHECK(!snap(g,dir,60+k)&&!show_probe(d,60+k));
    }
    if(!d){
        g->hud=1;g->attack=g->dig_time=g->message_until=0;g->dig_index=-1;
        g->player.hunger=9;
        const Kind items[]={PICK_IRON,BLADE,APPLE,WATER_FLASK,BOW,0};
        for(unsigned i=0;i<sizeof items/sizeof *items;i++){
            *selected(g)=(Stack){.kind=items[i],.n=!!items[i]};
            g->swing=0;g->extra.bow_ticks=0;g->meal=(Meal){0};
            CHECK(!snap(g,dir,67+2*i));
            if(i==2||i==3)g->meal=(Meal){*selected(g),0,32,13,i==3,0};
            else if(i==4){g->extra.bow_ticks=16;g->charge_slot=items[i];}
            else g->swing=4;
            CHECK(!snap(g,dir,68+2*i));
        }
    }
    return 0;
}
static int preview(Game *g,const char *dir){
    if(getenv("MCL_CONTACT_TEST"))return contact_preview(g,dir);
    if(getenv("MCL_FEEDBACK_TEST"))return feedback_preview(g,dir);
    if(getenv("MCL_WILDERNESS_TEST"))return wilderness_preview(g,dir);
    if(getenv("MCL_WORLD_TEST"))return survey(g,dir,NULL);
    if(getenv("MCL_LENS_TEST"))return lens_probe(g,dir);
    show_title(g);CHECK(!snap(g,dir,0));
    go_menu(g,WORLDS);CHECK(!snap(g,dir,1));
    go_menu(g,CREATE_WORLD);CHECK(!snap(g,dir,71));
    go_menu(g,TEMPLATES);CHECK(!snap(g,dir,72));
    go_menu(g,OPTIONS);CHECK(!snap(g,dir,73));
    go_menu(g,HELP);CHECK(!snap(g,dir,2));
    for(int i=1;i<HELP_PAGES;i++){browse_page(g,1);CHECK(!snap(g,dir,32+i));}
    go_menu(g,KEYSET_MENU);CHECK(!snap(g,dir,3));
    CHECK(!new_run(g,MAP_OAK,1,2674));CHECK(!snap(g,dir,4));
    for(int i=0;i<2;i++){
        key(g,KEY_F5);CHECK(!render_play(g));overlay(g);
        char p[PATH_MAX];CHECK(snprintf(p,sizeof p,"%s/%d.raw",dir,36+i)<PATH_MAX);
        CHECK(!dump_bytes(p,view,sizeof scene->surface));
    }
    const char *screens=getenv("MCL_PHOTO_TEST");
    if(screens&&strlen(screens)<sizeof g->profile){
        strcpy(g->profile,screens);key(g,KEY_F2);CHECK(!strncmp(g->message,"Screenshot_",11));*g->profile=0;g->message_until=0;
    }
    for(int i=0;i<4;i++)for(int k=1;k<ITEMS;k++)
        if(item[k].slot==i+1&&item[k].armor&&strstr(item[k].id,"_diamond")&&!strstr(item[k].id,"_enchanted")){
            g->armor[i]=(Stack){.kind=k,.n=1,.style=i==1?5:0};break;
        }
    g->player.yaw+=332;
    g->bag[0]=(Stack){.kind=PICK_DIAMOND,.n=1};
    for(int i=0;i<2;i++){
        CHECK(!render_play(g));overlay(g);
        char p[PATH_MAX];CHECK(snprintf(p,sizeof p,"%s/%d.raw",dir,38+i)<PATH_MAX);
        CHECK(!dump_bytes(p,view,sizeof scene->surface));
        key(g,KEY_F5);if(!g->perspective)key(g,KEY_F5);
    }
    memset(g->armor,0,sizeof g->armor);g->player.yaw-=332;
    g->bag[0]=(Stack){.kind=GRASS,.n=1};g->perspective=0;
    CHECK(!render_play(g));overlay(g);
    go_menu(g,CONTENT);g->selected=7;CHECK(!snap(g,dir,5));
    go_menu(g,PLAY);CHECK(!world_frame(g));go_menu(g,BACKPACK);CHECK(!snap(g,dir,6));
    CHECK(!new_run(g,MAP_VILLAGE,0,2674));
    CHECK(gain(g,WOOD,5)&&gain(g,PLANK,16)&&gain(g,COBBLE,16)&&gain(g,STICK,7));
    CHECK(!snap(g,dir,7));go_menu(g,WORKBENCH);g->guide=1;CHECK(!snap(g,dir,8));
    go_menu(g,BREAK_MENU);CHECK(!snap(g,dir,9));
    go_menu(g,OPTIONS);CHECK(!snap(g,dir,10));
    CHECK(!new_run(g,MAP_FRONTIER,0,8505));
    for(int n=0;n<2;n++)tick(g,keys_now());
    g->player.at.x=UNIT(71)+HALF;g->player.at.z=UNIT(78)+HALF;
    g->player.yaw=0;g->player.pitch=-64;
    CHECK(!snap(g,dir,11));
    CHECK(gain(g,GRAIN,24)&&gain(g,EMERALD,2));
    int resident=0;while(resident<MAX_MOBS&&g->mobs[resident].type!=VILLAGER)resident++;
    CHECK(resident<MAX_MOBS);g->vendor=resident;
    go_menu(g,TRADE);CHECK(!snap(g,dir,12));
    Merchant *vendor=market_find(g->world,resident);CHECK(vendor);
    vendor->job=LIBRARIAN;vendor->xp=119;g->selected=1;
    CHECK(gain(g,EMERALD,62)&&gain(g,BOOK,8));CHECK(!snap(g,dir,40));
    vendor->job=JOB_SHEPHERD;vendor->xp=250;g->first=85;g->selected=0;
    CHECK(!snap(g,dir,41));
    CHECK(!new_run(g,MAP_VILLAGE,0,2674));
    int x,y,z;gate_location(g,&x,&y,&z);
    g->player.at=(Vec){UNIT(x)+HALF,UNIT(y)+EYE,UNIT(z-5)+HALF};
    g->player.yaw=0;g->player.pitch=-125;g->range=22;
    CHECK(gain(g,END_EYE,12));CHECK(!snap(g,dir,13));
    CHECK(!switch_region(g,NETHER));tick(g,keys_now());
    CHECK(!snap(g,dir,14));
    g->player.at=(Vec){UNIT(118)+HALF,UNIT(40)+EYE,UNIT(96)+HALF};
    g->player.yaw=1024;g->player.pitch=0;CHECK(!snap(g,dir,15));
    CHECK(!switch_region(g,END));tick(g,keys_now());
    CHECK(!snap(g,dir,16));
    g->extra.pack.goals=4095;go_menu(g,JOURNAL);CHECK(!snap(g,dir,17));
    CHECK(!new_run(g,MAP_VILLAGE,0,2674));
    g->player.xp=experience(33);
    Kind kit[]={PICK_DIAMOND,GOLD_BOOTS,BLADE,WOOD,IRON,COAL,BOW,MCL_ARROW,BREAD,
        LAPIS,BOOK,BOOK_MAGIC,UPGRADE,NETHER_INGOT,templates[1],EMERALD,GRIND,ANVIL,
        WATER_BOTTLE,AWKWARD,HEALING,FIRE_PROOF,SUGAR,BLAZE_DUST,MELON_GOLD,NETHER_WART,BOTTLE};
    for(unsigned i=0;i<sizeof kit/sizeof *kit;i++)CHECK(gain(g,kit[i],i==9?18:i==7?28:1));
    g->bag[0].wear=672;
    CHECK(add_charm(g->bag+11,EN_MENDING,1)&&add_charm(g->bag+1,EN_SOUL_SPEED,3));
    CHECK(add_charm(g->bag+1,EN_PROTECTION,4)&&add_charm(g->bag+1,EN_UNBREAKING,2));
    g->bag[1].wear=28;g->bag[1].style=14;
    Aim station={.x=24,.y=67,.z=22,.valid=1};
    for(int i=-2;i<=2;i++)for(int j=-2;j<=2;j++)
        place(g->world,station.x+i,station.y,station.z+j,i*i>=4||j*j>=4?BOOKS:AIR);
    Kind work[]={ENCHANT,ANVIL,SMITH,BREWER};
    for(int i=0;i<4;i++){
        if(g->menu!=PLAY)go_menu(g,PLAY);
        CHECK(!world_frame(g));
        station.kind=work[i];CHECK(place(g->world,station.x,station.y,station.z,work[i]));
        CHECK(open_station(g,station));
        if(i==0)g->selected=2;
        if(i==1)g->second=11;
        if(i==2){g->second=13;g->third=12;}
        if(i==3){
            Store *b=g->world->stores+g->active_store;
            for(int j=0;j<3;j++)b->cells[j]=(Stack){.kind=AWKWARD,.n=1};
            b->cells[3]=(Stack){.kind=SUGAR,.n=1};
            b->cells[4]=(Stack){.kind=BLAZE_DUST,.n=4};
            for(int j=0;j<112;j++)furnaces(g);
        }
        CHECK(!snap(g,dir,i+18));
    }
    go_menu(g,PLAY);
    bottle_effect(g,NULL,(Stack){.kind=HASTE,.n=1,.style=EXTENDED},256);
    bottle_effect(g,NULL,(Stack){.kind=FIRE_PROOF,.n=1},256);
    bottle_effect(g,NULL,(Stack){.kind=STRENGTH,.n=1,.style=POTENT},256);
    CHECK(!world_frame(g));go_menu(g,BACKPACK);
    mouse_at(g,140,199);CHECK(!snap(g,dir,22));
    CHECK(!new_run(g,MAP_DEPOT,1,8505));
    tick(g,keys_now());
    CHECK(!snap(g,dir,23));
    g->player.at=(Vec){UNIT(60)+HALF,UNIT(37)+EYE,UNIT(49)+HALF};
    g->player.yaw=256;g->player.pitch=-440;
    CHECK(!snap(g,dir,24));
    g->player.at=(Vec){UNIT(55)+HALF,UNIT(36)+EYE,UNIT(48)+HALF};
    g->player.yaw=1850;g->player.pitch=-39;
    CHECK(!snap(g,dir,25));
    g->active_store=store_at(g->world,address(g->world,56,37,44),1);
    go_menu(g,CONTAINER);CHECK(!snap(g,dir,26));
    CHECK(!new_run(g,MAP_VILLAGE,0,2674));
    g->bag[0]=(Stack){.kind=EMPTY_MAP,.n=1};g->player.slot=0;
    g->bag[1]=(Stack){.kind=SUN_CLOCK,.n=1};
    g->bag[2]=(Stack){.kind=SPAWN_COMPASS,.n=1};
    g->bag[3]=(Stack){.kind=RECOVERY_COMPASS,.n=1};
    CHECK(navigation_use(g,(Aim){0}));
    for(int i=0;i<33;i++)update_chart(g);
    g->message_until=0;CHECK(!snap(g,dir,27));
    g->extra.pack.offhand=g->bag[0];g->bag[0]=(Stack){0};g->player.slot=1;
    CHECK(!snap(g,dir,28));
    g->bag[g->player.slot]=(Stack){.kind=QUILL,.n=1};
    g->extra.pack.offhand=(Stack){0};
    CHECK(!world_frame(g));
    CHECK(book_use(g,(Aim){0},0));
    Volume *v=g->world->personal.volumes[g->reading.volume];
    const char *notes="Day 7   Snow Village\n\nWe followed the river to the old bell. The path to the smithy is under the snow.\n\nI left a spare pick in the chest by the door.\n\nBring a compass!\n\nDay 8   At the ridge\n\nThe sun is up. We can see the new bridge from here.";
    strcpy(v->text,notes);v->len=strlen(notes);g->reading.cursor=17;
    CHECK(!snap(g,dir,29));
    page_action(g,PAGE_SIGN);strcpy(g->reading.title,"A Winter Walk");
    CHECK(!snap(g,dir,30));page_action(g,PAGE_SEAL);
    CHECK(!world_frame(g));CHECK(book_use(g,(Aim){0},0));CHECK(!snap(g,dir,31));
    page_action(g,PAGE_NEXT);CHECK(!snap(g,dir,32));book_close(g);
    return 0;
}
int preview_game(const char *dir){
    static Level level;static Game g;Display d;
    if(mkdir(dir,0700)&&errno!=EEXIST)return 1;
    setup(&g,&level);g.mode=RUN_PREVIEW;
    int panel=getenv("MCL_WORLD_PANEL")!=NULL;
    if(open_display(&d,panel?0:-1,0))return 1;
    int e=panel?survey(&g,dir,&d):preview(&g,dir);
    free_world(&level);close_display(&d);return e!=0;
}
