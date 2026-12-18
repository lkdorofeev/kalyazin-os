/* Decimal fixed point, six fractional digits. No binary floating-point math. */
#include "shell.h"
#include "workspace.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCALE 1000000LL
#define MAXIMUM 999999999999999LL
static struct {
    int64_t total,last;
    int op,prior,fresh,failed;
    char entry[28],legend[64];
} calc={.entry="0"};
typedef struct {char expression[64],answer[28];} Calculation;
enum { HISTORY_LEN=32,VISIBLE_RESULTS=7 };
static struct {
    Calculation row[HISTORY_LEN];
    int size,first;
    int64_t mem;
    int stored;
} tape;
static void record(void){
    if(calc.failed)return;
    if(tape.size<HISTORY_LEN)tape.size++;
    memmove(tape.row+1,tape.row,(size_t)(tape.size-1)*sizeof *tape.row);
    strcpy(tape.row[0].answer,calc.entry);
    strcpy(tape.row[0].expression,calc.legend);tape.first=0;
}
static const char *const keys[]={
    "AC","+/-","%","/", "7","8","9","x", "4","5","6","-", "1","2","3","+", "0",".","Del","="};
static void decimal(char *dst,size_t len,int64_t num){
    long long a=llabs(num);
    snprintf(dst,len,"%s%lld.%06lld",num<0?"-":"",a/SCALE,a%SCALE);
    char *end=dst+strlen(dst);
    while(end>dst&&end[-1]=='0')--end;
    if(end>dst&&end[-1]=='.')--end;
    *end=0;
}
static int64_t value(void){
    const char *s=calc.entry;int negative=*s=='-';if(negative)s++;
    int64_t val=0,t=SCALE;
    while(*s&&*s!='.')val=val*10+*s++-'0';
    val*=SCALE;
    if(*s=='.')for(s++;*s;s++)val+=(*s-'0')*(t/=10);
    return negative?-val:val;
}
static int64_t arithmetic(int64_t a,int op,int64_t b){
    int64_t result=b,x=llabs(a),y=llabs(b);
    int neg=(a<0)!=(b<0);
    if(op=='+')result=a+b;
    if(op=='-')result=a-b;
    if(op=='x'){
        if(x/SCALE&&y>MAXIMUM/(x/SCALE))goto large;
        result=(x/SCALE)*y+(x%SCALE)*(y/SCALE)+((x%SCALE)*(y%SCALE)+SCALE/2)/SCALE;
        if(neg)result=-result;
    }
    if(op=='/'){
        if(!y){calc.failed=1;return 0;}
        if(x/y>MAXIMUM/SCALE)goto large;
        result=x/y;x%=y;
        for(int i=0;i<6;i++){x*=10;result=result*10+x/y;x%=y;}
        if(2*x>=y)result++;
        if(neg)result=-result;
    }
    if(llabs(result)<=MAXIMUM)return result;
large:
    calc.failed=2;return 0;
}
static void reset(void){memset(&calc,0,sizeof calc);strcpy(calc.entry,"0");}
static void press(int n){
    if(n<0||n>=NITEMS(keys))return;
    const char *key=keys[n];
    int c=key[0];
    if(!n){reset();return;}
    if(calc.failed)reset();
    if((c>='0'&&c<='9')||c=='.'){
        if(calc.fresh){
            strcpy(calc.entry,"0");calc.fresh=0;
            if(!calc.op){*calc.legend=0;calc.prior=0;}
        }
        char *dotp=strchr(calc.entry,'.');
        size_t len=strlen(calc.entry);
        if(c=='.'&&dotp)return;
        if(dotp&&strlen(dotp)>6)return;
        if(c!='.'&&!dotp&&len-(calc.entry[0]=='-')>=9)return;
        if(c!='.'&&(!strcmp(calc.entry,"0")||!strcmp(calc.entry,"-0")))len--;
        if(len+1>=sizeof calc.entry)return;
        calc.entry[len]=(char)c;calc.entry[len+1]=0;return;
    }
    if(n==18){
        if(calc.fresh){strcpy(calc.entry,"0");calc.fresh=0;return;}
        size_t len=strlen(calc.entry);
        if(len<=1||(len==2&&calc.entry[0]=='-'))strcpy(calc.entry,"0");else calc.entry[len-1]=0;
        return;
    }
    int64_t v=value();
    if(n==1||n==2){
        if(n==1)v=-v;
        else if(calc.op=='+'||calc.op=='-')v=arithmetic(calc.total,'x',v/100);
        else v/=100;
        calc.fresh=0;decimal(calc.entry,sizeof calc.entry,v);return;
    }
    int action=calc.op;
    if(c=='='&&!action&&calc.prior){action=calc.prior;v=calc.last;}
    if(action&&(!calc.fresh||c=='=')){
        char l[25],r[25];
        decimal(l,sizeof l,calc.total);decimal(r,sizeof r,v);
        snprintf(calc.legend,sizeof calc.legend,"%s  %c  %s  =",l,action,r);
        calc.total=arithmetic(calc.total,action,v);
        calc.prior=action;calc.last=v;
        decimal(calc.entry,sizeof calc.entry,calc.total);record();
    }else if(!action)calc.total=v;
    calc.op=c=='='?0:c;calc.fresh=1;
    if(calc.op)snprintf(calc.legend,sizeof calc.legend,"%s  %c",calc.entry,c);
}
static void change(void){invalidate(glass_mode?glass_window():(Rect){0,39,800,441});}
static void use(const char *s){
    if(calc.failed||!calc.op)reset();
    strcpy(calc.entry,s);calc.fresh=0;
    change();
}
static void copy_number(void){
    if(calc.failed||workspace_copy(calc.entry,strlen(calc.entry)))notify("Cannot copy this result");
    else notify("Copied to the clipboard");
}
static int parse_number(const char *s){
    s+=strspn(s," \t\r\n");
    int neg=*s=='-';
    if(neg||*s=='+')s++;
    size_t first=strspn(s,"0123456789"),end=first,after=0;
    if(s[first]=='.'){
        after=strspn(s+first+1,"0123456789");
        end+=1+after;
    }
    if(first>9||after>6||!(first+after)||s[end+strspn(s+end," \t\r\n")])return -1;
    char num[28];
    snprintf(num,sizeof num,"%s%s%.*s",neg?"-":"",first?"":"0",(int)end,s);
    use(num);return 0;
}
static void paste_number(void){
    char s[60];
    if(workspace_paste(s,sizeof s)<=0||parse_number(s))notify("Paste a number with up to six decimal places");
}
static void memory(int i){
    if(i==0)tape.stored=0,tape.mem=0;
    else if(i==1&&tape.stored){
        char s[28];decimal(s,sizeof s,tape.mem);use(s);
    }else if(i>=2&&!calc.failed){
        int64_t a=arithmetic(tape.mem,i==2?'+':'-',value());
        if(calc.failed){calc.failed=0;notify("Memory limit reached");}
        else tape.mem=a,tape.stored=1;
    }
    change();
}
static void scroll(int n){
    tape.first=bound(tape.first+n,0,tape.size>VISIBLE_RESULTS?tape.size-VISIBLE_RESULTS:0);change();
}
/* A compact printing calculator. The LCD is recessed into the chassis
 * and the paper is a separate reusable history, with the newest entry first. */
