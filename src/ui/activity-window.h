/* The work log runs on tty8. It uses the desktop's existing canvas and
 * pointer preferences without modifying desktop windows or their hits. */
enum {
    WX=24,WY=16,WW=WIDTH-2*WX,RIGHT_EDGE=WX+WW,INNER=WW-2,
    CAPTION=24,SUMMARY=WY+CAPTION,STRIP=101,PROGRESS_H=20,
    DIVIDER=252,BAR=26,FOOT=HEIGHT-WY-26,BOTTOM=HEIGHT-WY,
    XCLOSE=RIGHT_EDGE-17,XLENS=RIGHT_EDGE-220,
    CMD_TEXT=WX+152,COLS=(RIGHT_EDGE-18-CMD_TEXT)/8,
    WH_CLOSE=1,WH_PAUSE,WH_TRACK=4,WH_PANE=6,
    WC_TITLE=1,WC_SUMMARY=2,WC_UPDATES=4,WC_COMMANDS=8,WC_FOOT=16,WC_MOUSE=32
};
/* Pause only the chosen pane. Keep a bounded copy of the filtered rows
 * then on screen so even a full publisher history rollover is harmless.
 * These lengths follow the ASCII field limits of the activity stream. */
typedef struct {char when[9],tag[9],title[71],explain[123];} WorkNote;
typedef struct {char when[9],source[9],line[233];} WorkCommand;
typedef struct {
    int count,paused,row,offset;
    int position[HISTORY+1];
    int64_t arrival;
} WorkPane;
static struct {
    WorkPane pane[2];
    WorkNote notes[RECENT];
    WorkCommand commands[HISTORY];
    DesktopMotion motion;
    int x,y,visible,hot,down,drag,dirty,glow,slide;
    unsigned progress;
    uint32_t summary,doing;
    int64_t start;
    Rect previous;
} work;
static int work_bar(int m){return m?DIVIDER:STRIP+(a.progress_total?PROGRESS_H:0);}
static Rect work_body(int m){
    int y=work_bar(m)+BAR;
    return (Rect){WX+1,y,INNER,(m?FOOT:DIVIDER)-y};
}
static Rect work_button(int m){return (Rect){RIGHT_EDGE-96,work_bar(m)+3,86,20};}
static int work_flag(int m){return m?WC_COMMANDS:WC_UPDATES;}
static int work_limit(int m){
    WorkPane *t=&work.pane[m];
    int h=t->position[t->count]-work_body(m).h;
    return h>0?h:0;
}
static int work_top(int m,int i){
    WorkPane *t=&work.pane[m];
    int edge=t->position[t->count]-work_limit(m);
    return work_body(m).y+(m?t->offset+edge-t->position[i+1]:t->position[i]-t->offset);
}
static int work_short(void){return a.progress_total?35:31;}
static void work_note_size(WorkPane *t,int i){
    t->position[i+1]=t->position[i]+work_short()+(width(UI12,work.notes[i].explain)<=WW-128?0:15);
}
static void work_reset(int64_t now){
    memset(&work,0,sizeof work);work.start=now;a.mode=1;
    work.x=bound(ui.mx,0,WIDTH-1);work.y=bound(ui.my,0,HEIGHT-1);
}
static void work_copy(char *to,size_t n,const char *from){
    size_t len=strnlen(from,n-1);
    memcpy(to,from,len);to[len]=0;
}
static int work_same(const Entry *in,const WorkCommand *shown){
    return !strcmp(in->when,shown->when)&&!strcmp(in->where,shown->source)&&!strcmp(in->text,shown->line);
}
static void work_refresh(int m){
    WorkPane *t=&work.pane[m];
    if(t->paused)return;
    int n=m?a.command_count:a.note_count;
    int changed=n!=t->count;
    /* Only animate a real one-line displacement. A new entry in a
     * half-empty terminal must not bounce all the prior lines. */
    int slide=m&&n>=2&&t->position[t->count]>=work_body(1).h&&
        (n==t->count+1||(n==HISTORY&&t->count==HISTORY))&&strlen(a.commands[0].text)<=COLS;
    for(int i=1;slide&&i<n;i++)slide=work_same(a.commands+i,work.commands+i-1);
    for(int i=0;i<n;i++){
        int lines;
        if(m){
            Entry c=a.commands[i];WorkCommand *to=work.commands+i;
            if(!work_same(&c,to)){
                work_copy(to->when,sizeof to->when,c.when);
                work_copy(to->source,sizeof to->source,c.where);
                work_copy(to->line,sizeof to->line,c.text);
                changed=1;
            }
            lines=bound(((int)strlen(to->line)+COLS-1)/COLS,1,4);
            t->position[i+1]=t->position[i]+lines*16;
        }else{
            Update u=a.notes[i];WorkNote *to=work.notes+i;
            if(strcmp(u.when,to->when)||strcmp(u.tag,to->tag)||strcmp(u.title,to->title)||strcmp(u.explain,to->explain)){
                work_copy(to->when,sizeof to->when,u.when);
                work_copy(to->tag,sizeof to->tag,u.tag);
                work_copy(to->title,sizeof to->title,u.title);
                work_copy(to->explain,sizeof to->explain,u.explain);
                changed=1;
            }
            if(changed||work.progress!=a.progress_total)work_note_size(t,i);
        }
    }
    if(changed){
        t->arrival=slide?msec():0;
        work.dirty|=work_flag(m);
    }
    t->count=n;
}
static uint32_t work_hash(const char *s){
    return desktop_checksum((const uint8_t*)s,strlen(s));
}
static void work_received(void){
    work_refresh(0);work_refresh(1);
    uint32_t summary=work_hash(a.title)+3*work_hash(a.detail)+a.progress_done;
    if(a.progress_total)summary+=7*work_hash(a.progress_name)+11*work_hash(a.progress_unit);
    if(summary!=work.summary||work.progress!=a.progress_total)work.dirty|=WC_SUMMARY;
    uint32_t doing=work_hash(a.doing);
    if(doing!=work.doing)work.dirty|=WC_UPDATES;
    if(work.progress!=a.progress_total){
        WorkPane *t=&work.pane[0];
        if(t->paused&&t->count){
            int distance=t->position[t->row]-t->offset;
            for(int i=0;i<t->count;i++)work_note_size(t,i);
            int height=t->position[t->row+1]-t->position[t->row];
            t->offset=t->position[t->row]-bound(distance,0,work_body(0).h-height);
        }
        t->offset=bound(t->offset,0,work_limit(0));
        work.dirty|=WC_UPDATES;
    }
    work.summary=summary;work.doing=doing;work.progress=a.progress_total;
}
static void work_link(void){work.dirty|=WC_TITLE|WC_UPDATES|WC_COMMANDS;}
static void work_focus(int m){
    if(a.mode!=m){a.mode=m;work.dirty|=WC_UPDATES|WC_COMMANDS|WC_FOOT;}
}
static void work_pause(int m,int on){
    WorkPane *t=&work.pane[m];
    t->paused=on;t->arrival=0;work.dirty|=WC_FOOT;
    if(!on){t->row=t->offset=0;work_refresh(m);t->arrival=0;}
    work.dirty|=work_flag(m);
}
static void work_select(int m,int row){
    WorkPane *t=&work.pane[m];
    if(!t->count)return;
    work_pause(m,1);
    t->row=bound(row,0,t->count-1);
    Rect body=work_body(m);
    int top=work_top(m,t->row),bottom=top+t->position[t->row+1]-t->position[t->row];
    int delta=top<body.y?body.y-top:bottom>body.y+body.h?body.y+body.h-bottom:0;
    t->offset=bound(t->offset+(m?delta:-delta),0,work_limit(m));
}
static void work_seek(int m,int offset){
    WorkPane *t=&work.pane[m];
    if(!t->count)return;
    work_pause(m,1);t->offset=bound(offset,0,work_limit(m));
    if(m)t->offset=((t->offset+8)/16)*16;
    int row=0;
    while(row<t->count-1&&t->position[row+1]<=t->offset)row++;
    t->row=row;
}
static void work_key(int key){
    int m=a.mode;WorkPane *t=&work.pane[m];
    switch(key){
    case '\t':work_focus(!m);break;
    case 'C':work_focus(1);break;
    case 'D':work_focus(0);break;
    case ' ':work_pause(m,!t->paused);break;
    case 'A':case 'k':work_select(m,t->row+(m?1:-1));break;
    case 'B':case 'j':work_select(m,t->row+(m?-1:1));break;
    case 0x101:case 0x102:{
        int page=work_body(m).h-16;
        work_seek(m,t->offset+((key==0x101)==m?page:-page));
        break;
    }
    case 'H':case 0x104:if(m)work_select(m,t->count-1);else work_pause(m,0);break;
    case 'F':case 0x103:if(m)work_pause(m,0);else work_select(m,t->count-1);break;
    case '\n':case '\r':case 'g':work_pause(m,0);break;
    }
}
static int work_hit(void){
    if(contains((Rect){XCLOSE-11,WY+1,22,21},work.x,work.y))return WH_CLOSE;
    int m=work.y>=DIVIDER;
    if(contains(work_button(m),work.x,work.y))return WH_PAUSE+m;
    Rect b=work_body(m);
    if(contains(b,work.x,work.y)&&work.x>=RIGHT_EDGE-14&&work_limit(m))return WH_TRACK+m;
    if(contains((Rect){WX+1,work_bar(m),INNER,b.h+BAR},work.x,work.y))return WH_PANE+m;
    return 0;
}
static void work_over(int hit){
    if(hit==WH_CLOSE)work.dirty|=WC_TITLE;
    else if(hit==WH_PAUSE||hit==WH_PAUSE+1)work.dirty|=work_flag(hit-WH_PAUSE);
}
static int work_thumb(int m,int *at){
    int h=work_body(m).h-8,limit=work_limit(m);
    int tall=bound(h*h/(h+limit),18,h);
    int off=work.pane[m].offset;
    *at=limit?(h-tall)*(m?limit-off:off)/limit:0;
    return tall;
}
static void work_scroll(int m,int press){
    int limit=work_limit(m);if(!limit)return;
    int at,tall=work_thumb(m,&at);
    Rect body=work_body(m);
    int y=work.y-body.y-4,travel=body.h-8-tall;
    if(press){
        if(y>=at&&y<at+tall){work.drag=y-at;work_pause(m,1);return;}
        work.drag=tall/2;
    }
    int offset=(bound(y-work.drag,0,travel)*limit+travel/2)/travel;
    work_seek(m,m?limit-offset:offset);
}
static int work_pointer(int kind,int value){
    if(kind==4){
        work_over(work.down);work_over(work.hot);
        work.visible=work.down=work.hot=0;work.dirty|=WC_MOUSE;
        return 0;
    }
    if(kind==2){
        int m=work.y>=DIVIDER;
        int delta=desktop_delta(&ui.prefs,&work.motion,REL_WHEEL,value);
        work_focus(m);
        work_select(m,work.pane[m].row+(m?delta:-delta));return 0;
    }
    if(kind==3||kind==6){
        if(desktop_button(&ui.prefs,kind==3?BTN_LEFT:BTN_RIGHT)!=BTN_LEFT)return 0;
    }else if(kind==0||kind==1){
        int d=desktop_delta(&ui.prefs,&work.motion,kind?REL_Y:REL_X,value);
        if(!d)return 0;
        if(kind)work.y=bound(work.y+d,0,HEIGHT-1);
        else work.x=bound(work.x+d,0,WIDTH-1);
        if(work.down==WH_TRACK||work.down==WH_TRACK+1)work_scroll(work.down-WH_TRACK,0);
    }else return 0;
    work.visible=1;work.dirty|=WC_MOUSE;
    int hit=work_hit();
    if(hit!=work.hot){work_over(work.hot);work_over(hit);work.hot=hit;}
    if(kind==3||kind==6){
        int held=work.down;
        work.down=value?hit:0;work_over(held);work_over(hit);
        if(value){
            if(hit>=WH_PAUSE)work_focus(work.y>=DIVIDER);
            int m=a.mode;
            if(hit==WH_TRACK+m)work_scroll(m,1);
            else if(hit==WH_PANE+m&&contains(work_body(m),work.x,work.y)){
                WorkPane *t=&work.pane[m];
                for(int i=0;i<t->count;i++){
                    int y=work_top(m,i)+(m?work.slide:0);
                    if(work.y>=y&&work.y<y+t->position[i+1]-t->position[i]){
                        work_select(m,i);break;
                    }
                }
            }
        }else if(hit&&held==hit){
            if(hit==WH_CLOSE)return -1;
            if(hit==WH_PAUSE+a.mode)work_pause(a.mode,!work.pane[a.mode].paused);
        }
    }
    return 0;
}

