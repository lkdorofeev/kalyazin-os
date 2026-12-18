#include "shell.h"
#include "wifi.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "prefetch.h"

static volatile sig_atomic_t quitting,ui_bench,game_bench,probe_cursor;
static int start_codex;
static void sig(int n){
    if(n==SIGUSR1)ui_bench=1;
    else if(n==SIGUSR2)game_bench=1;
    else if(n==SIGURG)probe_cursor=1;
    else quitting=1;
}
int boot_gui(int bits,int preview){
    memset(&ui,0,sizeof ui);
    ui.preview=preview;ui.diagnostic=!!bits;
    ui.seat.tty=-1;
    const char *home=getenv("HOME");
    if(!home||strlen(home)>PATH_MAX-100)return -1;
    strcpy(ui.home,home);
    if(preview){
        if(pathjoin(ui.media,sizeof ui.media,home,"media")||pathjoin(ui.runtime,sizeof ui.runtime,home,"run"))return -1;
        mkdir(ui.media,0700);mkdir(ui.runtime,0700);
    }else{
        strcpy(ui.media,"/media");strcpy(ui.runtime,"/run/smart");
        ui.drive=home_drive_detect();
    }
    if(panel_open(&ui.display,bits))return -1;
    Pixel *b=calloc(WIDTH*HEIGHT,sizeof(Pixel));
    if(!b||artwork_load()){free(b);panel_close(&ui.display);return -1;}
    paint_init(b);ui.now=ui.last_input=ui.last_clock=msec();
    ui.mx=658;ui.my=330;ui.need_cursor=1;
    settings_load();
    if(!glass_mode)dock_art();
    glass_init();tasks_init();sync_status();redraw();return 0;
}
void gui_close(void){
    motion_stop();motion_release();settings_wake();settings_flush();shutdown_apps();tasks_shutdown();seat_close(&ui.seat);panel_close(&ui.display);panel_unshare();
    glass_apps_dispose();artwork_release();free(canvas);canvas=NULL;
}
void screenshot(const char *file){
    present();if(dump_panel(&ui.display,file))perror("save screen");
}
static void savepid(void){
    char buf[60];int n=snprintf(buf,sizeof buf,"%ld\n",(long)getpid());
    save_text("/run/smart/ready",buf,(size_t)n,0600);
}
static int start_program(int diagnostic,int selection){
    if(ui.preview||ui.diagnostic)return -1;
    const char *path="/usr/bin/mineclonia",*option=NULL,*title="Mineclonia";
    if(selection==PLAY_MINE)selection=0;
    if(selection==PLAY_LOCAL){
        if(!ui.resume&&ui.movie[0]!='/')return -1;
        path="/usr/bin/smart-play";title="Video player";
    }else if(selection&&program_info(selection,&path,&option,&title))return -1;
    if(selection==CAT_TERMINAL+1&&start_codex){option="--codex";start_codex=0;}
    /* Treat a direct drive launch as Files for workspace and Dock state. */
    if(selection==OPEN_INTERNAL)selection=5;
    char message[104];
    if(access(path,X_OK)){
        snprintf(message,sizeof message,"%s is unavailable",title);notify(message);return -1;
    }
    settings_wake();settings_flush();
    if(!selection)go(DESK);
    motion_stop();motion_release();present();
    if(glass_mode&&!ui.prefs.v[PREF_REDUCE]&&!diagnostic&&
       ((selection>0&&selection<15)||selection==CAT_DISCORD+1)){
        char anchor[24];snprintf(anchor,sizeof anchor,"%d",motion_origin());
        setenv("SMART_LAUNCH_ORIGIN",anchor,1);
    }else unsetenv("SMART_LAUNCH_ORIGIN");
    seat_park(&ui.seat);
    int status=task_run(path,option,selection,diagnostic,&quitting);
    unsetenv("SMART_LAUNCH_ORIGIN");
    if(quitting)return -1;
    if(seat_resume(&ui.seat)){ui.exit=1;return -1;}
    preferences_resume();
    if(status<0){
        if(selection==PLAY_LOCAL)notify("Cannot play this video. Try H.264 MP4 at 180p.");
        else{snprintf(message,sizeof message,"%s closed unexpectedly",title);notify(message);}
    }
    if(!selection){ui.mx=673;ui.my=342;}
    ui.need_cursor=1;
    ui.now=ui.last_input=msec();ui.hover=ui.down=0;
    if(!ui.cursor_hidden)ui.focus=ui.keyboard=0;
    if(ui.app==NOTES)ui_notes(RESUME,0);
    if(ui.app==FINDER)ui_finder(RESUME,0);
    /* ui_tick samples overdue telemetry once after handing the desktop
     * back. Avoid blocking a switch on sysfs, sockets and a /proc scan. */
    redraw();present();savepid();return 0;
}
static int moving(void){
    if(motion_active())return 1;
    if(glass_mode)return glass_moving();
    if(ui.app!=DESK)return 0;
    for(int i=0;i<DOCK_COUNT;i++)if(ui.speed[i]||ui.lift[i]!=(over(LAUNCH+1+i)?(ui.down==LAUNCH+1+i?0:7<<16):0))return 1;
    return 0;
}
int benchmark(int live,int n){
    if(n<12||n>1200)return 2;
    go(DESK);motion_stop();ui.now=msec();ui.status.fps10=0;present();
    int64_t step=1000000000LL/60,first=ns(),deadline=first;
    int64_t drawtime=0,peak=0;int missed=0,late=0;
    uint64_t bytes=ui.display.bytes;
    int i=0;
    for(;i<n&&!quitting;i++){
        deadline+=step;
        int p=(i*5)%940;p=p<470?p:940-p;
        int x=165+p,y=414+(p%90>45?90-p%90:p%90)/3;
        ui.now=msec();
        int64_t a=ns();
        pointer(x,y);spring();present();
        int64_t b=ns(),dt=b-a;
        if(dt>peak)peak=dt;
        drawtime+=dt;
        if(b>deadline){
            late++;
            while(b>deadline+step){deadline+=step;missed++;}
        }else wait_until(deadline);
    }
    int64_t elapsed=ns()-first;
    if(!i||!elapsed)return 1;
    int fps100=(int)(i*100000000000LL/elapsed);
    char out[512];
    int len=snprintf(out,sizeof out,
        "backend=%s bpp=%d frames=%d elapsed_us=%lld fps=%d.%02d mean_draw_us=%lld peak_draw_us=%lld late=%d skipped=%d bytes=%llu\n",
        ui.display.simulated?"memory":"fb0",ui.display.bpp,i,(long long)(elapsed/1000),
        fps100/100,fps100%100,(long long)(drawtime/(i*1000)),(long long)peak/1000,late,missed,
        (unsigned long long)(ui.display.bytes-bytes));
    if(live)save_text("/run/smart/ui-bench",out,(size_t)len,0600);
    else fputs(out,stdout);
    ui.status.fps10=(fps100+5)/10;ui.now=ui.last_input=msec();
    pointer(655,329);redraw();present();return 0;
}
static int live(void){
    /* Only the foreground process opts into a brief head start. Linux
     * still schedules the normal kernel, mdev and network workers. Undo
     * it before dispatching any user action or starting another app. */
    int boosted=getpriority(PRIO_PROCESS,0)==0&&!setpriority(PRIO_PROCESS,0,-8);
    if(boot_gui(0,0))return 1;
    if(seat_open(&ui.seat,1)){gui_close();return 2;}
    signal(SIGTERM,sig);signal(SIGINT,sig);signal(SIGHUP,sig);signal(SIGUSR1,sig);signal(SIGUSR2,sig);
    signal(SIGPIPE,SIG_IGN);
    signal(SIGURG,sig); /* One-shot wake latency measurement, no coordinates. */
    settings_restore();catalog_scan();
    present();savepid();
    /* One-shot request. Never poll the SD card for a panel setting. */
    if(!unlink("/run/smart/show-display"))glass_settings_at(DISPLAY_CONTROL);
    /* Local, explicit sign-in request. Only a fixed application and option
     * are allowed. The shell never receives the code or a session token. */
    if(!unlink("/run/smart/open-codex")&&catalog_available(CAT_TERMINAL)){
        ui.program=CAT_TERMINAL+1;
        start_codex=1;
    }
    /* Prepare translucent wallpaper after the first usable frame. */
    if(glass_mode)glass_apps_prime();
    if(boosted&&setpriority(PRIO_PROCESS,0,0))perror("desktop priority");
    int64_t next=ns(),tally=next;
    int frames=0,advised=0;
    static const char *const startup[]={"/usr/bin/smartdesk","/usr/bin/smart-net","/usr/bin/sb-terminal"};
    int64_t after_hint=0;
    pid_t reader=0;
    while(!quitting&&!ui.exit){
        prefetch_collect(&reader);
        if(ui_bench){ui_bench=0;benchmark(1,300);tally=next=ns();frames=0;continue;}
        if(game_bench||ui.game||ui.program){
            int measure=game_bench,selection=measure||ui.game?0:ui.program;
            ui.program=ui.game=game_bench=0;
            start_program(measure,selection);ui.resume=0;ui.document[0]=0;tally=next=ns();frames=0;continue;
        }
        /* Checking the activity request is independent of cursor rate. */
        static int64_t work_at;
        if(ui.now>=work_at){
            work_at=ui.now+200;
            if(!access("/run/smart/show-work",F_OK)){
                unlink("/run/smart/show-work");ui.log=1;
            }
        }
        if(ui.log){
            motion_stop();ui.log=0;settings_wake();settings_flush();
            if(access("/run/smart/live",F_OK)&&access("/run/smart/activity",R_OK)){notify("No work log yet");}
            else if(seat_worklog(&ui.seat,activity_frame)){ui.exit=1;break;}
            ui.now=ui.last_input=msec();redraw();next=tally=ns();frames=0;
        }
        int busy=moving()||ui.need_cursor||ui.count||ui.full;
        int prepare=!busy&&glass_mode&&glass_apps_prepare(0);
        int delay=(busy||prepare)?0:ui.sleep_ms?ui.sleep_ms:ui.app==NOTES?95:330;
        int prevx=ui.mx,prevy=ui.my;
        int event=seat_pump(&ui.seat,delay,input,NULL);
        if(event<0)break;
        /* Hand the selected program its seat before an avoidable vblank
         * or the first frame of a fade that start_program would cancel. */
        if(ui.program||ui.game||game_bench)continue;
        if(prepare&&!event)glass_apps_prepare(1);
        /* Warm one program per quiet interval. Never hold the executable
         * resident, and abandon the queue if memory is getting tight. */
        if(!reader&&advised<NITEMS(startup)&&!event&&!busy&&!prepare&&ui.app==DESK&&
           ui.now>=after_hint&&ui.now-ui.last_input>=500){
            const char *path=startup[advised++];
            after_hint=ui.now+1500;
            if(ui.drive!=DRIVE_SD||ui.status.free_kb<32768)advised=NITEMS(startup);
            else if((reader=prefetch_app(path))<0)reader=0;
        }
        ui.now=msec();
        if(event>0)ui.last_input=ui.now;
        if(ui.app==DESK&&ui.seat.down[KEY_LEFTALT]&&ui.seat.down[KEY_F8])ui.log=1;
        ui_tick();
        if(ui.need_cursor||ui.count||ui.full||moving()){
            int64_t t=ns();
            if(t<next){
                wait_until(next);
                /* Sample motion accumulated during this frame's sleep once.
                 * Leave clicks, dragging and transitions in normal order. */
                if(ui.need_cursor&&!ui.cursor_hidden&&!ui.full&&!ui.count&&
                   !ui.down&&!moving()&&!ui.tasks&&!ui.confirm){
                    int more=seat_pump(&ui.seat,0,input,NULL);
                    if(more<0)break;
                    if(more){event=1;ui.now=ui.last_input=msec();}
                    if(quitting||ui.exit||ui.program||ui.game||game_bench||ui.log)continue;
                }
            }else if(t>next+16666666)next=t;
            int active=ui.need_cursor||moving()||event>0;
            uint64_t before=ui.display.frames;
            present();
            if(probe_cursor&&(prevx!=ui.mx||prevy!=ui.my)&&!ui.cursor_hidden){
                struct timespec ts;
                probe_cursor=0;
                if(!clock_gettime(CLOCK_BOOTTIME,&ts))
                    fprintf(stderr,"cursor-presented %lld.%03ld\n",(long long)ts.tv_sec,ts.tv_nsec/1000000L);
            }
            next+=16666667;
            if(motion_active())next=motion_deadline(next);
            /* Never spend a second frame replaying an elapsed deadline. */
            int64_t ready=ns();
            if(next<ready)next=ready;
            if(active&&before!=ui.display.frames)frames++;
        }
        int64_t t=ns();
        if(t-tally>=1000000000){
            int rate=(int)((int64_t)frames*10000000000LL/(t-tally));
            if(!frames&&ui.now-ui.last_input<2500)rate=ui.status.fps10;
            if(rate!=ui.status.fps10){
                ui.status.fps10=rate;if(desktop_meters(&ui.prefs)==1)invalidate(glass_mode?(Rect){310,0,376,GL_LINE}:(Rect){415,4,71,30});
            }
            frames=0;tally=t;
        }
    }
    unlink("/run/smart/ready");gui_close();return quitting?0:3;
}
int main(int argc,char **argv){
    if(argc==1)return live();
    if(!strcmp(argv[1],"--activity")&&argc==4){
        if(boot_gui(16,1))return 2;
        int rc=activity_preview(argv[2],argv[3]);gui_close();return rc;
    }
    if(!strcmp(argv[1],"--probe"))return device_probe();
    if(!strcmp(argv[1],"--self-test")&&argc==3){
        char temp[]="/tmp/smart-ui-XXXXXX";
        char *dir=mkdtemp(temp);if(!dir||setenv("HOME",dir,1))return 1;
        if(boot_gui(16,1))return 2;
        int rc=selftest(argv[2]);gui_close();return rc;
    }
    if(!strcmp(argv[1],"--controls-test")&&argc==3){
        char path[PATH_MAX];
        if(pathjoin(path,sizeof path,argv[2],"profile.XXXXXX")||!mkdtemp(path)||setenv("HOME",path,1))return 1;
        if(boot_gui(16,1))return 2;
        int rc=controls_test(argv[2]);gui_close();return rc;
    }
    if(!strcmp(argv[1],"--motion-test")&&argc==4){
        int bpp=atoi(argv[2]);
        if(bpp!=16&&bpp!=32)return 2;
        char temp[]="/tmp/smart-ui-XXXXXX";
        char *home=mkdtemp(temp);if(!home||setenv("HOME",home,1))return 1;
        if(boot_gui(bpp,1))return 2;
        int result=motion_test(argv[3]);gui_close();return result;
    }
    if(!strcmp(argv[1],"--launcher-test")){
        if(boot_gui(32,1))return 2;
        int rc=launcher_test();gui_close();return rc;
    }
    if(!strcmp(argv[1],"--benchmark")){
        int bits=argc>2?atoi(argv[2]):32;
        if(boot_gui(bits,0))return 2;
        ui.diagnostic=1;
        int rc=benchmark(0,240);gui_close();return rc;
    }
    fprintf(stderr,"Usage: smartshell [--probe | --self-test output-dir | --benchmark 16|32|0]\n");
    return 2;
}
