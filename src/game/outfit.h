/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The controller interprets 64x32 wearable sheets. The renderer sees
 * only ordinary indexed tiles. An invisible sleeve or an opening over
 * the eyes writes neither depth nor color. */
#include "kit.h"
enum { SUIT_TILE=1<<29 };
typedef struct {
    unsigned mask,dye,flip,glint,phase,w,h;
    const uint8_t *tex;
    int u0,du,dv;
} Garment;

/* The OBJ trim exporter uses several rotated and reflected faces.
 * Convert our front-left UV to the two axes in that face's corners.
 * This keeps the full-length sleeve and leg trim in registered space
 * even on opposite limbs and when viewed from behind. */
static void align_mask(Garment *a,const RackFace *f,int ax,int ay){
    const int16_t *p=rack_points[f->corners[0]],*q=rack_points[f->corners[1]],*r=rack_points[f->corners[3]];
    int u=ax<0?-ax:ax,v=ay<0?-ay:ay;
    int xx=(q[u-1]-p[u-1])*(ax<0?-1:1),xy=(q[v-1]-p[v-1])*(ay<0?-1:1);
    int yx=(r[u-1]-p[u-1])*(ax<0?-1:1),yy=(r[v-1]-p[v-1])*(ay<0?-1:1);
    int du=abs(xx)>abs(xy)?(xx<0?-1:1):(yx<0?-16:16);
    int dv=abs(yy)>abs(yx)?(yy<0?-16:16):(xy<0?-1:1);
    a->u0=(du<0?-15*du:0)+(dv<0?-15*dv:0);
    a->du=du;a->dv=dv;
}
static Garment garment(unsigned tile){
    /* Front, back, right, left, top and underside. The hat looks
     * down +Z. Index 8 is the raised belt underneath the breastplate. */
    static const uint8_t source[9][6]={
        {77,79,78,75,76,0},{69,73,71,66,68,0},
        {87,85,0,88,89,0},{82,84,81,0,80,0},
        {97,95,99,93,90,0},{104,106,108,102,101,0},
        {98,96,100,94,0,92},{105,107,109,103,0,0},
        {70,74,72,67,0,0}
    };
    static const int8_t right[6]={1,-1,3,-3,1,1},down[6]={-2,-2,-2,-2,-3,3};
    unsigned part=tile&63,box=part/6,face=part%6,metal=(tile>>6)&7;
    unsigned style=(tile>>9)&255,model_id=source[box][face];
    Garment a={.glint=(tile>>17)&1,.phase=(tile>>19)&7};
    if(style&&style<=TEMPLATE_COUNT*MINERAL_COUNT&&model_id){
        const RackFace *f=rack_faces+model_id;
        a.mask=f->mask[(style-1)/MINERAL_COUNT];
        a.dye=(style-1)%MINERAL_COUNT;
        if(a.mask)align_mask(&a,f,right[face],down[face]);
    }
    a.flip=box>=2&&box<8&&!(box&1);
    if(a.flip&&(face==2||face==3))face^=1;
    unsigned x=box==1||box==8?16:box==2||box==3?40:0,y=box?16:0;
    unsigned w=box==0||box==1||box==8?8:4,z=box?4:8;
    if(face==0)x+=z;
    else if(face==1)x+=2*z+w;
    else if(face==3)x+=z+w;
    else if(face>=4)x+=z+(face==5?w:0);
    if(face<4)y+=z;
    a.w=face==2||face==3?z:w;a.h=face>=4?z:box?12:8;
    unsigned layer=(box==4||box==5||box==8);
    a.tex=kit_wear[(metal-1)*2+layer]+y*64+x;
    return a;
}
static inline unsigned plate_ink(Garment a,int at){
    unsigned x=(at&15)^(a.flip?15:0);
    return a.tex[(((at>>4)*a.h)>>4)*64+((x*a.w)>>4)];
}
static inline unsigned plate_trim(Garment a,int at){
    unsigned pos=a.u0+(at&15)*a.du+(at>>4)*a.dv;
    return pos<256?rack_mask[a.mask][pos]:0;
}
static int plate_tile(unsigned key){
    if(portrait)return (int)key;
    key|=(scene->detail&1)<<18;
    unsigned h=(key*2654435761u)>>23;
    for(unsigned i=0;i<INLAYS;i++,h=(h+1)&511){
        if(inlays[h].key==key){inlays[h].frame=paint_frame;return FIRST_INLAY+h;}
        if(!inlays[h].key)break;
    }
    int n=pick_cell(key);
    if(!n)return -1;
    Garment a=garment(key);
    uint8_t *dst=scene->textures[FIRST_INLAY+n-1];
    for(int at=0;at<256;at++){
        unsigned ink=plate_ink(a,at),m=a.mask&&ink?plate_trim(a,at):0;
        unsigned index=m?rack_paint[a.dye][m]:wear_index[ink];
        if(!index){dst[at]=0;continue;}
        if(a.glint){
            /* Two grades are sufficient on the 8-bit world atlas. */
            unsigned glow=kit_shine[((a.phase*16+(at>>1))&127)*128+((at&15)*6+a.phase*8)%128];
            index=rack_glow[glow>=12][index];
        }
        dst[at]=index;
    }
    return FIRST_INLAY+n-1;
}
/* The player model and the portrait use the same equipment UVs. For a
 * close third-person view, keep the material colors that quantizing to
 * the landscape palette would lose. Record only the armor's existing
 * span heads. The worker still chooses the winning fragments. */