/* A small illuminated lens repeats the title-bar finish on the event
 * markers. Text carries the event meaning independently of its colour. */
static void work_lens(int x,int y,Pixel c,int shine){
    disc(x,y+1,6,RGB(0xe1eaf0));disc(x,y,6,RGB(0x46596a));
    disc(x,y,5,blend(c,BLACK,11));
    glass_ramp(x-4,y-4,9,9,4,blend(c,WHITE,14+shine),blend(c,BLACK,4));
    pane(x-3,y-3,7,3,1,WHITE,10+shine);
    fill(x-2,y-3,3,1,WHITE);
}
static int work_blink(int64_t now){
    if(ui.prefs.v[PREF_REDUCE]||!a.connected||now<=a.seen||now-a.seen>=720)return 0;
    return (720-(int)(now-a.seen))/60;
}
static void work_title(int64_t now){
    glass_ramp(WX+1,WY+1,INNER,22,4,RGB(0xe8eff3),RGB(0x9baebd));
    glass_ramp(WX+1,WY+15,INNER,8,0,RGB(0xb3c4d0),RGB(0x9baebd));
    fill(WX+4,WY+1,WW-8,1,RGB(0xfdfdfd));
    fill(WX,WY+23,WW,1,RGB(0x858585));
    cut_nickel(WX+3,WY+2,WW-6,20,0);
    polished_window(WX+3,WY+1,WW-6,21);
    int y=WY+12;
    glass_art(ART_TRACE,WX+15,y,20);glass_label(WX+29,y,SB,"Live Work Log");
    int waiting=!a.connected&&now-work.start<4550;
    const char *status=a.connected?"Connected":waiting?"Connecting":"Link lost";
    work.glow=work_blink(now);
    work_lens(XLENS,y,a.connected?blend(RGB(0x0fb164),RGB(0x87ff40),2*work.glow):
              waiting?RGB(0x7b97b6):RGB(0xe79c27),work.glow);
    glass_label(XLENS+12,y,UI12_B,status);
    fill(RIGHT_EDGE-112,WY+5,1,14,RGB(0x8e9da7));fill(RIGHT_EDGE-111,WY+5,1,14,WHITE);
    right(RIGHT_EDGE-38,y,MONO,INK,a.time);
    glass_lamp(XCLOSE,WY+11,0,work.hot==WH_CLOSE);
}

