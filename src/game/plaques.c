/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Mounted signboards and item frames. Their plank and rim geometry is
 * cached in the normal mesh. Text and contents have their own depth-tested
 * quads. Keep the old 27-slot storage format across frontier column swaps. */
#include "play.h"
#include <stdlib.h>
#include <string.h>

static const Kind hanging_item[SIGN_TYPES]={
    HANG_SIGN,2384,2385,2386,2387,2388,2389,2390,2391,2392,2393,2406
};
int sign_wood(Kind k){
    if(k>=WALL_SIGN)return k-WALL_SIGN;
    if(k>=POST_SIGN)return k-POST_SIGN;
    if(k==2406)return 11;
    if(k>=HANG_SIDE)return k-HANG_SIDE;
    if(k>=2384)return k-2383;
    return k>=HANG_FIXED?k-HANG_FIXED:0;
}
Kind sign_item(Kind k){
    if(!is_sign(k))return 0;
    int i=sign_wood(k);
    return k<POST_SIGN?hanging_item[i]:WALL_SIGN+i;
}
Plaque *sign_text(Level *w,const Store *s){
    int n=s->heat-1;return (unsigned)n<SIGN_COUNT?w->personal.signs[n]:NULL;
}
void release_sign(Level *w,int p){
    int i=store_at(w,p,0);if(i<0)return;
    Store *s=w->stores+i;
    int n=s->heat-1;
    if((unsigned)n<SIGN_COUNT){free(w->personal.signs[n]);w->personal.signs[n]=NULL;}
    *s=(Store){0};
}
static Plaque *get_paper(Level *w,Store *s){
    Plaque *p=sign_text(w,s);if(p)return p;
    for(int j=0;j<SIGN_COUNT;j++)if(!w->personal.signs[j]){
        p=calloc(1,sizeof *p);if(!p)return NULL;
        w->personal.signs[j]=p;s->heat=j+1;return p;
    }
    return NULL;
}
void mounted_form(Kind k,unsigned turn,Shape *out){
    Box *b=out->box;
    if(k==STANDING_FLAG){
        *b++=(Box){{7,0,7},{9,16,9}};
    }else if(k==HANGING_FLAG){
        *b++=(Box){{3,0,13},{13,16,15}};
    }else if(k==PAINTING){
        *b++=(Box){{0,0,15},{16,16,16}};
    }else if(in_frame(k)){
        *b++=turn==4?(Box){{1,0,1},{15,1,15}}:turn==5?(Box){{1,15,1},{15,16,15}}:
                     (Box){{1,1,15},{15,15,16}};
    }else if(k>=WALL_SIGN){
        *b++=(Box){{0,4,14},{16,12,16}};
    }else if(k>=POST_SIGN){
        *b++=(Box){{0,8,7},{16,16,9}};
        *b++=(Box){{7,0,7},{9,8,9}};
    }else{
        *b++=(Box){{1,2,7},{15,11,9}};
        int support=k>=HANG_SIDE&&k!=2406;
        int attached=k>=HANG_FIXED&&k<2384;
        if(support)*b++=(Box){{0,14,7},{16,16,9}};
        if(attached){
            *b++=(Box){{3,11,7},{5,13,9}};
            *b++=(Box){{11,11,7},{13,13,9}};
            *b++=(Box){{5,13,7},{7,15,9}};
            *b++=(Box){{9,13,7},{11,15,9}};
            *b++=(Box){{7,15,7},{9,16,9}};
        }else{
            *b++=(Box){{3,11,7},{4,support?14:16,9}};
            *b++=(Box){{12,11,7},{13,support?14:16,9}};
        }
    }
    out->n=b-out->box;out->turn=turn<4?turn:0;
    static const uint8_t rot[]={4,0,5,1};
    if(out->turn)for(int j=0;j<out->n;j++)out->box[j]=rotate_box(out->box[j],rot[turn]);
}
static void touch_sign(Game *g,Store *s){
    clear_overlays();
    mark_column(g->world,s->pos-1);g->world->wiring.dirty=1;
    g->auto_save=1;g->swing=6;
}
static int sign_side(Game *g,Store *s){
    Level *w=g->world;int x,y,z;
    if(!located(w,s->pos-1,&x,&y,&z)||w->blocks[s->pos-1]>=WALL_SIGN)return 0;
    int dx=g->player.at.x-UNIT(x)-HALF,dz=g->player.at.z-UNIT(z)-HALF;
    unsigned turn=heading(w,s->pos-1)&3;
    return (turn==0?dz:turn==1?dx:turn==2?-dz:-dx)>0;
}
static int open_sign(Game *g,int slot){
    Level *w=g->world;Store *s=w->stores+slot;
    Plaque *p=get_paper(w,s);
    if(!p){last_message(g,"No space for more signs");return 1;}
    int side=sign_side(g,s);
    g->writing=(SignEdit){.slot=slot,.side=side,.draft=p->side[side],.caret=strlen(p->side[side].line[0])};
    go_menu(g,SIGN_EDIT);return 1;
}
void board_close(Game *g,int save){
    if(g->menu!=SIGN_EDIT)return;
    SignEdit *e=&g->writing;
    if(save&&(unsigned)e->slot<MAX_STORES){
        Store *s=g->world->stores+e->slot;Plaque *p=sign_text(g->world,s);
        if(p&&!p->wax&&(unsigned)(s->pos-1)<(unsigned)g->world->count&&is_sign(g->world->blocks[s->pos-1])){
            p->side[e->side]=e->draft;touch_sign(g,s);play_sfx(FX_WOOD);
        }
    }
    *e=(SignEdit){0};go_menu(g,PLAY);
}
int hang_board(Game *g,Aim a,int x,int y,int z){
    Level *w=g->world;Kind k=selected(g)->kind;
    if(flag_node(k))return 0;
    if(k==PAINTING)return open_gallery(g,a,x,y,z);
    if(!a.valid||!mounted(k)||!within(w,x,y,z)||!(item[block(w,x,y,z)].flags&BUILD_OVER))return 0;
    int p=address(w,x,y,z);
    if(p<0||(!solid(a.kind)&&!is_sign(a.kind)&&a.kind!=1356))return 0;
    int turn=a.x>x?1:a.x<x?3:a.z>z?0:a.z<z?2:a.y<y?4:5;
    if(!in_frame(k)){
        int id=sign_wood(k);
        if(k>=POST_SIGN){
            if(turn==5)return 0;
            k=(turn==4?POST_SIGN:WALL_SIGN)+id;
        }else{
            if(turn==4)return 0;
            k=turn<4?HANG_SIDE+id:is_sign(a.kind)||a.kind==1356?HANG_FIXED+id:hanging_item[id];
        }
        if(turn>=4)turn=((g->player.yaw+512)>>10)&3;
    }
    int slot=store_at(w,p,1);
    if(slot<0){last_message(g,"No room for another display nearby");return 0;}
    Store *s=w->stores+slot;
    if(!place(w,x,y,z,k)){*s=(Store){0};return 0;}
    if(turn&&!aim_shape(w,x,y,z,turn)){place(w,x,y,z,0);*s=(Store){0};return 0;}
    if(!g->creative)take(selected(g),1);
    touch_sign(g,s);play_sfx(FX_WOOD);
    if(is_sign(k))return open_sign(g,slot);
    return 1;
}
int frame_signal(Level *w,int p){
    int i=store_at(w,p,0);
    if(i<0)return ship_rack(w,p);
    return !w->stores[i].cells[0].kind?0:1+(w->stores[i].progress&7);
}
int drop_art(Game *g,int p,Vec at){
    int pristine=ship_rack(g->world,p);
    int i=store_at(g->world,p,pristine);
    if(i<0){
        if(pristine)last_message(g,"No room for a display");
        return pristine;
    }
    Store *s=g->world->stores+i;
    if(!s->cells[0].kind)return 0;
    if(!add_stack(g->bag,BAG,s->cells[0]))spawn_drop(g,at,s->cells[0]);
    s->cells[0]=(Stack){0};s->progress=0;
    touch_sign(g,s);play_sfx(FX_POP);return 1;
}
int board_use(Game *g,Aim a,int sneak){
    if(!a.valid||!mounted(a.kind))return 0;
    Level *w=g->world;Stack *hand=selected(g);Kind k=hand->kind;
    if(block(w,a.x,a.y,a.z)!=a.kind)return 0;
    if(flag_node(a.kind)){
        if(sneak&&!k)return take_banner(g,a.x,a.y,a.z);
        if(!sneak&&k==FILLED_MAP)return chart_banner(g,a,*hand);
        if(!sneak&&!k&&g->extra.pack.offhand.kind==FILLED_MAP)
            return chart_banner(g,a,g->extra.pack.offhand);
        return 0;
    }
    if(a.kind==PAINTING){
        int id=picture_at(w,a.x,a.y,a.z,NULL);
        if(id>=0)last_message(g,collection[id].title);
        return 1;
    }
    int p=address(w,a.x,a.y,a.z),slot=store_at(w,p,1);
    if(slot<0){last_message(g,"No room for a display");return 1;}
    Store *s=w->stores+slot;
    if(in_frame(a.kind)){
        if(sneak&&!k)return drop_art(g,p,g->player.at);
        if(s->cells[0].kind)s->progress=(s->progress+(sneak?7:1))&7;
        else if(k){
            s->cells[0]=*hand;s->cells[0].n=1;
            /* A unique payload may never be cloned, even in creative. */
            if(!g->creative||((k==QUILL||crate_base[k])&&hand->style))take(hand,1);
        }else return 1;
        touch_sign(g,s);play_sfx(FX_CLICK);return 1;
    }
    if(sneak&&k&&(item[k].flags&NODE))return 0;
    Plaque *q=get_paper(w,s);
    if(!q){last_message(g,"No space for more signs");return 1;}
    if(q->wax){last_message(g,"This sign is sealed with wax");return 1;}
    Lettering *side=q->side+sign_side(g,s);
    if(k==COMB)q->wax=1;
    else if(k==GLOW_INK||k==INK_SAC){
        if(side->glow==(k==GLOW_INK))return 1;
        side->glow=k==GLOW_INK;
    }else if(k>=BLACK_DYE&&k<=YELLOW_DYE){
        if(k==WHITE_DYE){side->glow=0;side->tint=0;}
        else if(side->tint==k-BLACK_DYE)return 1;
        else side->tint=k-BLACK_DYE;
    }else return open_sign(g,slot);
    if(!g->creative)take(hand,1);
    touch_sign(g,s);play_sfx(FX_CLICK);return 1;
}
