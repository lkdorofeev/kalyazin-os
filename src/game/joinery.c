/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Doors, gates, stairs, beds and slabs share one shape table. Horizontal
 * headings 0,1,2,3 point in +Z,+X,-Z,-X order. Rotation is never baked
 * into a Kind passed to the renderer, catalog or inventory. */
#include "play.h"
#include "shapes.inc"
#include <stdlib.h>
#include <string.h>
static const int8_t ux[4]={0,1,0,-1},uz[4]={1,0,-1,0};
static unsigned lower(const Orient *a,int p){
    unsigned lo=0,hi=a->n;
    while(lo<hi){
        unsigned i=lo+((hi-lo)>>1);
        if((a->v[i]>>4)<(unsigned)p)lo=i+1;else hi=i;
    }
    return lo;
}
static int reserve(Orient *a,unsigned count){
    if(count<=a->cap-a->n)return 1;
    unsigned cap=a->cap?2*a->cap:16;
    if(cap>1u<<20)return 0;
    uint32_t *v=realloc(a->v,sizeof *v*cap);if(!v)return 0;
    a->v=v;a->cap=cap;return 1;
}
int prepare_heading(Orient *a){return reserve(a,1);}
int set_heading(Orient *a,int p,unsigned code){
    if((unsigned)p>=1u<<24||code>15)return 0;
    if(!a->n&&!code)return 1;
    unsigned i=lower(a,p);
    if(i<a->n&&(a->v[i]>>4)==(unsigned)p){
        if(!code){a->n--;memmove(a->v+i,a->v+i+1,(a->n-i)*sizeof *a->v);return 1;}
    }else{
        if(!code)return 1;
        if(!reserve(a,1))return 0;
        memmove(a->v+i+1,a->v+i,(a->n-i)*sizeof *a->v);
        a->n++;
    }
    a->v[i]=((unsigned)p<<4)|code;return 1;
}
void forget_range(Orient *a,int first,int n){
    if(!a->n)return;
    unsigned from=lower(a,first),to=lower(a,first+n);
    if(to>from){
        memmove(a->v+from,a->v+to,(a->n-to)*sizeof *a->v);
        a->n-=to-from;
    }
}
unsigned heading(const Level *w,int pos){
    const Orient *a=&w->orient;
    if(!a->n)return 0;
    unsigned i=lower(a,pos);
    return i<a->n&&(a->v[i]>>4)==(unsigned)pos?a->v[i]&15:0;
}
int legal_shape(unsigned record){
    Kind k=record&KIND_MASK;unsigned code=record>>12;
    if(k>=ITEMS||(k&&!(item[k].flags&NODE)))return 0;
    if(!code)return 1;
    if(k==STONECUTTER)return code<2;
    if(coffer(k)||k==DECORATED_POT||is_vault(k))return code<4;
    if(mounted(k))return code<(in_frame(k)?6u:4u);
    if(code>=16||!shape_id[k])return 0;
    int type=shape_of(k)->type;
    if((code&FLIPPED)&&type!=JO_STAIR&&type!=JO_HATCH)return 0;
    if((code&HINGE_RIGHT)&&type!=JO_DOOR)return 0;
    return type!=JO_SLAB;
}
Kind packed_node(const Level *w,int pos){return w->blocks[pos]|(heading(w,pos)<<12);}
int aim_shape(Level *w,int x,int y,int z,unsigned turn){
    int p=within(w,x,y,z)?address(w,x,y,z):-1;
    if(p<0||turn>15||!legal_shape(w->blocks[p]|(turn<<12))||!set_heading(&w->orient,p,turn))return 0;
    w->changed[p>>3]|=1u<<(p&7);w->stamp++;w->edited=1;
    mark_column(w,p);mark_mesh(w,x,y,z);return 1;
}
Box shaped_box(Kind k,int i,unsigned turn){
    const Item *m=item+k;
    Box b=m->count?boxes[m->box+i]:(Box){{0,0,0},{16,16,16}};
    if(coffer(k)){
        int part=chest_half(k);
        b=(Box){{part==2?0:1,0,1},{part==1?16:15,14,15}};
    }
    if(shape_of(k)->type==JO_DOOR&&variant(k)){
        if(!(variant(k)&1)){
            b=(turn&HINGE_RIGHT)?(Box){{13,0,0},{16,16,16}}:(Box){{0,0,0},{3,16,16}};
        }else b=(Box){{0,0,0},{16,16,3}};
    }
    if(turn&FLIPPED){
        unsigned lo=b.lo[1];b.lo[1]=16-b.hi[1];b.hi[1]=16-lo;
    }
    static const uint8_t dirs[]={4,0,5,1};
    return (turn&3)?rotate_box(b,dirs[turn&3]):b;
}
int walk_door(Kind k){return shape_of(k)->type==JO_DOOR&&variant(k)&&!shape_of(k)->locked;}
int bed_foot(Kind k){return shape_of(k)->type==JO_BED&&!variant(k);}
static int blocked(Game *g,int x,int y,int z){
    Vec p=g->player.at;
    if(p.x+RADIUS>UNIT(x)&&p.x-RADIUS<UNIT(x+1)&&p.z+RADIUS>UNIT(z)&&p.z-RADIUS<UNIT(z+1)&&
       p.y-EYE+BODY>UNIT(y)&&p.y-EYE<UNIT(y+1))return 1;
    for(int j=0;j<MAX_MOBS;j++){
        Mob *m=g->mobs+j;
        if(!m->type)continue;
        if((m->at.x>>16)==x&&(m->at.z>>16)==z&&m->at.y<UNIT(y+1)&&m->at.y+mob_height(m->type)>UNIT(y))return 1;
    }
    return 0;
}
static int top_half(Game *g,Aim a){
    if(a.py!=a.y)return a.py<a.y;
    Fx y=eye_at(g).y+times(a.distance,sinq(g->player.pitch));
    return y-UNIT(a.y)>=HALF;
}
static void used_block(Game *g){
    if(!g->creative)take(selected(g),1);
    g->auto_save=1;g->swing=6;play_sfx(FX_WOOD);
}
static int clear_spot(Game *g,int x,int y,int z){
    Level *w=g->world;
    return within(w,x,y,z)&&address(w,x,y,z)>=0&&
        (item[block(w,x,y,z)].flags&BUILD_OVER)&&!blocked(g,x,y,z);
}
static void footstep(int *x,int *z,unsigned rot,int n){
    *x+=n*ux[rot&3];*z+=n*uz[rot&3];
}
static unsigned angle(Game *g){return ((g->player.yaw+512)>>10)&3;}
static int complement(Kind k,Kind *mate,int *x,int *y,int *z,unsigned rot){
    const Family *f=shape_of(k);
    if(f->type==JO_BED){
        int top=variant(k);*mate=f->part[!top];footstep(x,z,rot,top?-1:1);return 1;
    }
    if(f->type==JO_DOOR&&variant(k)){
        int top=variant(k)>2;
        *mate=f->part[top?variant(k)-2:variant(k)+2];*y+=top?-1:1;return 1;
    }
    return 0;
}
static int pair_present(Level *w,int x,int y,int z,Kind mate,unsigned rot){
    return block(w,x,y,z)==mate&&heading(w,address(w,x,y,z))==rot;
}
void unjoin(Game *g,int x,int y,int z,Kind k,unsigned rot){
    Kind mate;
    if(complement(k,&mate,&x,&y,&z,rot)&&pair_present(g->world,x,y,z,mate,rot))
        place(g->world,x,y,z,0);
}
int hinge_set(Game *g,int x,int y,int z,int open,int remote){
    Level *w=g->world;Kind k=block(w,x,y,z);
    const Family *f=shape_of(k);int v=variant(k);
    int door=f->type==JO_DOOR;
    if(!door&&f->type!=JO_GATE&&f->type!=JO_HATCH)return 0;
    if(f->locked&&!remote){last_message(g,"Use redstone to open iron");return 0;}
    if(door){
        if(!v)return 0;
        if(v>2){y--;v-=2;}
        if(block(w,x,y,z)!=f->part[v]||block(w,x,y+1,z)!=f->part[v+2])return 0;
    }
    if(open==(v-door))return 1;
    if(!open&&(blocked(g,x,y,z)||(door&&blocked(g,x,y+1,z))))return 0;
    if(!place(w,x,y,z,f->part[open+door]))return 0;
    if(door)place(w,x,y+1,z,f->part[open+3]);
    sound_event(g,FX_DOOR,open?SUB_OPEN:SUB_CLOSE,
                &(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF});g->auto_save=1;return 1;
}
/* A chest's normal points toward the player, local -Z at heading 0.
 * Paired halves are never inferred from proximity after placement. */