static void work_summary(void){
    int h=work_bar(0)-SUMMARY;
    glass_ramp(WX+1,SUMMARY,INNER,h,0,WHITE,RGB(0xe6edf2));
    int w=WW-26,f=width(BOLD,a.title)<=w?BOLD:SB;
    elide(WX+13,SUMMARY+13,f,INK,w,a.title);
    wrap(a.detail,WX+13,SUMMARY+32,SM,RGB(0x345267),w,16,2);
    if(a.progress_total){
        unsigned done=a.progress_done<a.progress_total?a.progress_done:a.progress_total;
        int y=STRIP+7,p=(int)((uint64_t)done*100/a.progress_total);
        char count[64];snprintf(count,sizeof count,"%u / %u %.10s    %d%%",done,a.progress_total,a.progress_unit,p);
        elide(WX+13,y,UI12_B,INK,154,a.progress_name);
        right(RIGHT_EDGE-13,y,UI12,INK,count);
        snprintf(count,sizeof count,"%u / %u %.10s    100%%",a.progress_total,a.progress_total,a.progress_unit);
        int x=WX+175,wide=RIGHT_EDGE-x-width(UI12,count)-26;
        int n=(int)((uint64_t)done*(wide-2)/a.progress_total);
        roundbox(x,y-4,wide,11,5,WHITE);
        roundbox(x,y-5,wide,11,5,RGB(0x75899c));
        glass_ramp(x+1,y-4,wide-2,9,4,RGB(0xc3cfd7),WHITE);
        if(n)glass_ramp(x+1,y-4,n,9,4,RGB(0x58cbd8),RGB(0x045f83));
        if(n>4)pane(x+2,y-4,n-2,4,2,WHITE,9);
    }
}
static const char *work_tag(const char *tag,Pixel *c){
    if(!strcmp(tag,"PASS")){*c=RGB(0x159352);return "Passed";}
    if(!strcmp(tag,"WARN")){*c=RGB(0xe58115);return "Warning";}
    if(!strcmp(tag,"FIX")){*c=RGB(0x8a65b6);return "Fix";}
    *c=RGB(0x408bbd);
    return !strcmp(tag,"STEP")?"Step":tag;
}

