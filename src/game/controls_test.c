/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Run the same evdev and profile paths as a live session. The suite owns
 * a disposable profile, so an old format or torn write cannot affect saves. */
#include "display.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#define CHECK(test) do{if(!(test)){fprintf(stderr,"Key controls line %d: %s\n",__LINE__,#test);return -1;}}while(0)
static void press(Game *g,int key){game_input(g,EV_KEY,key,1);}
static void lift(Game *g,int key){game_input(g,EV_KEY,key,0);}
static void tap(Game *g,int key){press(g,key);lift(g,key);}
static void run_turn(Game *g,int hz,int x,int y){
    int elapsed=0;press(g,x);press(g,y);
    for(int t=1;t<=hz;t++){
        int now=t*ONE/hz;
        move_player(g,keys_now(),now-elapsed);
        elapsed=now;
    }
    lift(g,x);lift(g,y);
}
/* Follow physical key events through a real menu transition. Supplying a
 * constant Shift bit directly to move_player would mask this failure. */
static int ledge_menu_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));g->world_ready=1;
    CHECK(place(g->world,64,10,63,STONE));
    const Vec edge={UNIT(64)+HALF,UNIT(11)+EYE,UNIT(63)+HALF};
    for(int toggle=0;toggle<2;toggle++)for(int side=0;side<2;side++)for(int pause=0;pause<2;pause++){
        controls_reset();
        g->layout.flags=toggle?LATCH_CROUCH:0;
        g->player=(Player){.at=edge,.hp=20,.hunger=20,.ground=1};
        g->motion_x=g->motion_z=g->microtime=0;
        int sneak=side?KEY_RIGHTSHIFT:KEY_LEFTSHIFT;
        press(g,sneak);if(toggle)lift(g,sneak);
        tap(g,pause?KEY_ESC:KEY_E);
        CHECK(g->menu==(pause?BREAK_MENU:BACKPACK));
        CHECK(keys_now()[sneak]==!toggle);
        tap(g,KEY_ESC);CHECK(g->menu==PLAY);
        press(g,KEY_W);
        for(int i=0;i<60;i++)move_player(g,keys_now(),ONE/30);
        CHECK(g->player.at.z>edge.z&&g->player.at.y==edge.y&&g->player.hp==20&&g->crouched);
        lift(g,KEY_W);
        if(toggle)tap(g,sneak);else lift(g,sneak);
        CHECK(!keys_now()[KEY_LEFTSHIFT]);
    }
    /* Release in the menu actually drops protection. A second Shift is a
     * separate physical owner and may still be held when the first lifts. */
    g->layout.flags=0;
    press(g,KEY_LEFTSHIFT);press(g,KEY_RIGHTSHIFT);tap(g,KEY_E);
    lift(g,KEY_LEFTSHIFT);tap(g,KEY_E);CHECK(keys_now()[KEY_LEFTSHIFT]);
    tap(g,KEY_ESC);lift(g,KEY_RIGHTSHIFT);tap(g,KEY_ESC);
    CHECK(!keys_now()[KEY_LEFTSHIFT]);
    press(g,KEY_W);
    for(int i=0;i<60;i++)move_player(g,keys_now(),ONE/30);
    CHECK(g->player.at.y==UNIT(6)+EYE&&g->player.hp<20);lift(g,KEY_W);
    g->layout.code[5]=KEY_Z; /* Sneak remapped to a non-modifier */
    press(g,KEY_Z);tap(g,KEY_E);CHECK(!keys_now()[KEY_LEFTSHIFT]);
    tap(g,KEY_ESC);CHECK(keys_now()[KEY_LEFTSHIFT]);lift(g,KEY_Z);
    press(g,KEY_Z);tap(g,KEY_E);lift(g,KEY_Z);tap(g,KEY_ESC);
    CHECK(!keys_now()[KEY_LEFTSHIFT]);
    tap(g,KEY_E);tap(g,KEY_SLASH);CHECK(g->searching);
    press(g,KEY_Z);press(g,KEY_W);press(g,KEY_SPACE);
    tap(g,KEY_ESC);tap(g,KEY_ESC);
    game_input(g,EV_KEY,KEY_W,2);
    CHECK(g->menu==PLAY&&!keys_now()[KEY_LEFTSHIFT]&&!keys_now()[KEY_W]&&!keys_now()[KEY_SPACE]&&!g->jump_pending);
    lift(g,KEY_Z);lift(g,KEY_W);lift(g,KEY_SPACE);
    g->layout=(KeyLayout){.flags=LATCH_CROUCH|LATCH_RUN};
    tap(g,KEY_LEFTSHIFT);tap(g,KEY_LEFTCTRL);tap(g,KEY_E);
    game_input(g,EV_SYN,SYN_DROPPED,0);tap(g,KEY_E);
    CHECK(!keys_now()[KEY_LEFTSHIFT]&&!keys_now()[KEY_LEFTCTRL]);
    g->creative=g->player.fly=1;
    tap(g,KEY_RIGHTSHIFT);tap(g,KEY_RIGHTCTRL);tap(g,KEY_ESC);tap(g,KEY_ESC);
    CHECK(g->player.fly&&!keys_now()[KEY_LEFTSHIFT]&&!keys_now()[KEY_LEFTCTRL]);
    g->layout=(KeyLayout){0};controls_reset();
    puts("PASS Survival ledge after backpack and pause, hold, toggle, release, remap, typing, input loss and flight");
    return 0;
}
/* Exercise the navigation graph before generating any terrain. */
static int menu_routes(Game *g){
    /* The prior controller suite leaves a world open. Title entry normally
     * clears world_ready in show_title after painting its background. */
    g->world_ready=0;
    go_menu(g,HOME_MENU);
    CHECK(!check_arrow_routes(g,0)&&help_check());
    const int pages[]={WORLDS,CREATE_WORLD,OPTIONS,HELP};
    CHECK(widget_count==5&&!net_server());
    for(int i=0;i<4;i++)CHECK(widgets[i].act==ACT_GO&&widgets[i].value==pages[i]);
    CHECK(widgets[4].act==ACT_QUIT);
    tap(g,KEY_DOWN);tap(g,KEY_ENTER);CHECK(g->menu==CREATE_WORLD&&!g->pending);
    tap(g,KEY_ESC);tap(g,KEY_ESC);CHECK(g->menu==HOME_MENU&&!net_server());
    paint_menu(g);
    tap(g,KEY_ENTER);CHECK(g->menu==WORLDS);
    tap(g,KEY_ESC);CHECK(g->menu==HOME_MENU&&!net_server());
    tap(g,KEY_N);CHECK(g->menu==CREATE_WORLD&&!g->pending);
    paint_menu(g);
    tap(g,KEY_HOME);tap(g,KEY_END);
    CHECK(!g->quit&&g->menu==CREATE_WORLD&&!check_arrow_routes(g,0));
    tap(g,KEY_ESC);CHECK(g->menu==WORLDS&&!check_arrow_routes(g,0));
    tap(g,KEY_P);CHECK(g->menu==TEMPLATES&&!check_arrow_routes(g,0));
    tap(g,KEY_ESC);tap(g,KEY_ESC);CHECK(g->menu==HOME_MENU);
    tap(g,KEY_H);CHECK(g->menu==HELP&&!check_arrow_routes(g,0));
    tap(g,KEY_ESC);CHECK(g->menu==HOME_MENU&&g->selected==3);
    paint_menu(g);
    /* The pointer moves and Enter arrives before the next frame. */
    game_input(g,EV_REL,REL_X,130-g->mouse_x);game_input(g,EV_REL,REL_Y,150-g->mouse_y);
    tap(g,KEY_ENTER);CHECK(g->menu==OPTIONS&&!check_arrow_routes(g,0));
    tap(g,KEY_C);CHECK(g->menu==KEYSET_MENU);
    tap(g,KEY_ESC);paint_menu(g);
    CHECK(g->menu==OPTIONS&&widgets[g->selected].act==ACT_GO&&widgets[g->selected].value==KEYSET_MENU);
    tap(g,KEY_ESC);CHECK(g->menu==HOME_MENU&&g->selected==2);
    puts("PASS menu focus, single-player keyboard routes, title shortcuts and rapid mouse to Enter");
    return 0;
}
static int precision_test(Game *g){
    int yaw=g->player.yaw,pitch=g->player.pitch;
    g->player.pitch=g->player.yaw=0;
    for(int axis=0;axis<2;axis++){
        unsigned code=axis?REL_Y:REL_X;
        press(g,KEY_RIGHTALT);
        for(int i=0;i<80;i++)game_input(g,EV_REL,code,1);
        CHECK((axis?-g->player.pitch:g->player.yaw)==27&&!g->mouse_frac[axis]);
        lift(g,KEY_RIGHTALT);
        game_input(g,EV_REL,code,-16);
        CHECK(!g->player.pitch&&!g->player.yaw&&!g->mouse_frac[axis]);
    }
    g->player.yaw=yaw;g->player.pitch=pitch;
    return 0;
}
static int profile_versions(Game *g){
    int dir=open(g->profile,O_DIRECTORY|O_RDONLY|O_CLOEXEC);
    CHECK(dir>=0);
    int old=openat(dir,"settings.new",O_WRONLY|O_CREAT|O_EXCL,0600);
    CHECK(old>=0&&write(old,"old",3)==3&&close(old)==0);
    char tmp[48];snprintf(tmp,sizeof tmp,"settings.%ld.0.tmp",(long)getpid());
    CHECK(!symlinkat("settings.new",dir,tmp));
    g->look_speed=6;g->range=25;g->fov=5;g->visuals=MOTION_DEFAULT;
    g->layout.flags=15;g->layout.speed=2;
    CHECK(valid_layout(&g->layout));
    const KeyLayout saved=g->layout;
    profile_save(g);
    old=openat(dir,"settings.new",O_RDONLY);
    char data[128];
    CHECK(old>=0&&read(old,data,sizeof data)==3&&!memcmp(data,"old",3)&&!close(old));
    old=openat(dir,"settings",O_RDONLY);
    CHECK(old>=0&&read(old,data,sizeof data)==124&&!close(old));
    memset(&g->layout,0,sizeof g->layout);
    g->look_speed=1;profile_read(g);
    CHECK(g->look_speed==6&&g->range==25&&g->fov==5&&!memcmp(&saved,&g->layout,sizeof saved));
    g->visuals=SOFT_STEPS|SHOW_SUBTITLES;profile_save(g);
    g->visuals=MOTION_DEFAULT;profile_read(g);
    CHECK(g->visuals==(SOFT_STEPS|SHOW_SUBTITLES));
    /* Preserve the first 8, 9, or 10 words. Reject a corrupted extension. */
    data[123]^=1;
    for(int i=0;i<4;i++){
        int n=i==3?124:32+4*i;
        old=openat(dir,"settings",O_WRONLY|O_TRUNC);
        CHECK(old>=0&&write(old,data,n)==n&&!close(old));
        g->fov=1;g->visuals=0;g->layout=saved;g->look_speed=1;
        profile_read(g);
        CHECK(g->range==25&&g->look_speed==6&&g->fov==(i?5:1));
        CHECK(g->visuals==(i>=2?MOTION_DEFAULT:0));
        CHECK(!memcmp(&g->layout,&(KeyLayout){0},sizeof saved));
    }
    close(dir);
    g->range=24;g->look_speed=3;g->fov=NORMAL_LENS;
    return 0;
}
int key_layout_test(Game *g){
    int fov=g->fov,previous=g->visuals,dist=g->range,ms=g->look_speed;
    KeyLayout defaults={0},previous_keys=g->layout;
    g->layout=defaults;g->range=24;g->look_speed=3;g->visuals=MOTION_DEFAULT;
    CHECK(!menu_routes(g));
    CHECK(!ledge_menu_test(g));
    g->preferred=1;g->preferred_map=MAP_FLAT;
    CHECK(!new_run(g,MAP_FLAT,1,19937));g->world_ready=1;
    CHECK(!precision_test(g));
    tap(g,KEY_T);tap(g,KEY_SLASH);tap(g,KEY_TAB);
    CHECK(g->menu==PLAY&&!net_server());
    tap(g,KEY_ESC);CHECK(g->menu==BREAK_MENU&&!check_arrow_routes(g,0));
    CHECK(widget_count==7&&widgets[3].act==ACT_SAVE&&widgets[4].value==JOURNAL);
    tap(g,KEY_H);tap(g,KEY_ESC);CHECK(g->menu==BREAK_MENU&&g->selected==2);
    go_menu(g,OPTIONS);paint_menu(g);tap(g,KEY_C);
    CHECK(g->menu==KEYSET_MENU&&valid_layout(&g->layout));
    for(int p=0;p<4;p++){
        CHECK(g->bind_page==p&&!check_arrow_routes(g,0));
        /* The Classic chat and player list retain their stored binding
         * indices 22 and 23, but do not occupy space in normal play. */
        CHECK(widget_count==(p==3?12:p==1?16:18));
        for(int i=4;i<widget_count-2;i++){
            g->selected=i;
            if(p==3){
                int before=g->look_speed;
                tap(g,KEY_ENTER);tap(g,KEY_MINUS);
                CHECK(before==g->look_speed&&!memcmp(&defaults,&g->layout,sizeof defaults));
            }else{
                int id=12*p+i-4;
                CHECK(widgets[i].act==ACT_BIND&&widgets[i].value==id&&id!=22&&id!=23);
                tap(g,KEY_ENTER);CHECK(g->binding==id+1);
                game_input(g,EV_KEY,KEY_ENTER,2);CHECK(g->binding);
                tap(g,KEY_Z);CHECK(!g->binding&&valid_layout(&g->layout)&&g->layout.code[id]==KEY_Z);
                tap(g,KEY_BACKSPACE);CHECK(!memcmp(&defaults,&g->layout,sizeof defaults));
            }
        }
        tap(g,KEY_PAGEDOWN);
    }
    CHECK(!g->bind_page);paint_menu(g);tap(g,KEY_DOWN);CHECK(g->selected==4);
    tap(g,KEY_ENTER);tap(g,KEY_HOME);CHECK(g->binding&&!g->quit);
    tap(g,KEY_ESC);CHECK(g->menu==KEYSET_MENU&&!g->binding);
    tap(g,KEY_ENTER);tap(g,KEY_A);
    CHECK(g->layout.code[0]==KEY_A&&g->layout.code[1]==KEY_W&&valid_layout(&g->layout));
    tap(g,KEY_ENTER);tap(g,KEY_W);
    CHECK(!memcmp(&defaults,&g->layout,sizeof defaults));
    tap(g,KEY_ENTER);tap(g,KEY_Z);tap(g,KEY_ESC);
    CHECK(g->menu==OPTIONS);tap(g,KEY_ESC);CHECK(g->menu==BREAK_MENU);tap(g,KEY_ESC);
    CHECK(g->menu==PLAY);press(g,KEY_W);CHECK(!keys_now()[KEY_W]);lift(g,KEY_W);
    press(g,KEY_Z);CHECK(keys_now()[KEY_W]);lift(g,KEY_Z);CHECK(!keys_now()[KEY_W]);
    CHECK(!profile_versions(g));
    CHECK(!valid_layout(&(KeyLayout){.code={KEY_A}}));
    CHECK(!valid_layout(&(KeyLayout){.code={KEY_RIGHTALT}}));
    CHECK(!valid_layout(&(KeyLayout){.code={KEY_HOME}}));
    CHECK(!valid_layout(&(KeyLayout){.speed=6}));
    CHECK(!valid_layout(&(KeyLayout){.reserved=1}));
    go_menu(g,KEYSET_MENU);paint_menu(g);g->selected=4;
    tap(g,KEY_ENTER);tap(g,KEY_RIGHTSHIFT);CHECK(valid_layout(&g->layout));
    go_menu(g,PLAY);press(g,KEY_LEFTSHIFT);press(g,KEY_RIGHTSHIFT);
    lift(g,KEY_LEFTSHIFT);CHECK(keys_now()[KEY_W]);lift(g,KEY_RIGHTSHIFT);
    CHECK(!keys_now()[KEY_W]);press(g,KEY_W);CHECK(keys_now()[KEY_LEFTSHIFT]);lift(g,KEY_W);
    go_menu(g,KEYSET_MENU);paint_menu(g);g->selected=widget_count-2;
    tap(g,KEY_ENTER);CHECK(g->clear_all);tap(g,KEY_RIGHT);CHECK(!g->clear_all);
    tap(g,KEY_LEFT);tap(g,KEY_ENTER);tap(g,KEY_ENTER);CHECK(!g->clear_all&&!memcmp(&g->layout,&defaults,sizeof defaults));
    go_menu(g,PLAY);
    g->layout.flags=LATCH_CROUCH|LATCH_RUN|INVERT_AIM|INVERT_SCROLL;
    press(g,KEY_LEFTCTRL);press(g,KEY_RIGHTCTRL);lift(g,KEY_LEFTCTRL);lift(g,KEY_RIGHTCTRL);
    CHECK(keys_now()[KEY_LEFTCTRL]);tap(g,KEY_LEFTCTRL);CHECK(!keys_now()[KEY_LEFTCTRL]);
    tap(g,KEY_RIGHTSHIFT);CHECK(keys_now()[KEY_LEFTSHIFT]);
    game_input(g,EV_SYN,SYN_DROPPED,0);CHECK(!keys_now()[KEY_LEFTSHIFT]);
    g->player.pitch=0;game_input(g,EV_REL,REL_Y,16);CHECK(g->player.pitch==27);
    g->player.slot=0;game_input(g,EV_REL,REL_WHEEL,1);CHECK(g->player.slot==1);
    g->layout.flags=0;game_input(g,EV_REL,REL_WHEEL,1);CHECK(!g->player.slot);
    g->player.yaw=g->player.pitch=0;
    const int hz[]={20,24,30,60,90};
    for(unsigned i=0;i<sizeof hz/sizeof *hz;i++){
        run_turn(g,hz[i],KEY_RIGHT,KEY_UP);
        CHECK(g->player.yaw==1190&&g->player.pitch==920);
        run_turn(g,hz[i],KEY_LEFT,KEY_DOWN);
        CHECK(!g->player.yaw&&!g->player.pitch&&!g->turn_frac[0]&&!g->turn_frac[1]);
    }
    press(g,KEY_RIGHTALT);run_turn(g,30,KEY_RIGHT,KEY_UP);lift(g,KEY_RIGHTALT);
    CHECK(g->player.yaw==238&&g->player.pitch==184);
    for(int k=-1;k<=1;k+=2){
        game_input(g,EV_REL,REL_Y,k*1024);game_input(g,EV_REL,REL_Y,k*1024);
        CHECK(g->player.pitch==-1024*k);
        draw_actors(g);CHECK(!session_render(g)&&!scene->overflow);
        int sky=0;
        for(int i=1;i<=g->actor_spans;i++){
            const ActorSpan *s=&scene->spans[i];
            if(!(s->light&128))continue;
            unsigned tile=s->tex+((s->n>>12)<<8);
            CHECK(tile<sizeof scene->textures/sizeof *scene->textures&&!(s->light&112));
            if(s->iz<=4096&&s->iz>0&&!s->diz)sky++;
        }
        CHECK(k>0?!sky:sky>0);
    }
    g->fov=fov;g->visuals=previous;g->layout=previous_keys;g->range=dist;g->look_speed=ms;
    controls_reset();
    puts("PASS Controls: all 36 binds, 4 arrow layouts, 5 turn rates, fine aim, vertical views and settings recovery passed");
    return 0;
}
