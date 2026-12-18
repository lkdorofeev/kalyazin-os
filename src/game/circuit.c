/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Local 20 Hz block logic, ported from Mineclonia's redstone families.
 * Adjacency is cached by physical block position and invalidated when an SD
 * column moves. A chain of dust is resolved in one bounded pass. Timed
 * outputs advance together first, so feedback never recurses or consumes
 * another tick early because of placement order. */
#include "play.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

const int8_t axis6[6][3]={{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
const uint8_t component[ITEMS]={
#include "hinges.inc"
#include "bulbs.inc"
    [LEVER ... LEVER_ON]=SW_LEVER,[BUTTON ... BUTTON_LAST]=SW_BUTTON,
    [PLATE ... PLATE_LAST]=SW_PLATE,[SENSOR_RAIL ... SENSOR_ON]=SW_RAIL,
    [RED_BLOCK]=SW_BLOCK,[LIGHT_CELL ... LIGHT_CELL+1]=SW_SUN,
    [RED_TORCH-2 ... RED_TORCH+1]=SW_TORCH,[DUST ... RED_LAMP-1]=SW_DUST,
    [REPEATER ... REPEATER_ON+4]=SW_RELAY,[COMPARE ... SUBTRACT_ON]=SW_COMP,
    [OBSERVER-2 ... OBSERVER+3]=SW_WATCH,[RED_LAMP ... RED_LIT]=SW_LAMP,
    [BOOST_RAIL ... BOOST_ON]=SW_BOOST,[ACT_RAIL ... ACT_ON]=SW_ACT,
    [PISTON ... PISTON_ON]=SW_PISTON,[STICKY_PISTON ... STICKY_ON]=SW_PISTON,
    [HOPPER ... HOPPER+3]=SW_HOPPER,[DISPENSER ... DROPPER+2]=SW_NOZZLE,
    [NOTE_BLOCK]=SW_NOTE,[3218 ... 3219]=SW_TARGET
};
static inline int beside(const Level *w,int x,int y,int z,int f){
    const int8_t *v=axis6[f];x+=v[0];y+=v[1];z+=v[2];
    return within(w,x,y,z)?address(w,x,y,z):-1;
}
static inline int hashpos(int pos){return (uint32_t)pos*2654435761u>>23;}
static int find(const Level *w,int pos){
    if(pos<0)return -1;
    for(int j=hashpos(pos);;j=(j+1)&511){
        int idx=w->wiring.hash[j]-1;
        if(idx<0||w->devices[idx].pos==pos+1)return idx;
    }
}
Device *device_at(Level *w,int pos){
    if((unsigned)pos>=(unsigned)w->count)return NULL;
    if(!w->wiring.topology){int i=find(w,pos);return i<0?NULL:w->devices+i;}
    for(int i=0;i<MAX_DEVICES;i++)if(w->devices[i].pos==pos+1)return w->devices+i;
    return NULL;
}
static void wire(Level *w){
    Wiring *a=&w->wiring;
    memset(a->hash,0,sizeof a->hash);memset(a->family,0,sizeof a->family);
    a->n=a->topology=a->watch=a->containers=a->actuators=0;
    for(int i=0;i<MAX_DEVICES;i++){
        int p=w->devices[i].pos-1,x,y,z;if(p<0||!located(w,p,&x,&y,&z))continue;
        int type=component[w->blocks[p]];if(!type)continue;
        a->family[i]=type;a->live[a->n++]=i;
        if(type==SW_WATCH)a->watch=1;
        if(type==SW_COMP)a->containers=1;
        if(type==SW_PISTON)a->actuators=1;
        int j=hashpos(p);while(a->hash[j])j=(j+1)&511;
        a->hash[j]=i+1;
    }
    for(int j=0;j<a->n;j++){
        int i=a->live[j],x,y,z;coords(w,w->devices[i].pos-1,&x,&y,&z);
        for(int f=0;f<6;f++){
            int k=find(w,beside(w,x,y,z,f));
            if(k<0&&a->family[i]==SW_DUST&&f/2!=1){
                int b=beside(w,x,y,z,f);
                if(b>=0){
                    int up=solid(w->blocks[b])?1:-1;
                    if(up<0||!solid(block(w,x,y+1,z))){
                        int alt=find(w,beside(w,x,y+up,z,f));
                        if(alt>=0&&a->family[alt]==SW_DUST)k=alt;
                    }
                }
            }
            a->port[i][f]=k+1;
        }
    }
    a->dirty=a->n!=0;
}
int device_change(Level *w,int pos,Kind old,Kind k){
    Wiring *a=&w->wiring;
    int t=component[k],was=component[old];
    if(!t&&!was){
        if(inventory_node(k)||inventory_node(old)||in_frame(k)||in_frame(old)||bookcase(k)||bookcase(old)||k==LECTERN+1||old==LECTERN+1||compost_bin(k)||compost_bin(old)||external_signal(k)!=external_signal(old))a->dirty=1;
        if((a->n||a->topology)&&!!solid(old)!=!!solid(k))a->topology=1;
        return 0;
    }
    Device *d=device_at(w,pos);
    int last=d?d->face+1:0;
    if(!t){
        if(d)*d=(Device){0};
        a->topology=1;return last;
    }
    if(!d||t!=was){
        if(!d){
            for(int i=0;i<MAX_DEVICES;i++)if(!w->devices[i].pos){d=w->devices+i;break;}
            if(!d)return -1;
        }
        *d=(Device){.pos=pos+1,.face=t==SW_HOPPER?2:t==SW_TORCH?3:5};
        a->topology=1;
        if(t==SW_WATCH)a->watch=1;
        if(t==SW_PISTON)a->actuators=1;
    }
    if(t==SW_LEVER||t==SW_RAIL||t==SW_BLOCK||t==SW_TORCH||t==SW_BUTTON||t==SW_TARGET)
        d->signal=(k==LEVER_ON||k==SENSOR_ON||k==RED_BLOCK||k==RED_TORCH||k==RED_TORCH+1||
                   (t==SW_BUTTON&&!(k&1))||k==3219)?15:0;
    a->dirty=1;
    return last;
}
static inline int head(Kind k){return k==PUSHER||k==STICKY_HEAD;}
static inline int extended(Kind k){return k==PISTON_ON||k==STICKY_ON;}
void watch_change(Level *w,int x,int y,int z,Kind old,Kind k,int prev_face){
    if(extended(old)&&!component[k]&&prev_face>=0){
        int dst=beside(w,x,y,z,prev_face);
        if(dst>=0&&head(w->blocks[dst])){
            const int8_t *v=axis6[prev_face];place(w,x+v[0],y+v[1],z+v[2],AIR);
        }
    }
    if(head(old)&&!head(k)){
        for(int f=0;f<6;f++){
            int p=beside(w,x,y,z,f);
            if(p<0||!extended(w->blocks[p]))continue;
            Device *d=device_at(w,p);if(!d||d->face!=(f^1))continue;
            const int8_t *v=axis6[f];place(w,x+v[0],y+v[1],z+v[2],w->blocks[p]-1);
        }
    }
    if(!w->wiring.watch)return;
    for(int f=0;f<6;f++){
        int p=beside(w,x,y,z,f);
        if(p<0||component[w->blocks[p]]!=SW_WATCH)continue;
        Device *d=device_at(w,p);
        if(d&&d->face==f&&!d->wait&&!d->signal){
            d->wait=2;d->flags=15;mark_column(w,p);
        }
    }
}
static int update(Level *w,Device *d,Kind k){
    int x,y,z;
    if(!d->pos||k==w->blocks[d->pos-1]||!located(w,d->pos-1,&x,&y,&z))return 0;
    return place(w,x,y,z,k);
}
static void dirty(Level *w,Device *d){
    int x,y,z;
    if(located(w,d->pos-1,&x,&y,&z)){
        mark_column(w,d->pos-1);mark_mesh(w,x,y,z);w->stamp++;
    }
}
static int occupied(Game *g,int x,int y,int z){
    Vec p=g->player.at;
    if(p.x+RADIUS>UNIT(x)&&p.x-RADIUS<UNIT(x+1)&&p.z+RADIUS>UNIT(z)&&p.z-RADIUS<UNIT(z+1)&&
       p.y-EYE+BODY>UNIT(y)&&p.y-EYE<UNIT(y+1))return 1;
    for(int i=0;i<MAX_MOBS;i++){
        const Mob *m=g->mobs+i;if(!m->type)continue;
        if((m->at.x>>16)==x&&(m->at.z>>16)==z&&m->at.y<UNIT(y+1)&&m->at.y+mob_height(m->type)>UNIT(y))return 1;
    }
    return 0;
}
static int pushable(Level *w,int p){
    Kind k=w->blocks[p];
    return k!=BEACON&&solid(k)&&!component[k]&&!inventory_node(k)&&!head(k)&&k!=OBSIDIAN&&k!=DRAGON_EGG&&
        k!=END_FRAME&&k!=EYE_FRAME&&item[k].hardness>=0&&!(item[k].flags&BED)&&
        shape_of(k)->type!=JO_DOOR&&!heading(w,p)&&store_at(w,p,0)<0;
}
static void piston(Game *g,Device *d,int power){
    Level *w=g->world;int x,y,z,p=d->pos-1;
    Kind k=w->blocks[p];if(!!power==extended(k))return;
    coords(w,p,&x,&y,&z);
    const int8_t *v=axis6[d->face];
    int u=v[0],a=v[1],b=v[2];
    int nx=x+u,ny=y+a,nz=z+b;
    int dst=beside(w,x,y,z,d->face);if(dst<0)return;
    if(power){
        /* Discover the complete move first. A blocked or unloaded end
         * must leave all thirteen cells and their inventories untouched. */
        int n;
        for(n=1;n<=13;n++){
            int X=x+n*u,Y=y+n*a,Z=z+n*b;
            if(!within(w,X,Y,Z))return;
            if(occupied(g,X,Y,Z)){d->wait=2;return;}
            int q=address(w,X,Y,Z);if(q<0)return;
            if(!w->blocks[q]||liquid(w->blocks[q]))break;
            if(!pushable(w,q))return;
        }
        if(n>13)return;
        for(;n>1;n--)place(w,x+n*u,y+n*a,z+n*b,block(w,x+(n-1)*u,y+(n-1)*a,z+(n-1)*b));
        place(w,nx,ny,nz,k==STICKY_PISTON?STICKY_HEAD:PUSHER);
        update(w,d,k+1);
    }else{
        update(w,d,k-1);
        if(head(w->blocks[dst])){
            int p2=beside(w,nx,ny,nz,d->face);
            if(k==STICKY_ON&&p2>=0&&pushable(w,p2)&&!occupied(g,nx,ny,nz)){
                place(w,nx,ny,nz,w->blocks[p2]);place(w,nx+u,ny+a,nz+b,AIR);
            }else place(w,nx,ny,nz,AIR);
        }
    }
    g->auto_save=1; sound_event(g,FX_DOOR,SUB_PISTON,
                &(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF});
}

static Store *container(Level *w,int pos,int create){
    if(pos<0||(!bookcase(w->blocks[pos])&&!funnel_allowed(w->blocks[pos])))return NULL;
    int i=store_at(w,pos,create);return i<0?NULL:w->stores+i;
}
static int fullness(Level *w,int p){
    if((unsigned)p>=(unsigned)w->count)return 0;
    Store *s=container(w,p,0);int pair=chest_neighbour(w,p);
    if(w->blocks[p]==JUKEBOX)return disc_signal(s);
    if(!s&&pair<0)return 0;
    int n=store_slots(w->blocks[p]),fill=0;
    for(int half=0;half<=(pair>=0);half++){
        if(half)s=container(w,pair,0);
        if(!s)continue;
        for(int j=0;j<n;j++){
            Stack *v=s->cells+j;if(v->n)fill+=64*v->n/stack_limit(v->kind);
        }
    }
    return fill?1+14*fill/(64*n*(1+(pair>=0))):0;
}
static int insert(Level *w,Store *s,int f,Stack add){
    int p=s->pos-1;Kind k=w->blocks[p];int from=0,n=store_slots(k);
    if(k==JUKEBOX)return insert_record(w,s,add);
    if(crate_base[k]&&crate_base[add.kind])return 0;
    if(chest_half(k)){
        int other=chest_neighbour(w,p);
        Store *b=container(w,other,1);
        if(b){
            if(!(chest_half(k)==1?store_pair(s,b,add):store_pair(b,s,add)))return 0;
            mark_column(w,p);mark_column(w,other);w->wiring.dirty=1;return 1;
        }
    }
    if(bookcase(k)){
        if(!readable(add.kind)||add.n!=1)return 0;
        int slot=0;while(slot<6&&s->cells[slot].kind)slot++;
        if(slot==6)return 0;
        s->cells[slot]=add;update_shelf(w,s,slot);return 1;
    }
    if(hearth(k)){
        from=f==2?0:1;n=1;
        if(from&&add.kind==BUCKET){
            if(hearth(k)!=FURNACE||add.n!=1||s->cells[1].kind)return 0;
        }else if(from?!item[add.kind].fuel:!prepare_item(k,add.kind))return 0;
    }else if(brewing(k)){
        if(f==2){from=3;n=1;}
        else if(add.kind==BLAZE_DUST){from=4;n=1;}
        else n=3;
        if(!brew_slot(add.kind,from))return 0;
    }
    if(!add_stack(s->cells+from,n,add))return 0;
    if(component[k]==SW_HOPPER){
        Device *next=device_at(w,p);
        if(next&&!next->wait)next->wait=8;
    }
    mark_column(w,p);w->wiring.dirty=1;return 1;
}
static int pass_one(Level *w,Store *src,Store *dst,int f){
    if(!dst||!src||src==dst)return 0;
    Kind k=w->blocks[src->pos-1];
    int first=hearth(k)?2:0,n=bookcase(k)?6:brewing(k)?3:store_slots(k);
    if(brewing(k)&&src->progress)return 0;
    if(k==JUKEBOX&&src->progress)return 0;
    /* Prefer the output, then recover a spent lava bucket or water
     * from a sponge. Never pull unburnt fuel or uncooked ingredients. */
    int bucket=hearth(k)&&(src->cells[1].kind==BUCKET||src->cells[1].kind==WATER_BUCKET||
                           src->cells[1].kind==RIVER_BUCKET);
    for(int j=first;j<n+bucket;j++){
        int i=j==n?1:j;
        Stack *cell=src->cells+i;if(!cell->kind)continue;
        Stack add=*cell;add.n=1;
        if(insert(w,dst,f,add)){
            take(cell,1);mark_column(w,src->pos-1);
            if(k==JUKEBOX)src->heat=src->recipe=0;
            if(bookcase(k))update_shelf(w,src,i);
            return 1;
        }
    }
    return 0;
}
static int pass_item(Level *w,Store *src,Store *dst,int f){
    if(!src||!dst)return 0;
    int p=src->pos-1;
    if(!chest_half(w->blocks[p]))return pass_one(w,src,dst,f);
    Store *b=container(w,chest_neighbour(w,p),0);
    if(chest_half(w->blocks[p])==2){Store *swap=src;src=b;b=swap;}
    return pass_one(w,src,dst,f)||pass_one(w,b,dst,f);
}
static void funnel(Game *g,Device *d){
    Level *w=g->world;int x,y,z;
    if(d->signal||d->wait||!located(w,d->pos-1,&x,&y,&z))return;
    Store *mid=container(w,d->pos-1,1);if(!mid)return;
    int out=beside(w,x,y,z,d->face),in=beside(w,x,y,z,3);
    int changed=pass_item(w,mid,container(w,out,1),d->face);
    if(out>=0&&d->face==2&&compost_bin(w->blocks[out])){
        for(int j=0;j<5;j++){
            Stack *s=mid->cells+j;
            if(s->n&&add_compost(g,x,y-1,z,s->kind)){
                take(s,1);changed=1;break;
            }
        }
    }
    if(in>=0&&compost_bin(w->blocks[in])){
        if(w->blocks[in]==READY_BIN&&insert(w,mid,2,(Stack){.kind=MEAL,.n=1})){
            place(w,x,y+1,z,COMPOST);changed=1;
        }
    }else if(pass_item(w,container(w,in,0),mid,2))changed=1;
    else if(in>=0&&!inventory_node(w->blocks[in])){
        for(int j=0;j<MAX_DROPS;j++){
            Drop *it=g->drops+j;
            if(!it->stack.n||it->at.x>>16!=x||it->at.z>>16!=z||
               it->at.y<UNIT(y)||it->at.y>=UNIT(y+2))continue;
            if(insert(w,mid,2,it->stack)){*it=(Drop){0};changed=1;break;}
        }
    }
    if(changed){d->wait=8;g->auto_save=1;mark_column(w,d->pos-1);}
}
static void eject(Game *g,Device *d){
    Level *w=g->world;int x,y,z;
    Store *s=container(w,d->pos-1,0);if(!s||!located(w,d->pos-1,&x,&y,&z))return;
    Stack *chosen=NULL;int n=0;
    for(int i=0;i<9;i++)if(s->cells[i].kind&&!(random_u(g)%++n))chosen=s->cells+i;
    if(!chosen)return;
    int dest=beside(w,x,y,z,d->face);if(dest<0)return;
    Stack unit=*chosen;unit.n=1;
    const int8_t *v=axis6[d->face];
    x+=v[0];y+=v[1];z+=v[2];
    Vec at={UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF};
    Kind k=unit.kind,b=w->blocks[dest];int dispenser=w->blocks[d->pos-1]<DROPPER;
    int splash=potion(k).form==SPLASH||potion(k).form==LINGER;
    if(!dispenser&&(inventory_node(b)||bookcase(b))){
        Store *sink=container(w,dest,1);
        if(!sink||!insert(w,sink,d->face,unit))return;
    }else if(dispenser&&k==MEAL){
        if(!enrich(g,x,y,z))return;
    }else if(solid(b))return;
    else if(dispenser&&egg_mob(k)){
        if(!from_egg(g,k,x,y,z,bearing(v[0]*ONE,v[2]*ONE)))return;
    }else if(dispenser&&(ammo(k)||splash||k==FIREBALL||throwable(k))){
        int speed=splash||k==EXP_BOTTLE?35000:rocket(k)?24000:62000;
        Vec vel={v[0]*speed,v[1]*speed+(v[1]?0:splash?2900:1100),v[2]*speed};
        int id=fly_item(g,at,vel,throwable(k)?FL_TOSS:splash?FL_POTION:k==FIREBALL?FL_FIRE:FL_ARROW,k,splash||throwable(k)?0:4,MAX_MOBS+2);
        if(!id)return;
        g->flying[id-1].pad=unit.style<<(splash?0:1);
    }else if(dispenser&&!b&&(k==WATER_BUCKET||k==RIVER_BUCKET||k==LAVA_BUCKET)){
        if(k==LAVA_BUCKET||g->region!=NETHER){
            Kind out=k==RIVER_BUCKET?RIVER:k==WATER_BUCKET?WATER:g->region==NETHER?HOT_LAVA:LAVA;
            if(!place(w,x,y,z,out))return;
        }
        *chosen=(Stack){.kind=BUCKET,.n=1};chosen=NULL;
    }else if(dispenser&&k==BUCKET&&(source_water(b)||b==LAVA||b==HOT_LAVA)){
        Stack full={.kind=b==RIVER?RIVER_BUCKET:b==WATER?WATER_BUCKET:LAVA_BUCKET,.n=1};
        if(chosen->n==1){*chosen=full;chosen=NULL;}
        else if(!add_stack(s->cells,9,full))return;
        place(w,x,y,z,AIR);break_lily(g,x,y+1,z);
    }else spawn_drop(g,at,unit);
    if(chosen)take(chosen,1);
    mark_column(w,s->pos-1);g->auto_save=1;w->wiring.dirty=1;play_sfx(FX_CLICK);
}
static int plate(Game *g,int p,Kind k){
    int x,y,z;coords(g->world,p,&x,&y,&z);
    int count=0;
    for(int j=-1;j<MAX_MOBS;j++){
        if(j>=0&&!g->mobs[j].type)continue;
        Vec at=j<0?g->player.at:g->mobs[j].at;
        if(j<0)at.y-=EYE;
        if((at.x>>16)==x&&(at.z>>16)==z&&at.y>=UNIT(y)-2048&&at.y<=UNIT(y)+HALF)count++;
    }
    if((k-PLATE)/2!=12&&(k-PLATE)/2!=14)for(int i=0;i<MAX_DROPS;i++){
        Drop *it=g->drops+i;
        if(it->stack.n&&(it->at.x>>16)==x&&(it->at.z>>16)==z&&(it->at.y>>16)==y)count++;
    }
    if(!count)return 0;
    int what=(k-PLATE)/2;
    return what==6?limit((count+9)/10,1,15):what==8?limit(count,1,15):15;
}
static int detector(Game *g,int p){
    for(int j=0;j<MAX_RIDES;j++){
        Ride *r=g->extra.rides+j;
        if(!is_cart(r->kind)||r->origin_x!=g->extra.ox||r->origin_z!=g->extra.oz)continue;
        int x=r->at.x>>16,y=r->at.y>>16,z=r->at.z>>16;
        if(within(g->world,x,y,z)&&address(g->world,x,y,z)==p)return 15;
    }
    return 0;
}
static void advance(Game *g,int i){
    Level *w=g->world;Device *d=w->devices+i;int p=d->pos-1,t=w->wiring.family[i];
    Kind k=w->blocks[p];int signal=d->signal;
    if(d->wait){
        d->wait--;mark_column(w,p);
        if(d->wait)return;
        switch(t){
        case SW_PISTON:w->wiring.dirty=1;break;
        case SW_BUTTON:signal=0;update(w,d,k-(k%2==0));break;
        case SW_TARGET:signal=0;update(w,d,3218);break;
        case SW_WATCH:
            signal=d->flags&15;update(w,d,(k&~1)+!!signal);
            if(signal){d->flags=0;d->wait=2;}
            break;
        case SW_TORCH:
            signal=d->flags&15;update(w,d,RED_TORCH+(k&1)-(signal?0:2));break;
        case SW_RELAY:
            signal=d->flags&15;update(w,d,REPEATER+(k-REPEATER)%5+(signal?5:0));break;
        case SW_COMP:
            signal=d->flags&15;update(w,d,COMPARE+((k-COMPARE)&1)+(signal?2:0));break;
        default:break;
        }
    }
    if(t==SW_SUN)signal=g->region?0:k==LIGHT_CELL?g->light:15-g->light;
    if(t==SW_PLATE){
        signal=plate(g,p,k);
        if(!!signal!=!!d->signal)update(w,d,PLATE+((k-PLATE)&~1)+!!signal);
    }
    if(t==SW_RAIL){
        signal=detector(g,p);
        if(!!signal!=!!d->signal)update(w,d,signal?SENSOR_ON:SENSOR_RAIL);
    }
    if(d->signal!=signal){d->signal=signal;w->wiring.dirty=1;mark_column(w,p);}
}

static int emits(Level *w,int i,int f){
    if(i<0)return 0;
    int type=w->wiring.family[i];Device *d=w->devices+i;
    if(type==SW_WATCH||type==SW_RELAY||type==SW_COMP)return d->face==f?d->signal:0;
    if(type==SW_TORCH&&d->face==(f^1))return 0;
    return type<=SW_DUST||type==SW_TARGET?d->signal:0;
}
static int read_port(Level *w,int i,int f){
    int peer=w->wiring.port[i][f]-1;
    if(peer>=0)return emits(w,peer,f^1);
    int x,y,z;coords(w,w->devices[i].pos-1,&x,&y,&z);
    const int8_t *v=axis6[f];x+=v[0];y+=v[1];z+=v[2];
    if(w->trapped[0]&&within(w,x,y,z)){
        int p=address(w,x,y,z)+1;
        if(p&&(p==w->trapped[0]||p==w->trapped[1]))return 1;
    }
    if(!opaque(block(w,x,y,z)))return 0;
    /* One intervening full block may conduct strong power. Don't
     * treat dust as a second, self-sustaining source. */
    int top=0;
    if(w->trapped[0]&&within(w,x,y+1,z)){
        int p=address(w,x,y+1,z)+1;
        if(p&&(p==w->trapped[0]||p==w->trapped[1]))top=1;
    }
    for(int b=0;b<6;b++){
        if(b==(f^1))continue;
        int j=find(w,beside(w,x,y,z,b));
        if(j<0)continue;
        int t=w->wiring.family[j];
        if(t==SW_DUST||t==SW_BLOCK||t==SW_SUN)continue;
        if((t==SW_PLATE||t==SW_RAIL)&&b!=3)continue;
        if(t==SW_TORCH&&b!=2)continue;
        if((t==SW_LEVER||t==SW_BUTTON)&&w->devices[j].face!=b)continue;
        int s=emits(w,j,b^1);if(s>top)top=s;
    }
    return top;
}
static int strongest(Level *w,int i,int omit){
    int top=0;
    for(int f=0;f<6;f++)if(f!=omit){
        int value=read_port(w,i,f);
        if(value>top)top=value;
        if(top==15)break;
    }
    return top;
}
static void propagate(Level *w,int rail){
    /* Intrusive buckets visited high to low. At most one entry per
     * device and no variable-size queue, including on closed loops. */
    Wiring *a=&w->wiring;
    uint8_t front[16]={0},links[MAX_DEVICES],out[MAX_DEVICES]={0};
    for(int j=0;j<a->n;j++){
        int i=a->live[j],t=a->family[i];
        if(rail?(t!=SW_ACT&&t!=SW_BOOST):t!=SW_DUST)continue;
        int value=0;
        for(int f=0;f<6;f++){
            if(!rail&&f==3)continue;
            int peer=a->port[i][f]-1;
            if(peer>=0&&a->family[peer]==t)continue;
            int n=read_port(w,i,f);if(n>value)value=n;
        }
        if(!value)continue;
        if(rail)value=9;
        out[i]=value;links[i]=front[value];front[value]=i+1;
    }
    /* A seed of strength 1 can share an edge with a stronger network.
     * Relocate it when improved. The higher bucket has not been drained. */
    for(int s=15;s>1;s--)for(int i=front[s]-1;i>=0;i=links[i]-1){
        for(int f=0;f<6;f++){
            if(f/2==1)continue;
            int n=a->port[i][f]-1;
            if(n<0||a->family[n]!=a->family[i]||out[n]>=s-1)continue;
            if(out[n]){
                uint8_t *p=front+out[n];
                while(*p&&*p!=n+1)p=links+*p-1;
                *p=links[n];
            }
            out[n]=s-1;links[n]=front[s-1];front[s-1]=n+1;
        }
    }
    for(int j=0;j<a->n;j++){
        int i=a->live[j],t=a->family[i];Device *d=w->devices+i;
        if(rail?(t!=SW_ACT&&t!=SW_BOOST):t!=SW_DUST)continue;
        if(d->signal==out[i])continue;
        d->signal=out[i];mark_column(w,d->pos-1);
        if(rail)update(w,d,(t==SW_ACT?ACT_RAIL:BOOST_RAIL)+!!out[i]);
        else dirty(w,d);
    }
}
static void schedule(Level *w,int i){
    Wiring *a=&w->wiring;Device *d=w->devices+i;
    Kind k=w->blocks[d->pos-1];int v=read_port(w,i,d->face^1),delay=2;
    if(a->family[i]==SW_TORCH)v=v?0:15;
    else{
        int side=0;
        for(int f=0;f<6;f++){
            if(f/2==1||f/2==d->face/2)continue;
            int peer=a->port[i][f]-1;
            if(peer<0)continue;
            if(a->family[i]==SW_RELAY&&a->family[peer]!=SW_RELAY&&a->family[peer]!=SW_COMP)continue;
            int s=emits(w,peer,f^1);if(s>side)side=s;
        }
        if(a->family[i]==SW_RELAY){
            int n=(k-REPEATER)%5;
            if(side){
                if(n!=4){
                    d->flags=n<<4;d->wait=0;update(w,d,REPEATER+4+(d->signal?5:0));
                }
                return;
            }
            if(n==4){n=(d->flags>>4)&3;update(w,d,REPEATER+n+(d->signal?5:0));}
            delay=(n+1)*2;v=v?15:0;
        }else{
            int x,y,z;coords(w,d->pos-1,&x,&y,&z);
            int p=beside(w,x,y,z,d->face^1);
            if(p>=0&&inventory_node(w->blocks[p]))v=fullness(w,p);
            else if(p>=0&&compost_bin(w->blocks[p]))v=w->blocks[p]-COMPOST;
            else if(p>=0&&in_frame(w->blocks[p]))v=frame_signal(w,p);
            else if(p>=0&&(bookcase(w->blocks[p])||w->blocks[p]==LECTERN+1))v=library_signal(w,p);
            else if(p>=0&&external_signal(w->blocks[p]))v=external_signal(w->blocks[p]);
            if((k-COMPARE)&1)v=limit(v-side,0,15);else if(side>v)v=0;
        }
    }
    if(d->wait&&(d->flags&15)==v)return;
    if(v==d->signal&&!d->wait)return;
    if(a->family[i]==SW_RELAY&&d->wait&&(d->flags&15)&&!v)return;
    d->wait=v==d->signal?0:delay;d->flags=v;mark_column(w,d->pos-1);
}
void circuit_tick(Game *g,int step){
    Level *w=g->world;Wiring *a=&w->wiring;
    if(a->topology)wire(w);
    if(!a->n)return;
    if(step)for(int j=0;j<a->n;j++)advance(g,a->live[j]);
    if(a->dirty||(step&&a->containers&&!(g->ticks&3))){
        a->dirty=0;propagate(w,0);propagate(w,1);
        for(int j=0;j<a->n;j++){
            int i=a->live[j],t=a->family[i];
            if(t==SW_RELAY||t==SW_COMP||t==SW_TORCH){schedule(w,i);continue;}
            if(t!=SW_LAMP&&t!=SW_HOPPER&&t!=SW_PISTON&&t!=SW_NOZZLE&&t!=SW_NOTE&&t!=SW_HINGE&&t!=SW_BULB)continue;
            Device *d=w->devices+i;
            int v=strongest(w,i,t==SW_PISTON?d->face:-1);
            if(t==SW_PISTON)piston(g,d,v);
            if(v==d->signal)continue;
            Kind k=w->blocks[d->pos-1];
            if(t==SW_HINGE){
                int x,y,z;coords(w,d->pos-1,&x,&y,&z);
                if(!hinge_set(g,x,y,z,v!=0,1)){a->dirty=1;continue;}
            }
            if(t==SW_BULB&&!!v!=!!d->signal)update(w,d,bulb_state(k,!!v));
            if(t==SW_LAMP)update(w,d,v?RED_LIT:RED_LAMP);
            if(t==SW_HOPPER)update(w,d,HOPPER+((k-HOPPER)&2)+!!v);
            if(t==SW_NOZZLE&&v&&!d->signal)eject(g,d);
            if(t==SW_NOTE&&v&&!d->signal)ring_note(g,d,0);
            d->signal=v;mark_column(w,d->pos-1);
        }
    }
    if(step)for(int j=0;j<a->n;j++){
        int i=a->live[j];if(a->family[i]==SW_HOPPER)funnel(g,w->devices+i);
    }
}
static int facing(Game *g){
    return g->player.pitch>720?3:g->player.pitch< -720?2:face_yaw(g->player.yaw);
}
static void turn(Level *w,Device *d,int f){
    Kind k=w->blocks[d->pos-1];int t=component[k];
    if(t==SW_HOPPER){
        if(f==3)f=2;
        update(w,d,HOPPER+(f==2?0:2)+!!d->signal);
    }
    if(t==SW_NOZZLE)update(w,d,(k>=DROPPER?DROPPER:DISPENSER)+(f==2?1:f==3?2:0));
    if(t==SW_WATCH)update(w,d,OBSERVER+(f==2?2:f==3?-2:0)+!!d->signal);
    d->face=f;dirty(w,d);w->wiring.dirty=1;
}
void orient_machine(Game *g,int x,int y,int z,Aim a){
    Level *w=g->world;Device *d=device_at(w,address(w,x,y,z));if(!d)return;
    int t=component[w->blocks[d->pos-1]],f=face_yaw(g->player.yaw);
    if(t==SW_HOPPER)f=x>a.x?0:x<a.x?1:z>a.z?4:z<a.z?5:2;
    if(t==SW_PISTON||t==SW_NOZZLE||t==SW_WATCH)f=facing(g)^1;
    if(t==SW_TORCH||t==SW_LEVER||t==SW_BUTTON)f=x>a.x?1:x<a.x?0:z>a.z?5:z<a.z?4:3;
    turn(w,d,f);
}
int machine_use(Game *g,Aim a,int sneak){
    if(!a.valid)return 0;
    Level *w=g->world;int t=component[a.kind];
    if(!t)return 0;
    Device *d=device_at(w,address(w,a.x,a.y,a.z));if(!d)return 0;
    int k=a.kind;
    if(base_kind(selected(g)->kind)==DRIVER&&
       (t==SW_HOPPER||t==SW_NOZZLE||t==SW_WATCH||t==SW_PISTON||t==SW_RELAY||t==SW_COMP)){
        if(extended(k)){last_message(g,"Retract the piston first");return 1;}
        static const uint8_t next[]={5,4,5,5,0,1};
        static const char *const name[]={"West","East","Down","Up","North","South"};
        int f=next[d->face];
        if(sneak&&t!=SW_RELAY&&t!=SW_COMP)f=d->face==2&&t!=SW_HOPPER?3:d->face==3?face_yaw(g->player.yaw):2;
        turn(w,d,f);wear_tool(g);last_message(g,name[d->face]);
    }else if(sneak)return 0;
    else if(t==SW_LEVER)update(w,d,k==LEVER?LEVER_ON:LEVER);
    else if(t==SW_BUTTON){
        if(d->wait)return 1;
        d->wait=k==BUTTON_STONE||k==359?20:30;update(w,d,k+1);
    }else if(t==SW_SUN)update(w,d,k==LIGHT_CELL?LIGHT_CELL+1:LIGHT_CELL);
    else if(t==SW_RELAY){
        int n=(k-REPEATER)%5;if(n==4){last_message(g,"Repeater locked");return 1;}
        n=(n+1)&3;d->wait=0;update(w,d,REPEATER+n+(d->signal?5:0));
        char s[40];snprintf(s,sizeof s,"Delay  %d ms",100*(1+n));last_message(g,s);
    }else if(t==SW_COMP){
        int sub=(k-COMPARE)&1;
        update(w,d,k+(sub?-1:1));last_message(g,sub?"Compare":"Subtract");
    }else if(t==SW_NOTE){d->flags=(d->flags+1)%25;ring_note(g,d,1);mark_column(w,d->pos-1);}
    else return 0;
    g->auto_save=1;g->swing=5;circuit_tick(g,0);if(t!=SW_NOTE)play_sfx(FX_CLICK);return 1;
}

/* Edges in order west, east, north, south. The model and the cart
 * controller use the same occupancy bits, including at SD boundaries. */
int rail_edges(const Level *w,int x,int y,int z){
    return on_rail(block(w,x-1,y,z))|on_rail(block(w,x+1,y,z))<<1|
        on_rail(block(w,x,y,z-1))<<2|on_rail(block(w,x,y,z+1))<<3;
}
int machine_face(Level *w,int x,int y,int z){
    int pos=address(w,x,y,z);
    if(pos<0)return 4;
    if(head(w->blocks[pos])){
        for(int f=0;f<6;f++){
            int p=beside(w,x,y,z,f);
            if(p<0||!extended(w->blocks[p]))continue;
            Device *d=device_at(w,p);if(d&&d->face==(f^1))return d->face;
        }
        return 4;
    }
    Device *d=device_at(w,pos);
    if(!d)return 4;
    int f=d->face;
    /* The hopper model's outlet starts on the west wall. */
    if(component[w->blocks[pos]]==SW_HOPPER){
        static const uint8_t turn[]={4,5,4,4,1,0};f=turn[f];
    }
    return f;
}
Box rotate_box(Box b,int face){
    Box out;
    /* For each new positive axis store the corresponding old normal. */
    static const uint8_t map[][3]={{5,3,0},{4,3,1},{1,5,2},{1,4,3},{1,3,5},{0,3,4}};
    for(int i=0;i<3;i++){
        int n=map[face][i],from=n>>1;
        out.lo[i]=n&1?b.lo[from]:16-b.hi[from];
        out.hi[i]=n&1?b.hi[from]:16-b.lo[from];
    }
    return out;
}
