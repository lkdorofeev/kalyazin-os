/* Clock pull-down. Navigate civil months without time_t arithmetic:
 * no DST discontinuities, no write to the clock and no overflow in 2038. */
#include <time.h>
enum {
    CAL_PREV=65,CAL_TODAY,CAL_NEXT,CAL_NOTE,
    CAL_GRID=GL_ITEM+17,CAL_W=228,CAL_ROW=23,CAL_H=241,
    CAL_FIRST=1900*12,CAL_LAST=9999*12+11
};
static struct {
    int today,day,shown,selected,anchor,hover;
    uint32_t marked;
    char summary[128];
} almanac;
static int month_days(int m){
    static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    int y=m/12;
    return days[m%12]+(m%12==1&&!(y%4)&&(y%100||!(y%400)));
}
static int month_start(int m){
    int y=m/12-1;
    int total=1+365*y+y/4-y/100+y/400;
    for(int k=m-m%12;k<m;k++)total+=month_days(k);
    return total%7;
}
static void calendar_dirty(void){
    invalidate((Rect){nav.l,nav.top,CAL_W,CAL_H});
}
static void choose_day(int m,int day){
    if(m<CAL_FIRST||m>CAL_LAST||day<1||day>month_days(m))return;
    if(m!=almanac.shown)almanac.marked=note_days(m);
    almanac.shown=m;almanac.selected=almanac.anchor=day;
    almanac.summary[0]=0;
    if(almanac.marked&(1u<<day))note_excerpt(m,day,almanac.summary,sizeof almanac.summary);
    calendar_dirty();
}
static void calendar_sync(void){
    if(!nav.open||nav.index!=CLOCK_MENU)return;
    int m=2026*12+11,d=13;
    if(!ui.preview){
        time_t now=time(NULL);struct tm tm;
        if(localtime_r(&now,&tm)&&tm.tm_year>=0&&tm.tm_year<=8099){
            m=(tm.tm_year+1900)*12+tm.tm_mon;d=tm.tm_mday;
        }else if(almanac.today)return;
        else {m=1970*12;d=1;}
    }
    if(m==almanac.today&&d==almanac.day)return;
    int follow=almanac.shown==almanac.today&&almanac.selected==almanac.day;
    almanac.today=m;almanac.day=d;
    if(follow&&almanac.shown)choose_day(m,d);else calendar_dirty();
}
static void calendar_open(void){
    entry(CAL_PREV,"Previous month","PgUp");entry(CAL_NEXT,"Next month","PgDn");
    entry(CAL_TODAY,"Today","Home");entry(CAL_NOTE,"Notes","Enter");
    nav.l=WIDTH-CAL_W-4;nav.top=GL_LINE;nav.wide=CAL_W;nav.high=CAL_H;
    almanac.shown=0;almanac.hover=-1;
    calendar_sync();choose_day(almanac.today,almanac.day);
}
static void calendar_move(int action){
    if(action==CAL_TODAY){choose_day(almanac.today,almanac.day);return;}
    int m=almanac.shown+(action==CAL_NEXT?1:-1),day=almanac.anchor;
    if(m<CAL_FIRST||m>CAL_LAST)return;
    choose_day(m,bound(day,1,month_days(m)));
    almanac.anchor=day;
}
static int calendar_start(void){return (month_start(almanac.shown)+(ink_ru?6:0))%7;}
/* Both a week step and a click on a dimmed date can cross a month. */
static void calendar_walk(int day){
    int m=almanac.shown;
    if(day<1)day+=month_days(--m);
    else if(day>month_days(m)){day-=month_days(m);m++;}
    choose_day(m,day);
}
static int calendar_key(int key){
    if(ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL])return 0;
    switch(key){
        case KEY_UP:calendar_walk(almanac.selected-7);break;
        case KEY_DOWN:calendar_walk(almanac.selected+7);break;
        case KEY_LEFT:calendar_walk(almanac.selected-1);break;
        case KEY_RIGHT:calendar_walk(almanac.selected+1);break;
        case KEY_HOME:calendar_move(CAL_TODAY);break;
        case KEY_END:calendar_walk(month_days(almanac.shown));break;
        case KEY_PAGEUP:case KEY_PAGEDOWN:
            calendar_move(key==KEY_PAGEUP?CAL_PREV:CAL_NEXT);break;
        default:return 0;
    }
    ui.keyboard=1;nav.active=3;almanac.hover=-1;calendar_dirty();
    return 1;
}
static int calendar_cell(void){
    int x=ui.mx-nav.l-9,y=ui.my-nav.top-48;
    return (unsigned)x<210&&(unsigned)y<6*CAL_ROW?x/30+7*(y/CAL_ROW):-1;
}
static void calendar_hover(int id){
    int i=id==CAL_GRID?calendar_cell():-1,old=almanac.hover;
    if(i==old)return;
    almanac.hover=i;
    if(old>=0)invalidate((Rect){nav.l+9+old%7*30,nav.top+48+old/7*CAL_ROW,30,CAL_ROW});
    if(i>=0)invalidate((Rect){nav.l+9+i%7*30,nav.top+48+i/7*CAL_ROW,30,CAL_ROW});
}
static void calendar_pick(void){
    int i=calendar_cell();if(i<0)return;
    calendar_walk(i-calendar_start()+1);
}
static void calendar_draw(void){
    static const char *const months[]={"January","February","March","April","May","June",
        "July","August","September","October","November","December"};
    static const char *const week[]={"Su","Mo","Tu","We","Th","Fr","Sa"};
    static const char *const ru_week[]={"Пн","Вт","Ср","Чт","Пт","Сб","Вс"};
    static const char *const ru_months[]={"Январь","Февраль","Март","Апрель","Май","Июнь",
        "Июль","Август","Сентябрь","Октябрь","Ноябрь","Декабрь"};
    int sunday=ink_ru?6:0;
    int x=nav.l,y=nav.top,w=CAL_W,h=CAL_H,m=almanac.shown;
    char b[40];
    add(GL_ITEM+18,(Rect){x,y,w,h});
    shadow(x,y,w,h,5,4);
    roundbox(x-1,y-1,w+2,h+2,5,RGB(0x415663));
    glass_ramp(x,y,w,h,4,WHITE,RGB(0xd1dbe3));
    glass_ramp(x,y,w,28,0,RGB(0x436b7d),RGB(0x183d53));
    polished_window(x+1,y+1,w-2,25);
    pane(x+1,y+1,w-2,11,1,WHITE,4);
    fill(x,y+27,w,1,RGB(0x153544));
    snprintf(b,sizeof b,"%s  %d",(ink_ru?ru_months:months)[m%12],m/12);
    center(x+w/2,y+15,SB,RGB(0x0e2e3c),b);
    center(x+w/2,y+14,SB,WHITE,b);
    for(int k=0;k<2;k++){
        Rect r={x+(k?w-31:5),y+3,26,22};
        add(GL_ITEM+k,r);
        int cx=r.x+13;
        if(nav.active==k)glass_ramp(r.x,r.y,r.w,r.h,4,RGB(0x85b5d3),RGB(0x316580));
        for(int j=-4;j<=4;j++){
            int span=5-(j<0?-j:j);
            fill(cx+(k?-2:3-span),y+14+j,span,1,WHITE);
        }
    }
    for(int i=0;i<7;i++)center(x+24+i*30,y+38,UI12_B,i==sunday?RGB(0x914336):SLATE,ink_ru?ru_week[i]:week[i]);
    add(CAL_GRID,(Rect){x+9,y+48,210,6*CAL_ROW});
    fill(x+8,y+47,212,6*CAL_ROW+2,RGB(0x9eacb6));
    int start=calendar_start(),end=start+month_days(m);
    for(int i=0;i<42;i++){
        int col=i%7,px=x+9+col*30,py=y+48+(i/7)*CAL_ROW;
        if(py>=clip.y+clip.h||py+CAL_ROW<=clip.y||px>=clip.x+clip.w||px+30<=clip.x)continue;
        int n=i-start+1,other=i<start||i>=end;
        int today=!other&&m==almanac.today&&n==almanac.day;
        if(i<start)n+=month_days(m-1);
        if(i>=end)n=i-end+1;
        int picked=!other&&n==almanac.selected;
        if(picked){
            glass_ramp(px,py,30,CAL_ROW,0,RGB(0x5191b8),RGB(0x175377));
            fill(px,py,30,1,RGB(0x174365));fill(px,py+1,30,1,RGB(0x89b9d3));
        }else{
            Pixel paper=almanac.hover==i?RGB(0xcbe5f7):today?RGB(0xffefbd):
                other?RGB(0xe6ebef):col!=sunday?RGB(0xfbfdfd):RGB(0xfff8f4);
            fill(px,py,30,CAL_ROW,paper);
            if(i<35)fill(px,py+CAL_ROW-1,30,1,RGB(0xe0e7ec));
        }
        snprintf(b,sizeof b,"%d",n);
        center(px+15,py+10,today||picked?UI12_B:UI12,picked?WHITE:other?RGB(0x8191a0):col!=sunday?INK:RGB(0x914336),b);
        if(!other&&(almanac.marked&(1u<<n)))
            disc(px+15,py+18,2,picked?RGB(0xffdb80):RGB(0x21768a));
    }
    int marked=!!(almanac.marked&(1u<<almanac.selected));
    int dow=(start+almanac.selected-1)%7;
    snprintf(b,sizeof b,"%s %d",(ink_ru?ru_week:week)[dow],almanac.selected);
    label(x+10,y+199,UI12_B,INK,b);
    fill(x+56,y+192,1,14,RGB(0xa1b2bf));fill(x+57,y+192,1,14,WHITE);
    const char *hint=marked?KL("Saved note","Есть запись"):KL("Use arrows to pick a day","Выбор стрелками");
    elide(x+65,y+199,UI12,marked?INK:SLATE,w-75,*almanac.summary?almanac.summary:hint);
    Rect r={x+8,y+212,68,23};add(GL_ITEM+2,r);
    glass_bevel(r,0,ui.down==GL_ITEM+2,1,nav.active==2);
    center(r.x+r.w/2,r.y+11,UI12_B,INK,ui_copy("Today"));
    Rect note={x+82,y+212,138,23};add(GL_ITEM+3,note);
    glass_bevel(note,0,ui.down==GL_ITEM+3,1,nav.active==3);
    glass_art(ART_NOTES,note.x+14,note.y+11,18);
    label(note.x+27,note.y+11,UI12_B,INK,marked?KL("Open note","Открыть"):KL("Add note","Записать"));
    /* Bent Return arrow, leaving clear space for the Russian label. */
    int tip=note.x+note.w-24,mid=note.y+13;
    fill(tip,mid,14,2,SLATE);fill(tip+12,mid-6,2,6,SLATE);
    for(int j=0;j<2;j++){
        line(tip,mid+j,tip+4,mid-4+j,SLATE);line(tip,mid+j,tip+4,mid+4+j,SLATE);
    }
}
