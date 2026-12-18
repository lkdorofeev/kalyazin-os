/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Four centered lines on an actual plank from the chosen wood set. */
#include "hud.h"
#include "lettering.inc"
#include <string.h>
enum { LEFT_X=72, TOP_Y=43, FIRST_Y=57, LINE_STEP=26 };
static int prefix(const char *s,int n){
    char line[SIGN_CHARS+1];
    memcpy(line,s,n);line[n]=0;return n?2+2*measure(line):0;
}
static int start_x(const char *s){return 200-measure(s);}
void sign_view(Game *g){
    SignEdit *e=&g->writing;
    Store *s=g->world->stores+e->slot;
    if((unsigned)(s->pos-1)>=(unsigned)g->world->count)return;
    Kind k=g->world->blocks[s->pos-1];if(!is_sign(k))return;
    int tile=node_tile(3365+sign_wood(k),4)-1;
    hud_mid(200,13,"Edit Sign Message",WHITE,2);
    shadow_box(LEFT_X+3,TOP_Y+3,256,128,22);
    for(int j=0;j<16;j++)for(int i=0;i<32;i++){
        int index=j*16+(i&15);
        Pixel col=tile>=0&&(scene->detail&1)?scene->palette[scene->textures[tile][index]]:RGB(0xbb935a);
        hud_box(LEFT_X+8*i,TOP_Y+8*j,8,8,col);
    }
    edge(LEFT_X-1,TOP_Y-1,258,130,RGB(0x352019));
    Lettering *b=&e->draft;
    Pixel color=(b->glow?bright_rgb:ink_rgb)[b->tint];
    for(int j=0;j<SIGN_LINES;j++){
        int y=FIRST_Y+LINE_STEP*j;
        const char *line=b->line[j];int x=start_x(line);
        if(b->glow)flat_text(x+1,y+1,line,RGB(0x342f25),2);
        flat_text(x,y,line,color,2);
        if(e->row==j){
            int a=x+prefix(line,e->caret);
            hud_box(a,y-2,2,19,color);
            flat_text(LEFT_X+7,y,">",color,2);
            flat_text(LEFT_X+238,y,"<",color,2);
        }
        widget(g,LEFT_X,y-5,256,24,ACT_SIGN,j,0);
    }
    button(g,94,181,102,21,"Done",ACT_SIGN,4);
    button(g,204,181,102,21,"Cancel",ACT_SIGN,5);
    hud_mid(200,209,"Enter  Next line     Ctrl+S  Save     Esc  Cancel",WHITE,1);
}
void sign_action(Game *g,int op){
    if(op>=4){board_close(g,op==4);return;}
    if(op<0)return;
    SignEdit *e=&g->writing;
    e->row=op;
    char *s=e->draft.line[op];int x=g->mouse_x-start_x(s);
    e->caret=0;
    while(s[e->caret]&&2*x>prefix(s,e->caret)+prefix(s,e->caret+1))e->caret++;
}
void sign_key(Game *g,unsigned code,int value){
    if(!value)return;
    const unsigned char *keys=keys_now();
    int ctrl=keys[KEY_LEFTCTRL]||keys[KEY_RIGHTCTRL];
    int shift=keys[KEY_LEFTSHIFT]||keys[KEY_RIGHTSHIFT];
    SignEdit *e=&g->writing;
    char *s=e->draft.line[e->row];int n=strlen(s),at=e->caret;
    if((ctrl&&code==KEY_S)||code==KEY_KPENTER){board_close(g,1);return;}
    if(code==KEY_UP||code==KEY_DOWN||code==KEY_ENTER||code==KEY_TAB){
        if(code==KEY_ENTER&&e->row==3){board_close(g,1);return;}
        e->row=(e->row+(code==KEY_UP||(shift&&code==KEY_TAB)?3:1))&3;
        e->caret=strlen(e->draft.line[e->row]);return;
    }
    if(code==KEY_END){e->caret=n;return;}
    if(code==KEY_LEFT){e->caret=ctrl?0:limit(at-1,0,n);return;}
    if(code==KEY_RIGHT){e->caret=ctrl?n:limit(at+1,0,n);return;}
    if(code==KEY_BACKSPACE||code==KEY_DELETE){
        if(code==KEY_BACKSPACE)at--;
        if(at>=0&&at<n){memmove(s+at,s+at+1,n-at);e->caret=at;}
        else if(at<0&&e->row){e->row--;e->caret=strlen(e->draft.line[e->row]);}
        return;
    }
    int c=key_ascii(code,shift);
    if(c<32||c>126||ctrl)return;
    if(n>=SIGN_CHARS){
        if(e->row>=3||at!=n||e->draft.line[e->row+1][0])return;
        s=e->draft.line[++e->row];at=n=0;
    }
    memmove(s+at+1,s+at,n-at+1);s[at]=c;e->caret=at+1;
}


#include <stdio.h>
static void thumbnail(int x,int y,const Picture *a){
    int longside=a->width>a->height?a->width:a->height;
    int width=32*a->width/longside,height=32*a->height/longside;
    x+=16-width/2;y+=16-height/2;
    edge(x-1,y-1,width+2,height+2,RGB(0x26201c));
    for(int j=0;j<height;j++){
        int py=(j*16*a->height*a->density)/height;
        for(int i=0;i<width;i++){
            int px=(i*16*a->width*a->density)/width;
            const uint8_t *tile=canvas_tiles[a->first+(py>>4)*a->width*a->density+(px>>4)];
            view[(y+j)*400+x+i]=scene->palette[tile[(py&15)*16+(px&15)]];
        }
    }
}
void gallery_view(Game *g){
    bevel(11,17,378,202);
    flat_text(23,27,"Paintings",INK,1);
    int selected_id=g->selected;
    int focused=-1;
    for(int j=0;j<PICTURES;j++){
        int x=21+40*(j%9),y=44+40*(j/9);
        const Picture *a=collection+j;
        int hot=widget(g,x,y,38,38,ACT_CANVAS,j,0);
        if(hot)focused=j;
        hud_box(x,y,38,38,RGB(0x8b8b8b));
        edge(x,y,38,38,hot?WHITE:RGB(0x454545));
        thumbnail(x+3,y+3,a);
        if(!(g->gallery.space>>j&1))shadow_box(x+2,y+2,34,34,20);
        if(hot)edge(x+1,y+1,36,36,WHITE);
    }
    button(g,361,23,16,16,"x",ACT_BACK,0);
    if(focused<0)focused=g->guide_focus>=0&&g->guide_focus<PICTURES?g->guide_focus:0;
    if(selected_id>=0)g->guide_focus=focused;
    const Picture *a=collection+focused;
    char title[81];snprintf(title,sizeof title,"%s   (%d x %d)",a->title,a->width,a->height);
    text_center(200,173,title,INK);
    int fits=(g->gallery.space>>focused)&1;
    button(g,130,188,140,20,fits?"Hang Painting":"Needs more room",ACT_CANVAS,focused);
}