static void keypad(int id,int index,Rect rect){
    int hot=over(id),press=hot&&ui.down==id;
    int x=rect.x,y=rect.y+press,w=rect.w,h=rect.h-press;
    int op=index%4==3,dark=op||index<3||index==18;
    Pixel a=op?RGB(0x6285a0):dark?RGB(0x747e86):RGB(0xffffff);
    Pixel b=op?RGB(0x254760):dark?RGB(0x404952):RGB(0xd6d7d6);
    Pixel edge=op?RGB(0x182e3d):dark?RGB(0x393d40):RGB(0x909293);
    if(index==19){a=RGB(0xffb66e);b=RGB(0xe4610c);edge=RGB(0x934408);}
    if(index==0){a=RGB(0xc95949);b=RGB(0x933521);edge=RGB(0x672111);}
    add(id,rect);
    if(hot)roundbox(x-2,y-2,w+4,h+4,7,RGB(0x4c9eea));
    roundbox(x,y+1,w,h,5,RGB(0x434547));
    roundbox(x,y,w,h,5,edge);
    glass_ramp(x+1,y+1,w-2,h-3,4,a,b);
    if(press)pane(x+1,y+1,w-2,h-3,4,BLACK,7);
    else{
        pane(x+2,y+1,w-4,h/2-2,3,WHITE,dark?5:16);
        pane(x+4,y+1,w-8,1,0,WHITE,dark?14:31);
    }
    int f=index<2||index==18?BOLD:TITLE;
    center(x+w/2,y+h/2,f,dark?edge:WHITE,keys[index]);
    center(x+w/2,y+h/2-1,f,dark?WHITE:RGB(0x162026),keys[index]);
}
static void glass_calculator(void){
    Rect w=glass_window();
    int metal=w.w*55/100,x=w.x+13,y=w.y+32,ww=metal-26;
    int paper=w.x+metal,tw=w.w-metal-1,top=w.y+24,h=w.h-29;
    glass_ramp(w.x+1,top,metal-1,h,0,RGB(0xe1e4e5),RGB(0xa5a9ac));
    fill(paper-1,top,1,h,RGB(0x72777d));fill(paper,top,1,h,WHITE);
    roundbox(x,y+1,ww,57,6,WHITE);roundbox(x,y,ww,57,6,RGB(0x4c5657));
    glass_ramp(x+2,y+2,ww-4,53,5,RGB(0x171e1c),RGB(0x59635f));
    glass_ramp(x+5,y+5,ww-10,47,3,RGB(0x9eaf92),RGB(0xd9e5c5));
    pane(x+6,y+6,ww-12,20,2,WHITE,5);
    if(tape.stored)label(x+11,y+15,MICRO_B,RGB(0x364433),"M");
    if(*calc.legend)elide(x+31,y+15,UI12,RGB(0x354937),ww-43,calc.legend);
    const char *display=calc.failed==1?"Cannot divide by zero":calc.failed==2?"Number too large":calc.entry;
    int font=width(HEAD,display)>ww-26?TITLE:HEAD;
    right(x+ww-12,y+36,font,calc.failed?RGB(0x862b23):RGB(0x1a2718),display);
    const char *names[]={"MC","MR","M+","M-","Copy","Paste"};
    for(int i=0;i<6;i++){
        int id=i<4?((tape.stored||i>=2)?CALC_MEM+i:0):i==4?CALC_COPY:CALC_PASTE;
        int u=x+i*(ww+4)/6,v=x+(i+1)*(ww+4)/6-4;
        button(id,u,y+63,v-u,23,names[i],-1,4);
    }
    int space=w.h-127;
    for(int j=0;j<5;j++)for(int i=0;i<4;i++){
        int index=j*4+i;
        int u=x+i*(ww+6)/4,v=x+(i+1)*(ww+6)/4-6;
        int q=y+93+j*space/5,t=y+93+(j+1)*space/5;
        keypad(CALC_KEY+index,index,(Rect){u,q,v-u,t-q-6});
    }
    glass_ramp(paper+1,top,tw-1,35,0,RGB(0xf0f0f1),RGB(0xc6c6c6));
    glass_label(paper+13,top+17,SB,"History");
    button(tape.size?CALC_CLEAR:0,paper+tw-81,top+6,70,22,ui_copy("Clear"),-1,4);
    fill(paper+1,top+35,tw-1,h-35,RGB(0xdddcd5));
    int u=paper+11,v=top+36,span=tw-21,tall=h-42;
    roundbox(u-4,v-3,span+8,7,3,RGB(0x555856));
    fill(u+2,v+1,span,tall+2,RGB(0xb6b6b0));
    fill(u,v,span,tall,RGB(0xfffef6));
    glass_ramp(u,v,span,7,0,RGB(0xcacac2),RGB(0xfffef6));
    for(int i=0;i<span-3;i+=4){
        fill(u+i+1,v+tall,3,1,RGB(0xfffef6));dot(u+i+2,v+tall+1,RGB(0xfffef6));
    }
    fill(u+11,v+6,1,tall-7,RGB(0xf1c4be));
    if(!tape.size)center(u+span/2,v+26,SM,RGB(0x74736b),"No calculations yet");
    for(int i=0;i<VISIBLE_RESULTS;i++){
        int a=v+5+i*(tall-7)/VISIBLE_RESULTS,end=v+5+(i+1)*(tall-7)/VISIBLE_RESULTS;
        fill(u+1,end-1,span-2,1,RGB(0xd4e0e3));
        if(i+tape.first>=tape.size)continue;
        int id=CALC_HISTORY+i,hot=over(id);
        Calculation *r=tape.row+tape.first+i;
        add(id,(Rect){u,a,span,end-a});
        if(hot)glass_ramp(u+1,a,span-2,end-a-1,0,RGB(0x66aaf2),RGB(0x2264c4));
        elide(u+17,a+9,UI12,hot?WHITE:RGB(0x585957),span-32,r->expression);
        right(u+span-13,end-11,SB,hot?WHITE:RGB(0x1e2935),r->answer);
    }
    glass_scroll(paper+tw-9,v+4,tall-8,tape.size,tape.first,VISIBLE_RESULTS);
}
static void draw(void){
    if(glass_mode){glass_calculator();return;}
    fill(0,39,452,441,LIGHT);fill(452,39,1,441,FAINT);
    fill(0,39,452,79,WHITE);fill(0,118,452,1,FAINT);
    right(435,59,SM,SLATE,calc.legend);
    right(435,91,HEAD,calc.failed?ROSE:INK,calc.failed==1?"Cannot divide by zero":calc.failed==2?"Number too large":calc.entry);
    const char *memkeys[]={"MC","MR","M+","M-"};
    for(int i=0;i<4;i++)
        button((tape.stored||i>=2)?CALC_MEM+i:0,11+57*i,125,53,29,memkeys[i],-1,4);
    button(CALC_COPY,270,125,84,29,ui_copy("Copy"),I_COPY,4);
    button(CALC_PASTE,359,125,83,29,ui_copy("Paste"),I_PASTE,4);
    for(int i=0;i<20;i++){
        int id=CALC_KEY+i,x=11+i%4*109,y=162+i/4*55;
        int action=(i%4==3),hot=over(id);
        add(id,(Rect){x,y,104,50});
        Pixel bg=i==19?SEA:action?POND:i<3?MIST:WHITE;
        if(hot)bg=blend(bg,i==19?AQUA:SEA,ui.down==id?13:5);
        roundbox(x,y,104,50,5,hot?SEA:FAINT);
        roundbox(x+1,y+1,102,48,4,bg);
        center(x+52,y+25+(ui.down==id),TITLE,i==19?WHITE:i==0?ROSE:action?SEA:INK,keys[i]);
    }
    label(469,63,BOLD,INK,ui_copy("History"));
    button(tape.size?CALC_CLEAR:0,693,49,90,28,ui_copy("Clear"),-1,4);
    fill(453,86,347,1,FAINT);
    if(!tape.size)label(469,113,SM,SLATE,"No calculations yet");
    for(int i=0;i<VISIBLE_RESULTS&&tape.first+i<tape.size;i++){
        Calculation *r=tape.row+tape.first+i;
        int y=88+i*51,id=CALC_HISTORY+i;
        add(id,(Rect){454,y,345,50});
        if(over(id))fill(454,y,345,50,POND);
        elide(469,y+13,SM,SLATE,306,r->expression);
        right(782,y+34,BOLD,INK,r->answer);fill(468,y+50,316,1,LIGHT);
    }
    if(tape.size>VISIBLE_RESULTS){
        int h=356*VISIBLE_RESULTS/tape.size;
        fill(793,88+(356-h)*tape.first/(tape.size-VISIBLE_RESULTS),4,h,SLATE);
    }
    fill(0,446,800,34,MIST);
    if(tape.stored){
        char s[28];decimal(s,sizeof s,tape.mem);label(16,463,SB,SEA,"M");label(40,463,SM,INK,s);
    }else label(16,463,SM,SLATE,"Ctrl+C  Copy     Ctrl+V  Paste");
    if(tape.size)right(782,463,SM,SLATE,"Select a result to use it again");
}
int ui_calc(int event,int arg){
    if(event==DRAW)draw();
    if(event==WHEEL){scroll(-arg);return 1;}
    if(event==ARROW){
        if(arg==KEY_UP&&ui.focus==CALC_HISTORY&&tape.first>0){scroll(-1);return 1;}
        if(arg==KEY_DOWN&&ui.focus==CALC_HISTORY+VISIBLE_RESULTS-1&&tape.first+VISIBLE_RESULTS<tape.size){
            scroll(1);return 1;
        }
    }
    if(event==CLICK){
        if(arg==CALC_COPY){copy_number();return 1;}
        if(arg==CALC_PASTE){paste_number();return 1;}
        if(arg==CALC_CLEAR){memset(tape.row,0,sizeof tape.row);tape.size=tape.first=0;change();return 1;}
        if(arg>=CALC_MEM&&arg<CALC_MEM+4){memory(arg-CALC_MEM);return 1;}
        if(arg>=CALC_HISTORY&&arg<CALC_HISTORY+VISIBLE_RESULTS){
            int j=tape.first+arg-CALC_HISTORY;
            if(j<tape.size)use(tape.row[j].answer);
            return 1;
        }
    }
    int n=-1;
    if(event==CLICK)n=arg-CALC_KEY;
    else if(event==KEY){
        if(ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL]){
            if(arg==KEY_C)copy_number();
            if(arg==KEY_V)paste_number();
            return 1;
        }
        if(arg==KEY_PAGEUP||arg==KEY_PAGEDOWN){scroll(arg==KEY_PAGEUP?-VISIBLE_RESULTS:VISIBLE_RESULTS);return 1;}
        int shift=ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT];
        int c=key_ascii(arg,shift);
        if(arg==KEY_ENTER||arg==KEY_KPENTER)c='=';
        if(arg==KEY_BACKSPACE||arg==KEY_DELETE)n=18;
        if(c=='c'||c=='C')n=0;
        if(c=='*'||arg==KEY_KPASTERISK)c='x';
        if(arg==KEY_KPPLUS)c='+';
        if(arg==KEY_KPMINUS)c='-';
        if(arg==KEY_KPSLASH)c='/';
        if(arg==KEY_KPDOT)c='.';
        if(arg>=KEY_KP7&&arg<=KEY_KP0)c="789-456+1230"[arg-KEY_KP7];
        for(int i=0;i<NITEMS(keys);i++)if(!keys[i][1]&&keys[i][0]==c)n=i;
    }
    if(n>=0&&n<20){
        press(n);change();return 1;
    }
    return 0;
}
int calc_check(void){
    reset();press(12);press(15);press(13);press(19);
    if(strcmp(calc.entry,"3"))return 1;
    press(19);if(strcmp(calc.entry,"5"))return 2;
    reset();press(12);press(3);press(14);press(19);
    if(strcmp(calc.entry,"0.333333"))return 3;
    reset();press(5);press(7);press(4);press(19);
    if(strcmp(calc.entry,"56"))return 4;
    reset();press(12);press(3);press(16);press(19);if(calc.failed!=1)return 5;
    reset();press(13);press(17);press(9);press(7);press(13);press(19);
    if(strcmp(calc.entry,"5"))return 6;
    if(tape.size!=5||strcmp(tape.row[0].answer,"5"))return 7;
    if(parse_number("  -32.125\n")||value()!=-32125000||!parse_number("2.0b")||
       !parse_number("1234567890")||!parse_number(".0000001")||!parse_number("-"))return 8;
    memory(2);reset();memory(1);if(value()!=-32125000)return 9;
    memset(&tape,0,sizeof tape);reset();return 0;
}
