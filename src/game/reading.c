/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Physical keyboard and mouse only. Book pages are laid out using the
 * same proportional bitmap metrics as the hotbar and inventory. */
#include "hud.h"
#include "reading.inc"
#include <stdio.h>
#include <string.h>
enum { PAPER_X=127, PAPER_Y=7, MARGIN=143, FIRST=36, INSET=115, LINES=12, LEAD=10 };
/* This array uses anonymous pages on demand. Even 12800 consecutive
 * returns have a valid last blank line and one final sentinel. */
static uint16_t starts[MAX_PAGES_TEXT+2];
static int rows;
static const char empty[]="";
static int advance(char c){char one[2]={c,0};return 1+measure(one);}
static Volume *active(Game *g){
    int i=g->reading.volume;
    return (unsigned)i<LIBRARY_SIZE?g->world->personal.volumes[i]:NULL;
}
static int wrap(const char *text,int n){
    int at=0,width=0,space=-1;
    starts[0]=0;rows=1;
    while(at<n){
        int c=text[at];
        if(c=='\n'){starts[rows++]=++at;space=-1;width=0;continue;}
        int w=advance(c);
        if(width+w>INSET&&at>starts[rows-1]){
            if(space>=starts[rows-1])at=space+1;
            starts[rows++]=at;
            space=-1;width=0;continue;
        }
        if(c==' ')space=at;
        at++;width+=w;
    }
    starts[rows]=n;return (rows+LINES-1)/LINES;
}
static int row_for(int pos){
    int low=0,high=rows;
    while(low+1<high){
        int m=(low+high)>>1;
        if(starts[m]<=pos)low=m;else high=m;
    }
    return low;
}
static int right_limit(int row){
    return starts[row+1]-(row+1<rows);
}
static int offset(const char *text,int row,int x){
    int i=starts[row],max=right_limit(row);
    while(i<max){
        int w=advance(text[i]);
        if(x<w/2)break;
        x-=w;i++;
    }
    return i;
}
static int caret_x(const char *text,int row,int at){
    int x=0;for(int i=starts[row];i<at;i++)x+=advance(text[i]);
    return x;
}
static void draw_line(int x,int y,const char *s,int from,int past,Pixel c,int caret){
    char line[INSET+2];
    if(past>from&&s[past-1]=='\n')past--;
    int len=limit(past-from,0,INSET+1);
    memcpy(line,s+from,len);line[len]=0;
    flat_text(x,y,line,c,1);
    if(caret>=from&&caret<=past){
        int pos=caret-from;
        line[limit(pos,0,len)]=0;
        hud_box(x+measure(line)+(pos!=0),y-1,1,10,RGB(0x68291c));
    }
}
static void arrow(Game *g,int x,int dir){
    int focus=widget(g,x,157,21,14,ACT_READER,dir>0?PAGE_NEXT:PAGE_PREV,0);
    Pixel c=focus?RGB(0xba331b):RGB(0x673e2c);
    for(int y=-4;y<=4;y++){
        int a=y<0?-y:y;int p=x+10+dir*(5-a);
        hud_box(p-1,164+y,3,1,c);
    }
    hud_box(dir>0?x+4:x+6,163,11,3,c);
}
static void sign_page(Game *g){
    Reader *r=&g->reading;
    text_center(200,32,"Enter Book Title",INK);
    int n=strlen(r->title);wrap(r->title,n);
    for(int i=0;i<rows;i++)
        draw_line(MARGIN,50+i*10,r->title,starts[i],starts[i+1],BLACK,i==rows-1?n:-1);
    char who[32];snprintf(who,sizeof who,"by %.16s",g->player_name);
    text_center(200,111,who,RGB(0x713524));
    flat_text(MARGIN,132,"You can't edit this",INK,1);
    flat_text(MARGIN,143,"book after signing.",INK,1);
    button(g,106,194,110,20,"Sign and Close",ACT_READER,PAGE_SEAL);
    button(g,220,194,74,20,"Cancel",ACT_READER,PAGE_CANCEL);
}
void reading_view(Game *g){
    Reader *r=&g->reading;Volume *v=active(g);
    for(int j=0;j<90;j++)for(int i=0;i<73;i++){
        Pixel p=sheet[j*73+i];
        if(p)hud_box(PAPER_X+2*i,PAPER_Y+2*j,2,2,p);
    }
    if(r->signing){sign_page(g);return;}
    const char *text=v?v->text:empty;
    int pages=wrap(text,v?v->len:0);
    int row=row_for(r->cursor);
    if(!r->readonly)r->page=row/LINES;
    r->page=limit(r->page,0,pages-1);
    if(r->stand>=0)store_book_level(g,r->page,pages);
    int top=r->page*LINES,end=limit(top+LINES,0,rows);
    char msg[48];snprintf(msg,sizeof msg,"Page %d of %d",r->page+1,pages);
    flat_text(257-measure(msg),21,msg,INK,1);
    for(int i=top;i<end;i++){
        draw_line(MARGIN,FIRST+(i-top)*LEAD,text,starts[i],starts[i+1],BLACK,
            !r->readonly&&i==row?r->cursor:-1);
    }
    if(!r->readonly)widget(g,MARGIN-2,FIRST-3,120,LINES*LEAD+3,ACT_READER,PAGE_EDIT,0);
    if(r->page>0)arrow(g,141,-1);
    if(r->page+1<pages)arrow(g,238,1);
    if(!r->readonly){
        button(g,111,194,87,20,"Sign",ACT_READER,PAGE_SIGN);
        button(g,202,194,87,20,"Done",ACT_READER,PAGE_DONE);
        shadow_box(94,219,212,15,24);
        hud_mid(200,223,"Ctrl+S  Sign     Esc  Done     PgUp / PgDn",PAPER,1);
    }else{
        if(r->stand>=0){
            button(g,110,194,88,20,"Take Book",ACT_READER,PAGE_TAKE);
            button(g,202,194,88,20,"Done",ACT_READER,PAGE_DONE);
        }else button(g,126,194,148,20,"Done",ACT_READER,PAGE_DONE);
        if(v&&v->signed_text){
            char info[78];snprintf(info,sizeof info,"%.35s   by %.16s",v->title,v->author);
            shadow_box(193-measure(info)/2,219,14+measure(info),15,24);
            hud_mid(200,223,info,WHITE,1);
        }
    }
}
static void move_page(Game *g,int move){
    Reader *r=&g->reading;
    Volume *v=active(g);if(!v)return;
    int pages=wrap(v->text,v->len);
    int row=row_for(r->cursor);
    int page=r->readonly?r->page:row/LINES;
    int next=limit(page+move,0,pages-1);
    if(next!=page)r->cursor=starts[next*LINES];
    r->page=next;
    if(r->stand>=0)store_book_level(g,r->page,pages);
}
void page_action(Game *g,int what){
    if(g->menu!=READING)return;
    Reader *r=&g->reading;Volume *v=active(g);event_dirty();
    if(what==PAGE_DONE){book_close(g);return;}
    if(what==PAGE_CANCEL){r->signing=0;return;}
    if(what==PAGE_TAKE&&r->stand>=0){
        if(take_lectern_book(g,r->stand))book_close(g);
        return;
    }
    if(!v)return;
    if(what==PAGE_PREV||what==PAGE_NEXT){
        if(!r->signing)move_page(g,what==PAGE_NEXT?1:-1);
        return;
    }
    if(r->readonly||v->signed_text)return;
    if(what==PAGE_SIGN){r->signing=1;return;}
    if(what==PAGE_SEAL&&r->signing){
        char *title=r->title;
        while(*title==' ')title++;
        int n=strlen(title);while(n&&title[n-1]==' ')n--;
        if(!n){last_message(g,"Enter a title first");return;}
        Stack *s=selected(g);
        if(s->kind!=QUILL||s->style!=r->volume+1)return;
        memcpy(v->title,title,n);v->title[n]=0;
        snprintf(v->author,sizeof v->author,"%.16s",g->player_name[0]?g->player_name:"Explorer");
        v->signed_text=1;s->kind=WRITTEN;g->auto_save=1;
        book_close(g);last_message(g,"Book signed");return;
    }
    if(what==PAGE_EDIT&&!r->signing){
        int pages=wrap(v->text,v->len);
        int line=limit(r->page,0,pages-1)*LINES+limit((g->mouse_y-FIRST)/LEAD,0,LINES-1);
        r->cursor=offset(v->text,limit(line,0,rows-1),g->mouse_x-MARGIN);
    }
}
void book_key(Game *g,unsigned code,int value){
    const unsigned char *keys=keys_now();
    int ctrl=keys[KEY_LEFTCTRL]||keys[KEY_RIGHTCTRL];
    int enter=code==KEY_ENTER||code==KEY_KPENTER;
    int c=key_ascii(code,keys[KEY_LEFTSHIFT]||keys[KEY_RIGHTSHIFT]);
    Volume *v=active(g);Reader *r=&g->reading;
    if(r->signing){
        if(enter){if(value==1)page_action(g,PAGE_SEAL);return;}
        int n=strlen(r->title);
        if(code==KEY_BACKSPACE&&n)r->title[n-1]=0;
        else if(c>=32&&n<BOOK_TITLE){r->title[n]=c;r->title[n+1]=0;}
        return;
    }
    if(code==KEY_PAGEUP||code==KEY_PAGEDOWN){move_page(g,code==KEY_PAGEUP?-1:1);return;}
    if(r->readonly||!v||v->signed_text){
        if(code==KEY_LEFT||code==KEY_UP)move_page(g,-1);
        else if(code==KEY_RIGHT||code==KEY_DOWN||code==KEY_SPACE)move_page(g,1);
        else if(enter)page_action(g,PAGE_DONE);
        else if(code==KEY_T&&r->stand>=0)page_action(g,PAGE_TAKE);
        return;
    }
    if(ctrl&&code==KEY_S){page_action(g,PAGE_SIGN);return;}
    if(ctrl&&enter){page_action(g,PAGE_DONE);return;}
    int at=limit(r->cursor,0,v->len);
    if(code==KEY_LEFT){r->cursor=ctrl?0:limit(at-1,0,v->len);return;}
    if(code==KEY_RIGHT){r->cursor=ctrl?v->len:limit(at+1,0,v->len);return;}
    if(code==KEY_UP||code==KEY_DOWN||code==KEY_END){
        wrap(v->text,v->len);
        int row=row_for(at);
        if(code==KEY_END)r->cursor=right_limit(row);
        else r->cursor=offset(v->text,limit(row+(code==KEY_DOWN?1:-1),0,rows-1),caret_x(v->text,row,at));
        return;
    }
    if(code==KEY_BACKSPACE||code==KEY_DELETE){
        if(code==KEY_BACKSPACE)at--;
        if(at<0||at>=v->len)return;
        memmove(v->text+at,v->text+at+1,v->len-at);
        v->len--;r->cursor=at;
        memset(v->text+v->len,0,4-(v->len&3));
    }else if(enter||(!ctrl&&c>=32&&c<=126)){
        if(v->len==MAX_PAGES_TEXT){last_message(g,"Book is full");return;}
        memmove(v->text+at+1,v->text+at,v->len-at+1);
        v->text[at]=enter?'\n':c;
        v->len++;r->cursor=at+1;
        memset(v->text+v->len,0,4-(v->len&3));
    }else return;
    g->auto_save=1;
}
