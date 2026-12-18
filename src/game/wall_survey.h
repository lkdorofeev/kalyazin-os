/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A frame points to the same survey as a held copy. Keep only tile
 * references here. Texture bytes use the normal replaceable actor atlas.
 * No pointer, palette index or dirty bit is written to the save file. */
typedef struct {
    const Chart *map;
    /* Keep all levels so distant copies don't evict a nearby wall map. */
    uint16_t slot[1+4+16+64];
} WallSurvey;
static WallSurvey atlas_page[MAX_CHARTS];
static Pixel ink_source[512];
static uint8_t ink_slot[512];
static unsigned kit_nearest(Pixel p);

static void clear_wall_surveys(void){
    memset(atlas_page,0,sizeof atlas_page);
    memset(ink_slot,0,sizeof ink_slot);
}
static inline uint16_t *wall_level(WallSurvey *c,unsigned n){
    return c->slot+(n*n-1)/3;
}
/* One dirty bit per 16-row group. A column costs at most one cache
 * lookup, even when every sampled elevation changed. */
void wall_ink_changed(const Chart *map,int x,unsigned bands){
    for(unsigned j=0;j<MAX_CHARTS;j++){
        WallSurvey *c=atlas_page+j;
        if(c->map!=map)continue;
        if(x<0)memset(c->slot,0,sizeof c->slot);
        else while(bands){
            unsigned y=__builtin_ctz(bands);bands&=bands-1;
            for(unsigned n=8;n;n>>=1)
                wall_level(c,n)[(y*n/8)*n+(unsigned)x*n/128]=0;
        }
    }
}
static uint8_t ink_color(Pixel p){
    unsigned i=((uint32_t)p*2654435761u)>>23;
    if(!ink_slot[i]||ink_source[i]!=p){
        ink_source[i]=p;ink_slot[i]=(uint8_t)kit_nearest(p);
    }
    return ink_slot[i];
}
/* Only a changed visible map needs a temporary paper surface. Keep the
 * page's real ink, pins and village stamp. Maps don't have the hand's
 * animated player arrow or the parchment margin between adjacent pages. */
static __attribute__((noinline)) void paint_survey(const Chart *map,WallSurvey *c,
        unsigned n,const uint16_t *slots,const uint8_t *replace){
    Pixel paper[128*128];
    unsigned log=__builtin_ctz(n),side=n<<4;
    chart_paper(map,paper,3-log);
    for(unsigned j=0;j<n*n;j++)if(replace[j]){
        unsigned slot=slots[j];
        const Pixel *begin=paper+16*((j>>log)*side+(j&(n-1)));
        uint8_t *out=scene->textures[FIRST_INLAY+slot-1];
        for(unsigned y=0;y<16;y++){
            const Pixel *row=begin+y*side;
            for(unsigned x=0;x<16;x++)*out++=ink_color(row[x]);
        }
        wall_level(c,n)[j]=slot;
    }
}
/* Reserve all retained tiles before replacing any. If another artwork
 * needs the spare space, retry the complete chart at the next lower
 * atlas density. Never evict a tile already referenced this frame. */
static int bind_survey(const Chart *map,unsigned id,unsigned n){
    WallSurvey *c=&atlas_page[id];
    if(c->map!=map){memset(c->slot,0,sizeof c->slot);c->map=map;}
    uint16_t *level=wall_level(c,n);
    uint16_t slots[64];uint8_t replace[64];
    unsigned count=n*n,needs=0,retain=0;
    uint32_t base=0xe0000000u|(id<<12)|(n<<7);
    for(unsigned i=0;i<count;i++){
        unsigned s=level[i];
        replace[i]=!s||inlays[s-1].key!=base+i;
        if(replace[i])needs++;
        else retain+=inlays[s-1].frame!=paint_frame;
    }
    if(needs){
        unsigned free_count=0;
        for(unsigned i=0;i<INLAYS&&free_count<needs+retain;i++)
            free_count+=inlays[i].frame!=paint_frame;
        if(free_count<needs+retain)return 0;
    }
    for(unsigned i=0;i<count;i++)if(!replace[i])inlays[level[i]-1].frame=paint_frame;
    if(!needs)return 1;
    for(unsigned i=0;i<count;i++)if(replace[i])slots[i]=(uint16_t)pick_cell(base+i);
    paint_survey(map,c,n,slots,replace);
    return 1;
}
static int wall_survey(Stack item_stack,Vec mid,unsigned turn){
    const Chart *map=chart_for(active,item_stack);
    if(!map)return 0;
    int id=item_stack.style-1;
    unsigned n=8;
    while(n>1&&mid.z>0&&(int64_t)mid.z*8*n>=UNIT(lens))n>>=1;
    while(!bind_survey(map,id,n)){
        if(n==1)return 0;
        n>>=1;
    }
    /* Square maps rotate in quarter turns. Redstone still sees the
     * frame's eight distinct rotation states. Share exact tile corners. */
    Vec r=ex,u=ey;
    for(unsigned j=0;j<(turn&3);j++){
        Vec t=r;r=scale(u,-ONE);u=t;
    }
    const uint16_t *level=wall_level(&atlas_page[id],n);
    Fx unit=ONE>>__builtin_ctz(n);
    Vec row[9];
    for(unsigned x=0;x<=n;x++)row[x]=plus(mid,plus(scale(r,(int)x*unit-HALF),scale(u,HALF)));
    for(unsigned y=0;y<n;y++){
        Vec left=row[0];
        Fx dy=HALF-(int)(y+1)*unit;
        row[0]=plus(mid,plus(scale(r,-HALF),scale(u,dy)));
        for(unsigned x=0;x<n;x++){
            Vec right=row[x+1];
            row[x+1]=plus(mid,plus(scale(r,(int)(x+1)*unit-HALF),scale(u,dy)));
            extra=FIRST_INLAY+level[y*n+x]-1;
            face(left,right,row[x+1],row[x],0,0);
            left=right;
        }
    }
    extra=-1;return 1;
}
