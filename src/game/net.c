/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Direct Classic v7 multiplayer. No extension advertisement or remote
 * resource downloads. Protocol and block order match the supplied client.
 * Reflect Z so its -Z forward agrees with this renderer's +Z forward. */
#include "hud.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <signal.h>
enum { OFF, DIAL, HELLO, LEVEL, SPAWN, ONLINE, NET_MAX=12*1024*1024 };
static const uint16_t size_v7[16]={131,1,1,1028,7,0,8,74,10,7,5,4,2,66,65,2};
static const Kind classic[50]={
    AIR,STONE,GRASS,SOIL,COBBLE,PLANK,SAPLING,BEDROCK,WATER,WATER,LAVA,LAVA,SAND,GRAVEL,
    852,IRON_ORE,COAL_ORE,WOOD,LEAVES,2434,GLASS,
    3528,3522,3534,3518,3512,3510,3510,3516,3506,3526,3520,3524,3504,3514,3530,WOOL,
    DANDELION,POPPY,1605,1606,GOLD,795,STONE,2744,BRICK,TNT,BOOKS,TRIM,OBSIDIAN
};
static struct {
    int fd,state,field,used,queued,mapfd,bytes,progress;
    unsigned char rx[16384],tx[4096];
    int64_t deadline,next;
    int16_t peer[MAX_PEERS],slot[256];int dirty,lost;
    char host[40],port[6],ticket[65],message[4][65],server[65],why[80];
    int64_t until[4];
    char input[65];
} link7={.fd=-1,.mapfd=-1,.port="25565"};
static int read16(const uint8_t *p){return p[0]*256+p[1];}
static void write16(uint8_t *p,int i){p[0]=(unsigned)i>>8;p[1]=i;}
static void pack(uint8_t *p,const char *s){
    size_t n=strlen(s);if(n>64)n=64;memcpy(p,s,n);memset(p+n,32,64-n);
}
static void unpack(char *s,const uint8_t *p,int max){
    int n=0;
    for(int j=0;j<64&&n<max-1;j++){
        if(p[j]=='&'&&j<63){j++;continue;}
        if(p[j]>=32&&p[j]<127)s[n++]=p[j];
    }
    while(n&&s[n-1]==' ')n--;
    s[n]=0;
}
static void push_message(const char *text){
    for(int i=3;i;i--){
        memcpy(link7.message[i],link7.message[i-1],65);
        link7.until[i]=link7.until[i-1];
    }
    snprintf(link7.message[0],65,"%.64s",text);link7.until[0]=msec()+6400;
    event_dirty();
}
static int send7(const void *v,int size){
    if(size>(int)sizeof link7.tx-link7.queued){link7.lost=1;return -1;}
    memcpy(link7.tx+link7.queued,v,size);link7.queued+=size;return 0;
}
static int flush7(void){
    if(!link7.queued)return 0;
    ssize_t n=send(link7.fd,link7.tx,link7.queued,MSG_NOSIGNAL);
    if(n<0)return errno==EAGAIN||errno==EINTR?0:-1;
    if(!n)return -1;
    link7.queued-=n;memmove(link7.tx,link7.tx+n,link7.queued);
    memset(link7.tx+link7.queued,0,n);return 0;
}
int net_online(void){return link7.state>=SPAWN;}
int net_is_guest(void){return net_online();}
int net_server(void){return link7.state;}
int net_allowed(Kind k){
    for(int i=1;i<50;i++)if(classic[i]==k&&k!=BEDROCK&&k!=WATER&&k!=LAVA)return i;
    return 0;
}
void net_end(Game *g){
    if(link7.fd>=0)close(link7.fd);
    if(link7.mapfd>=0)close(link7.mapfd);
    if(net_online())g->world_ready=0;
    link7.fd=link7.mapfd=-1;link7.state=OFF;
    link7.queued=link7.used=link7.lost=link7.bytes=link7.progress=0;
    memset(link7.ticket,0,sizeof link7.ticket);memset(link7.tx,0,sizeof link7.tx);
    memset(link7.message,0,sizeof link7.message);memset(link7.until,0,sizeof link7.until);
    memset(link7.peer,-1,sizeof link7.peer);memset(link7.slot,-1,sizeof link7.slot);g->peer_slots=0;
    memset(g->peers,0,sizeof g->peers);
    event_dirty();
}
void net_cancel(Game *g){net_end(g);}
void net_setup(Game *g){
    net_end(g);link7.input[0]=link7.server[0]=link7.why[0]=0;link7.field=0;
}
void net_field(int i){if((unsigned)i<4)link7.field=i;}
static void failed(Game *g,const char *s){
    char why[80];snprintf(why,sizeof why,"%.77s",s);
    net_end(g);g->world_ready=0;g->pending=0;
    if(g->menu!=CONNECT)go_menu(g,CONNECT);
    snprintf(link7.why,sizeof link7.why,"%s",why);
}
int start_client(Game *g){
    if(link7.state||g->world_ready)return -1;
    int port=atoi(link7.port);
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(port)};
    if(port<=0||port>65535||inet_pton(AF_INET,link7.host,&a.sin_addr)!=1||!g->player_name[0]){
        failed(g,"Enter an IPv4 address, port and player name");return -1;
    }
    int fd=socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(fd<0){failed(g,"Socket unavailable");return -1;}
    link7.fd=fd;link7.state=DIAL;link7.why[0]=0;link7.deadline=msec()+12000;
    if(connect(fd,(struct sockaddr*)&a,sizeof a)&&errno!=EINPROGRESS){
        failed(g,"Could not reach server");return -1;
    }
    event_dirty();return 0;
}
void net_chat(Game *g,const char *msg){
    if(!net_online()||!*msg)return;
    uint8_t p[66]={13,255};pack(p+2,msg);send7(p,66);
}
void net_send_block(Game *g,int x,int y,int z,int k){
    if(!net_online())return;
    int id=k?net_allowed(k):net_allowed(selected(g)->kind);
    if(k&&!id)return;
    uint8_t p[9]={5};write16(p+1,x);write16(p+3,y);write16(p+5,g->world->l-1-z);
    p[7]=!!k;p[8]=id?id:1;send7(p,sizeof p);
}
static void update_pos(Game *g){
    const Player *e=&g->player;
    uint8_t p[10]={8,255}; /* Classic v7 self ID, no extension flags */
    write16(p+2,e->at.x>>11);
    write16(p+4,((e->at.y-EYE)>>11)+51);
    write16(p+6,(UNIT(g->world->l)-e->at.z)>>11);
    p[8]=e->yaw>>4;p[9]=(-e->pitch)>>4;send7(p,sizeof p);
}
static int exact(int fd,void *dst,int count){
    uint8_t *data=dst;
    while(count){
        ssize_t n=read(fd,data,count);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return -1;
        data+=n;count-=n;
    }
    return 0;
}
static int read_level(Game *g,int w,int h,int l){
    if(link7.mapfd<0||lseek(link7.mapfd,0,SEEK_SET)<0||allocate_world(g->world,w,h,l))return -1;
    int p[2];if(pipe2(p,O_CLOEXEC))return -1;
    pid_t pid=fork();
    if(pid==0){
        if(dup2(link7.mapfd,0)<0||dup2(p[1],1)<0)_exit(121);
        execl("/bin/gunzip","gunzip","-c",(char*)NULL);_exit(122);
    }
    close(p[1]);close(link7.mapfd);link7.mapfd=-1;
    int status=-1;
    if(pid<0){close(p[0]);return -1;}
    int count=w*h*l;
    uint8_t buf[4096];
    if(exact(p[0],buf,4)||read16(buf)!=count>>16||read16(buf+2)!=(count&65535))goto done;
    int step=(4096/w)*w;
    for(int n=0;n<count;){
        int part=count-n<step?count-n:step;
        if(exact(p[0],buf,part))goto done;
        for(int b=0;b<part;b+=w){
            int i=(n+b)/w;
            Kind *dst=g->world->blocks+(i/l*l+(l-1-i%l))*w;
            for(int x=0;x<w;x++){unsigned k=buf[b+x];dst[x]=k<50?classic[k]:STONE;}
        }
        n+=part;
    }
    if(read(p[0],buf,1)!=0)goto done;
    status=0;
done:
    close(p[0]);
    if(status)kill(pid,SIGKILL);
    int st;
    while(waitpid(pid,&st,0)<0)if(errno!=EINTR)return -1;
    if(status||!WIFEXITED(st)||WEXITSTATUS(st))return -1;
    g->world_id=MAP_FLAT;g->region=0;g->world_ready=0;
    g->clock=7000;g->day_mode=1;g->light=15;g->underwater=0;
    g->save_ok=0;g->dirty=1;g->player=(Player){.hp=20,.air=300,.hunger=20};
    memset(g->mobs,0,sizeof g->mobs);memset(g->drops,0,sizeof g->drops);
    start_inventory(g,1);g->bag[8]=(Stack){WOOL,1,.wear=0};
    g->attack=g->using_item=g->teleport=0;
    link7.state=SPAWN;link7.next=0;link7.deadline=msec()+10000;
    return 0;
}
static int peer(Game *g,int id,int create){
    if((unsigned)id>=255)return -1;
    int i=link7.slot[id];
    if(i>=0||!create)return i;
    for(i=0;i<MAX_PEERS&&link7.peer[i]>=0;i++){}
    if(i==MAX_PEERS)return -1;
    if(i>=g->peer_slots)g->peer_slots=i+1;
    link7.slot[id]=i;link7.peer[i]=id;return i;
}
static int position(Game *g,int opcode,int id,const uint8_t *a){
    int self=id==255,i=self?-1:peer(g,id,opcode==7);
    Peer *p=i<0?NULL:&g->peers[i];
    if(!self&&!p)return 0;
    int yaw=self?g->player.yaw:p->yaw,pitch=self?g->player.pitch:p->pitch;
    Vec pos=self?g->player.at:p->at;
    pos.y-=EYE;
    if(opcode==7){if(p)unpack(p->name,a,sizeof p->name);a+=64;}
    if(opcode<=8){
        pos.x=(int16_t)read16(a)*2048;
        pos.y=((int16_t)read16(a+2)-51+(self?22:0))*2048;
        pos.z=UNIT(g->world->l)-(int16_t)read16(a+4)*2048;a+=6;
    }else if(opcode<=10){
        pos.x+=(int8_t)a[0]*2048;pos.y+=(int8_t)a[1]*2048;pos.z-=(int8_t)a[2]*2048;a+=3;
    }
    if(opcode!=10){yaw=a[0]*16;pitch=limit(-(int8_t)a[1]*16,-994,994);}
    if(pos.x<0||pos.x>UNIT(g->world->w)||pos.z<0||pos.z>UNIT(g->world->l)||
       pos.y< -UNIT(2)||pos.y>UNIT(g->world->h+6)){
        if(p)p->active=0;
        return 0;
    }
    pos.y+=EYE;
    if(self){
        g->player.at=pos;g->player.yaw=yaw;g->player.pitch=pitch;
        if(opcode<=8)g->player.vel=g->player.fall=0;
        if(link7.state==SPAWN){
            g->world_ready=1;g->spawn[0]=pos;link7.state=ONLINE;
            go_menu(g,PLAY);last_message(g,link7.server);
        }
    }else{p->active=1;p->at=pos;p->pitch=pitch;p->yaw=yaw;}
    return 0;
}
static int packet(Game *g,const uint8_t *p){
    int op=*p++;int state=link7.state;
    if(op==1||op==15)return 0;
    if(op==14){unpack(link7.why,p,sizeof link7.why);return -1;}
    if(op==13){
        char line[65];unpack(line,p+1,65);push_message(line);return 0;
    }
    if(op==0&&state==HELLO&&p[0]==7){unpack(link7.server,p+1,sizeof link7.server);return 0;}
    if(op==2&&(state==HELLO||state==ONLINE||state==SPAWN)){
        if(state!=HELLO){
            g->world_ready=0;g->menu=CONNECT;memset(g->peers,0,sizeof g->peers);
            memset(link7.peer,-1,sizeof link7.peer);memset(link7.slot,-1,sizeof link7.slot);g->peer_slots=0;
        }
        link7.mapfd=memfd_create("classic-level",MFD_CLOEXEC);
        if(link7.mapfd<0)return -1;
        link7.state=LEVEL;link7.bytes=link7.progress=0;
        link7.deadline=msec()+45000;event_dirty();return 0;
    }
    if(op==3&&state==LEVEL){
        int n=read16(p);if(n>1024||link7.bytes>NET_MAX-n)return -1;
        if(write(link7.mapfd,p+2,n)!=n)return -1;
        link7.bytes+=n;
        int progress=limit(p[1026],0,100);
        if(progress!=link7.progress){link7.progress=progress;event_dirty();}
        return 0;
    }
    if(op==4&&state==LEVEL){
        int r=read_level(g,read16(p),read16(p+2),read16(p+4));
        if(r)snprintf(link7.why,sizeof link7.why,"Unsupported map. Use a multiple of 8 up to 256.");
        return r;
    }
    if(state<SPAWN)return -1;
    if(op==6){
        int x=read16(p),y=read16(p+2),z=g->world->l-1-read16(p+4);
        if(within(g->world,x,y,z))place(g->world,x,y,z,p[6]<50?classic[p[6]]:STONE);
        return 0;
    }
    if(op>=7&&op<=11)return position(g,op,p[0],p+1);
    if(op==12){
        int i=peer(g,*p,0);
        if(i>=0){
            g->peers[i].active=0;link7.peer[i]=-1;link7.slot[*p]=-1;
            while(g->peer_slots&&link7.peer[g->peer_slots-1]<0)g->peer_slots--;
        }
        return 0;
    }
    return -1;
}
void net_tick(Game *g){
    if(!link7.state)return;
    int64_t now=msec();
    if(link7.state!=ONLINE&&now>=link7.deadline){failed(g,"Server timed out");return;}
    if(link7.state==DIAL){
        struct pollfd sock={link7.fd,POLLOUT,0};
        if(poll(&sock,1,0)<=0)return;
        int err=0;socklen_t len=sizeof err;
        if(getsockopt(link7.fd,SOL_SOCKET,SO_ERROR,&err,&len)||err){failed(g,"Connection failed");return;}
        uint8_t p[131]={0,7};pack(p+2,g->player_name);pack(p+66,link7.ticket);p[130]=0;
        send7(p,131);memset(link7.ticket,0,sizeof link7.ticket);link7.state=HELLO;
    }
    if(link7.lost||flush7())goto dead;
    for(int spins=0;spins<4;spins++){
        ssize_t n=recv(link7.fd,link7.rx+link7.used,sizeof link7.rx-link7.used,0);
        if(n<0&&(errno==EAGAIN||errno==EINTR))break;
        if(n<=0)goto dead;
        link7.used+=n;
        int off=0;
        while(off<link7.used){
            int op=link7.rx[off],size=op<16?size_v7[op]:0;
            if(!size)goto bad;
            if(link7.used-off<size)break;
            if(packet(g,link7.rx+off))goto bad;
            off+=size;
        }
        link7.used-=off;memmove(link7.rx,link7.rx+off,link7.used);
    }
    if(link7.state==ONLINE&&now>=link7.next){link7.next=now+50;update_pos(g);if(flush7())goto dead;}
    return;
bad:failed(g,link7.why[0]?link7.why:"Unsupported Classic packet");return;
dead:failed(g,"Disconnected from the server");
}


