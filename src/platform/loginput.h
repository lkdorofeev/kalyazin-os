/* The work log on tty8 uses the kernel console keyboard. Linux often
 * splits an escape sequence across reads. Keep a partial sequence for
 * 45 ms, then resolve a lone Escape without swallowing the next key. */
typedef struct {int stage,digits;int64_t until;} LogKeys;
static int log_timeout(LogKeys *s,int64_t now){
    if(!s->stage||now<s->until)return 0;
    int esc=s->stage==1;
    *s=(LogKeys){0};
    return esc?27:0;
}
static int log_key(LogKeys *s,unsigned ch,int64_t now){
    if(ch==27){*s=(LogKeys){1,0,now+45};return 0;}
    if(!s->stage)return ch;
    if(s->stage==1){
        if(ch=='\t'){*s=(LogKeys){0};return 27;} /* console Alt+Tab */
        if(ch=='['||ch=='O')s->stage=2;
        else s->stage=0;
        return 0;
    }
    if(s->stage==2&&ch>='0'&&ch<='9'){
        if(s->digits<100)s->digits=s->digits*10+(int)ch-'0';
        else s->stage=3;
        return 0;
    }
    if(ch=='['||ch==';'){s->stage=3;return 0;}
    if(s->stage==3&&ch<64)return 0;
    int id=s->digits,stage=s->stage;*s=(LogKeys){0};
    if(stage!=2)return 0;
    if(ch=='~'){
        switch(id){
          case 1:case 7:return 0x104;
          case 4:case 8:return 0x103;
          case 5:return 0x101;
          case 6:return 0x102;
          case 19:return 0x108;
        }
    }
    if(ch=='H')return 0x104;
    if(ch=='F')return 0x103;
    return ch>='A'&&ch<='D'?(int)ch:0;
}

typedef struct {int (*fn)(int);int dirty,quit;const unsigned char *down;} LogMouse;
static void log_input(void *arg,unsigned type,unsigned code,int value){
    LogMouse *m=arg;
    if(type==EV_KEY&&value==1&&(code==KEY_F4||code==KEY_TAB)&&
       (m->down[KEY_LEFTALT]||m->down[KEY_RIGHTALT])){
        m->quit=code==KEY_F4?4:1;
        return;
    }
    if(!m->fn)return;
    int kind=-1;
    if(type==EV_REL)kind=code==REL_X?0:code==REL_Y?1:code==REL_WHEEL?2:-1;
    if(type==EV_KEY&&value!=2)kind=code==BTN_LEFT?3:code==BTN_RIGHT?6:-1;
    if(type==EV_SYN&&code==SYN_DROPPED){kind=4;value=0;}
    if(kind<0||m->quit)return;
    if(value>2047)value=2047;
    if(value< -2048)value=-2048;
    m->dirty=1;
    if(m->fn(0x10000|(kind<<12)|(value&4095))<0)m->quit=1;
}
static int seat_collect(Seat *,int,InputHandler,void *,int);
static int log_can_return(int home,int active){
    return active==8||(active==4&&home==4);
}
/* Alt+F4 may activate tty4 before the tty8 poll loop wakes. Read only
 * pending events, suppress painting, and follow that exact chord home.
 * A switch to another VT must leave it alone. */
static int log_fourth(Seat *seat){
    int r=poll(seat->fds,seat->num,0);
    LogMouse m={.down=seat->down};
    if(r>0){
        seat->fds[seat->num].revents=0;
        seat_collect(seat,r,log_input,&m,2);
    }
    return m.quit==4;
}
static int log_loop(Seat *primary,int tty,int (*paint)(int)){
    /* This auxiliary seat has no keyboard grab and never changes VT mode. */
    Seat mouse={.tty=tty,.watch=-1};
    LogKeys keys={0};
    LogMouse input={.fn=paint,.down=mouse.down};
    int opening=1,delay=0,go_home=0;
    for(;;){
        struct vt_stat vt;
        if(ioctl(primary->tty,VT_GETSTATE,&vt)<0||vt.v_active==primary->id)break;
        if(vt.v_active!=8){
            if(vt.v_active==4&&!opening&&log_fourth(&mouse)){go_home=4;break;}
            if(!opening){release(&mouse);opening=1;}
            poll(NULL,0,180);continue;
        }
        if(opening){
            keys=(LogKeys){0};memset(mouse.down,0,sizeof mouse.down);
            mouse.watch=watch_inputs();scan(&mouse,2);
            opening=0;delay=paint(-1);
        }
        if(delay<0){go_home=1;break;}
        struct pollfd p[MAX_INPUTS+2];
        int count=mouse.num;
        memcpy(p,mouse.fds,sizeof(*p)*count);
        p[count]=(struct pollfd){.fd=mouse.watch,.events=POLLIN};
        p[count+1]=(struct pollfd){.fd=tty,.events=POLLIN};
        int64_t now=msec();
        int timeout=bound(delay,0,220);
        if(keys.stage&&keys.until-now<timeout)timeout=keys.until<=now?0:(int)(keys.until-now);
        int rc=poll(p,count+2,timeout);
        if(rc<0&&errno==EINTR)continue;
        if(rc<0||(p[count+1].revents&(POLLERR|POLLHUP|POLLNVAL))){go_home=1;break;}
        if(ioctl(primary->tty,VT_GETSTATE,&vt)<0)break;
        if(vt.v_active!=8)continue;
        now=msec();
        if(log_timeout(&keys,now)){go_home=1;break;}
        int updated=0;
        if(p[count+1].revents&POLLIN){
            unsigned char seq[32];
            ssize_t n=read(tty,seq,sizeof seq);
            for(ssize_t j=0;j<n;j++){
                int key=log_key(&keys,seq[j],now);
                if(!key)continue;
                if(key=='q'||key=='Q'||key==0x108||key==27){go_home=1;break;}
                delay=paint(key);updated=1;
                if(delay<0){go_home=1;break;}
            }
            if(go_home)break;
        }
        memcpy(mouse.fds,p,sizeof(*p)*(count+1));
        input.dirty=0;
        seat_collect(&mouse,rc,log_input,&input,2);
        if(input.quit){go_home=input.quit;break;}
        if(input.dirty)delay=paint(0x15000);
        else if(!updated)delay=paint(0);
    }
    release(&mouse);return go_home;
}