static void work_strip(int m){
    WorkPane *t=&work.pane[m];
    int y=work_bar(m),cy=y+BAR/2;
    glass_ramp(WX+1,y,INNER,BAR,0,a.mode==m?RGB(0xe9f7ff):RGB(0xf1f6fb),
               a.mode==m?RGB(0x98bedb):RGB(0xbecbd7));
    fill(WX+1,y,INNER,1,RGB(0x93a4b3));fill(WX+1,y+1,INNER,1,WHITE);
    fill(WX+1,y+BAR-1,INNER,1,RGB(0x8094a6));
    if(a.mode==m)glass_ramp(WX+1,y+1,4,BAR-2,0,RGB(0x53bdeb),RGB(0x116ca2));
    if(m){
        roundbox(WX+12,cy-8,21,16,2,RGB(0x4a6876));fill(WX+13,cy-7,19,14,NIGHT);
        label(WX+15,cy,MONO,CYAN,">_");
    }else glass_art(ART_WRITE,WX+22,cy,20);
    glass_label(WX+40,cy,SB,m?"Commands":"Updates");
    const char *detail=t->paused?"Paused":!a.connected?"Last received":m?
        "Private settings are hidden":a.doing;
    elide(WX+153,cy,UI12,t->paused?RGB(0x884215):SLATE,WW-330,detail);
    char count[36];snprintf(count,sizeof count,"%d %s",t->count,t->count==1?"entry":"entries");
    right(RIGHT_EDGE-108,cy,UI12,SLATE,count);
    int id=WH_PAUSE+m;
    Rect r=work_button(m);
    int held=work.down==id&&work.hot==id;
    glass_bevel(r,t->paused,held,1,0);
    if(!t->paused&&work.hot==id&&!held)pane(r.x+1,r.y+1,r.w-2,r.h-2,4,RGB(0x41a5ff),5);
    if(t->paused){
        for(int i=0;i<6;i++)fill(r.x+9+i,cy-5+i,1,11-2*i,WHITE);
    }else{
        fill(r.x+9,cy-4,3,8,INK);fill(r.x+14,cy-4,3,8,INK);
    }
    center(r.x+50,cy,UI12_B,t->paused?WHITE:INK,t->paused?"Resume":"Pause");
}
static void work_note(int i,int y,int h,int selected){
    WorkNote *u=work.notes+i;
    fill(WX+1,y,INNER,h,selected?RGB(0xd4eaff):i&1?RGB(0xf4f7fb):WHITE);
    int cx=WX+93,dy=a.progress_total?10:8;
    if(i+1<work.pane[0].count)fill(cx-1,y+dy,2,h-dy,RGB(0xa4b8c8));
    if(i)fill(cx-1,y,2,dy,RGB(0xa4b8c8));
    y+=dy;
    label(WX+12,y,MONO,SLATE,u->when);
    Pixel c;const char *tag=work_tag(u->tag,&c);
    work_lens(cx,y,c,0);
    elide(cx+15,y,UI12_B,SLATE,65,tag);
    elide(cx+85,y,UI12_B,INK,WW-201,u->title);
    wrap(u->explain,cx+15,y+15,UI12,RGB(0x38566d),WW-128,15,h>work_short()?2:1);
}
static void work_command(int i,int y,int h,int selected){
    WorkCommand *e=work.commands+i;
    Pixel c=!strcmp(e->source,"Error")?RGB(0xffb69b):!strcmp(e->source,"Device")?
        RGB(0x8be6bd):!strcmp(e->source,"Build")?RGB(0xfac682):RGB(0x8fcef7);
    if(selected)fill(WX+3,y,INNER-4,h,RGB(0x225479));
    label(WX+12,y+8,MONO,RGB(0x9eb6c5),e->when);
    elide(WX+89,y+8,UI12_B,c,58,e->source);
    const char *s=e->line;
    for(int j=0;j<h;j+=16){
        char b[COLS+1];size_t n=strnlen(s,COLS);
        memcpy(b,s,n);b[n]=0;
        label(CMD_TEXT,y+j+8,MONO,RGB(0xe2f1ee),b);s+=n;
    }
}
static void work_body_paint(int m){
    WorkPane *t=&work.pane[m];
    Rect r=work_body(m),prior=clip;clip=cut(prior,r);
    if(m){
        fill(r.x,r.y,r.w,r.h,RGB(0x0c1d26));
        fill(r.x,r.y,2,r.h,RGB(0x273e4c));fill(r.x+r.w-2,r.y,2,r.h,RGB(0x273e4c));
        fill(r.x+2,r.y,144,r.h,RGB(0x132933));
        fill(r.x+145,r.y,1,r.h,RGB(0x2b4650));
    }else fill(r.x,r.y,r.w,r.h,WHITE);
    for(int i=0;i<t->count;i++){
        int y=work_top(m,i)+(m?work.slide:0);
        int h=t->position[i+1]-t->position[i];
        if(y+h<=r.y||y>=r.y+r.h)continue;
        int selected=t->paused&&i==t->row;
        if(m)work_command(i,y,h,selected);
        else work_note(i,y,h,selected);
    }
    if(!t->count)center(WIDTH/2,r.y+r.h/2,SM,m?COOL:SLATE,m?
        "No commands in this session yet.":"No updates in this session yet.");
    if(work_limit(m)){
        int at,h=work_thumb(m,&at);
        pane(RIGHT_EDGE-11,r.y+4+at,7,h,3,m?WHITE:BLACK,15);
    }
    clip=prior;
}
static void work_footer(void){
    int y=FOOT+13;
    glass_ramp(WX+1,FOOT,INNER,BOTTOM-FOOT-1,3,RGB(0xf1f5f8),RGB(0xbcccd8));
    fill(WX+1,FOOT,INNER,1,RGB(0x899ca9));fill(WX+1,FOOT+1,INNER,1,WHITE);
    glass_label(WX+12,y,UI12_B,"CPU");
    char b[48];unsigned busy=a.usage[(a.count+GRAPH-1)%GRAPH];
    snprintf(b,sizeof b,"%u%%",busy);
    right(WX+82,y,UI12,INK,a.count?b:"--");
    int x=WX+89;
    roundbox(x,y-8,76,18,3,WHITE);roundbox(x,y-9,76,18,3,RGB(0x526674));
    glass_ramp(x+1,y-8,74,16,2,RGB(0x0a161c),RGB(0x1a3334));
    for(int k=1;k<6;k++)fill(x+2+12*k,y-7,1,14,RGB(0x304c4e));
    fill(x+2,y,72,1,RGB(0x304c4e));
    int n=a.count>GRAPH?GRAPH:(int)a.count,px=0,py=0;
    for(int k=0;k<n;k++){
        unsigned value=a.usage[(a.count-n+k)%GRAPH];
        int xx=x+3+(GRAPH-n+k)*69/(GRAPH-1),yy=y+6-(int)value*12/100;
        if(k)line(px,py,xx,yy,RGB(0xacfa84));
        px=xx;py=yy;
    }
    if(n)dot(px,py,WHITE);
    glass_label(WX+179,y,UI12_B,"RAM");
    snprintf(b,sizeof b,"%d MiB free",ui.status.free_kb/1024);
    label(WX+216,y,UI12,INK,ui.status.total_kb?b:"--");
    glass_label(WX+329,y,UI12_B,"Wi-Fi");
    snprintf(b,sizeof b,"%d dBm",ui.status.signal);
    label(WX+375,y,UI12,INK,!ui.status.online?ui_copy("Offline"):
          ui.status.signal<=-110||ui.status.signal>=0?"Online":b);
    right(RIGHT_EDGE-188,y,UI12,SLATE,"Tab switches");
    snprintf(b,sizeof b,"Space %s %s",work.pane[a.mode].paused?"resumes":"pauses",a.mode?"commands":"updates");
    right(RIGHT_EDGE-12,y,UI12,SLATE,b);
}

