/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Controller only. Recompute on a cell change or a terrain edit. Palette
 * entries stay shared with the normal ARM renderer. No extra light volume,
 * no queries from the scanline loop and no dependency on the clock for rays. */
static int cave_source(const Level *w,int x,int y,int z){
    int strongest=0;
    for(int dz=-6;dz<=6;dz++)for(int dx=abs(dz)-6;dx<=6-abs(dz);dx++){
        int lateral=abs(dx)+abs(dz);
        if(15-lateral<=strongest)continue;
        int lo=y-(6-lateral),hi=y+(6-lateral);
        if(lo<0)lo=0;
        if(hi>=w->h)hi=w->h-1;
        if(!within(w,x+dx,lo,z+dz))continue;
        int col=address(w,x+dx,lo,z+dz);
        if(col<0)continue;
        for(int a=lo;a<=hi;a++,col+=256){
            Kind k=w->blocks[col];
            if(!k||!(item[k].flags&LIGHT))continue;
            int strength=item[k].light-lateral-abs(a-y);
            if(strength<=strongest)continue;
            /* A hidden lava lake must not illuminate a sealed tunnel. */
            int n=abs(dx);if(abs(dz)>n)n=abs(dz);if(abs(a-y)>n)n=abs(a-y);
            int blocked=0;
            for(int i=1;i<n;i++){
                int u=x+(dx*i+(dx<0?-n:n)/2)/n;
                int v=y+((a-y)*i+(a<y?-n:n)/2)/n;
                int b=z+(dz*i+(dz<0?-n:n)/2)/n;
                if(opaque(block(w,u,v,b))){blocked=1;break;}
            }
            if(!blocked)strongest=strength;
            if(strongest>=13)return 13;
        }
    }
    return strongest;
}
static void sample_cave(const Game *g){
    const Level *w=g->world;
    CaveLight *s=&worker.cave;
    if(!w->land||w->region||w->h!=LAND_TALL||
       (w->land->natural!=LAND_CLIMATE&&w->land->natural!=LAND_WILDERNESS)){
        s->generator=s->cover=0;s->biome=BIO_COUNT;
        return;
    }
    int x=g->player.at.x>>16,y=g->player.at.y>>16,z=g->player.at.z>>16;
    int ax=x+w->land->ox,az=z+w->land->oz;
    if(s->generator==w->land->natural&&s->seed==w->seed&&s->stamp==w->stamp&&
       s->x==ax&&s->z==az&&s->y==y&&s->submerged==g->underwater)return;
    *s=(CaveLight){ax,y,az,w->seed,w->stamp,w->land->natural,0,0,BIO_COUNT,g->underwater};
    if(y<0||y>=w->h-4)return;
    /* Keep trees, bridges, player roofs and open water in natural light.
     * Check actual columns as well as depth under the terrain surface.
     * Skylight can reach the player through a shaft beside their feet. */
    if(g->underwater==1)s->biome=current_biome(g,x,y,z);
    int ground=climate_height(w->seed,ax,az,generated_structures(w->land));
    if(ground-y<3)return;
    static const int8_t rays[][2]={{0,0},{3,0},{-3,0},{0,3},{0,-3}};
    int shade=0;
    for(unsigned i=0;i<5;i++){
        int u=x+rays[i][0],v=z+rays[i][1],thick=0;
        if(!within(w,u,y,v))continue;
        int first=address(w,u,y,v);
        if(first<0)continue;
        for(int k=1;k<=64&&k+y<w->h;k++){
            Kind b=w->blocks[first+256*k];
            if(b&&opaque(b)&&!(item[b].flags&LOGS)&&++thick==6)break;
        }
        shade+=i?thick:4*thick;
    }
    if(shade<18)return;
    s->cover=shade>=42&&ground-y>=10?3:shade>=32&&ground-y>=6?2:1;
    s->biome=current_biome(g,x,y-1,z);
    s->light=cave_source(w,x,y,z);
}
static int cave_brightness(const Game *g){
    const CaveLight *s=&worker.cave;
    if(!s->cover)return g->light;
    if(g->extra.pack.effect[EF_NIGHT_VISION].rank)return 15;
    int natural=limit(g->light-4*s->cover,3,12);
    int emitted=s->light;
    Kind a=g->bag[g->player.slot].kind,b=g->extra.pack.offhand.kind;
    if((item[a].flags&LIGHT)&&(int)item[a].light-2>emitted)emitted=item[a].light-2;
    if((item[b].flags&LIGHT)&&(int)item[b].light-2>emitted)emitted=item[b].light-2;
    return emitted>natural?emitted:natural;
}
static void cave_colors(const Game *g){
    const CaveLight *s=&worker.cave;
    unsigned base=0x182132;
    switch(s->biome){
        case BIO_ICE_CAVES:base=0x233f58;break;
        case BIO_LUSH_CAVES:base=0x153335;break;
        case BIO_SULFUR_CAVES:base=0x312619;break;
        case BIO_DRIPSTONE_CAVES:base=0x302226;break;
        case BIO_DEEP_DARK:base=0x061417;break;
    }
    if(s->cover<3)base=sky_rgb(base,g->light<7?0x263452:0x869cbc,s->cover==2?48:112);
    color_ramp(sky_rgb(base,0x080d1b,100),base,lens_pixels(g));
}
