/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Deterministic cameras and fixed 20 Hz simulation, plus a wall-clocked live
 * variant. No file I/O in the timing interval unless reference mode is set. */
#include "display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sched.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <time.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>
static FILE *report;
static void log_line(const char *fmt,...){
    va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);fflush(stdout);
    if(report){va_start(ap,fmt);vfprintf(report,fmt,ap);va_end(ap);fflush(report);}
}
/* Sample CPU clocks only twice. The original kernel rounds time charged
 * to a task to a scheduler tick. Taking the difference across a full run
 * avoids summing per-frame rounding errors. PMU counters are optional.
 * An unavailable counter is reported as -1 with its errno, never faked. */
typedef struct {
    clockid_t clock;
    int fd,err;
    int64_t first,last,cycles0,cycles1;
} Meter;
static int64_t cpu_stamp(clockid_t id){
    struct timespec t;
    if(clock_gettime(id,&t))return -1;
    return t.tv_sec*1000000000LL+t.tv_nsec;
}
static int64_t count_hw(int fd){
    int64_t n;
    return fd>=0&&read(fd,&n,sizeof n)==sizeof n?n:-1;
}
static int meter_open(Meter *t,pid_t pid){
    t->fd=-1;
    if(clock_getcpuclockid(pid,&t->clock))return -1;
    struct perf_event_attr p={.type=PERF_TYPE_HARDWARE,.size=sizeof p,.config=PERF_COUNT_HW_CPU_CYCLES};
    t->fd=syscall(SYS_perf_event_open,&p,pid,-1,-1,PERF_FLAG_FD_CLOEXEC);
    t->err=t->fd<0?errno:0;
    return 0;
}
static void meter_begin(Meter *t){
    t->cycles0=count_hw(t->fd);
    t->first=cpu_stamp(t->clock);
}
static void meter_end(Meter *t){
    t->last=cpu_stamp(t->clock);
    t->cycles1=count_hw(t->fd);
}
static void meter_print(const char *name,const Meter *t){
    int64_t hw=t->cycles0>=0&&t->cycles1>=t->cycles0?t->cycles1-t->cycles0:-1;
    log_line("cpu role=%s start_ns=%lld end_ns=%lld total_ns=%lld hw_cycles=%lld pmu_errno=%d\n",name,
        (long long)t->first,(long long)t->last,(long long)(t->last-t->first),(long long)hw,t->err);
}
static long memory(void){
    FILE *f=fopen("/proc/meminfo","r");if(!f)return -1;
    long total=0,avail=0;char line[160];
    while(fgets(line,sizeof line,f)){
        if(!strncmp(line,"MemTotal:",9))total=strtol(line+9,NULL,10);
        if(!strncmp(line,"MemAvailable:",13)){avail=strtol(line+13,NULL,10);break;}
    }
    fclose(f);return avail?total-avail:-1;
}
static int cmp(const void *a,const void *b){
    int x=*(const int*)a,y=*(const int*)b;return (x>y)-(x<y);
}
static int hundredths(int us){return us>0?100000000/us:0;}
static void fps(const char *label,int mean){
    int rate=hundredths(mean);
    log_line("%s_us=%d fps=%d.%02d ",label,mean,rate/100,rate%100);
}
static void summary(int *samples,int n,int64_t ns_total){
    /* This sort runs once after recording, never on geometry or in a frame. */
    qsort(samples,n,sizeof *samples,cmp);
    int tail=(n+99)/100,p99=samples[((99*n+99)/100)-1],low=0;
    for(int i=0;i<tail;i++)low+=samples[n-1-i];
    fps("mean",(int)(ns_total/1000/n));
    log_line("p99_us=%d peak_us=%d ",p99,samples[n-1]);fps("slowest_1pct",low/tail);
}
static int list_mobs(const Game *g){
    int n=0,mask=0;
    for(int i=0;i<MAX_MOBS;i++)if(g->mobs[i].type){n++;if(g->mobs[i].type<31)mask|=1<<g->mobs[i].type;}
    log_line("actors=%d species=0x%02x ",n,mask);
    return mask==126?0:-1;
}
static uint8_t none[KEY_CNT];
static int step(Game *g){
    draw_actors(g);
    if(session_render(g))return -1;
    overlay(g);
    return 0;
}
#ifdef MOTION_LAB
#include <limits.h>
#include "../../tests/motion.h"
#endif
/* Reproducible packet-equivalent load on a private, unsaved copy of
 * each map. Remote transforms and block edits use the production paths.
 * This measures local contention, not server latency or network RTT. */