static int chest_side(const Level *w,int x,int y,int z,unsigned turn,int dir){
    x+=dir*ux[(turn+1)&3];z+=dir*uz[(turn+1)&3];
    return within(w,x,y,z)?address(w,x,y,z):-1;
}
int chest_neighbour(const Level *w,int pos){
    int x,y,z;
    if((unsigned)pos>=(unsigned)w->count)return -1;
    Kind k=w->blocks[pos];int part=chest_half(k);
    if(!part||!located(w,pos,&x,&y,&z))return -1;
    unsigned rot=heading(w,pos);
    int q=chest_side(w,x,y,z,rot,part==1?1:-1);
    if(q<0||chest_base(w->blocks[q])!=chest_base(k)||chest_half(w->blocks[q])!=3-part||heading(w,q)!=rot)return -1;
    return q;
}
int place_chest(Game *g,int x,int y,int z,Kind k){
    Level *w=g->world;int p=within(w,x,y,z)?address(w,x,y,z):-1;
    if(p<0||!coffer(k)||!(item[w->blocks[p]].flags&BUILD_OVER))return 0;
    Kind type=chest_base(k);
    unsigned turn=angle(g);
    int peer=-1,side=0;
    for(int dx=-1;type&&dx<=1;dx+=2){
        int q=chest_side(w,x,y,z,turn,dx);
        if(q<0||chest_base(w->blocks[q])!=type||chest_half(w->blocks[q])||heading(w,q)!=turn)continue;
        peer=q;side=dx;break;
    }
    if(turn&&!reserve(&w->orient,1))return 0;
    int slot=type?store_at(w,p,1):-1;
    if(type&&slot<0){last_message(g,"No storage slots left");return 0;}
    Kind left=type+1,right=type+(type==TRAPPED?6:2);
    Kind chosen=peer<0?(type?type:ENDER_STORE):side==1?left:right;
    if(!place(w,x,y,z,chosen)){
        if(slot>=0)w->stores[slot]=(Store){0};
        return 0;
    }
    if(turn)aim_shape(w,x,y,z,turn);
    if(peer>=0){
        int a,b,c;coords(w,peer,&a,&b,&c);
        if(!place(w,a,b,c,side==1?right:left))place(w,x,y,z,type);
    }
    if(!g->creative)take(selected(g),1);
    g->auto_save=1;g->swing=6;play_sfx(FX_WOOD);return 1;
}
int joinery_put(Game *g,Aim a,int x,int y,int z){
    Level *w=g->world;Kind k=selected(g)->kind;
    const Family *f=shape_of(k);if(!f->type||variant(k)||!clear_spot(g,x,y,z))return 0;
    unsigned rot=angle(g);Kind lo=k,hi=0;int u=x,v=y,h=z;
    if(f->type==JO_DOOR||f->type==JO_BED){
        if(!solid(block(w,x,y-1,z)))return 0;
        if(f->type==JO_DOOR){
            lo=f->part[1];hi=f->part[3];v++;
            int px=x,pz=z;footstep(&px,&pz,rot+1,-1);
            Kind near=block(w,px,y,pz);
            if((near==lo||near==f->part[2])&&heading(w,address(w,px,y,pz))==rot)rot|=HINGE_RIGHT;
        }else{
            hi=f->part[1];footstep(&u,&h,rot,1);
            if(!solid(block(w,u,v-1,h)))return 0;
        }
        if(!clear_spot(g,u,v,h))return 0;
    }else if(f->type==JO_SLAB){
        lo=f->part[top_half(g,a)];rot=0;
    }else if(f->type==JO_STAIR||f->type==JO_HATCH){
        if(top_half(g,a))rot|=FLIPPED;
    }
    if(rot&&!reserve(&w->orient,2))return 0;
    if(!place(w,x,y,z,lo))return 0;
    if(hi&&!place(w,u,v,h,hi)){place(w,x,y,z,AIR);return 0;}
    if(rot){
        aim_shape(w,x,y,z,rot);
        if(hi)aim_shape(w,u,v,h,rot);
    }
    home_schedule(g,x,y,z,lo);
    used_block(g);if(component[lo])circuit_tick(g,0);return 1;
}
int joinery_use(Game *g,Aim a,int sneak){
    if(!a.valid||!shape_id[a.kind])return 0;
    const Family *f=shape_of(a.kind);int v=variant(a.kind);
    int x=a.x,y=a.y,z=a.z;
    Level *w=g->world;Kind k=base_kind(selected(g)->kind);
    if(f->type==JO_SLAB&&v!=2&&k==f->part[0]&&a.py-a.y==(v?-1:1)){
        if(!blocked(g,x,y,z)&&place(w,x,y,z,f->part[2]))used_block(g);
        return 1;
    }
    if(k==DRIVER){
        if(f->type==JO_BED||blocked(g,x,y,z))return 1;
        if(f->type==JO_SLAB){
            if(v==2||!place(w,x,y,z,f->part[!v]))return 1;
        }else{
            unsigned rot=heading(w,address(w,x,y,z)),next=(rot&~3u)|((rot+1)&3);
            if(sneak&&(f->type==JO_STAIR||f->type==JO_HATCH))next=rot^FLIPPED;
            if(sneak&&f->type==JO_DOOR)next=rot^HINGE_RIGHT;
            if(!reserve(&w->orient,2))return 1;
            int u=x,b=y,h=z;Kind mate;
            if(complement(a.kind,&mate,&u,&b,&h,rot)){
                if(!pair_present(w,u,b,h,mate,rot)||blocked(g,u,b,h))return 1;
                aim_shape(w,u,b,h,next);
            }
            if(!aim_shape(w,x,y,z,next))return 1;
        }
        g->auto_save=1;wear_tool(g);play_sfx(FX_CLICK);return 1;
    }
    if(sneak)return 0;
    int door=f->type==JO_DOOR;
    if((door&&v)||f->type==JO_HATCH||f->type==JO_GATE){
        int open=door?(v&1):!v;
        hinge_set(g,x,y,z,open,0);return 1;
    }
    return 0;
}