static char *field(Game *g,int n,int *len){
    if(n==0){*len=15;return link7.host;}
    if(n==1){*len=5;return link7.port;}
    if(n==2){*len=16;return g->player_name;}
    *len=64;return link7.ticket;
}
void chat_open(Game *g,int slash){
    link7.input[0]=slash?'/':0;link7.input[1]=0;
    go_menu(g,CHAT);
}
int net_input(Game *g,unsigned code,int value){
    int chat=g->menu==CHAT;
    const unsigned char *keys=keys_now();
    int shift=keys[KEY_LEFTSHIFT]||keys[KEY_RIGHTSHIFT];
    if(!chat&&link7.state)return 1;
    if(code==KEY_TAB||code==KEY_DOWN||code==KEY_UP){
        if(!chat){
            int step=(code==KEY_UP||(code==KEY_TAB&&shift))?-1:1;
            enum { CHOICES=6 }; /* four text fields, Join and Back */
            g->selected=(g->selected+step+CHOICES)%CHOICES;
            g->pointer=0;
            if(g->selected<4)net_field(g->selected);
        }
        return 1;
    }
    if(code==KEY_ENTER||code==KEY_KPENTER){
        if(value!=1)return 1;
        if(chat){net_chat(g,link7.input);link7.input[0]=0;go_menu(g,PLAY);}
        else if(!g->pointer&&g->selected==5)menu_back(g);
        else start_client(g);
        return 1;
    }
    int len=64,n=link7.field;
    char *dst=chat?link7.input:field(g,n,&len);
    int size=strlen(dst);
    if(code==KEY_BACKSPACE){if(size)dst[size-1]=0;return 1;}
    if(code==KEY_DELETE){dst[0]=0;return 1;}
    int ch=key_ascii(code,shift);
    if(!ch||size>=len)return 1;
    if(!chat){
        if(n<=1&&!(ch>='0'&&ch<='9')&&!(n==0&&ch=='.'))return 1;
        if(ch==' '&&n==2)return 1;
        g->selected=n;g->pointer=0;
    }
    dst[size]=ch;dst[size+1]=0;return 1;
}
static void textbox(int x,int y,int w,const char *text,int active,int mask){
    char a[68];int n=strnlen(text,64);
    if(mask)memset(a,'*',n);else memcpy(a,text,n);
    if(active)a[n++]='_';
    a[n]=0;
    const char *s=a;while(*s&&measure(s)>w-10)s++;
    hud_box(x,y,w,17,RGB(0x0f1012));edge(x,y,w,17,active?WHITE:RGB(0x77777f));
    flat_text(x+5,y+5,s,WHITE,1);
}
void draw_connect(Game *g){
    shadow_box(23,8,354,212,23);hud_mid(200,16,"Classic v7",WHITE,2);
    if(link7.state){
        hud_mid(200,98,link7.state==DIAL?"Connecting...":link7.state==LEVEL?"Receiving world...":"Joining...",WHITE,1);
        if(link7.state==LEVEL){
            hud_box(99,122,202,6,RGB(0x52525a));
            hud_box(100,123,link7.progress*2,4,RGB(0x83db59));
        }
        button(g,120,164,160,21,"Cancel",ACT_BACK,0);return;
    }
    hud_mid(200,40,"Direct connection",RGB(0xcfcfd3),1);
    const char *label[]={"Server IPv4","Port","Player name","Join key (optional)"};
    for(int i=0;i<4;i++){
        int y=60+i*26,len;
        char *s=field(g,i,&len);
        int focus=widget(g,163,y,184,17,ACT_CONNECT_FIELD,i,0);
        hud_text(52,y+5,label[i],focus?GOLDEN:WHITE,1);
        textbox(163,y,184,s,link7.field==i,i==3);
    }
    if(link7.why[0])hud_mid(200,164,link7.why,RGB(0xff9999),1);
    else hud_mid(200,164,"Use only a server join key. Connection is unencrypted.",RGB(0xb7b7bc),1);
    button(g,52,185,145,21,"Join server",ACT_JOIN,0);
    button(g,202,185,145,21,"Back",ACT_BACK,0);
}
static void player_list(Game *g){
    int count=1;
    for(int i=0;i<g->peer_slots;i++)count+=!!g->peers[i].active;
    int pages=(count+47)/48;
    int page=(g->tab%pages),show=limit(count-page*48,1,48);
    int cols=(show+15)/16,rows=(show+cols-1)/cols;
    int left=200-64*cols,top=10;
    hud_invalidate(left,top,128*cols,22+rows*11);
    shadow_box(left,top,128*cols,22+rows*11,22);
    char text[80];
    if(pages>1)snprintf(text,sizeof text,"%d online    %d / %d    PgUp / PgDn",count,page+1,pages);
    else snprintf(text,sizeof text,"%d online",count);
    hud_mid(200,top+4,text,WHITE,1);
    int n=0;
    for(int i=-1;i<g->peer_slots;i++){
        if(i>=0&&!g->peers[i].active)continue;
        int index=n++-page*48;
        if((unsigned)index>=(unsigned)show)continue;
        int x=left+128*(index/rows),y=top+17+(index%rows)*11;
        char name[20];snprintf(name,sizeof name,"%.16s",i<0?g->player_name:g->peers[i].name);
        hud_box(x+3,y-1,122,10,RGB(0x363634));
        hud_text(x+7,y,*name?name:"Player",i<0?MINT:WHITE,1);
    }
}
void net_hud(Game *g){
    if(g->menu==PLAY&&keys_now()[KEY_TAB]){player_list(g);return;}
    int64_t now=msec();
    for(int i=0;i<4;i++){
        const char *s=link7.message[i];
        if(!*s||(g->menu!=CHAT&&link7.until[i]<=now))continue;
        int y=164-i*12;
        int width=measure(s)+8;
        hud_invalidate(2,y-2,width,12);
        shadow_box(2,y-2,width,12,17);hud_text(5,y,s,WHITE,1);
    }
}
void chat_menu(Game *g){
    net_hud(g);
    textbox(4,217,392,link7.input,1,0);
}
/* Exercise the real socket, framing, level decoder, entities and game
 * controller against tests/classic-server.py on loopback. */
