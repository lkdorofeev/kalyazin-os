/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Native implementation of the supplied Mineclonia banner and loom rules.
 * Keep immutable 24-byte layer lists, shared across stacks and realms.
 * New designs are interned only after the player takes the output. */
#include "play.h"
#include "cloth.inc"
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(Silk)==24,"silk section size");
int fabric_color(Kind k){
    if(banner(k))return k-BANNER;
    if(shield_item(k)){
        k=base_kind(k);
        for(int j=0;j<16;j++)if(k==cloth_colors[j].shield)return j;
    }
    return -1;
}
int layer_count(const Silk *s){
    int n=0;
    if(s)while(n<SILK_LAYERS&&s->layer[n])n++;
    return n;
}
int silk_valid(const Silk *s){
    if(!s||!s->layer[0])return 0;
    int count=layer_count(s);
    for(int j=0;j<count;j++){
        unsigned k=s->layer[j]>>4;
        if(!k||k>MOTIFS)return 0;
    }
    for(int j=count;j<SILK_LAYERS;j++)if(s->layer[j])return 0;
    return 1;
}
const Silk *silk_of(const Level *w,Stack stack){
    unsigned id=stack.style;
    return w&&id&&id<=w->personal.fabric.n?w->personal.fabric.v+id-1:NULL;
}
static int pattern_id(const Level *w,const Silk *s){
    if(!s->layer[0])return 0;
    const Designs *d=&w->personal.fabric;
    for(unsigned i=0;i<d->n;i++)if(!memcmp(s,d->v+i,sizeof *s))return i+1;
    return d->n<SILK_LIMIT?(int)d->n+1:-1;
}
int silk_store(Level *w,const Silk *s,unsigned style){
    Designs *d=&w->personal.fabric;
    if(!style)return !s->layer[0];
    if(!silk_valid(s)||style>SILK_LIMIT||style>d->n+1)return 0;
    if(style<=d->n)return !memcmp(d->v+style-1,s,sizeof *s);
    if(d->cap<=d->n){
        unsigned next=d->cap?d->cap*2:8;
        if(next>SILK_LIMIT)next=SILK_LIMIT;
        Silk *v=realloc(d->v,next*sizeof *v);if(!v)return 0;
        d->cap=next;d->v=v;
    }
    d->v[d->n++]=*s;return 1;
}
/* In world space a 4x4 Bayer matrix represents translucent gradients
 * in the indexed atlas. Previews keep the whole 5-bit coverage value. */
