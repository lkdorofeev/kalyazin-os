/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Project the sky through the regular cutout/depth path. The keys 1..4
 * sit behind every face even at the widest lens and maximum range.
 * Nothing is inferred from the RGB of terrain, windows or leaves. */
enum { SKY_SUN,SKY_MOON,SKY_STAR,SKY_CLOUD,SKY_SHOWER };
static uint8_t sky_nearest(unsigned rgb){
    int r=rgb>>19,g=(rgb>>10)&63,b=(rgb>>3)&31;
    int best=20000;uint8_t found=1;
    /* Reserve the palette's clear and sky entries. */
    for(int i=1;i<255;i++){
        uint16_t c=scene->palette[i];
        int dr=(c>>11)-r,dg=((c>>5)&63)-g,db=(c&31)-b;
        int score=dr*dr*3+dg*dg+db*db*2;
        if(score<best){best=score;found=i;}
    }
    return found;
}
static int sky_tile(int style,int phase){
    uint32_t key=0xe4000000u|(unsigned)style<<8|phase;
    unsigned h=(key*2654435761u)>>23;
    for(int i=0;i<INLAYS;i++,h=(h+1)&511){
        if(inlays[h].key==key){inlays[h].frame=paint_frame;return FIRST_INLAY+h;}
        if(!inlays[h].key)break;
    }
    int slot=pick_cell(key);if(!slot)return -1;
    uint8_t *t=scene->textures[FIRST_INLAY+slot-1];
    /* Pattern cells are 12 blocks wide at cloud altitude. Compose long
     * joined banks and smaller, disconnected trailing clouds. */
    static const uint16_t sky[16]={
        0x001e,0x003e,0x0800,0x0c00,0x0000,0x0000,0xf003,0x3001,
        0x0040,0x0000,0x0c00,0x0c10,0x0038,0x0000,0x0000,0x0000};
    uint8_t snow=sky_nearest(0xfffdf8),cool=sky_nearest(0xddeaff),gray=sky_nearest(0xb1c5db);
    uint8_t deep=sky_nearest(0x8798b1),warm=sky_nearest(0xffefae),gold=sky_nearest(0xffc470);
    for(int j=0;j<16;j++)for(int i=0;i<16;i++){
        int x=2*i-15,y=2*j-15,d=abs(x)>abs(y)?abs(x):abs(y);
        uint32_t v=dice((unsigned)(78+17*j+i));
        int a=0;
        if(style==SKY_CLOUD||style==SKY_SHOWER){
            int filled=sky[j]>>i&1,edge=(sky[(j+1)&15]>>i&1)==0;
            if(style==SKY_SHOWER)filled|=(sky[(j+6)&15]>>((i+8)&15))&1;
            if(filled)a=style==SKY_SHOWER?(edge?deep:gray):edge?cool:snow;
        }else if(style==SKY_SUN){
            a=d<=7?snow:d<=9?warm:d<=11?gold:0;
        }else if(style==SKY_MOON){
            static const int16_t cutoff[]={-16,-8,0,8,16,8,0,-8};
            if(d<=11){
                int side=phase>4?-x:x;
                a=side<cutoff[phase]?deep:(v&7)==0?gray:((v&7)==1?cool:snow);
            }
        }else a=i?gray:snow;
        t[j*16+i]=(uint8_t)a;
    }
    return FIRST_INLAY+slot-1;
}
static void far_strip(int y,int x,int right,int tile,int shade,int depth,Fx u,Fx v,Fx du,Fx dv){
    if(y<0||y>=240||right<=0||x>=400||tile<0||active->actor_spans+1>=MAX_ACTOR)return;
    if(x<0){u-=du*x;v-=dv*x;x=0;}
    if(right>400)right=400;
    if(right<=x)return;
    int i=++active->actor_spans;
    scene->spans[i]=(ActorSpan){u,v,du,dv,depth<<10,0,x,(right-x)|((tile>>8)<<12),
                                 scene->actor_row[y],tile,128|shade};
    scene->actor_row[y]=i;
    scene->actor_mask[y]|=cover16(x,right);
}
static void celestial(Game *g,int angle){
    int high=sinq(angle);
    int is_moon=high<0;
    int sign=is_moon?-1:1;
    Vec pos=camera((Vec){sign*cosq(angle),sign*times(high,57866),sign*times(high,30761)});
    if(pos.z<ONE/8)return;
    int x=200+pos.x*lens/pos.z,y=120-pos.y*lens/pos.z;
    int d=(is_moon?5325:6720)*lens/pos.z+1;
    if(x+d<0||x-d>=400||y+d<0||y-d>=240)return;
    int tile=sky_tile(is_moon?SKY_MOON:SKY_SUN,is_moon?(g->ticks/24000)&7:0);
    int step=HALF/d;
    for(int j=0;j<2*d;j++)
        far_strip(y-d+j,x-d,x+d,tile,6,2,step/2,step*j+step/2,step,0);
}
static void constellation(Game *g,int angle){
    const int tile=sky_tile(SKY_STAR,0);
    Fx s=sinq(angle),c=cosq(angle);
    for(int i=0;i<600;i++){
        unsigned v=dice((unsigned)i*773+g->seed);
        int h=v&4095,t=(v>>13&2047)-1024;
        Fx ct=cosq(t);
        Fx x=times(ct,cosq(h)),y=times(ct,sinq(h)),z=sinq(t);
        Vec p=camera((Vec){times(x,c)-times(y,s),times(x,s)+times(y,c),z});
        if(p.z<ONE/8)continue;
        int px=200+p.x*lens/p.z,py=120-p.y*lens/p.z;
        int size=(v>>28)==0?2:1;
        far_strip(py,px,px+size,tile,6,1,(v&256)?0:4096,0,0,0);
        if(size==2)far_strip(py+1,px,px+1,tile,6,1,0,0,0,0);
    }
}
static void sky_scene(Game *g){
    if(!(g->visuals&SHOW_SKY)||g->region||g->underwater||worker.cave.cover||!(scene->detail&1))return;
    int angle=(int)(g->clock*4096u/24000u)-1024;
    int wet=local_weather(g)!=SKY_DRY;
    if(!wet){
        if(g->light<7)constellation(g,angle);
        celestial(g,angle);
    }
    Vec eye=eye_at(g);
    int h=limit(UNIT(128)-eye.y,UNIT(16),UNIT(132));
    int tile=sky_tile(wet?SKY_SHOWER:SKY_CLOUD,0);
    int shade=g->light<7?0:g->light<11?3:6;
    const int width=256;
    Fx origin_u=eye.x+UNIT(g->extra.ox%width)+(int)((g->ticks%15360)*65536u/60);
    Fx origin_v=eye.z+UNIT(g->extra.oz%width);
    for(int y=0;y<240;y++){
        int dy=239-2*y;
        Fx up=sp*lens+(cp*dy)/2;
        if(up<ONE*lens/5)continue; /* hide the repeated plane in the far haze */
        Fx forward=cp*lens-(sp*dy)/2;
        Fx dist=(Fx)(((int64_t)h*ONE)/up);
        Fx a=times(sy,forward)-cy*200+cy/2;
        Fx b=times(cy,forward)+sy*200-sy/2;
        Fx u=(origin_u+times(a,dist))/width,v=(origin_v+times(b,dist))/width;
        Fx du=times(cy,dist)/width,dv=-times(sy,dist)/width;
        far_strip(y,0,400,tile,shade,4,u,v,du,dv);
    }
}