static unsigned busy_load(Game *g,int clients,int frame,int edits){
    for(int i=0;i<clients;i++){
        int angle=(i*4096/clients+frame*(i&1?4:-5))&4095;
        int distance=5+i%13;
        Peer *p=g->peers+i;
        p->active=1;p->yaw=(angle+(i&1?1024:3072))&4095;
        p->at.x=g->player.at.x+distance*sinq(angle);
        p->at.z=g->player.at.z+distance*cosq(angle);
        p->at.y=g->player.at.y+(((i&3)-1)*HALF)+(sinq(frame*55+i*900)>>3);
    }
    g->peer_slots=clients;
    int n=0;
    for(int i=0;i<edits;i++){
        int x=(g->player.at.x>>16)+(i%4)*7-11;
        int z=(g->player.at.z>>16)+(i/4)*7-4;
        int y=(g->player.at.y>>16)+((i+2)%3)-1;
        n+=place(g->world,x,y,z,((frame+i)&1)?GLASS:PLANK);
    }
    return n;
}
#ifdef COMPARE_DMA
/* Matched moving views in AB/BA order, same addresses and KMS queue.
 * This compares compute time, not scanout rate. Both images get shown. */
static int twin(Display *d,Game *g,int turns,int base,int peers,int validate){
    if(!(scene->bits&WIDE_PAIR)||!d->dma||d->flip!=2)return -1;
    int64_t work[2]={0},wait[2]={0},blit[2]={0};
    int prior=worker.disabled,wins=0;
    int *delta=calloc(turns,sizeof(int));if(!delta)return -1;
    worker.disabled=1;
    for(int i=0;i<turns;i++){
        g->player.yaw=(base+i*4096/turns)&4095;
        if(i)tick(g,none);
        if(peers)busy_load(g,peers,i,12);
        draw_actors(g);
        if(session_prepare(g))goto failed;
        int us[2];
        for(int j=0;j<2;j++){
            int b=(i+j)&1;
            if(b)scene->bits|=WIDE_PAIR;else scene->bits&=~WIDE_PAIR;
            int64_t t=ns(),u=worker.present_us,v=d->blocked_ns;
            if(session_render(g)||scene->retain||scene->overflow)goto failed;
            overlay(g);
            if(present(d)||!d->dma)goto failed;
            int64_t stall=d->blocked_ns-v;
            us[b]=(ns()-t-stall)/1000;
            work[b]+=us[b];wait[b]+=stall;blit[b]+=worker.present_us-u;
            if(validate&&verify_page(d,2*i+j))goto failed;
        }
        delta[i]=us[1]-us[0];wins+=delta[i]<0;
    }
    scene->bits|=WIDE_PAIR;worker.disabled=prior;
    if(wait_present(d)||d->failed)goto failed;
    qsort(delta,turns,sizeof(int),cmp);
    for(int i=0;i<2;i++)log_line("paired=%s turns=%d work_us=%ld blit_us=%ld wait_us=%ld\n",
        i?"combined":"ordinary",turns,(long)(work[i]/turns),(long)(blit[i]/turns),(long)(wait[i]/1000/turns));
    log_line("paired gain_us=%ld median_delta=%d Q1=%d Q3=%d wins=%d/%d checked=%d\n",
        (long)((work[0]-work[1])/turns),delta[turns/2],delta[turns/4],delta[3*turns/4],wins,turns,validate);
    memset(g->peers,0,sizeof g->peers);g->peer_slots=0;free(delta);return 0;
failed:
    free(delta);return -1;
}
#endif
#ifdef WALK_TRACE
#include "../../tests/trace_walk.h"
#endif
static int cycle(Display *d,Game *g,int map,int frames,int live,FILE *reference){
    if(new_run(g,map,1,2674))return -1;
    g->range=22;benchmark_mobs(g);g->peer_slots=0;
    int busy=getenv("MCL_BUSY")!=NULL,peers=busy?24:0;
    int landscape=getenv("MCL_TERRAIN")!=NULL;
    int walk=getenv("MCL_TRAVERSE")!=NULL;
    unsigned kept0=worker.kept,packed0=worker.packed;
    for(int i=0;i<20;i++){tick(g,none);move_player(g,none,3277);}
    char name[64];
    snprintf(name,sizeof name,"%.40s",map_names[map]);
    log_line("MAP %s seed=%u range=%d fb=400x240 format=RGB565 ticks=%s ",
        name,g->seed,g->range,live?"wall20":"fixed20");
    if(list_mobs(g)){log_line("MISSING SPECIES\n");return -1;}
    if(session_prepare(g))return -1;
    log_line("static_quads=%d within_range=%d cached_quads=%d batches=%d\n",scene->static_quads,scene->in_range,scene->nfaces,scene->nbatch);
    int base=g->player.yaw;
    int fixed_eye=getenv("MCL_STILL")!=NULL;
    int verify=getenv("MCL_VALIDATE")!=NULL;
    Vec start=g->player.at;
    log_line("camera=%s\n",walk?"traverse":fixed_eye?"fixed":"sweep");
    /* Reserve the fourth warm-up flip for the timing anchor. The reset
     * microbenchmark and /proc snapshot may take several refreshes. */
    for(int i=0;i<3;i++)if(step(g)||present(d))return -1;
    if(wait_present(d))return -1;
    log_line("initial submitted=%d spans=%d hidden=%d active_KiB=%ld flip=%d\n",g->stats.faces,
        g->stats.spans,g->stats.hidden,memory(),d->flip);
    int fastest=10000000,total=0;
    for(int j=0;j<6;j++){
        int64_t t=ns();
        if(session_command(CMD_TEST))return -1;
        int sample=(ns()-t)/8000;
        if(sample<fastest)fastest=sample;
        total+=sample;
    }
    log_line("reset_avg_us=%d reset_best_us=%d row_resets=%d count=48\n",total/6,fastest,g->stats.clears);
    if(getenv("MCL_REPORT"))session_report(getenv("MCL_REPORT"));
#ifdef COMPARE_DMA
    if(step(g)||present(d)||wait_present(d))return -1;
    return twin(d,g,frames,base,peers,verify);
#endif
    int *samples=calloc(frames*3,sizeof(int));if(!samples)return -1;
    int *visible=samples+frames,*render=samples+frames*2;
    Meter control={.fd=-1},engine={.fd=-1};
    int measure_cpu=!!getenv("MCL_CPU");
    if((measure_cpu&&(meter_open(&control,0)||meter_open(&engine,worker.pid)))||
       step(g)||present(d)||wait_present(d)){
        if(control.fd>=0)close(control.fd);
        if(engine.fd>=0)close(engine.fd);
        free(samples);return -1;
    }
    /* d->w.when now identifies a completed, untimed warm-up page.
     * All N intervals below run from this page to the Nth test flip. */
    unsigned done0=worker.rebuilds,updates=0,most=0,backlog=0;
    unsigned old_refresh=worker.patched,old_full=worker.full;
    int64_t hzf=0,hzb=0;
    int64_t faces=0,hidden=0,spans=0,actors=0,setup=0,work=0,worker_ns=0;
    int64_t show0=worker.present_us,blocked0=d->blocked_ns;
    int64_t dq=d->dma_queue_ns,dw=d->dma_wait_ns;int jobs=d->jobs,paired=d->paired;
    int flip0=d->flips,skipped0=d->skipped,overflow0=worker.overflow;
    g->ai_ns=0;g->ai_ticks=0;
    /* Exclude reusable warm-up frames from the rotating comparison. */
    if(!fixed_eye)worker.last.rev=0;
    unsigned reused=worker.reused;int sparse=d->sparse;
#ifdef MOTION_LAB
    motion_begin(g);
#endif
    if(measure_cpu){meter_begin(&control);meter_begin(&engine);}
    int64_t last=d->w.when,first=last,begin=ns(),next=begin+50000000;
    int result=-1,max_spans=0,live_count=0,peak_faces=0;
    int64_t last_poll=begin;
    int64_t streamed=0;int64_t pack0=worker.mesh_us;
    for(int i=0;i<frames;i++){
        int64_t t=ns();
        g->player.yaw=fixed_eye?base:(base+i*4096/frames)&4095;
        if(live){
            last_poll=t;
            while(t>=next){tick(g,none);move_player(g,none,3277);next+=50000000;}
        }else if(i)tick(g,none);
        if(walk){
            /* Diary of yaw, vertical motion, single and multi-axis patch
             * transitions. Identical for independent renderer binaries. */
            int angle=i*4096/frames;
            g->player.at=(Vec){start.x+7*sinq(2*angle),start.y+UNIT(3)+2*sinq(angle),
                               start.z+10*sinq(angle)};
        }
        if(busy)updates+=busy_load(g,peers,i,12);
        unsigned count=worker.rebuilds;
#ifdef WALK_TRACE
        int64_t r0=worker.render_us,m0=worker.mesh_us,f0=d->blocked_ns;
        unsigned s0=worker.sorted,c0=worker.cold,k0=worker.kept,b0=worker.full;
#endif
        int64_t a=ns();draw_actors(g);int64_t b=ns();
        if(landscape)memset(scene->actor_row,0,sizeof scene->actor_row);
        setup+=b-a;
        if(session_render(g))goto out;
#ifdef MOTION_LAB
        motion_resolve();
#endif
        int64_t finish=ns();worker_ns+=finish-b;
        if(worker.rebuilds-count>most)most=worker.rebuilds-count;
        if(g->world->pending_count>backlog)backlog=g->world->pending_count;
        render[i]=(finish-b)/1000;
        if(!landscape)overlay(g);
#ifdef WALK_TRACE
        int64_t finish_hud=ns();
#endif
        if(reference){
            narrow_all();
            if(fwrite(view,sizeof scene->surface,1,reference)!=1)goto out;
        }
        if(present(d))goto out;
        if(verify&&verify_page(d,i))goto out;
#ifdef KEEP_MOMENTS
        /* Diagnostic only. The entire 800x480 scanout has already matched.
         * Never sample the display inside a timed replay. */
        if(verify&&(i==8||i==74||i==161||i==243)){
            const char *dir=getenv("MCL_MOMENTS");
            if(dir){
                char namebuf[512];
                if(snprintf(namebuf,sizeof namebuf,"%s/page-%03d.xrgb",dir,i)>=(int)sizeof namebuf||
                   capture(d,namebuf))goto out;
                log_line("readback_frame=%d page=%d actors=%d peers=%d\n",i,d->w.front,g->drawn,peers);
            }
        }
#endif
        int64_t end=ns();
        samples[i]=(end-t)/1000;
#ifdef WALK_TRACE
        trace_rows[i]=(TraceRow){
            (a-t)/1000,(b-a)/1000,worker.mesh_us-m0,worker.render_us-r0,
            (finish_hud-finish)/1000,(end-finish_hud)/1000,samples[i],(d->blocked_ns-f0)/1000,
            (finish-b)/1000-(worker.mesh_us-m0)-(worker.render_us-r0),worker.full-b0,
            worker.cold-c0,worker.rebuilds-count,worker.sorted-s0,worker.kept-k0,scene->nfaces,
            g->stats.faces,g->stats.spans,g->stats.hidden,g->stats.hiz_face
        };
#endif
        if(d->flip==2&&d->w.when!=last){
            visible[live_count++]=(int)(d->w.when-last);last=d->w.when;
        }
        work+=end-t;
        streamed+=scene->nfaces;
        if(scene->nfaces>peak_faces)peak_faces=scene->nfaces;
        hzf+=g->stats.hiz_face;hzb+=g->stats.hiz_batch;
        faces+=g->stats.faces;spans+=g->stats.spans;hidden+=g->stats.hidden;actors+=g->drawn;
        if(g->actor_spans>max_spans)max_spans=g->actor_spans;
    }
    if(wait_present(d))goto out;
    int64_t end=ns();
    if(measure_cpu){
        meter_end(&engine);meter_end(&control);
        if(control.first<0||engine.first<0||control.last<control.first||engine.last<engine.first)goto out;
        log_line("timing frames=%d wall_ns=%lld user_hz=%ld\n",frames,(long long)(end-begin),
            sysconf(_SC_CLK_TCK));
        meter_print("controller",&control);meter_print("renderer",&engine);
    }
    if(d->flip==2&&d->w.when!=last&&live_count<frames)visible[live_count++]=(int)(d->w.when-last);
    if(verify)log_line("readback validated_pages=%d bad_pixels=0 checked_pixels=%d\n",frames,frames*384000);
    log_line("samples=%d %s ",frames,verify?"validation-only":reference?"reference-only":"loop");
    summary(samples,frames,work);log_line("incl_final_wait_us=%ld\n",(long)((end-begin)/1000/frames));
    if(live_count){
        log_line("anchor=last_warmup first_interval_us=%d last_interval_us=%d total_display_us=%lld loop_with_wait_us=%lld\n",
            visible[0],visible[live_count-1],(long long)(d->w.when-first),(long long)((end-begin)/1000));
#ifdef DISPLAY_TRACE
        /* Both clocks have stopped and the final page is latched.
         * Retain the order for A/B pairs before summary sorts in place. */
        for(int j=0;j<live_count;j++)log_line("interval %d %d\n",j,visible[j]);
#endif
        log_line("display samples=%d ",live_count);
        summary(visible,live_count,(d->w.when-first)*1000);
        log_line("flips=%d seq_gaps=%d\n",d->flips-flip0,d->skipped-skipped0);
    }
    log_line("core ");summary(render,frames,worker_ns);
    log_line("ai_us/tick=%ld ai_ticks=%d actor_setup_us=%ld blit_us=%ld wait_us=%ld\n",
        g->ai_ticks?(long)(g->ai_ns/1000/g->ai_ticks):0L,g->ai_ticks,
        (long)(setup/frames/1000),(long)((worker.present_us-show0)/frames),
        (long)((d->blocked_ns-blocked0)/1000/frames));
    log_line("retained=%u/%d patched=%d\n",worker.reused-reused,frames,d->sparse-sparse);
    if(walk)log_line("crossing kept=%u selections=%u packed=%u arena=%d\n",
        worker.kept-kept0,worker.full-old_full,worker.packed-packed0,worker.used);
    log_line("dma=%d band=%d jobs=%d combined=%d queue_us=%ld fence_us=%ld\n",d->dma,d->band,d->jobs-jobs,d->paired-paired,
        (long)((d->dma_queue_ns-dq)/frames/1000),(long)((d->dma_wait_ns-dw)/frames/1000));
    log_line("active_mean=%ld peak=%d select_us=%ld ",(long)(streamed/frames),peak_faces,(long)((worker.mesh_us-pack0)/frames));
    log_line("hiz_batch=%ld hiz_quads=%ld ",(long)(hzb/frames),(long)(hzf/frames));
    log_line("submitted=%ld hidden=%ld spans=%ld drawn_x100=%ld peak_actor_spans=%d overflow=%d flip_errors=%d ",
        (long)(faces/frames),(long)(hidden/frames),(long)(spans/frames),(long)(actors*100/frames),
        max_spans,worker.overflow-overflow0,d->failed);
    result=list_mobs(g);log_line("\n");
    if(live){
        /* The time of the last simulation poll, not the last page flip,
         * determines how many complete 50 ms periods were due. */
        int64_t elapsed=last_poll-begin;
        int due=(int)(elapsed/50000000);
        log_line("simulation elapsed_ns=%lld ticks=%d expected=%d phase_ns=%ld\n",
            (long long)elapsed,g->ai_ticks,due,(long)(elapsed%50000000));
        if(g->ai_ticks!=due||last_poll>=next||last_poll<next-50000000)result=-1;
    }
#ifdef WALK_TRACE
    trace_flush(frames);
#endif
#ifdef MOTION_LAB
    if(motion_end(d,g))result=-1;
#endif
    if(busy){
        int drains=0;
        while(g->world->pending_count&&drains++<96){
            unsigned prev=worker.rebuilds;
            if(session_render(g)||worker.rebuilds-prev>1){result=-1;break;}
        }
        narrow_all();
        uint32_t actual=crc32_data(view,sizeof scene->surface);
        if(!drains){
            if(session_render(g))result=-1;
            narrow_all();
            actual=crc32_data(view,sizeof scene->surface);
        }
        invalidate_all(g->world);g->dirty=1;
        if(session_render(g))result=-1;
        narrow_all();
        uint32_t after=crc32_data(view,sizeof scene->surface);
        log_line("stress peers=%d edits=%u peak_rebuilds=%u peak_pending=%u drains=%d pending=%u mesh_refreshes=%u full_selections=%u rebuilt=%u prior=%08x fresh=%08x\n",
            peers,updates,most,backlog,drains,g->world->pending_count,worker.patched-old_refresh,
            worker.full-old_full,worker.rebuilds-done0,actual,after);
        if(!updates||most!=1||g->world->pending_count||actual!=after)result=-1;
        memset(g->peers,0,sizeof g->peers);g->peer_slots=0;
    }
    if(worker.overflow-overflow0||max_spans>=MAX_ACTOR-1||d->failed)result=-1;
out:if(control.fd>=0)close(control.fd);
    if(engine.fd>=0)close(engine.fd);
    free(samples);return result;
}
int replay(int bits,int n,int selection,int live,const char *output){
    if(n<2||n>3600||selection< -1||selection>1)return -1;
    int status=-1;Display disp;
    static Game g;static Level level;
    setup(&g,&level);
    const char *lens=getenv("MCL_BENCH_LENS");
    if(lens){
        g.fov=limit(atoi(lens),0,LENS_COUNT-1);
        log_line("lens=%d focal=%d\n",lens_degrees(&g),lens_pixels(&g));
    }
    const char *log=getenv("MCL_LOG");
    if(log){
        int fd=open(log,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC|O_NOFOLLOW,0600);
        if(fd>=0)report=fdopen(fd,"w");
    }
    FILE *refs=NULL;
    const char *path=getenv("MCL_FRAMES");
    if(path){
        int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC|O_NOFOLLOW,0600);
        if(fd<0)goto done;
        refs=fdopen(fd,"wb");if(!refs){close(fd);goto done;}
    }
    log_line("before_KiB=%ld\n",memory());
    if(open_display(&disp,bits,!!getenv("MCL_DIAGNOSTIC")))goto done;
    struct sched_param p={0};
    int policy=sched_getscheduler(worker.pid);sched_getparam(worker.pid,&p);
    log_line("renderer policy=%d priority=%d nice=%d mode=%d\n",policy,p.sched_priority,
        getpriority(PRIO_PROCESS,worker.pid),disp.flip);
    for(int i=0;i<2;i++)if(selection<0||i==selection){
        if(cycle(&disp,&g,i,n,live,refs))goto closed;
    }
    if(output){
        /* Screenshot the same starting vista after measurement. */
        int map=selection<0?1:selection;
        if(new_run(&g,map,1,2674))goto closed;
        g.range=22;benchmark_mobs(&g);
        for(int i=0;i<20;i++){tick(&g,none);move_player(&g,none,3277);}
        if(step(&g)||present(&disp)||capture(&disp,output))goto closed;
        log_line("capture=%s source_crc32=%08x\n",output,crc32_data(view,sizeof scene->surface));
    }
    status=0;
closed:
    free_world(&level);close_display(&disp);
    log_line("after_KiB=%ld replay_status=%d\n",memory(),status);
done:
    if(refs)fclose(refs);
    if(report){fclose(report);report=NULL;}
    return status;
}
