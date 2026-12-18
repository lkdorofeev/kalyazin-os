/* Each interactive suite owns at most one session. Only the foreground
 * app opens input devices. Parked apps have closed them and are waiting
 * on a private Unix socket. Their unsaved work stays in their own RAM. */
#include "shell.h"
#include "workspace.h"
#include <stdio.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>

typedef struct {
    pid_t pid;
    int fd,selected;
    const char *path;
    unsigned order;
} Task;
enum { DOCUMENT_SUITES=3 };
static const char *const games[]={"supertux","racer","kart"};
enum { MINE_SLOT=DOCUMENT_SUITES+NITEMS(games), ARCADE_SLOT, VIDEO_SLOT, STORY_SLOT, DISCORD_SLOT, TERMINAL_SLOT, SLOT_TOTAL };
static Task apps[SLOT_TOTAL];
static unsigned sequence;
static int chosen,quick;
static const char *const suites[]={"SmartDesk","Internet","Telegram","Platform game","Downhill racing","Kart racing","Block world","Arcade","Local video","Storybook","Discord","Terminal"};
_Static_assert(NITEMS(apps)==NITEMS(suites),"one slot per managed program");
enum {DESKTOP_TASKS=NITEMS(apps)};
static int suite(const char *path){
    if(!strcmp(path,"/usr/bin/smartdesk"))return 0;
    if(!strcmp(path,"/usr/bin/smart-net"))return 1;
    if(!strcmp(path,"/usr/bin/smart-courier"))return 2;
    if(!strcmp(path,"/usr/bin/sb-supertux"))return 3;
    if(!strcmp(path,"/usr/bin/sb-tuxracer"))return 4;
    if(!strcmp(path,"/usr/bin/sb-tuxkart"))return 5;
    if(!strcmp(path,"/usr/bin/mineclonia"))return MINE_SLOT;
    if(!strcmp(path,"/usr/bin/smart-arcade"))return ARCADE_SLOT;
    if(!strcmp(path,"/usr/bin/smart-play"))return VIDEO_SLOT;
    if(!strcmp(path,"/usr/bin/smart-ml")||!strcmp(path,"/usr/bin/smart-ml-plus"))return STORY_SLOT;
    if(!strcmp(path,"/usr/bin/sb-terminal"))return TERMINAL_SLOT;
    if(!strcmp(path,"/usr/bin/smart-discord"))return DISCORD_SLOT;
    return -1;
}
static int export_fd(const char *name,int fd){
    char number[32];
    snprintf(number,sizeof number,"%d",fd);
    return setenv(name,number,1);
}
void tasks_init(void){
    /* Do not inherit any old channel, including from a crashed parent. */
    unsetenv(WORKSPACE_CHANNEL);unsetenv(WORKSPACE_CLIP);
    if(!ui.preview&&!ui.diagnostic)panel_share(&ui.display);
    char tmp[PATH_MAX];
    if(pathjoin(tmp,sizeof tmp,ui.runtime,".text-XXXXXX"))return;
    int fd=mkstemp(tmp);
    if(fd<0)return;
    if(unlink(tmp)||fd<3||fcntl(fd,F_SETFD,FD_CLOEXEC)||export_fd(WORKSPACE_CLIP,fd))
        close(fd);
}
static int task_order(int row){
    for(int i=0;i<DESKTOP_TASKS;i++){
        if(!apps[i].pid)continue;
        int pos=0;
        for(int j=0;j<DESKTOP_TASKS;j++)
            if(apps[j].pid&&apps[j].order>apps[i].order)pos++;
        if(row==pos)return i;
    }
    return -1;
}
int task_index_at(int row){
    int i=task_order(row);
    return i<0?-1:apps[i].selected-1;
}
int task_count(void){
    int n=0;
    for(int i=0;i<DESKTOP_TASKS;i++)if(apps[i].pid)n++;
    return n;
}
int task_current(int index){
    for(int i=0;i<DESKTOP_TASKS;i++)
        if(apps[i].pid&&apps[i].selected==index+1)return 1;
    return 0;
}
void task_request(int index,int close){
    for(int i=0;i<DESKTOP_TASKS;i++){
        if(!apps[i].pid||apps[i].selected!=index+1)continue;
        /* Route a quit only to an existing parked session. Taking the normal
         * foreground path lets the editor display Save / Cancel safely. */
        ui.resume=close?RESUME_QUIT:RESUME_SHOW;
        ui.program=apps[i].selected;return;
    }
}
/* A private process can be parked on the workspace socket. Built-in
 * windows have a model but no process. The switcher includes both, while
 * shutdown and the shell task strip still count only actual child jobs. */
