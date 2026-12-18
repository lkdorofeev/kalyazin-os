/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Event-driven finite flow. A falling stream resets the horizontal reach.
 * A bounded reverse search finds the supplying source after a bucket is
 * used or a channel is blocked. No per-block levels or idle world scans. */
#include "play.h"
#include <string.h>
static const int8_t step[6][3]={{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{0,-1,0},{0,1,0}};
static int family(Kind k){return river(k)?RIVER:water(k)?WATER:magma(k)?LAVA:0;}
static int feed(Kind k,int type){return family(k)==type;}
static int source_of(Kind k,int type){return k==type||(k==HOT_LAVA&&type==LAVA);}
static int edge(const Level *w,int x,int y,int z){
    return within(w,x,y,z)&&address(w,x,y,z)>=0;
}
static void queue(Level *w,int index,int delay){
    if(index<0||!family(w->blocks[index]))return;
    unsigned tail=w->flow_start+w->flow_count;
    for(unsigned j=w->flow_start;j<tail;j++){
        Flow *q=w->flows+(j&(FLOW_LIMIT-1));
        if(q->pos!=index+1)continue;
        if(q->delay>delay)q->delay=delay;
        return;
    }
    if(w->flow_count==FLOW_LIMIT){w->flow_retry=1;return;}
    w->flows[tail&(FLOW_LIMIT-1)]=(Flow){.pos=index+1,.delay=delay};
    w->flow_count++;
}
void flow_restore(Level *w,int index){
    Kind k=w->blocks[index];
    if(family(k))queue(w,index,magma(k)?6:2);
}
static void nearby(Level *w,int x,int y,int z){
    for(int n=0;n<6;n++){
        int a=x+step[n][0],b=y+step[n][1],c=z+step[n][2];
        Kind k=block(w,a,b,c);
        if(family(k))queue(w,address(w,a,b,c),magma(k)?5:1);
    }
}
void flow_wake(Level *w,int x,int y,int z,Kind was,Kind k){
    if(family(k))flow_restore(w,address(w,x,y,z));
    /* Newly flowing cells already have a supply. Only removal, a new
     * source, or a new barrier can change the supply of older neighbours. */
    if(!k||family(was)||source_water(k)||k==LAVA||k==HOT_LAVA)nearby(w,x,y,z);
}
static int reach(const Level *w,int x,int y,int z,int type){
    int steps=water(type)?7:3;
    if(source_of(block(w,x,y,z),type)||feed(block(w,x,y+1,z),type))return steps;
    /* At most 113 cells in a Manhattan ball of radius seven. */
    unsigned char q[116];uint16_t seen[16]={0};
    int begin=0,end=1;q[0]=119;seen[7]=1u<<7;
    for(int d=1;d<=steps&&begin<end;d++){
        int old=end;
        while(begin<old){
            int p=q[begin++],bx=p&15,bz=p>>4;
            for(int j=0;j<4;j++){
                int nx=bx+step[j][0],nz=bz+step[j][2];
                if(seen[nz]&(1u<<nx))continue;
                seen[nz]|=(uint16_t)(1u<<nx);
                int a=x+nx-7,b=z+nz-7;Kind k=block(w,a,y,b);
                if(!feed(k,type))continue;
                if(source_of(k,type)||feed(block(w,a,y+1,b),type))return steps-d;
                if(d<steps)q[end++]=(unsigned char)((nz<<4)|nx);
            }
        }
    }
    return -1;
}
/* Moving water takes a stack toward lower head, following the same
 * seven-block supply distance used by update(). A bend cannot take the
 * diagonal through its inside wall. Equal outlets cancel in a pool. */
static DropFlow item_flow(const Level *w,int cell,int x,int y,int z,Kind k){
    DropFlow out={.cell=cell+1};
    if(wet_plant(k))return out;
    int type=family(k);
    if(source_water(k)){
        out.lift=water_jet(w,x,y,z);
        if(out.lift<0||(out.lift>0&&water(block(w,x,y+1,z))))return out;
    }else if(block(w,x,y-1,z)==type-1){
        out.lift=-1;
        return out;
    }
    int head=-2,dx=0,dz=0;
    for(int n=0;n<4;n++){
        int a=x+step[n][0],b=z+step[n][2];
        if(block(w,a,y,b)!=type-1)continue;
        if(head==-2)head=reach(w,x,y,z,type);
        int next=reach(w,a,y,b,type);
        if(next>=0&&next<head){dx+=step[n][0];dz+=step[n][2];}
    }
    out.dx=dx;out.dz=dz;
    return out;
}
void drift_drop(const Level *w,Vec *p,DropFlow cache[8]){
    int x=p->x>>16,z=p->z>>16,y=p->y>>16;
    Kind k=block(w,x,y,z);
    if(!water(k)&&!wet_plant(k)){
        if(!solid(block(w,x,(p->y-ONE/4)>>16,z)))p->y-=8192;
        return;
    }
    int cell=address(w,x,y,z);
    if(cell<0)return;
    DropFlow *flow=cache+((unsigned)(cell^(cell>>8))&7);
    if(flow->cell!=cell+1)*flow=item_flow(w,cell,x,y,z,k);
    if(flow->lift<0){
        Kind below=block(w,x,y-1,z);
        p->y-=16384;
        if(!water(below)&&!wet_plant(below)&&p->y<UNIT(y)+ONE/8)p->y=UNIT(y)+ONE/8;
        return;
    }
    Kind over=block(w,x,y+1,z);
    if(water(over)||wet_plant(over))p->y+=flow->lift?24576:6144;
    else{
        int target=UNIT(y+1)-(solid(over)?ONE/2:ONE/8);
        p->y+=limit(target-p->y,-6144,flow->lift?24576:6144);
    }
    if(!flow->dx&&!flow->dz)return;
    int speed=flow->dx&&flow->dz?3221:4555;
    Fx xx=p->x+speed*flow->dx,zz=p->z+speed*flow->dz;
    int row=p->y>>16;
    // Ease off the inside corner of a turn. At the first tick on a
    // new axis the item may still straddle the previous channel wall.
    if(!flow->dx)xx+=limit(UNIT(x)+HALF-xx,-2277,2277);
    if(!flow->dz)zz+=limit(UNIT(z)+HALF-zz,-2277,2277);
    if(water(block(w,xx>>16,row,z)))p->x=xx;
    if(water(block(w,p->x>>16,row,zz>>16)))p->z=zz;
}

static int pour(Level *w,int type,int x,int y,int z){
    if(y<=0||!edge(w,x,y,z))return 0;
    Kind old=block(w,x,y,z);
    if(old&&(!(item[old].flags&PLANT)||old==PORTAL||old==END_PORTAL||
             (water(type)&&wet_plant(old))))return 0;
    return place(w,x,y,z,type-1);
}
static void update(Game *g,int pos){
    Level *w=g->world;int x,y,z;
    if(!located(w,pos,&x,&y,&z))return;
    int type=family(w->blocks[pos]);if(!type)return;
    for(int n=0;n<6;n++){
        int a=x+step[n][0],b=y+step[n][1],c=z+step[n][2];
        Kind v=block(w,a,b,c);
        if(type==LAVA&&water(v)){
            place(w,x,y,z,source_of(w->blocks[pos],LAVA)?OBSIDIAN:COBBLE);g->auto_save=1;return;
        }
        if(water(type)&&v==SPONGE&&sponge_absorb(g,a,b,c,0))return;
        if(water(type)&&magma(v))queue(w,address(w,a,b,c),0);
    }
    int left=reach(w,x,y,z,type);
    if(left<0){place(w,x,y,z,AIR);g->auto_save=1;return;}
    if(pour(w,type,x,y-1,z)){g->auto_save=1;return;}
    if(!left||block(w,x,y-1,z)==type-1)return;
    for(int j=0;j<4;j++){
        int a=x+step[j][0],b=z+step[j][2];
        if(pour(w,type,a,y,b))g->auto_save=1;
    }
}
void flow_tick(Game *g){
    Level *w=g->world;
    if(!w->flow_count&&!w->flow_retry)return;
    int count=bound(w->flow_count,0,18),budget=8;
    /* Revisit the changed bitmap incrementally if a large spill filled
     * the queue. Scan 256 bytes, never the entire world, in one tick. */
    if(w->flow_retry&&w->flow_count<FLOW_LIMIT/2){
        int end=(w->count+7)>>3;
        unsigned stop=(unsigned)bound(w->flow_cursor+256,0,end);
        if(!w->flow_cursor)w->flow_retry=2;
        for(;w->flow_cursor<stop;w->flow_cursor++){
            unsigned bits=w->changed[w->flow_cursor];
            while(bits){
                int i=w->flow_cursor*8+__builtin_ctz(bits);bits&=bits-1;
                if(i<w->count&&liquid(w->blocks[i]))flow_restore(w,i);
            }
        }
        if(stop==(unsigned)end){w->flow_cursor=0;if(w->flow_retry==2)w->flow_retry=0;}
    }
    while(count--&&budget){
        Flow q=w->flows[w->flow_start];
        w->flows[w->flow_start]=(Flow){0};
        w->flow_start=(w->flow_start+1)&(FLOW_LIMIT-1);
        w->flow_count--;
        if(!q.pos)continue;
        if(q.delay){
            q.delay--;w->flows[(w->flow_start+w->flow_count++)&(FLOW_LIMIT-1)]=q;continue;
        }
        update(g,q.pos-1);budget--;
    }
}
/* Terrain picking normally passes through water. Bucket, bottle and boat
 * actions specifically need the liquid hit. */
Aim liquid_hit(Game *g,int source){
    const Player *p=&g->player;
    Fx cp=cosq(p->pitch);Vec step3={times(sinq(p->yaw),cp)>>4,sinq(p->pitch)>>4,times(cosq(p->yaw),cp)>>4};
    Vec v=p->at;
    for(int i=0;i<=16*PICK;i++){
        int x=v.x>>16,y=v.y>>16,z=v.z>>16;
        Kind k=block(g->world,x,y,z);
        if(family(k)&&(!source||source_water(k)||k==LAVA||k==HOT_LAVA))return (Aim){.valid=1,.x=x,.y=y,.z=z,.kind=k,.distance=i<<12};
        if(solid(k))break;
        v.x+=step3.x;v.y+=step3.y;v.z+=step3.z;
    }
    return (Aim){0};
}
static void swap_one(Game *g,Kind k){
    Stack *s=selected(g);
    if(s->n==1)*s=(Stack){k,1,.wear=0};
    else{take(s,1);award(g,k,1,g->player.at);}
    g->swing=6;g->auto_save=1;play_sfx(FX_SWIM);
}
int bucket_use(Game *g){
    Stack *s=selected(g);Kind k=s->kind;
    if(k==BUCKET||k==BOTTLE){
        Aim a=liquid_hit(g,1);if(!a.valid)return 0;
        if(k==BOTTLE){if(!water(a.kind))return 0;swap_one(g,river(a.kind)?RIVER_FLASK:WATER_BOTTLE);}
        else if(place(g->world,a.x,a.y,a.z,AIR)){
            break_lily(g,a.x,a.y+1,a.z);
            swap_one(g,river(a.kind)?RIVER_BUCKET:a.kind==WATER?WATER_BUCKET:LAVA_BUCKET);
        }
        else return 0;
        return 1;
    }
    if(k!=WATER_BUCKET&&k!=RIVER_BUCKET&&k!=LAVA_BUCKET)return 0;
    Aim a=ray(g);if(!a.valid)return 0;
    int x=a.px,y=a.py,z=a.pz;
    if(!edge(g->world,x,y,z)||solid(block(g->world,x,y,z)))return 0;
    Kind put=k==LAVA_BUCKET?LAVA:k==RIVER_BUCKET?RIVER:WATER,there=block(g->world,x,y,z);
    if(water(put)&&g->region==NETHER){last_message(g,"The water evaporated");}
    else{
        if(water(put)&&magma(there))put=source_of(there,LAVA)?OBSIDIAN:COBBLE;
        else if(put==LAVA&&water(there))put=STONE;
        if(!place(g->world,x,y,z,put))return 0;
    }
    if(!g->creative)swap_one(g,BUCKET);
    else{play_sfx(FX_SWIM);g->swing=6;g->auto_save=1;}
    return 1;
}

/* Ordinary targeting ignores liquids. A lily pad instead snaps onto the
 * first source or ice face underneath it, with a one-texel walk surface. */
int place_lily(Game *g,Aim a){
    Aim hit=liquid_hit(g,1);
    if(hit.valid)a=hit;
    Level *w=g->world;
    if(!a.valid||!pad_support(a.kind)||block(w,a.x,a.y+1,a.z)||
       (!hit.valid&&a.py!=a.y+1)){
        last_message(g,"Place lily pads on water sources or ice");return 1;
    }
    if(!place(w,a.x,a.y+1,a.z,WATERLILY))return 0;
    if(!g->creative)take(selected(g),1);
    g->auto_save=1;g->swing=6;play_sfx(FX_GRASS);return 1;
}
void break_lily(Game *g,int x,int y,int z){
    Level *w=g->world;if(block(w,x,y,z)!=WATERLILY||!place(w,x,y,z,AIR))return;
    spawn_drop(g,(Vec){UNIT(x)+HALF,UNIT(y)+ONE/4,UNIT(z)+HALF},(Stack){.kind=WATERLILY,.n=1});
    g->auto_save=1;
}
