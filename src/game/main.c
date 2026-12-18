/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Mineclonia Smartbook. One input seat, one process for simulation and UI,
 * one bounded graphics worker. No window manager, GPU or scripting engine. */
#include "foreground.h"
#include "workspace.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sched.h>
#include <sys/resource.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>

static volatile sig_atomic_t leaving;
static void on_signal(int sig){leaving=1;}
static int directory(const char *name){
    struct stat st;
    return (mkdir(name,0700)&&errno!=EEXIST)||lstat(name,&st)||!S_ISDIR(st.st_mode)||
        st.st_uid!=getuid()?-1:0;
}
static int game_home(Game *g){
    const char *home=getenv("HOME");
    if(!home||!*home||strlen(home)>sizeof g->profile-80)return -1;
    char path[PATH_MAX];
    int n=snprintf(path,sizeof path,"%s/Games",home);
    if(n<0||n>=PATH_MAX-40||directory(path))return -1;
    memcpy(path+n,"/Mineclonia",12);
    if(directory(path))return -1;
    strcpy(g->profile,path);
    return 0;
}
typedef struct {
    unsigned fields[10],magic;
    KeyLayout keys;
    uint32_t sum;
} Preferences;
enum { PROFILE_KEYS=0x3159454b };
_Static_assert(sizeof(Preferences)==124,"compatible settings header");
void profile_read(Game *g){
    if(!g->profile[0])return;
    int dir=open(g->profile,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(dir<0)return;
    int fd=openat(dir,"settings",O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    close(dir);if(fd<0)return;
    Preferences full={0};unsigned *a=full.fields;
    ssize_t n=read(fd,&full,sizeof full);close(fd);
    if((n!=sizeof full&&n!=sizeof full.fields&&n!=9*sizeof a[0]&&n!=8*sizeof a[0])||a[0]!=0x85050001||a[1]<22||a[1]>MAX_RANGE||a[2]<1||a[2]>8||
       a[3]>1||a[4]>1||a[5]>1||a[6]>=MAP_COUNT)return;
    g->range=a[1];g->look_speed=a[2];g->sound=a[3];g->info=a[4];
    if(n>=9*(ssize_t)sizeof a[0]&&a[8]<LENS_COUNT)g->fov=a[8];
    if(n>=(ssize_t)sizeof full.fields&&a[9]<=VALID_VISUALS)g->visuals=a[9];
    memset(&g->layout,0,sizeof g->layout);
    if(n==sizeof full&&full.magic==PROFILE_KEYS&&valid_layout(&full.keys)&&
       full.sum==crc32_data(&full.keys,sizeof full.keys))g->layout=full.keys;
    g->preferred=a[5];g->preferred_map=a[6];g->world_seed=a[7];
}
void profile_save(Game *g){
    if(!g->profile[0]||g->mode==RUN_PREVIEW)return;
    int dir=open(g->profile,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(dir<0)return;
    const Preferences data={{0x85050001,g->range,g->look_speed,g->sound,g->info,
        g->preferred,g->preferred_map,g->world_seed,g->fov,g->visuals},
        PROFILE_KEYS,g->layout,crc32_data(&g->layout,sizeof g->layout)};
    /* With unchanged preferences, save/exit and opening another world
     * need neither an SD rewrite nor a directory flush. */
    int old=openat(dir,"settings",O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(old>=0){
        unsigned char buf[sizeof data+1];
        int same=read(old,buf,sizeof buf)==sizeof data&&!memcmp(&data,buf,sizeof data);
        close(old);
        if(same){close(dir);return;}
    }
    char tmp[48];
    int fd=-1;
    for(int i=0;i<8;i++){
        snprintf(tmp,sizeof tmp,"settings.%ld.%d.tmp",(long)getpid(),i);
        fd=openat(dir,tmp,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
        if(fd>=0||errno!=EEXIST)break;
    }
    if(fd>=0){
        int valid=write(fd,&data,sizeof data)==sizeof data&&!fsync(fd);
        if(!close(fd)&&valid)renameat(dir,tmp,dir,"settings");
        unlinkat(dir,tmp,0);fsync(dir);
    }
    close(dir);
}
static int loop(Game *g,Seat *s,Display *d,int classic,int channel){
    show_title(g);
    if(classic&&!g->quit)go_menu(g,CONNECT);
    int64_t stamp=ns(),anim=stamp,next=stamp+50000000,deadline=stamp,save=stamp+30000000000LL;
    int frames=0,motion_remainder=0;
    Vec saved_pos={0};int saved_ox=0,saved_oz=0,saved_hp=-1,saved_food=-1;
    while(!leaving&&!g->quit){
        int dirty=input_dirty();
        int idle=g->menu==PLAY||dirty?0:(net_server()?10:32);
        int switched=foreground_input(g,s,d,idle,channel,&leaving);
        if(switched<0)return -1;
        if(g->quit||leaving)break;
        if(switched){
            /* Do not replay elapsed desktop time into player movement,
             * world ticks, autosaves or the first frame's FPS counter. */
            stamp=anim=deadline=ns();next=stamp+50000000;save=stamp+30000000000LL;frames=motion_remainder=0;
            continue;
        }
        if(net_server())net_tick(g);
        audio_follow(g);audio_pump();
        if(g->pending){
            paint_menu(g);if(present(d)||wait_present(d))return -1;
            int map=g->pending-1;g->pending=0;
            profile_save(g);
            if(start_loaded(g,map,g->preferred))event_dirty();
            stamp=anim=deadline=ns();next=stamp+50000000;save=stamp+30000000000LL;frames=motion_remainder=0;
            continue;
        }
        int64_t t=ns();
        if(g->world_ready&&(g->menu==PLAY||net_online()||g->menu==OVEN||g->menu==BREW||g->menu==CONTAINER)){
            if(t-next>250000000)next=t-200000000;
            while(t>=next){
                tick(g,keys_now());next+=50000000;
                if(g->menu==OVEN||g->menu==BREW||g->menu==CONTAINER)dirty=1;
            }
            if(g->menu==PLAY){
                int64_t elapsed=t-anim;
                if(elapsed>0)move_player(g,keys_now(),movement_time(elapsed,&motion_remainder));
                if(g->teleport){
                    controls_reset();
                    if(switch_region(g,g->teleport-1)&&!g->world_ready){show_title(g);continue;}
                    t=ns();next=t+50000000;
                }
            }
        }else next=t+50000000;
        anim=t;
        if(g->world_ready&&t>=save&&!net_online()){
            /* Pure exploration can cross many columns without marking a
             * block. Remember the actual position, hunger and respawn too. */
            if(g->save_ok&&(g->auto_save||g->world->edited||!g->revision||
               memcmp(&saved_pos,&g->player.at,sizeof saved_pos)||saved_ox!=g->extra.ox||
               saved_oz!=g->extra.oz||saved_hp!=g->player.hp||saved_food!=g->player.hunger)){
                if(!save_active(g)){
                    saved_pos=g->player.at;saved_ox=g->extra.ox;saved_oz=g->extra.oz;
                    saved_hp=g->player.hp;saved_food=g->player.hunger;
                }else event_dirty();
            }
            save=t+30000000000LL;
        }
        if(g->menu!=PLAY){
            if(g->message_until&&msec()>=g->message_until)dirty=1;
            if(input_dirty()||dirty){
                paint_menu(g);if(present(d))return -1;
            }
            frames=0;stamp=deadline=t;continue;
        }
        if(!g->world_ready)return -1;
        g->subtick=limit((int)((t-next+50000000)*ONE/50000000),0,ONE-1);
        if(render_play(g))return -1;
        /* Refresh only the small cover image, before the HUD or a menu
         * gets painted. Publish it on a successful save and exit. */
        if(g->card.magic&&!(g->frame&255)){narrow_all();card_capture(g,view);}
        overlay(g);
        if(present(d))return -1;
        g->frame++;frames++;
        int64_t end=ns();
        if(end-stamp>=1000000000){
            g->fps10=(int)(frames*10000000000LL/(end-stamp));frames=0;stamp=end;
        }
        deadline+=16666667;
        if(end<deadline)wait_until(deadline);
        else if(end>deadline+16666667)deadline=end;
    }
    return g->errors?-1:0;
}
static int live(int classic){
    static Level world;static Game g;Seat s;Display d;
    setup(&g,&world);
    g.fov=NORMAL_LENS;g.visuals=MOTION_DEFAULT;
    if(game_home(&g)){perror("Mineclonia profile");return 1;}
    profile_read(&g);
    int channel=workspace_init()?workspace_channel():-1;
    if(seat_open(&s,1))return 1;
    if(open_display(&d,0,0)){seat_close(&s);return 1;}
    sound_enabled(g.sound);
    int status=loop(&g,&s,&d,classic,channel);
    controls_reset();
    if(g.world_ready&&keep_world(&g))status=-1;
    profile_save(&g);net_end(&g);audio_stop();free_world(&world);
    close_display(&d);seat_close(&s);
    if(channel>=0)workspace_detach();
    return status!=0;
}
static int verify_link(int port){
    static Level world;static Game g;Display d;
    setup(&g,&world);
    if(open_display(&d,-1,0))return 1;
    int status=net_test_link(&g,port);
    free_world(&world);close_display(&d);return status;
}
int main(int argc,char **argv){
    umask(077);signal(SIGPIPE,SIG_IGN);signal(SIGHUP,on_signal);
    signal(SIGTERM,on_signal);signal(SIGINT,on_signal);
    if(argc==1)return live(0);
    if(argc==2&&!strcmp(argv[1],"--classic-v7"))return live(1);
    if(!strcmp(argv[1],"--test-link")&&argc==3)return verify_link(atoi(argv[2]));
    if(!strcmp(argv[1],"--test-scheduler")){
        struct sched_param p={.sched_priority=99};
        struct rlimit t;
        if(getrlimit(RLIMIT_RTTIME,&t)||t.rlim_max>250000||getuid()!=1000)return 2;
        if(setpriority(PRIO_PROCESS,0,-20)||sched_setscheduler(0,SCHED_FIFO,&p))return 3;
        int policy=sched_getscheduler(0),nice=getpriority(PRIO_PROCESS,0);
        p.sched_priority=0;
        if(sched_setscheduler(0,SCHED_OTHER,&p)||setpriority(PRIO_PROCESS,0,0))return 4;
        printf("renderer uid=%d policy=%d nice=%d RTTIME=%lu/%lu us, reset to normal\n",
            (int)getuid(),policy,nice,(unsigned long)t.rlim_cur,(unsigned long)t.rlim_max);
        return policy!=SCHED_FIFO||nice!=-20;
    }
    if(!strcmp(argv[1],"--music-check"))return music_check();
    if(!strcmp(argv[1],"--audio-check"))return audio_check();
    if(!strcmp(argv[1],"--field-test")&&argc==5)return field_test(atoi(argv[2]),atoi(argv[3]),argv[4]);
    if(!strcmp(argv[1],"--self-test"))return game_test();
#ifdef GENERATED_JOURNEY
    if(argc==2&&!strcmp(argv[1],"--generated-journey"))return run_generated_journey();
#endif
    if(!strcmp(argv[1],"--preview")&&argc==3)return preview_game(argv[2]);
    if(!strcmp(argv[1],"--live-bench")){
        setenv("MCL_LOG","/run/smart/game-bench",0);
        setenv("MCL_REPORT","/run/smart/engine.maps",0);
        return !!replay(0,argc>2?atoi(argv[2]):120,-1,1,"/run/smart/snow.xrgb");
    }
    if(!strcmp(argv[1],"--benchmark")){
        return !!replay(argc>2?atoi(argv[2]):-1,argc>3?atoi(argv[3]):120,
            argc>4?atoi(argv[4]):-1,argc>5?atoi(argv[5]):0,argc>6?argv[6]:NULL);
    }
    fputs("mineclonia [--classic-v7 | --self-test | --audio-check | --music-check | --preview dir | --live-bench frames | --benchmark bits frames world live file]\n",stderr);
    return 2;
}