/* Stair corners depend on four immediate neighbours. Derive them during a
 * mesh rebuild or a nearby collision, so an edit never rewrites adjacent
 * columns or changes the heading that was originally placed. */
static int neighbour_turn(const Level *w,int x,int y,int z,unsigned d){
    footstep(&x,&z,d,1);
    Kind k=block(w,x,y,z);
    return shape_of(k)->type==JO_STAIR?(int)heading(w,address(w,x,y,z)):-1;
}
static Kind stair_corner(const Level *w,int x,int y,int z,Kind k,unsigned *turn){
    unsigned base=*turn;
    for(int ahead=0;ahead<=2;ahead+=2){
        int side=neighbour_turn(w,x,y,z,base+ahead);
        if(side<0||((side^base)&(FLIPPED|1))!=1)continue;
        if(neighbour_turn(w,x,y,z,side+(ahead?0:2))==(int)base)continue;
        if(((side-base)&3)==1)*turn=side;
        return shape_of(k)->part[ahead?1:2];
    }
    return k;
}
static int connects_to(Kind k,int cls){
    if(!k)return 0;
    if(connects[k])return connects[k]==cls;
    if(shape_of(k)->type==JO_GATE)return cls<=JO_WALL;
    return solid(k)&&!item[k].count&&!(item[k].flags&LEAF);
}
static void connected(const Level *w,int x,int y,int z,int cls,Shape *s){
    int mask=0;
    for(int i=0;i<4;i++)if(connects_to(block(w,x+ux[i],y,z+uz[i]),cls))mask|=1<<i;
    Box *p=s->box;
    int e=(mask&2)?16:9,b=(mask&1)?16:9,a=(mask&8)?0:7,c=(mask&4)?0:7;
    if(cls>=JO_GLASS){
        if((mask&10)||!mask)*p++=(Box){{a,0,7},{e,16,9}};
        if(mask&5)*p++=(Box){{7,0,c},{9,16,b}};
    }else if(cls==JO_WALL){
        int pillar=(mask!=10&&mask!=5)||solid(block(w,x,y+1,z));
        if(pillar)*p++=(Box){{4,0,4},{12,16,12}};
        if(mask&10)*p++=(Box){{a,0,5},{e,13,11}};
        if(mask&5)*p++=(Box){{5,0,c},{11,13,b}};
    }else{
        *p++=(Box){{6,0,6},{10,16,10}};
        for(int y0=6;y0<=12;y0+=6){
            if(mask&10)*p++=(Box){{a,y0,7},{e,y0+3,9}};
            if(mask&5)*p++=(Box){{7,y0,c},{9,y0+3,b}};
        }
    }
    s->n=(int)(p-s->box);s->turn=0;
}
/* A vine on a wall follows the supporting face. Free-hanging chains
 * under a canopy have no wall normal and keep a camera-facing leaf. */
