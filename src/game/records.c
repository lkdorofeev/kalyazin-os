/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Gameplay state and disc timing stay independent of the optional sound
 * device. A silent game runs the very same hopper and comparator updates. */
#include "play.h"
#include "music.inc"
#include "notes.inc"
#include <stdio.h>

Kind rare_record(Game *g){
    unsigned n=random_u(g)%6;
    for(int i=0;i<SONGS;i++)if(records[i].creeper&&!n--)return FIRST_DISC+i;
    return FIRST_DISC;
}
int disc_signal(const Store *s){
    const Song *r=s?song(s->cells[0].kind):NULL;
    return r?r->signal:0;
}
static void touched(Level *w,Store *s){
    w->edited=1;mark_column(w,s->pos-1);w->wiring.dirty=1;
}
int insert_record(Level *w,Store *s,Stack add){
    if(!song(add.kind)||add.n!=1||s->cells[0].kind||!valid_stack(add))return 0;
    s->cells[0]=add;s->recipe=add.kind;s->heat=0;s->progress=1;touched(w,s);
    return 1;
}
int play_record(Game *g,Aim a){
    Level *w=g->world;
    if(!a.valid||block(w,a.x,a.y,a.z)!=JUKEBOX)return 0;
    int p=address(w,a.x,a.y,a.z),slot=store_at(w,p,1);
    if(slot<0){last_message(g,"No free storage nearby");return 1;}
    Store *s=w->stores+slot;
    if(s->cells[0].kind){
        Stack old=s->cells[0];
        if(!add_stack(g->bag,BAG,old))
            spawn_drop(g,(Vec){UNIT(a.x)+HALF,UNIT(a.y+1)+HALF,UNIT(a.z)+HALF},old);
        *s=(Store){.pos=p+1};touched(w,s);
        if(g->turntable==slot+1)g->turntable=0;
        last_message(g,"Disc ejected");play_sfx(FX_POP);
    }else{
        Stack add=*selected(g);add.n=1;
        if(!insert_record(w,s,add)){last_message(g,"Insert a music disc");return 1;}
        take(selected(g),1);
        const Song *r=song(add.kind);
        char text[96];snprintf(text,sizeof text,"Now playing   %s  -  %s",r->artist,r->title);
        last_message(g,text);g->message_until+=3200;
        g->turntable=slot+1;g->volume=256;
    }
    g->auto_save=1;g->swing=6;return 1;
}
void spin_record(Game *g,Store *s){
    if(!s->progress)return;
    const Song *r=song(s->cells[0].kind);
    if(!r||s->recipe!=s->cells[0].kind||s->heat>=(r->frames+1199)/1200){
        s->progress=0;touched(g->world,s);return;
    }
    if(!(s->heat++%100))mark_column(g->world,s->pos-1);
    int x,y,z;
    if(!located(g->world,s->pos-1,&x,&y,&z))return;
    x-=g->player.at.x>>16;y-=g->player.at.y>>16;z-=g->player.at.z>>16;
    int distance=x*x+y*y+z*z;
    if(distance>=65*65||(g->turntable&&distance>=g->audible))return;
    g->turntable=(s-g->world->stores)+1;g->audible=distance;
    g->volume=limit((65*65-distance)*256/(65*65-100),0,256);
}


/* A note or chord is latched on the high edge. Display, mixer and tests
 * share the same event queue. Ignore covered notes except mob heads. */
int ring_note(Game *g,Device *d,int report){
    if(!d||!d->pos)return 0;
    int x,y,z;Level *w=g->world;
    if(!located(w,d->pos-1,&x,&y,&z))return 0;
    Kind top=block(w,x,y+1,z);int voice=instrument_id[block(w,x,y-1,z)];
    if(top){
        if((unsigned)(top-1314)>=21u)return 0;
        const int calls[]={16,17,18,19,0,19,20};
        voice=calls[(top-1314)/3];if(!voice)return 0;
    }
    int pitch=d->flags%25;
    if(report){
        char s[48];
        snprintf(s,sizeof s,"%s   %d / 25",instrument_name[voice],pitch+1);
        last_message(g,s);
    }
    int dx=x-(g->player.at.x>>16),dy=y-(g->player.at.y>>16),dz=z-(g->player.at.z>>16);
    if(dx*dx+dy*dy+dz*dz>48*48)return 0;
    if(g->visuals&SHOW_SUBTITLES)subtitle_event(g,SUB_NOTE,
        &(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF});
    unsigned index=g->note_count++%TONES;
    g->tones[index]=(Tone){d->pos,g->ticks,pitch,voice,g->region,1};
    return 1;
}