typedef struct { int window,slot; unsigned stamp; } Card;
enum { CARD_LIMIT=DESKTOP_TASKS+WALL };
static unsigned hidden_at[WALL+1];
static Card cards[CARD_LIMIT];
static int displayed;
void tasks_hidden(int app){
    if((unsigned)app<=WALL)hidden_at[app]=++sequence;
}
int switch_count(void){
    int count=task_count();
    if(glass_mode)for(int app=FILES;app<=WALL;app++)count+=glass_is_hidden(app);
    return count;
}
static void fill_cards(void){
    displayed=0;
    for(int i=0;i<DESKTOP_TASKS;i++)if(apps[i].pid)
        cards[displayed++]=(Card){0,i,apps[i].order};
    if(glass_mode)for(int app=FILES;app<=WALL;app++)if(glass_is_hidden(app))
        cards[displayed++]=(Card){app,-1,hidden_at[app]};
    for(int j=1;j<displayed;j++){
        Card current=cards[j];
        int i=j;
        while(i&&cards[i-1].stamp<current.stamp){cards[i]=cards[i-1];--i;}
        cards[i]=current;
    }
}
static void hide_tasks(void){
    ui.tasks=ui.hover=ui.focus=ui.down=ui.keyboard=quick=chosen=0;
    ui.nhit=displayed=0;ui.toast[0]=0;redraw();
}
void tasks_choose(int row){
    int app=0,i=-1;
    if(!ui.tasks)i=task_order(row);
    else if((unsigned)row<(unsigned)displayed){i=cards[row].slot;app=cards[row].window;}
    hide_tasks();
    if(app&&glass_is_hidden(app))glass_restore_window(app);
    else if(i>=0&&apps[i].pid){ui.resume=1;ui.program=apps[i].selected;}
}
void tasks_open(int automatic){
    if(ui.tasks){hide_tasks();return;}
    fill_cards();
    if(!displayed){notify("No applications are minimized");return;}
    ui.hover=ui.focus=ui.down=ui.nhit=0;
    ui.toast[0]=0;ui.tasks=1;ui.keyboard=1;chosen=0;quick=automatic;
    if(automatic&&(ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT]))chosen=displayed-1;
    redraw();
}
/* Hover, Alt release and Alt+F4 must refer to the very same task. */
void tasks_pointer(int id){
    if(!ui.tasks||id<TASK_ROW||id>=TASK_ROW+displayed)return;
    int row=id-TASK_ROW;
    if(row==chosen)return;
    mark(TASK_ROW+chosen);
    chosen=row;
    mark(id);
}
int tasks_key(unsigned code,int value){
    if(!ui.tasks)return 0;
    if(!value){
        if(quick&&(code==KEY_LEFTALT||code==KEY_RIGHTALT))tasks_choose(chosen);
        return 1;
    }
    int n=displayed;
    if(!n||code==KEY_ESC||code==KEY_F11){hide_tasks();return 1;}
    if(value==1&&code==KEY_F4&&(ui.seat.down[KEY_LEFTALT]||ui.seat.down[KEY_RIGHTALT])&&
       chosen>=0&&chosen<n){
        Card picked=cards[chosen];
        hide_tasks();
        if(picked.slot>=0)task_request(apps[picked.slot].selected-1,1);
        else glass_quit_hidden(picked.window);
        return 1;
    }
    if(code==KEY_UP||code==KEY_DOWN||code==KEY_TAB||code==KEY_LEFT||code==KEY_RIGHT){
        int rev=code==KEY_UP||code==KEY_LEFT||(code==KEY_TAB&&(ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT]));
        chosen=(chosen+(rev?n-1:1))%n;ui.keyboard=1;redraw();
    }else if(value==1&&(code==KEY_KPENTER||code==KEY_ENTER||code==KEY_SPACE))tasks_choose(chosen);
    else if(value==1&&(code==KEY_HOME||code==KEY_END)){chosen=code==KEY_HOME?0:n-1;ui.keyboard=1;redraw();}
    else if(value==1&&code>=KEY_1&&code<=KEY_9&&code<KEY_1+(unsigned)n)tasks_choose((int)code-KEY_1);
    else if(value==1&&code==KEY_0&&n>=10)tasks_choose(9);
    return 1;
}
static void switch_draw(void){
    int n=displayed,step=bound((HEIGHT-92)/n,22,53);
    int w=344,h=39+step*n,x=(WIDTH-w)/2,y=(HEIGHT-h)/2;
    shadow(x,y,w,h,8,4);
    roundbox(x,y,w,h,7,RGB(0x374955));
    glass_ramp(x+1,y+1,w-2,h-2,6,WHITE,RGB(0xb7c4cd));
    glass_ramp(x+2,y+2,w-4,25,5,RGB(0xf6f9fc),RGB(0xa8bac9));
    fill(x+2,y+24,w-4,4,RGB(0xa8bac9));
    fill(x+1,y+28,w-2,1,RGB(0x738593));
    roundbox(x+5,y+32,w-10,step*n+3,4,RGB(0x909fae));
    roundbox(x+6,y+33,w-12,step*n+1,3,RGB(0xf7fafc));
    label(x+12,y+15,SB,RGB(0x20313f),"Minimized windows");
    right(x+w-13,y+15,UI12,RGB(0x3e5363),"Alt + Tab");
    for(int j=0;j<n;j++){
        const Card *c=cards+j;
        int id=TASK_ROW+j,ty=y+33+j*step,mid=ty+step/2;
        int hot=chosen==j;
        int app=c->window,idx=app?-1:apps[c->slot].selected-1;
        const char *name=app?glass_window_name(app):catalog_title(idx);
        int art=app?glass_window_icon(app):glass_program_icon(idx);
        add(id,(Rect){x+7,ty,w-14,step});
        if(hot){
            roundbox(x+7,ty+1,w-14,step-1,4,RGB(0x215778));
            glass_ramp(x+8,ty+2,w-16,step-3,3,RGB(0x5896bc),RGB(0x20557a));
            fill(x+12,ty+2,w-24,1,RGB(0x93c5dc));
        }else if(j)fill(x+9,ty,w-18,1,RGB(0xdfe6ec));
        glass_art(art,x+33,mid,step-9);
        const char *sub=app?(app==SETTINGS?glass_preferences_title():""):
            c->slot==2?"Personal inbox":suites[c->slot];
        int detail=step>=45&&*sub&&strcmp(sub,name);
        elide(x+64,mid-(detail?8:0),SB,hot?WHITE:RGB(0x142939),w-112,name);
        if(detail)elide(x+64,mid+9,UI12,hot?RGB(0xd1ebfb):RGB(0x526573),w-112,sub);
        if(j<10){
            char key[2]={(char)('0'+(j+1)%10),0};
            roundbox(x+w-39,mid-10,23,21,4,hot?RGB(0x245673):RGB(0xb4c1ca));
            glass_ramp(x+w-38,mid-9,21,19,3,WHITE,RGB(0xd4dfe6));
            center(x+w-28,mid,UI12,RGB(0x384e5e),key);
        }
    }
}
void tasks_draw(void){
    int n=displayed,step=n>7?bound((HEIGHT-62)/n,22,40):56,w=346,h=46+n*step,x=(800-w)/2,y=(480-h)/2;
    if(!n)return;
    ui.nhit=0;
    add(TASK_DISMISS,(Rect){0,0,800,480});
    if(glass_mode){switch_draw();return;}
    shadow(x,y,w,h,10,3);roundbox(x,y,w,h,10,WHITE);
    label(x+16,y+20,BOLD,INK,"Open applications");
    right(x+w-16,y+20,SM,SLATE,"Alt + Tab");
    fill(x+10,y+37,w-20,1,FAINT);
    for(int j=0;j<n;j++){
        int i=cards[j].slot;
        if(i<0)continue;
        int idx=apps[i].selected-1,ty=y+42+j*step;
        int hot=chosen==j;
        add(TASK_ROW+j,(Rect){x+6,ty,w-12,step-2});
        if(hot)roundbox(x+6,ty,w-12,step-2,7,POND);
        if(step==56)catalog_glyph(x+38,ty+27,idx);
        else glass_art(glass_program_icon(idx),x+38,ty+21,31);
        label(x+74,ty+(step==56?17:21),BOLD,INK,catalog_title(idx));
        if(step==56)label(x+74,ty+37,SM,SLATE,i==2?ui_copy("Personal inbox"):suites[i]);
        if(j<10){
            char key[2]={(char)('0'+(j+1)%10),0};
            right(x+w-24,ty+step/2,SB,hot?SEA:SLATE,key);
        }
    }
}
static void drop(Task *t){
    if(t->fd>=0)close(t->fd);
    *t=(Task){.fd=-1};
}
void tasks_sweep(void){
    for(int i=0;i<DESKTOP_TASKS;i++){
        Task *t=&apps[i];
        if(!t->pid)continue;
        int st;
        if(waitpid(t->pid,&st,WNOHANG)!=t->pid)continue;
        drop(t);hide_tasks();
        if(!WIFEXITED(st)||WEXITSTATUS(st))notify("An application closed in the background");
    }
}
void tasks_shutdown(void){
    for(int i=0;i<DESKTOP_TASKS;i++)if(apps[i].pid){
        /* Disconnection lets each parked process unwind on its own. */
        drop(&apps[i]);
    }
    workspace_detach();
}
static int tab_for(Task *t,const char *tab){
    int group=suite(t->path);
    if(group==TERMINAL_SLOT)return t->selected==CAT_TERMINAL+1&&!strcmp(tab,"terminal")?CAT_TERMINAL+1:0;
    if(group==DISCORD_SLOT)return t->selected==CAT_DISCORD+1&&!strcmp(tab,"discord")?CAT_DISCORD+1:0;
    if(group==STORY_SLOT)return !strcmp(tab,"story")?7:0;
    if(group==MINE_SLOT)return !strcmp(tab,"mineclonia")?PLAY_MINE:0;
    if(group==VIDEO_SLOT)return !strcmp(tab,"video")?PLAY_LOCAL:0;
    if(group==ARCADE_SLOT){
        for(int n=CAT_ARCADE+1;n<=CAT_SIGNAL+1;n++){
            const char *path,*opt,*title;
            if(program_info(n,&path,&opt,&title)||suite(path)!=ARCADE_SLOT)continue;
            if(!strcmp(tab,opt?opt:"menu"))return n;
        }
        return 0;
    }
    if(group>=DOCUMENT_SUITES&&group<MINE_SLOT){
        /* Standalone games have no launcher option. Accept only the
         * session name assigned to this exact executable and selection. */
        const char *path,*opt,*name;
        if(strcmp(tab,games[group-DOCUMENT_SUITES])||
           program_info(t->selected,&path,&opt,&name)||opt||strcmp(path,t->path))return 0;
        return t->selected;
    }
    for(int i=1;i<=catalog_size();i++){
        const char *path,*option,*title;
        if(program_info(i,&path,&option,&title)==0&&option&&!strcmp(option,tab)&&!strcmp(path,t->path))return i;
    }
    return 0;
}
static int give(Task *t,const char *option,const char *path){
    TaskRequest req={0};
    if(option){
        if(strlen(option)>=sizeof req.option)return -1;
        strcpy(req.option,option);
    }
    if(path&&*path){
        if(path[0]!='/'||strlen(path)>=sizeof req.path)return -1;
        strcpy(req.path,path);
    }
    ssize_t n;
    do n=send(t->fd,&req,sizeof req,MSG_NOSIGNAL);while(n<0&&errno==EINTR);
    return n==(ssize_t)sizeof req?0:-1;
}
static int follow(Task *t,volatile sig_atomic_t *quit){
    int st,term=0,broken=0;
    for(;;){
        if(*quit&&!term){kill(t->pid,SIGTERM);term=1;}
        int result=waitpid(t->pid,&st,WNOHANG);
        if(result==t->pid||(result<0&&errno!=EINTR)){
            drop(t);
            return result>0&&!broken&&WIFEXITED(st)&&!WEXITSTATUS(st)?0:-1;
        }
        /* The periodic child check also covers a worker that inherited
         * the descriptor before exec or a foreground process dying. */
        struct pollfd p={.fd=t->fd,.events=POLLIN};
        int rc=poll(&p,1,t->fd<0?20:500);
        if(rc<=0)continue;
        if((p.revents&POLLIN)&&!term){
            char tab[32];
            ssize_t n=recv(t->fd,tab,sizeof tab,MSG_DONTWAIT);
            if(n>1&&n<=(ssize_t)sizeof tab&&!tab[n-1]&&strlen(tab)==(size_t)n-1){
                int selection=tab_for(t,tab);
                if(selection){
                    t->selected=selection;
                    t->order=++sequence;
                    return 1;
                }
            }
            if(n<0&&(errno==EINTR||errno==EAGAIN))continue;
            if(n)broken=1;
        }
        close(t->fd);t->fd=-1;
    }
}
static void prepare_client(int fd){
    struct stat sb;
    int c=workspace_file(&sb);
    if(c>=0&&fcntl(c,F_SETFD,0)<0)_exit(126);
    if(export_fd(WORKSPACE_CHANNEL,fd)||fcntl(fd,F_SETFD,0))_exit(126);
}
int task_run(const char *path,const char *option,int selection,int diagnostic,volatile sig_atomic_t *quit){
    int i=diagnostic?-1:suite(path),status;
    Task *t=i<0?NULL:&apps[i];
    const char *arg=i==0&&ui.document[0]?ui.document:NULL;
    if(t&&t->pid){
        /* A parked Mineclonia owns its world regardless of which launcher
         * opened it. Never start a second controller over the same saves. */
        if(i==MINE_SLOT)selection=PLAY_MINE;
        if(i==ARCADE_SLOT&&!option)option="menu";
        if(ui.resume==RESUME_QUIT&&t->selected!=selection)return -1;
        if(give(t,ui.resume==RESUME_QUIT?"--quit":ui.resume?NULL:option,ui.resume?NULL:arg))return -1;
        return follow(t,quit);
    }
    if(ui.resume)return -1;
    int pair[2]={-1,-1};
    if(t&&socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair))return -1;
    pid_t child=fork();
    if(!child){
        const char *name=strrchr(path,'/')+1;
        if(t){close(pair[0]);prepare_client(pair[1]);}
        if(i==0)panel_offer();
        if(diagnostic)execl(path,name,"--live-bench","240",(char*)NULL);
        else if(selection==PLAY_LOCAL)execl(path,name,"--file",ui.movie,(char*)NULL);
        else if(option)execl(path,name,option,arg,(char*)NULL);
        else execl(path,name,(char*)NULL);
        _exit(127);
    }
    if(t){
        close(pair[1]);
        if(child<0){close(pair[0]);return -1;}
        *t=(Task){.pid=child,.fd=pair[0],.selected=selection,.path=path};
        return follow(t,quit);
    }
    if(child<0)return -1;
    while(waitpid(child,&status,0)<0){
        if(errno!=EINTR)return -1;
        if(*quit)kill(child,SIGTERM);
    }
    return WIFEXITED(status)&&!WEXITSTATUS(status)?0:-1;
}