static void vine_form(const Level *w,int x,int y,int z,Shape *o){
    o->n=1;o->turn=0;o->box[0]=(Box){{0,0,0},{16,16,16}};
    for(int n=0;n<6;n++){
        if((n>>1)==1)continue;
        Kind k=block(w,x+axis6[n][0],y,z+axis6[n][2]);
        if(!solid(k)||item[k].count)continue;
        if(n&1)o->box[0].lo[n>>1]=15;
        else o->box[0].hi[n>>1]=1;
        return;
    }
}
void form_at(const Level *w,int x,int y,int z,Kind k,Shape *o){
    if(k==SNOW_DUST||on_rail(k)||component[k]==SW_DUST){
        o->n=1;o->turn=0;
        o->box[0]=(Box){{0,0,0},{16,k==SNOW_DUST?2:1,16}};
        return;
    }
    if(low_frond(k)){
        o->n=1;o->turn=0;
        o->box[0]=(Box){{2,0,2},{14,k==FIELD_FERN?13:10,14}};
        return;
    }
    if(k==WALL_VINE){vine_form(w,x,y,z,o);return;}
    if(litter(k)||sunflower(k)){
        o->n=1;o->turn=0;
        o->box[0]=litter(k)?(Box){{0,0,0},{16,3,16}}:
            (Box){{3,0,3},{13,k==SUN_HEAD?14:16,13}};
        return;
    }
    if(connects[k]){connected(w,x,y,z,connects[k],o);return;}
    unsigned turn=heading(w,address(w,x,y,z));
    if(ceramic(k)){
        o->turn=turn;
        if(planter(k)){o->n=1;o->box[0]=(Box){{5,0,5},{11,6,11}};}
        else{
            o->n=3;o->box[0]=(Box){{1,0,1},{15,16,15}};
            o->box[1]=(Box){{5,16,5},{11,17,11}};
            o->box[2]=(Box){{4,17,4},{12,20,12}};
        }
        return;
    }
    if(mounted(k)){mounted_form(k,turn,o);return;}
    if(!variant(k)&&shape_of(k)->type==JO_STAIR)k=stair_corner(w,x,y,z,k,&turn);
    o->turn=turn;
    o->n=coffer(k)?1:item[k].count?item[k].count:1;
    for(int i=0;i<o->n;i++)o->box[i]=shaped_box(k,i,turn);
}

