/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A fed dolphin leads the swimmer through real water. Find a route on
 * interaction only. Keep its cells relative to the absolute destination
 * so an LRU window shift cannot turn a course into a different chest.
 * No actor reference, coffer contents or temporary search reaches disk. */
enum { DIVE_NODES=1024 };
typedef struct {
    uint8_t x,z;
    uint16_t y,parent,priority;
} DivePoint;
typedef struct {
    DivePoint point[DIVE_NODES];
    uint16_t seen[DIVE_NODES*2],open[DIVE_NODES];
    int used,n;
} DiveSearch;
static int swim_cell(Level *w,int x,int y,int z){
    Kind k=block(w,x,y,z);
    return water(k)||wet_plant(k);
}
static void dive_add(DiveSearch *s,Level *w,int x,int y,int z,int parent,int goal_x,int goal_y,int goal_z){
    if(s->used==DIVE_NODES||!within(w,x,y,z)||!swim_cell(w,x,y,z))return;
    unsigned j=(x*113u+z*537u+y*877u)%(2*DIVE_NODES);
    while(s->seen[j]){
        DivePoint *p=s->point+s->seen[j]-1;
        if(p->x==x&&p->z==z&&p->y==y)return;
        j=(j+1)%(2*DIVE_NODES);
    }
    unsigned n=s->used++;
    int dx=abs(goal_x-x),dz=abs(goal_z-z),dy=abs(goal_y-y);
    /* Prefer level swimming when equally far from the hull. */
    int rank=(dx+dz+dy)*8+(dy>7?7:dy);
    s->point[n]=(DivePoint){x,z,y,parent,rank};
    s->seen[j]=n+1;
    int h=s->n++;
    while(h>0){
        int parent_slot=(h-1)/2;
        if(s->point[s->open[parent_slot]].priority<=rank)break;
        s->open[h]=s->open[parent_slot];h=parent_slot;
    }
    s->open[h]=n;
}
static int dive_pop(DiveSearch *s){
    int best=s->open[0],end=s->open[--s->n],i=0;
    while(2*i+1<s->n){
        int c=2*i+1;
        if(c+1<s->n&&s->point[s->open[c+1]].priority<s->point[s->open[c]].priority)c++;
        if(s->point[s->open[c]].priority>=s->point[end].priority)break;
        s->open[i]=s->open[c];i=c;
    }
    s->open[i]=end;return best;
}
static int dive_search(DiveSearch *s,Level *w,Vec start,const int chest[3],DiveRoute *r){
    int x=chest[0]-w->land->ox,y=chest[1],z=chest[2]-w->land->oz;
    /* Finish beside the hatch, leaving a clear line through water from
     * the swimmer to the lid. Do not lead to an inaccessible hold. */
    if(!swim_cell(w,x,y+1,z)||!swim_cell(w,x,y+2,z))return 0;
    s->used=s->n=0;memset(s->seen,0,sizeof s->seen);
    dive_add(s,w,start.x>>16,start.y>>16,start.z>>16,0,x,y+2,z);
    while(s->n){
        int i=dive_pop(s);
        const DivePoint *p=s->point+i;
        int dx=p->x-x,dz=p->z-z,dy=p->y-y;
        if(dx*dx+dz*dz==1&&dy==2){
            int n=0;
            for(;;){
                if(n==DIVE_PATH||abs(p->x-x)>127||abs(p->z-z)>127||abs(p->y-y)>127)return 0;
                r->steps[n][0]=p->x-x;r->steps[n][1]=p->y-y;r->steps[n++][2]=p->z-z;
                if(!p->parent)break;
                p=s->point+p->parent-1;
            }
            r->x=chest[0];r->y=y;r->z=chest[2];r->left=n;
            return 1;
        }
        static const int8_t dirs[6][3]={{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{0,1,0},{0,-1,0}};
        for(int d=0;d<6;d++)dive_add(s,w,p->x+dirs[d][0],p->y+dirs[d][1],p->z+dirs[d][2],i+1,x,y+2,z);
    }
    return 0;
}
int guide_dolphin(Game *g,int slot){
    Mob *m=g->mobs+slot;Level *w=g->world;
    if(!m->hp||(m->state&PANIC)||(g->animal[slot].flags&LEASHED)||net_online())return 0;
    if(g->dive.owner)return 0;
    int chests[4][3],n=wreck_chests(w,m->at,chests);
    if(!n)return 0;
    DiveSearch *s=malloc(sizeof *s);
    if(!s)return 0;
    DiveRoute route={0};
    for(int i=0;i<n;i++)if(dive_search(s,w,m->at,chests[i],&route)){
        route.owner=slot+1;route.ttl=1200;g->dive=route;
        break;
    }
    free(s);return !!route.owner;
}
static int lead_swimmer(Game *g,int i){
    DiveRoute *r=&g->dive;Mob *m=g->mobs+i;Level *w=g->world;
    if(!w->land||w->region||!g->player.hp||!r->ttl||(m->state&PANIC)||
       g->impacts[i].step||(g->animal[i].flags&LEASHED))goto stop;
    int x=r->x-w->land->ox,z=r->z-w->land->oz;
    if(!unopened_hull(w,x,r->y,z))goto stop;
    Vec *a=&m->at;
    if(!swim_cell(w,a->x>>16,a->y>>16,a->z>>16))goto stop;
    r->ttl--;m->state&=~(MOVE|PURSUE);m->vx=m->vy=m->vz=0;
    if(!in_school_range(*a,g->player.at,12))return 1;
    if(!r->left){
        if(!r->linger)goto stop;
        r->linger--;
        return 1;
    }
    int8_t *to=r->steps[r->left-1];
    int X=x+to[0],Y=r->y+to[1],Z=z+to[2];
    if(!swim_cell(w,X,Y,Z))goto stop;
    Fx dx=UNIT(X)+HALF-a->x,dy=UNIT(Y)+ONE/8-a->y,dz=UNIT(Z)+HALF-a->z;
    if(mag(dx)>ONE*2||mag(dy)>ONE*2||mag(dz)>ONE*2)goto stop;
    if(dx||dz){
        int da=((mob_heading(dx,dz)-m->yaw+2048)&4095)-2048;
        m->yaw=(m->yaw+limit(da,-256,256))&4095;
        if(mag(da)>640)return 1;
    }
    const Fx speed=ONE/4;
    m->vx=limit(dx,-speed,speed);m->vy=limit(dy,-speed,speed);m->vz=limit(dz,-speed,speed);
    a->x+=m->vx;a->y+=m->vy;a->z+=m->vz;
    m->state|=MOVE;m->phase=(m->phase+220)&4095;
    if(m->vx==dx&&m->vy==dy&&m->vz==dz&&!--r->left){
        r->linger=120;
        last_message(g,"The dolphin stops above the wreck");
    }
    return 1;
stop:
    r->owner=0;return 0;
}
