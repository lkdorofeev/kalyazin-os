/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Particle art from the supplied Mineclonia mcl_player/textures/
 * mcl_particles_bubble.png. Eight source samples per side, passed
 * through the active world palette once on first use. */
static int current_tile(void){
    const uint32_t key=0xe4000500u;
    unsigned h=(key*2654435761u)>>23;
    for(int i=0;i<INLAYS;i++,h=(h+1)&511){
        if(inlays[h].key==key){inlays[h].frame=paint_frame;return FIRST_INLAY+h;}
        if(!inlays[h].key)break;
    }
    int slot=pick_cell(key);if(!slot)return -1;
    #include "bubble.inc"
    uint8_t pal[5]={0};
    for(int i=1;i<5;i++)pal[i]=sky_nearest(rgb[i]);
    uint8_t *t=scene->textures[FIRST_INLAY+slot-1];
    for(int i=0;i<256;i++)t[i]=pal[sample[((i>>5)<<3)|((i>>1)&7)]];
    return FIRST_INLAY+slot-1;
}
/* Discovery is local to the camera. Changing the view angle alone
 * needs no rescan. A recenter or world edit changes the level stamp.
 * This table only limits decoration. Breath and movement always use
 * the whole column, including in unmeshed regions and with effects off. */
static void jet_candidate(Level *w,int x,int y,int z,int end,int dir){
    if(!dir||end<y)return;
    unsigned i=w->bubbles.n,cap=sizeof w->bubbles.jets/sizeof w->bubbles.jets[0];
    /* Keep the closest columns when a player builds a wide fountain. */
    if(i==cap){
        int ax=x-w->bubbles.x,az=z-w->bubbles.z,far=ax*ax+az*az;
        for(unsigned j=0;j<cap;j++){
            ax=(int)w->bubbles.jets[j].x-w->bubbles.x;az=(int)w->bubbles.jets[j].z-w->bubbles.z;
            if(ax*ax+az*az>far){far=ax*ax+az*az;i=j;}
        }
        if(i==cap)return;
    }else w->bubbles.n++;
    w->bubbles.jets[i].x=x;w->bubbles.jets[i].z=z;
    w->bubbles.jets[i].low=y;w->bubbles.jets[i].high=end;
    w->bubbles.jets[i].drift=dir;
}
static void find_currents(Level *w,int eye_x,int eye_y,int eye_z){
    if(w->bubbles.valid&&w->bubbles.stamp==w->stamp&&
       abs(eye_x-w->bubbles.x)<3&&abs(eye_y-w->bubbles.y)<3&&abs(eye_z-w->bubbles.z)<3)return;
    w->bubbles.valid=1;w->bubbles.stamp=w->stamp;
    w->bubbles.x=eye_x;w->bubbles.y=eye_y;w->bubbles.z=eye_z;w->bubbles.n=0;
    int top=limit(eye_y+10,0,w->h-1),bottom=limit(eye_y-11,1,w->h-1);
    int stride=w->land?256:w->w*w->l;
    /* X is contiguous in a loaded 16-wide chunk. The old vertical
     * walk hit the same cache sets up to 22 times for every X/Z.
     * Search contiguous rows for the two possible base materials,
     * then inspect only actual columns. Also test the bottom row for
     * tall columns whose source lies below the discovery volume. */
    int left=limit(eye_x-10,0,w->w),right=limit(eye_x+11,0,w->w);
    int near=limit(eye_z-10,0,w->l),far=limit(eye_z+11,0,w->l);
    if(top<bottom)return;
    for(int x=left;x<right;){
        int endx=w->land?limit((x|15)+1,x,right):right;
        for(int z=near;z<far;z++){
            int ix=address(w,x,bottom-1,z);
            if(ix<0)continue;
            const Kind *row=w->blocks+ix;
            int n=endx-x;
            if(bottom>1)for(int i=0;i<n;i++){
                if(!source_water(row[i])||!source_water(row[i+stride]))continue;
                int drift=water_jet(w,x+i,bottom-1,z);
                if(!drift)continue;
                int end=bottom;
                for(int at=i+2*stride;end<top&&source_water(row[at]);at+=stride)end++;
                jet_candidate(w,x+i,bottom,z,end,drift);
            }
            for(int y=bottom-1;y<top;y++,row+=stride)for(int i=0;i<n;i++){
                Kind k=row[i];
                if(k!=SOUL_SAND&&k!=MAGMA_BLOCK)continue;
                if(!source_water(row[i+stride]))continue;
                int end=y+1;
                for(int at=i+2*stride;end<top&&source_water(row[at]);at+=stride)end++;
                jet_candidate(w,x+i,y+1,z,end,k==SOUL_SAND?1:-1);
            }
        }
        x=endx;
    }
}
static void draw_currents(Game *g){
    Level *w=g->world;
    Vec eye=eye_at(g);
    find_currents(w,eye.x>>16,eye.y>>16,eye.z>>16);
    if(!w->bubbles.n)return;
    int tile=current_tile();
    if(tile<0)return;
    light=10-(15-scene->light)/4;
    unsigned elapsed=((g->ticks&65535u)<<16)+(unsigned)g->subtick;
    for(int i=0;i<w->bubbles.n;i++){
        int x=w->bubbles.jets[i].x,z=w->bubbles.jets[i].z;
        int lo=w->bubbles.jets[i].low,hi=w->bubbles.jets[i].high;
        int dir=w->bubbles.jets[i].drift;
        if(lo<(eye.y>>16)-9)lo=(eye.y>>16)-9;
        if(hi>(eye.y>>16)+9)hi=(eye.y>>16)+9;
        uint32_t hash=dice((unsigned)x*65537u+z*257u);
        /* Each source column has its own stream. A particle keeps
         * its radius and orbit as it crosses a block boundary. */
        unsigned clock=hash+(dir>0?(elapsed>>4):0u-(elapsed>>4));
        Fx phase=(Fx)(clock&(HALF-1));
        for(int k=lo*2;k<=hi*2+1;k++){
            unsigned particle=((unsigned)k-(clock>>15))&255;
            uint32_t h=dice(hash+particle);
            Fx height=HALF*k+phase;
            int angle=(int)(((elapsed>>9)+h)&4095);
            Fx wobble=9000+(int)((h>>15)&8191);
            Vec pos={UNIT(x)+HALF+times(sinq(angle),wobble),height,
                     UNIT(z)+HALF+times(cosq(angle),wobble)};
            Vec p=camera(minus(pos,eye));
            Fx r=4100+(int)(h&4095);
            if(r<p.z/80)r=p.z/80;
            fleck(p,tile+1,r);
        }
    }
}