int fabric_pixel(const Silk *s,int color,int x,int y,int indexed){
    static const uint8_t bayer[]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    if((unsigned)color>=16||(unsigned)x>=20||(unsigned)y>=40)return 0;
    int d=2*bayer[(y&3)*4+(x&3)]+1;
    Pixel rgb=cloth_colors[color].rgb;
    if(s)for(int j=0;j<SILK_LAYERS&&s->layer[j];j++){
        unsigned k=(s->layer[j]>>4)-1,c=s->layer[j]&15;
        if(k>=MOTIFS)break;
        int weight=motifs[k].alpha[y*20+x];
        if(!weight)continue;
        if(indexed){if(weight>d)color=c;continue;}
        uint32_t fg=cloth_colors[c].rgb;
        if(weight==32)rgb=fg;
        else{
            int rb=(fg&0xf81f)*weight+(rgb&0xf81f)*(32-weight);
            int g=(fg&0x07e0)*weight+(rgb&0x07e0)*(32-weight);
            rgb=((rb>>5)&0xf81f)|((g>>5)&0x07e0);
        }
    }
    return indexed?cloth_colors[color].index:rgb;
}
static int append_layer(Level *w,Stack stack,int dye,int motif,Silk *out){
    if(!banner(stack.kind)||(unsigned)dye>=16||(unsigned)motif>=MOTIFS)return 0;
    const Silk *existing=silk_of(w,stack);
    if(stack.style&&!existing)return 0;
    int n=layer_count(existing);if(n>=SILK_LAYERS)return 0;
    *out=existing?*existing:(Silk){0};
    out->layer[n]=((motif+1)<<4)|dye;return 1;
}
static int dye_item(Kind k){return (unsigned)(k-BLACK_DYE)<16;}
int silk_grid(Game *g,int size){
    if(size!=3)return 0;
    int a=-1,b=-1,dye=-1,pattern=0,sig=0;
    for(int i=0;i<9;i++){
        Kind k=g->grid[i].kind;if(!k)continue;
        if(banner(k)){
            if(a<0)a=i;else if(b<0)b=i;else return 0;
        }else if(dye_item(k)){
            if(dye>=0&&dye!=k-BLACK_DYE)return 0;
            dye=k-BLACK_DYE;pattern|=1<<i;
        }else if(!sig)sig=k;else return 0;
    }
    if(a<0)return 0;
    Stack result=g->grid[a];result.n=1;
    if(b>=0){
        if(dye!=-1||sig||result.kind!=g->grid[b].kind||
            !!g->grid[b].style==!!result.style)return 0;
        int source=result.style?a:b;
        if(!silk_of(g->world,g->grid[source]))return 0;
        result.style=g->grid[source].style;
        g->loom.keep=source+1; /* the original is a reusable template */
    }else{
        if(dye<0)return 0;
        int k=0;
        while(k<MOTIFS&&(sig?motifs[k].source!=sig:motifs[k].shape!=pattern))k++;
        if(!append_layer(g->world,result,dye,k,&g->loom.pending))return 0;
        int id=pattern_id(g->world,&g->loom.pending);
        if(id<0)return 0;
        result.style=id;
    }
    g->result=result;return 1;
}
static int from_template(Kind k){
    if(!pattern_item(k))return -1;
    for(int j=BASIC_MOTIFS;j<MOTIFS;j++)if(motifs[j].card==k)return j;
    return -1;
}
int loom_select(Game *g,int slot){
    Weave *m=&g->loom;
    if(slot<0){
        if(slot==-1)m->banner=-1;
        else if(slot==-2)m->dye=-1;
        else if(slot==-3){m->card=-1;m->motif=m->page=0;}
        else return 0;
        return 1;
    }
    if(slot>=BAG)return 0;
    Kind k=g->bag[slot].kind;
    if(banner(k))m->banner=slot;
    else if(dye_item(k))m->dye=slot;
    else if(pattern_item(k)){
        if(slot==m->card){m->card=-1;m->page=m->motif=0;}
        else{m->card=slot;m->motif=from_template(k);m->page=0;}
    }else return 0;
    return 1;
}
int weave_open(Game *g){
    Weave *m=&g->loom;
    *m=(Weave){.banner=-1,.dye=-1,.card=-1};
    for(int i=0;i<BAG;i++){
        if(m->banner<0&&banner(g->bag[i].kind))m->banner=i;
        if(m->dye<0&&dye_item(g->bag[i].kind))m->dye=i;
    }
    loom_select(g,g->player.slot);go_menu(g,WEAVING);return 1;
}
int weave_take(Game *g){
    Weave *m=&g->loom;
    if(g->menu!=WEAVING||station_at(g)!=LOOM)return 0;
    if((unsigned)m->banner>=BAG||!banner(g->bag[m->banner].kind)){last_message(g,"Choose a banner");return 0;}
    if((unsigned)m->dye>=BAG||!dye_item(g->bag[m->dye].kind)){last_message(g,"Choose a dye");return 0;}
    if(m->card<0?(unsigned)m->motif>=BASIC_MOTIFS:
       (unsigned)m->card>=BAG||m->motif!=from_template(g->bag[m->card].kind))return 0;
    Stack result=g->bag[m->banner];result.n=1;
    Silk design;
    if(!append_layer(g->world,result,g->bag[m->dye].kind-BLACK_DYE,m->motif,&design)){
        last_message(g,"This banner has 12 layers");return 0;
    }
    int id=pattern_id(g->world,&design);
    if(id<0){last_message(g,"The design album is full");return 0;}
    result.style=id;
    Stack bag[BAG];memcpy(bag,g->bag,sizeof bag);
    if(!g->creative){take(&bag[m->banner],1);take(&bag[m->dye],1);}
    int slot=m->banner;
    if(!bag[slot].kind)bag[slot]=result;
    else{
        if(!add_stack(bag,BAG,result)){last_message(g,"Make room for the banner");return 0;}
        slot=0;while(slot<BAG&&!same_item(bag[slot],result))slot++;
        if(slot==BAG)return 0;
    }
    if(!silk_store(g->world,&design,id))return 0;
    memcpy(g->bag,bag,sizeof bag);m->banner=slot;
    if(!dye_item(g->bag[m->dye].kind))m->dye=-1;
    g->auto_save=1;g->message_until=0;play_sfx(FX_CRAFT);return 1;
}
int wash_banner(Game *g,Aim a){
    Stack s=*selected(g);int n=a.kind-CAULDRON;
    if(!banner(s.kind)||!s.style||n<1||n>12||((n-1)&3)==1||((n-1)&3)==2)return 0;
    const Silk *stored=silk_of(g->world,s);if(!stored)return 0;
    Silk next=*stored;int count=layer_count(stored);if(!count)return 0;
    next.layer[count-1]=0;
    int id=pattern_id(g->world,&next);if(id<0)return 1;
    Stack bag[BAG];memcpy(bag,g->bag,sizeof bag);
    take(bag+g->player.slot,1);s.n=1;s.style=id;
    if(!add_stack(bag,BAG,s)){last_message(g,"Make room for the banner");return 1;}
    if(!silk_store(g->world,&next,id))return 1;
    if(!g->creative&&!place(g->world,a.x,a.y,a.z,n<=4?CAULDRON:a.kind-4))return 1;
    memcpy(g->bag,bag,sizeof bag);g->auto_save=1;g->swing=6;play_sfx(FX_SWIM);return 1;
}
int raise_banner(Game *g,Aim a){
    Level *w=g->world;Stack *s=selected(g);
    int x=a.px,y=a.py,z=a.pz;
    if(!banner(s->kind)||!a.valid||!solid(a.kind)||y<a.y||!within(w,x,y,z)||!(item[block(w,x,y,z)].flags&BUILD_OVER))return 0;
    int standing=y>a.y;
    if(standing&&block(w,x,y+1,z))return 0;
    int turn=standing?((g->player.yaw+512)>>10)&3:a.x>x?1:a.x<x?3:a.z>z?0:2;
    int pos=address(w,x,y,z),slot=store_at(w,pos,1);
    if(slot<0)return 0;
    Store *holder=&w->stores[slot];
    if(!place(w,x,y,z,standing?STANDING_FLAG:HANGING_FLAG)){*holder=(Store){0};return 0;}
    if(turn&&!aim_shape(w,x,y,z,turn)){place(w,x,y,z,0);*holder=(Store){0};return 0;}
    holder->cells[0]=*s;holder->cells[0].n=1;
    if(!g->creative)take(s,1);
    g->swing=6;g->auto_save=1;play_sfx(FX_WOOD);return 1;
}
int take_banner(Game *g,int x,int y,int z){
    Level *w=g->world;
    if(!flag_node(block(w,x,y,z)))return 0;
    int i=store_at(w,address(w,x,y,z),0);
    Stack s=i>=0?w->stores[i].cells[0]:(Stack){0};
    if(!place(w,x,y,z,0))return 0;
    chart_erase_banner(g,x,y,z);
    if(i>=0)w->stores[i]=(Store){0};
    if(!g->creative&&banner(s.kind)&&!add_stack(g->bag,BAG,s))
        spawn_drop(g,(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF},s);
    g->swing=6;g->auto_save=1;play_sfx(FX_WOOD);return 1;
}
