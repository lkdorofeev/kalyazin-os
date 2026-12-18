/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See LICENSES/ClassiCube.txt for the original notice and conditions. */
/* Controller-only adaptation of ClassiCube's terrain particles. Use a
 * smaller stratified grid and 4x4 crops of the actual struck face. Travel
 * and lifetime are fixed simulation ticks, independent of frame rate. */
static void chip_shape(const Level *w,int x,int y,int z,Kind k,Shape *s){
    if(shaped(k)){
        form_at(w,x,y,z,k,s);
        if(s->n)return;
    }
    s->turn=0;
    s->n=limit(item[k].count,0,sizeof s->box/sizeof *s->box);
    if(k==SNOW_DUST||!s->n){
        s->n=1;s->box[0]=(Box){{0,0,0},{16,k==SNOW_DUST?2:16,16}};
    }else memcpy(s->box,boxes+item[k].box,s->n*sizeof(Box));
}
static int chip_blocked(const Level *w,Fx x,Fx y,Fx z){
    Kind k=block(w,x>>16,y>>16,z>>16);
    if(k==SNOW_DUST)return (y&65535)<8192;
    if(!solid(k))return 0;
    if(!item[k].count&&!shaped(k))return 1;
    Shape s;chip_shape(w,x>>16,y>>16,z>>16,k,&s);
    x=(x>>12)&15;y=(y>>12)&15;z=(z>>12)&15;
    for(int i=0;i<s.n;i++){
        const Box *b=s.box+i;
        if(x>=b->lo[0]&&x<b->hi[0]&&y>=b->lo[1]&&y<b->hi[1]&&z>=b->lo[2]&&z<b->hi[2])return 1;
    }
    return 0;
}
/* Clip the next step before interpolation. Even a slow display cannot
 * show a fragment travelling through the floor or an adjacent wall. */
static void chip_step(const Level *w,Chip *c){
    Fx x=c->at.x+c->step.x,y=c->at.y+c->step.y,z=c->at.z+c->step.z;
    if(!chip_blocked(w,x,y,z))return;
    if(chip_blocked(w,x,c->at.y,z)){
        c->step.x=c->step.z=0;
        x=c->at.x;z=c->at.z;
    }
    if(chip_blocked(w,x,y,z)){
        if(c->step.y<0&&c->life>4)c->life=4;
        c->step.y=0;c->step.x>>=1;c->step.z>>=1;
    }
}
static void tick_chips(Game *g){
    unsigned keep=0;
    for(unsigned i=0;i<g->chips;i++){
        Chip *c=g->chip+i;
        if(!--c->life)continue;
        c->at.x+=c->step.x;c->at.y+=c->step.y;c->at.z+=c->step.z;
        c->angle+=c->spin;
        c->step.x-=c->step.x>>4;c->step.z-=c->step.z>>4;
        c->step.y=limit(c->step.y-c->gravity*256,-16384,16384);
        chip_step(g->world,c);
        if(i!=keep)g->chip[keep]=*c;
        keep++;
    }
    g->chips=keep;
}
static void release_chips(Game *g,Aim a,const Shape *shape,int broken){
    if(!scene||!(scene->detail&1))return;
    int dx=limit(a.px-a.x,-1,1),dy=limit(a.py-a.y,-1,1),dz=limit(a.pz-a.z,-1,1);
    int face=dx?(dx>0):dy?2+(dy>0):4+(dz>0);
    Kind k=a.kind;
    if(shape->turn){
        static const uint8_t sides[4][6]={{0,1,2,3,4,5},{4,5,2,3,1,0},{1,0,2,3,5,4},{5,4,2,3,0,1}};
        face=sides[shape->turn&3][face];
        if((face>>1)==1&&(shape->turn&FLIPPED))face^=1;
    }
    int tile=node_tile(k,face);
    if(!tile)return;
    const uint8_t *art=scene->textures[tile-1];
    int soft=item[k].flags&(LEAF|PLANT),wood=item[k].flags&LOGS;
    int count=!broken?3:soft||k==SNOW_DUST?14:26;
    uint32_t seed=dice((unsigned)(g->extra.ox+a.x)*97u+(unsigned)(g->extra.oz+a.z)*131u+
                       a.y*17u+k*307u+g->ticks*977u);
    int cell[]={a.x,a.y,a.z};
    Fx hit[3]={0};
    if(!broken){
        Vec eye=eye_at(g);
        Fx flat=times(cosq(g->player.pitch),a.distance);
        hit[0]=eye.x+times(flat,sinq(g->player.yaw));
        hit[1]=eye.y+times(a.distance,sinq(g->player.pitch));
        hit[2]=eye.z+times(flat,cosq(g->player.yaw));
        if(shape->n==1){
            Box b=shape->box[0];
            for(int j=0;j<3;j++)
                hit[j]=limit(hit[j],UNIT(cell[j])+b.lo[j]*4096,UNIT(cell[j])+b.hi[j]*4096);
        }
    }
    if(g->chips+count>MAX_CHIPS){
        unsigned keep=MAX_CHIPS-count;
        memmove(g->chip,g->chip+g->chips-keep,keep*sizeof(Chip));
        g->chips=keep;
    }
    for(int i=0;i<count;i++){
        unsigned bits=dice(seed+i*0x9e3779b9u);
        /* Walk a permutation for sparse glass, petals and cutout leaves.
         * A crop can still have transparent pixels, but never all 16. */
        unsigned sample=bits&255;
        for(int n=0;!art[sample];n++){
            if(n==255)return;
            sample=(sample+71)&255;
        }
        int u=limit((int)(sample&15)-2,0,12),v=limit((int)(sample>>4)-2,0,12);
        int grid=count==14?i*2:i+(i>=13);
        int slot[]={grid%3,grid/3%3,grid/9};
        int normal[]={dx,dy,dz};
        /* Scatter within real parts, including flipped stair treads. */
        Box b=shape->box[((bits>>16)*shape->n)>>16];
        Fx at[3],speed[3];
        for(int j=0;j<3;j++){
            int noise=(int)((bits>>(j*8))&255)-128;
            if(broken){
                int fraction=683+1365*slot[j]+noise*3;
                at[j]=UNIT(cell[j])+b.lo[j]*4096+(b.hi[j]-b.lo[j])*fraction;
                speed[j]=(slot[j]-1)*4736+noise*16+normal[j]*1280;
            }else{
                at[j]=hit[j]+(normal[j]?normal[j]*4096:noise*48);
                speed[j]=normal[j]*4608+noise*32;
            }
        }
        speed[1]+=broken?6048:3840;
        int width=(broken?5:3)+((bits>>24)&3);
        int height=wood?width/2:width-(int)((bits>>26)&1);
        int spin=4+((bits>>27)&7);
        Chip *c=g->chip+g->chips++;
        *c=(Chip){.at={at[0],at[1],at[2]},.step={speed[0],speed[1],speed[2]},
            .tile=tile-1,.uv=u|(v<<4),.size=width|(height<<4),
            .life=broken?10+(bits&7):5+(bits&3),.angle=bits>>16,
            .spin=(bits>>31)?spin:-spin,.gravity=soft?4:wood?7:9};
        chip_step(g->world,c);
    }
}