/* Synthetic clients exercise the same IPC and clipboard used on the LCD.
 * Never launch an app or load a profile during the shell self-test. */
static void test_client(int group,int fd){
    prepare_client(fd);
    if(!workspace_init())_exit(11);
    char tab[32],file[PATH_MAX],text[64];
    const char *current=group==0?"write":group==1?"web":"--open";
    if(!group&&workspace_copy("Draft title",11))_exit(12);
    if(group&&(workspace_paste(text,sizeof text)!=11||strcmp(text,"Draft title")))_exit(13);
    if(workspace_pause(current,tab,sizeof tab,file,sizeof file))_exit(14);
    if(group){
        if((group==1?strcmp(tab,"--quit"):*tab)||*file)_exit(15);
    }else{
        if(strcmp(tab,"files")||strcmp(file,"/tmp/guest/Quarterly report.ods"))_exit(16);
        if(workspace_copy("Done",4))_exit(17);
        if(workspace_pause("files",tab,sizeof tab,file,sizeof file)||
           strcmp(tab,"--internal")||*file)_exit(19);
        if(workspace_pause("sheet",tab,sizeof tab,file,sizeof file)||*tab||*file)_exit(18);
    }
    _exit(0);
}
int game_tasks_check(void){
    if(!ui.preview||!glass_mode||task_count())return -1;
    volatile sig_atomic_t quit=0;
    static const struct {int selection;const char *tag;} cases[]={
        {CAT_TUX+1,"supertux"},{CAT_RACER+1,"racer"},{CAT_KART+1,"kart"},{PLAY_MINE,"mineclonia"},
        {CAT_ARCADE+1,"menu"},{CAT_RIVET+1,"drive"},{CAT_SIGNAL+1,"rush"},
        {PLAY_LOCAL,"video"},{7,"story"},{CAT_DISCORD+1,"discord"},{CAT_TERMINAL+1,"terminal"}
    };
    for(int k=0;k<NITEMS(cases);k++){
        const char *path,*opt,*name,*tag=cases[k].tag;
        int selection=cases[k].selection,pair[2];
        if(selection==PLAY_MINE)path="/usr/bin/mineclonia";
        else if(selection==PLAY_LOCAL)path="/usr/bin/smart-play";
        else if(program_info(selection,&path,&opt,&name))return -1;
        int i=suite(path);
        if(i<DOCUMENT_SUITES||i>=DESKTOP_TASKS||
           socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair))return -1;
        pid_t child=fork();
        if(!child){
            close(pair[0]);prepare_client(pair[1]);
            char result[32];
            if(!workspace_init()||workspace_pause(tag,result,sizeof result,NULL,0)||*result)_exit(31);
            if(workspace_pause(tag,result,sizeof result,NULL,0)||strcmp(result,"--quit"))_exit(32);
            _exit(0);
        }
        close(pair[1]);if(child<0){close(pair[0]);return -1;}
        Task *t=apps+i;
        *t=(Task){.pid=child,.fd=pair[0],.selected=selection,.path=path};
        if(tab_for(t,"not-this-game")||follow(t,&quit)!=1||!task_current(selection-1))return -1;
        tasks_open(1);tasks_key(KEY_LEFTALT,0);
        if(ui.program!=selection||ui.resume!=RESUME_SHOW||task_run(path,NULL,selection,0,&quit)!=1||t->pid!=child)return -1;
        ui.program=ui.resume=0;
        tasks_open(1);ui.seat.down[KEY_RIGHTALT]=1;tasks_key(KEY_F4,1);ui.seat.down[KEY_RIGHTALT]=0;
        if(ui.program!=selection||ui.resume!=RESUME_QUIT||task_run(path,NULL,selection,0,&quit)||task_count())return -1;
        ui.program=ui.resume=0;
    }
    printf("PASS %d fullscreen launch paths, Alt+Tab restore, same process, Alt+F4 close from switcher\n",NITEMS(cases));
    return 0;
}