static struct {
    int first,last,top,end;
    uint16_t row[240];
} armor_rows;
static void remember_gear(int first){
    int last=active->actor_spans;
    if(first==last||worker.folded||!(scene->detail&1))return;
    int top=240,end=0;
    for(int y=0;y<240;y++){
        int head=scene->actor_row[y];
        armor_rows.row[y]=head>first?head:0;
        if(head>first){if(top==240)top=y;end=y+1;}
    }
    armor_rows.first=first;armor_rows.last=last;armor_rows.top=top;armor_rows.end=end;
}
int outfit_depth(const Game *g){
    if(!g->view_active||!armor_rows.end||worker.folded||g->actor_spans<armor_rows.last)return 0;
    for(int y=armor_rows.top;y<armor_rows.end;y++)if(armor_rows.row[y])scene->glaze[y]|=2;
    return 1;
}
/* Shade at most one copy of each visible face of the player's own
 * equipment. A slot contains its final RGB565 and the low 12 bits of
 * the worker's winning key. Empty sleeve and helmet openings stay clear.
 * Unused faces occupy only virtual space. Nothing is decoded when the
 * camera is inside the character or the player wears no armor. */
typedef struct {unsigned key,light,haze;} ClothStamp;
/* Opposite faces cannot both face the viewer. Slot pairs
 * (front/back, left/right, top/base) share one decoded tile. */