/* Only if the primary ARM grid walk hits a partial structure, find the
 * first actual surface instead of treating the remainder of its cell as
 * opaque. Work entirely in Q16.16 and share three ray slopes over all boxes. */
static Fx far_bound(int64_t d){return d>0x40000000?0x40000000:d< -0x40000000?-0x40000000:(Fx)d;}
static Fx along(int distance,Fx inv){return far_bound(((int64_t)distance*inv)>>16);}
Aim precise_aim(const Game *g,Aim a){
    if(!a.valid||!precise_cell(a.kind))return a;
    const Player *p=&g->player;const Level *w=g->world;
    Vec eye=eye_at(g);
    Fx o[]={eye.x,eye.y,eye.z},cp=cosq(p->pitch);
    Fx d[]={times(sinq(p->yaw),cp),sinq(p->pitch),times(cosq(p->yaw),cp)},dt[3],next[3];
    int sign[3],cell[3]={a.x,a.y,a.z};
    int prev=a.x!=a.px?0:a.y!=a.py?1:2;
    Fx entry=a.distance;
    for(int i=0;i<3;i++){
        sign[i]=d[i]>0?1:-1;int speed=abs(d[i]);
        if(speed<10){dt[i]=0;next[i]=0x40000000;continue;}
        dt[i]=(Fx)((1LL<<32)/speed);
        next[i]=along((UNIT(cell[i]+(sign[i]>0))-o[i])*sign[i],dt[i]);
    }
    for(int j=0;j<20&&entry<=UNIT(6);j++){
        int x=cell[0],y=cell[1],z=cell[2];
        if(!within(w,x,y,z))break;
        Kind k=block(w,x,y,z);
        if(k&&!liquid(k)){
            Fx best=UNIT(6)+1;int side=prev;
            if(!precise_cell(k))best=entry;
            else{
                Shape s;form_at(w,x,y,z,k,&s);
                for(int q=0;q<s.n;q++){
                    const Box *b=s.box+q;
                    int axis=prev;Fx near=0,far=best;
                    for(int i=0;i<3;i++){
                        int lo=UNIT(cell[i])-o[i]+4096*b->lo[i],hi=lo+4096*(b->hi[i]-b->lo[i]);
                        if(!dt[i]){if(lo>0||hi<=0){far=-1;break;}continue;}
                        Fx t=along(sign[i]>0?lo:-hi,dt[i]),u=along(sign[i]>0?hi:-lo,dt[i]);
                        if(t>near){axis=i;near=t;}
                        if(u<far)far=u;
                        if(near>=far)break;
                    }
                    if(near<far&&near<best){best=near;side=axis;}
                }
            }
            if(best<=UNIT(6)){
                return (Aim){x,y,z,x-(side==0?sign[0]:0),y-(side==1?sign[1]:0),z-(side==2?sign[2]:0),1,k,best};
            }
        }
        prev=next[1]<next[0]?1:0;if(next[2]<next[prev])prev=2;
        cell[prev]+=sign[prev];entry=next[prev];next[prev]+=dt[prev];
    }
    return (Aim){0};
}