static void work_screen(int64_t now){
    clip=display;
    memcpy(canvas,ui.back,WIDTH*HEIGHT*sizeof(Pixel));
    shadow(WX,WY,WW,BOTTOM-WY,7,4);
    roundbox(WX,WY,WW,BOTTOM-WY,4,RGB(0x455767));
    roundbox(WX+1,WY+1,INNER,BOTTOM-WY-2,4,RGB(0xededed));
    work_title(now);work_summary();
    for(int m=0;m<2;m++){work_strip(m);work_body_paint(m);}
    work_footer();
}
/* Keep the canvas cursor-free, including under stationary pointers when
 * a new command arrives. Each movement copies at most two 21x26 patches. */
static void work_cursor(void){
    if(work.previous.w)panel_rect(&ui.display,canvas,work.previous);
    work.previous=(Rect){0};
    if(!work.visible)return;
    Rect r=cut(display,(Rect){work.x,work.y,21,26});
    Pixel save[26][21];Pixel *p=canvas+r.y*WIDTH+r.x;
    for(int j=0;j<r.h;j++)memcpy(save[j],p+j*WIDTH,r.w*sizeof(Pixel));
    draw_cursor(r.x,r.y);
    panel_rect(&ui.display,canvas,r);
    for(int j=0;j<r.h;j++)memcpy(p+j*WIDTH,save[j],r.w*sizeof(Pixel));
    work.previous=r;
}