enum { CLOTH_SLOTS=9*3 };
static ClothStamp stamps[CLOTH_SLOTS];
static void forget_cloth(void){memset(stamps,0,sizeof stamps);}
static uint32_t cloth[CLOTH_SLOTS][256] __attribute__((aligned(32)));
static void shade_plate(unsigned k,unsigned key,unsigned tile,unsigned shade,unsigned tick,unsigned haze){
    Garment suit=garment(key);
    const uint8_t *tex=scene->textures[tile];
    for(int at=0;at<256;at++){
        unsigned ink=plate_ink(suit,at);
        if(!ink||!tex[at]){cloth[k][at]=0;continue;}
        unsigned detail=suit.mask?plate_trim(suit,at):0;
        Pixel c=detail?scene->palette[rack_paint[suit.dye][detail]]:kit_wear_rgb[ink];
        if(suit.glint)c=kit_glow(c,4*(at&15),4*(at>>4),tick);
        c=material_light(c,shade,haze);
        cloth[k][at]=(shade<<24)|((unsigned)tex[at]<<16)|c;
    }
}
#ifdef ARM_RIG
extern void cloth_span(const ActorSpan *,const uint32_t *,const uint32_t *,Pixel *,unsigned);
#endif
void outfit_finish(const Game *g,unsigned haze){
    for(int y=armor_rows.top;y<armor_rows.end;y++){
        int id=armor_rows.row[y];
        if(!id)continue;
        const uint32_t *depth=scene->through[y];
        Pixel *line=scene->surface+y*400;
        unsigned changed=0;
        for(;id>armor_rows.first;id=scene->spans[id].next){
            const ActorSpan *s=scene->spans+id;
            unsigned tile=s->tex|((s->n>>12)<<8),shade=s->light&15;
            if(!(s->light&128)||tile<FIRST_INLAY)continue;
            unsigned key=inlays[tile-FIRST_INLAY].key,k=(key&63)>>1;
            if(!(key&SUIT_TILE)||k>=CLOTH_SLOTS||!((key>>6)&7))continue;
            unsigned stamp=shade|(key&(1u<<17)?(g->ticks&127u)<<4:0);
            unsigned filter=(shade>6||scene->underwater)?haze:0;
            if(stamps[k].key!=key||stamps[k].light!=stamp||stamps[k].haze!=filter){
                stamps[k]=(ClothStamp){key,stamp,filter};
                shade_plate(k,key,tile,shade,g->ticks,filter);
            }
            const uint32_t *table=cloth[k];
            int end=s->x+(s->n&4095);
            unsigned mask=cover16(s->x,end);
            narrow_needed(y,mask);
#ifdef ARM_RIG
            cloth_span(s,table,depth+s->x,line+s->x,scene->epochs[y]);
#else
            unsigned u=s->u,v=s->v,iz=(unsigned)s->iz+(scene->epochs[y]<<10);
            for(int x=s->x;x<end;x++,u+=s->du,v+=s->dv,iz+=s->diz){
                unsigned sample=table[((v>>8)&240)|((u>>12)&15)];
                if(sample&&depth[x]==(((iz>>10)<<12)|(sample>>16)))
                    line[x]=(Pixel)sample;
            }
#endif
            changed|=mask;
        }
        scene->dirty[y]|=changed;
        scene->glaze[y]&=1;
    }
}
static void plate_face(unsigned key,int side,Vec a,Vec b,Vec c,Vec d){
    extra=plate_tile(key+side);
    if(extra>=0)face(a,b,c,d,0,side<2?1:side<4?2:side==4?0:3);
}
static void plate_box(unsigned outfit,int box,Joint j,int x,int y,int z,int w,int h,int l){
    Vec mid=joint_point(j,x,y,z),u=scale(ex,w*256),v=scale(j.up,h*256),n=scale(j.forward,l*256);
    Vec p=plus(mid,plus(v,n)),q=plus(mid,minus(v,n));
    Vec a=minus(p,u),b=plus(p,u),c=plus(q,u),d=minus(q,u);
    p=plus(mid,minus(n,v));q=minus(mid,plus(n,v));
    Vec e=minus(p,u),f=plus(p,u),g=plus(q,u),k=minus(q,u);
    Fx front=dot(mid,j.forward),side=dot(mid,ex),above=dot(mid,j.up);
    unsigned key=outfit+box*6;
    if(front< -l*256)plate_face(key,0,b,a,e,f);
    else if(front>l*256)plate_face(key,1,d,c,g,k);
    if(side< -w*256)plate_face(key,2,c,b,f,g);
    else if(side>w*256)plate_face(key,3,a,d,k,e);
    if(above< -h*256)plate_face(key,4,d,c,b,a);
    else if(above>h*256)plate_face(key,5,e,f,g,k);
}
static void dressed(int slot,unsigned metal,Stack stack,const Joint *j){
    unsigned key=SUIT_TILE|((unsigned)stack.style<<9)|(metal<<6);
    if(rune(stack))key|=1u<<17|(((unsigned)active->ticks>>2)&7)<<19;
    if(!slot)plate_box(key,0,j[1],0,424,0,65,65,65);
    else if(slot==1){
        plate_box(key,1,j[0],0,282,0,60,97,36);
        for(int i=0;i<2;i++)plate_box(key,2+i,j[4+i],i?82:-82,280,0,36,104,38);
    }else if(slot==2){
        plate_box(key,8,j[0],0,280,0,56,94,32);
        for(int i=0;i<2;i++)plate_box(key,4+i,j[2+i],i?32:-32,102,0,32,102,32);
    }else{
        for(int i=0;i<2;i++)plate_box(key,6+i,j[2+i],i?33:-33,100,2,33,100,37);
    }
}
