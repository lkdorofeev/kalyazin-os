/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* mcl_mobs/movement.lua and mobs_mc/{cod,salmon,tropical_fish}.lua.
 * School membership is local to loaded water. Nothing is written to saves
 * and formation changes do not consume the world's random stream. */
static unsigned school_slots(int type){
    return type==BEAST_COD?8:type==BEAST_SALMON?5:type==BEAST_TROPICAL_FISH?9:0;
}
static int in_school_range(Vec a,Vec b,int r){
    int64_t x=a.x-b.x,y=a.y-b.y,z=a.z-b.z,bound=UNIT(r);
    if(x< -bound||x>bound||y< -bound||y>bound||z< -bound||z>bound)return 0;
    return x*x+y*y+z*z<=bound*bound;
}
/* mobs_mc/dolphin.lua checks for a swimmer every 0.3 s. Match the
 * five-second grace window on a fixed cadence, independently of the
 * world's random sequence. No actor-slot reference crosses a reload. */
static void swim_partner(Game *g){
    if(!g->player.hp||!g->run||g->underwater!=1||g->player.fly||g->extra.riding||net_online()){
        g->dolphin=0;return;
    }
    if(g->dolphin){
        int i=g->dolphin-1;
        Mob *m=&g->mobs[i];
        if(m->type!=BEAST_DOLPHIN||!m->hp||(m->state&PANIC)||
           (g->animal[i].flags&LEASHED)||!in_school_range(g->player.at,m->at,16))
            g->dolphin=0;
    }
    if(g->ticks%6)return;
    int best=-1;
    int64_t score=(int64_t)UNIT(16)*UNIT(16);
    Vec eye=g->player.at;
    Kind head=block(g->world,eye.x>>16,(eye.y-g->eye_drop)>>16,eye.z>>16);
    if(water(head)||wet_plant(head))for(int i=0;i<MAX_MOBS;i++){
        const Mob *m=g->mobs+i;
        if(m->type!=BEAST_DOLPHIN||!m->hp||(m->state&PANIC)||(g->animal[i].flags&LEASHED))continue;
        Vec a=m->at;
        int64_t x=a.x-eye.x,y=a.y-eye.y,z=a.z-eye.z;
        int64_t d=x*x+y*y+z*z;
        if(d>=score)continue;
        Kind k=block(g->world,a.x>>16,a.y>>16,a.z>>16);
        if((water(k)||wet_plant(k))&&sight(g,m)){score=d;best=i;}
    }
    g->dolphin=(uint8_t)(best+1);
    if(best>=0)g->extra.pack.dolphin_grace=(Status){.rank=1,.time=100};
}
static Fx dolphin_step(Mob *m,Fx dx,Fx dz){
    Fx reach=ONE*5/2;
    int da=((mob_heading(dx,dz)-m->yaw+2048)&4095)-2048;
    m->yaw=(m->yaw+limit(da,-228,228))&4095;
    m->state&=~MOVE;
    if((int64_t)dx*dx+(int64_t)dz*dz<(int64_t)reach*reach||mag(da)>768)return 0;
    m->state|=MOVE;
    return limit(largest(dx,dz)/12,8200,22938);
}
void school_fish(Game *g){
    uint8_t old[MAX_MOBS],eligible[MAX_MOBS]={0};
    int count=0;
    for(int i=0;i<MAX_MOBS;i++){
        const Mob *m=g->mobs+i;
        if(!school_slots(m->type)||!m->hp||(m->state&PANIC)||(g->animal[i].flags&LEASHED))continue;
        Kind k=block(g->world,m->at.x>>16,m->at.y>>16,m->at.z>>16);
        if(water(k)||wet_plant(k)){eligible[i]=1;count++;}
    }
    memcpy(old,g->shoal,sizeof old);
    memset(g->shoal,0,sizeof g->shoal);
    memset(g->shoal_rank,0,sizeof g->shoal_rank);
    if(count<2)return;
    /* Reconnect nearby members first. A school should not exchange its
     * leader each time two streams meet. Give new schools the remaining fish. */
    for(int pass=0;pass<2;pass++)for(int i=0;i<MAX_MOBS;i++){
        if(!eligible[i]||g->shoal[i]||((old[i]==i+1)!=(pass==0)))continue;
        Mob *a=g->mobs+i;
        unsigned rank=0,cap=school_slots(a->type);
        for(int recruit=pass;recruit<2;recruit++)for(int j=0;j<MAX_MOBS&&rank<cap;j++){
            const Mob *b=g->mobs+j;
            if(j==i||!eligible[j]||g->shoal[j]||a->type!=b->type)continue;
            if(!recruit&&old[j]!=i+1)continue;
            if(recruit&&old[j]==j+1)continue;
            if(!in_school_range(a->at,b->at,recruit?8:11))continue;
            if(!clear_mob_path(g->world,a->at,b->at))continue;
            g->shoal[j]=i+1;g->shoal_rank[j]=(uint8_t)++rank;
        }
        if(rank)g->shoal[i]=i+1;
    }
}
static Fx swim_with_school(Game *g,int i,Fx speed){
    unsigned rank=g->shoal_rank[i],id=g->shoal[i];
    Mob *m=g->mobs+i;
    if(!id||!school_slots(m->type))return speed;
    const Mob *head=g->mobs+id-1;
    if(head->type!=m->type||!head->hp||!in_school_range(m->at,head->at,11)){
        leave_school(g,i);return speed;
    }
    /* Alternate shoulders and trail behind the leader. Smooth changes of
     * direction with a bounded angular step, including a turn from behind. */
    Fx side=(rank&1?1:-1)*(ONE/3+(int)(rank%3)*ONE/8);
    Fx aft=HALF+(int)((rank-1)>>1)*(ONE*3/5);
    Fx s=sinq(head->yaw),c=cosq(head->yaw);
    Fx x=head->at.x-m->at.x+times(c,side)-times(s,aft);
    Fx z=head->at.z-m->at.z-times(s,side)-times(c,aft);
    Fx gap=largest(x,z);
    m->timer=12;
    if(gap<ONE/6){m->state&=~MOVE;return 0;}
    s=sinq(m->yaw);c=cosq(m->yaw);
    Fx cross=times(x,c)-times(z,s),dot=times(x,s)+times(z,c);
    int turn=dot<0?(cross<0?-156:156):limit(cross>>8,-130,130);
    m->yaw=(m->yaw+turn)&4095;
    m->state|=MOVE;
    if(dot<0)return speed>>2;
    if(gap>UNIT(2))return speed+(speed>>1);
    return gap<HALF?speed>>1:speed;
}