int tasks_check(void){
    if(!ui.preview)return -1;
    volatile sig_atomic_t quit=0;
    static const int ids[DOCUMENT_SUITES]={3,10,13};
    if(!task_count()){
        for(int i=0;i<DOCUMENT_SUITES;i++){
            const char *path,*opt,*name;
            int fds[2];
            if(program_info(ids[i],&path,&opt,&name)||suite(path)!=i)return -1;
            if(socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,fds))return -1;
            pid_t c=fork();
            if(!c){
                close(fds[0]);
                for(int j=0;j<i;j++)close(apps[j].fd);
                test_client(i,fds[1]);
            }
            close(fds[1]);
            if(c<0)return -1;
            apps[i]=(Task){.pid=c,.fd=fds[0],.path=path};
            if(follow(&apps[i],&quit)!=1||apps[i].selected!=ids[i])return -1;
        }
        return task_count()!=3||task_order(0)!=2||!task_current(2);
    }
    if(give(apps,"files","/tmp/guest/Quarterly report.ods")||
        follow(apps,&quit)!=1||apps[0].selected!=5||task_order(0))return -1;
    const char *desk,*internal,*title;
    if(program_info(OPEN_INTERNAL,&desk,&internal,&title)||!internal||
       strcmp(desk,apps[0].path)||ui.document[0]||ui.resume||
       task_run(desk,internal,5,0,&quit)!=1||apps[0].selected!=4||task_order(0))return -1;
    char buf[12];
    if(workspace_paste(buf,4)!=-1||workspace_paste(buf,sizeof buf)!=4||strcmp(buf,"Done"))return -1;
    for(int i=0;i<DOCUMENT_SUITES;i++){
        if(i==1){
            task_request(9,1);
            if(ui.resume!=RESUME_QUIT||ui.program!=10)return -1;
            if(task_run(apps[i].path,NULL,ui.program,0,&quit))return -1;
            ui.resume=ui.program=0;
        }else if(give(apps+i,NULL,NULL)||follow(apps+i,&quit))return -1;
    }
    puts("WORKSPACE_OK clients=3 handovers=9 clipboard=shared document=open focus=restored internal=files");
    redraw();
    return task_count();
}