int net_test_link(Game *g,int port){
    if(port<1||port>65535||!scene)return 1;
    go_menu(g,CONNECT);
    strcpy(link7.host,"127.0.0.1");snprintf(link7.port,sizeof link7.port,"%d",port);
    if(start_client(g))return 1;
    int stress=getenv("MCL_NETWORK_STRESS")!=NULL;
    int64_t deadline=msec()+(stress?27500:12500),started=0;
    int sent=0,ok=0,frames=0;
    unsigned edits=0,peak=0,peak_queue=0,old_stamp=0;
    do{
        net_tick(g);
        if(!link7.state)break;
        if(link7.state==ONLINE&&g->peers[0].active&&!sent&&block(g->world,2,4,3)==BRICK){
            if(g->world->w!=32||g->world->l!=32||g->world->h!=16||
               block(g->world,1,3,1)!=GRASS||block(g->world,2,4,3)!=BRICK||
               strcmp(g->peers[0].name,"Fern")||g->peers[0].at.y!=UNIT(4)+EYE)break;
            draw_actors(g);if(session_render(g))break;
            net_chat(g,"hello from ARM");
            net_send_block(g,5,7,3,GLASS);net_send_block(g,5,7,3,AIR);sent=1;
            old_stamp=g->world->stamp;
        }
        if(stress&&sent==1&&g->peer_slots==24){
            if(!started)started=msec();
            unsigned prev=worker.rebuilds;
            if(g->world->pending_count>peak_queue)peak_queue=g->world->pending_count;
            draw_actors(g);
            if(session_render(g)||scene->overflow)break;
            frames++;edits=g->world->stamp-old_stamp;
            unsigned delta=worker.rebuilds-prev;
            if(delta>peak)peak=delta;
            if(!strcmp(link7.message[0],"all blocks sent")&&!g->world->pending_count){
                for(int i=0;i<12;i++)
                    if(block(g->world,5+i%4*7,5,12+i/4*7)!=((119+i)&1?GLASS:PLANK))goto done;
                for(int i=0;i<24;i++){
                    const Peer *p=g->peers+i;
                    if(!p->active||p->at.x!=UNIT(10+(i%6)*2)||p->yaw!=((119*4+i)&255)*16)goto done;
                }
                int64_t elapsed=msec()-started;
                uint32_t actual=crc32_data(view,sizeof scene->surface);
                invalidate_all(g->world);g->dirty=1;
                if(session_render(g))break;
                uint32_t fresh=crc32_data(view,sizeof scene->surface);
                printf("Classic v7 peers=24 edits=%u peak_rebuilds=%u max_pending=%u frames=%d ms=%ld cached=%08x fresh=%08x\n",
                    edits,peak,peak_queue,frames,(long)elapsed,actual,fresh);
                if(peak!=1||edits!=1440||actual!=fresh)break;
                net_chat(g,"all blocks rendered");sent=2;
            }
            usleep(1500);continue;
        }
        if(sent==stress+1&&!strcmp(link7.message[0],"received")&&!g->peer_slots){
            ok=1;break;
        }
        usleep(10000);
    }while(msec()<deadline);
done:
    printf("Classic v7 loopback %s, level=%d bytes, updates=%d, state=%d %s\n",
        ok?"passed":"failed",link7.bytes,sent,link7.state,link7.why);
    net_end(g);return !ok;
}