static int work_slide(int64_t now){
    WorkPane *t=&work.pane[1];int64_t dt=now-t->arrival;
    if(!t->arrival||dt<0||dt>=120||ui.prefs.v[PREF_REDUCE]||!a.connected||t->paused)return 0;
    int remaining=(int)(120-dt);
    return remaining*remaining/900;
}
static int work_present(int64_t now,int full,int second){
    int changed=work.dirty|(second?WC_TITLE|WC_FOOT:0);
    int shift=work_slide(now);
    if(work.slide!=shift){work.slide=shift;changed|=WC_COMMANDS;}
    work.dirty=0;clip=display;
    if(full){
        work_screen(now);panel_rect(&ui.display,canvas,display);
    }else{
        if(changed&WC_TITLE){
            /* Composite translucent corners over the painting once on entry. */
            clip=(Rect){WX+5,WY+1,WW-10,CAPTION-1};
            work_title(now);panel_rect(&ui.display,canvas,clip);clip=display;
        }else if(work.glow!=work_blink(now)){
            clip=(Rect){XLENS-8,WY+4,17,17};
            work_title(now);panel_rect(&ui.display,canvas,clip);clip=display;
            changed|=WC_TITLE;
        }
        if(changed&WC_SUMMARY){
            work_summary();panel_rect(&ui.display,canvas,(Rect){WX+1,SUMMARY,INNER,work_bar(0)-SUMMARY});
        }
        for(int m=0;m<2;m++)if(changed&work_flag(m)){
            work_strip(m);work_body_paint(m);
            Rect b=work_body(m);b.y-=BAR;b.h+=BAR;
            panel_rect(&ui.display,canvas,b);
        }
        if(changed&WC_FOOT){
            clip=(Rect){WX+5,FOOT,WW-10,BOTTOM-FOOT-1};
            work_footer();panel_rect(&ui.display,canvas,clip);clip=display;
        }
    }
    if(full||changed)work_cursor();
    if(shift)return 30;
    return a.connected&&!ui.prefs.v[PREF_REDUCE]&&now-a.seen<720?60:150;
}
