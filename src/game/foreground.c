/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Cooperative foreground ownership. Only the live controller speaks to
 * SmartShell. The game and renderer remain independent of the desktop. */
#include "foreground.h"
#include "workspace.h"

typedef struct { Game *game; Seat *seat; unsigned request; } Input;
static void dispatch(void *context,unsigned type,unsigned code,int value){
    Input *in=context;
    if(type==EV_SYN&&code==SYN_DROPPED)in->request=0;
    if(in->request||in->game->quit||in->game->pending)return;
    /* Physical chords precede remapping. Keep plain Alt for fine aim,
     * plain Tab for the roster and text fields, and standalone F4. */
    const unsigned char *down=in->seat->down;
    if(type==EV_KEY&&(code==KEY_TAB||code==KEY_F4)&&value&&
       (down[KEY_LEFTALT]||down[KEY_RIGHTALT])){
        if(value==1)in->request=code;
        return;
    }
    game_input(in->game,type,code,value);
}
static int refuse(Game *g,const char *why){
    last_message(g,why);event_dirty();return 1;
}
static int can_save(Game *g){
    /* save_active deliberately skips a damaged or unavailable world.
     * That is not a successful checkpoint for a desktop handoff. */
    if(g->world_ready&&!net_online()&&(!g->save_ok||!*g->profile)){
        refuse(g,"Cannot save. Check free space.");return 0;
    }
    return 1;
}
static int close_game(Game *g){
    /* Editor drafts live in RAM outside the saved world. A dock Quit
     * brings the same editor back so the player can make this choice. */
    if(g->menu==SIGN_EDIT)return refuse(g,"Finish or cancel the sign before quitting.");
    if(g->menu==READING&&!g->reading.readonly)
        return refuse(g,"Finish editing the book before quitting.");
    if(g->menu==WORLD_DETAIL||g->menu==CREATE_WORLD)
        return refuse(g,"Finish or cancel the world changes first.");
    if(g->menu==CHAT)return refuse(g,"Send or cancel your message before quitting.");
    if(!can_save(g)||keep_world(g)){event_dirty();return 1;}
    g->quit=1;return 0;
}
static int disconnected(int channel){
    struct pollfd fd={.fd=channel};
    return poll(&fd,1,0)>0&&(fd.revents&(POLLERR|POLLNVAL|POLLHUP));
}
static int parked(Game *g,int channel,const volatile sig_atomic_t *stop){
    /* Split workspace_pause at the same packet boundary so a live
     * Classic v7 connection can continue servicing its normal packets.
     * Do not advance physics, hunger or player input while off screen. */
    if(workspace_begin("mineclonia"))return -1;
    struct pollfd fd={.fd=channel,.events=POLLIN};
    while(!*stop){
        int ready=poll(&fd,1,net_server()?50:-1);
        if(ready<0&&errno==EINTR)continue;
        if(ready<0||*stop||(fd.revents&(POLLERR|POLLNVAL|POLLHUP)))return -1;
        if(!ready){net_tick(g);continue;}
        char option[32];
        if(workspace_receive(option,sizeof option,NULL,0))return -1;
        if(!*option)return 1;
        if(!strcmp(option,"--quit"))return close_game(g);
        /* An obsolete launch request can still arrive from a desktop
         * that was running during an upgrade. Resume the current game
         * unchanged, without discarding its drafts or switching modes. */
        return 1;
    }
    return -1;
}
int foreground_input(Game *g,Seat *s,Display *d,int idle,int channel,
                     const volatile sig_atomic_t *stop){
    Input in={g,s,0};
    if(seat_pump(s,idle,dispatch,&in)<0)return -1;
    if(*stop||g->quit)return 0;
    if(channel>=0&&(g->menu!=PLAY||!(g->frame&31))&&disconnected(channel))return -1;
    if(!in.request)return 0;
    /* Release keys, mouse drags and charged actions only after the full
     * input batch. Never close evdev descriptors inside a callback. */
    game_input(g,EV_SYN,SYN_DROPPED,0);
    if(in.request==KEY_F4)return close_game(g);
    if(channel<0)return refuse(g,"Launch from Applications to use Alt+Tab.");
    if(!can_save(g)||save_active(g))return 1;
    profile_save(g);
    if(park_display(d))return -1;
    audio_stop();seat_close(s);
    for(;;){
        int show=parked(g,channel,stop);
        if(show<=0)return show;
        if(*stop||disconnected(channel))return -1;
        if(!seat_open(s,1)){
            if(!resume_display(d)){
                sound_enabled(g->sound);
                event_dirty();return 1;
            }
            seat_close(s);
        }
        /* A temporarily unavailable VT or renderer does not end a world.
         * Give ownership back and let the same task be resumed again. */
    }
}
