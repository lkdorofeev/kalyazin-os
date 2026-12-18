/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "hud.h"
#include "menu_private.h"
#include "glyphs.inc"
#include "hud.inc"
#include "bar.inc"
#include "instruments.inc"
#include "glass.inc"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int partial(void){
    return scene->retain||(worker.prepared_feed&&worker.prepared_feed==scene->seq);
}
void hud_invalidate(int x,int y,int w,int h){
    if(!partial()||x>=400||y>=240||x+w<=0||y+h<=0)return;
    unsigned mask=cover16(limit(x,0,399),limit(x+w,1,400));
    for(int j=limit(y,0,240);j<y+h&&j<240;j++){
        narrow_needed(j,mask);
        scene->dirty[j]|=mask;
    }
}
static void pixel(int x,int y,Pixel p){
    if((unsigned)x<400&&(unsigned)y<240)view[400*y+x]=p;
}
void hud_box(int x,int y,int w,int h,Pixel color){
    int left=x<0?0:x,right=x+w>400?400:x+w;
    int bot=y+h>240?240:y+h;
    if(right<=left)return;
    for(int v=y<0?0:y;v<bot;v++){
        Pixel *p=view+v*400;
        for(int i=left;i<right;i++)p[i]=color;
    }
}
void edge(int x,int y,int w,int h,Pixel c){
    hud_box(x,y,w,1,c);hud_box(x,y+h-1,w,1,c);
    hud_box(x,y,1,h,c);hud_box(x+w-1,y,1,h,c);
}
void shadow_box(int x,int y,int w,int h,int shade){
    for(int v=limit(y,0,240);v<y+h&&v<240;v++){
        Pixel *line=view+v*400;
        for(int i=limit(x,0,400);i<x+w&&i<400;i++)line[i]=mix565(line[i],0,shade);
    }
}
static inline unsigned glyph(unsigned char c){return c>=32&&c<127?c-32:'?'-32;}
int measure(const char *s){
    int w=0;while(*s)w+=gamefont[glyph(*s++)][8]+1;
    return w?w-1:0;
}
void flat_text(int x,int y,const char *s,Pixel c,int z){
    while(*s&&x<400){
        const uint8_t *d=gamefont[glyph(*s++)];
        for(int j=0;j<8;j++){
            unsigned bits=d[j];
            while(bits){
                int i=__builtin_ctz(bits);bits&=bits-1;
                if(z==1)pixel(x+i,y+j,c);
                else hud_box(x+i*z,y+j*z,z,z,c);
            }
        }
        x+=(d[8]+1)*z;
    }
}
void hud_text(int x,int y,const char *s,Pixel c,int z){
    flat_text(x+z,y+z,s,(c>>2)&0x39e7,z);
    flat_text(x,y,s,c,z);
}
void text_center(int x,int y,const char *s,Pixel c){flat_text(x-measure(s)/2,y,s,c,1);}
void hud_mid(int x,int y,const char *s,Pixel c,int z){hud_text(x-measure(s)*z/2,y,s,c,z);}
void sprite(int x,int y,int w,int h,const Pixel *art){
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){Pixel p=art[j*w+i];if(p)pixel(x+i,y+j,p);}
}
void hud_title(void){
    sprite(74,21,252,35,gui_logo);
}
void last_message(Game *g,const char *s){
    snprintf(g->message,sizeof g->message,"%s",s);g->message_until=msec()+1800;
}
static inline Pixel texel(int t,int u,int v){
    if(t<1)return 0;
    if(scene->detail&1)return scene->palette[scene->textures[t-1][(v&15)*16+(u&15)]];
    return scene->icons[(t-1)&127][((v&15)>>1)*8+((u&15)>>1)];
}
typedef struct {Kind kind;int detail;Pixel tile[16*16];} Badge;
/* Project the actual front and right motifs. Four taps preserve dark
 * one-pixel markings when a face shrinks into a seven-pixel-wide icon. */
static void clay_icon(Pixel *dst,Stack s){
    unsigned code=pottery(s);
    int a=pot_tile((code>>10)&31),b=pot_tile(code>>15),c=node_tile(DECORATED_POT,3);
    memset(dst,0,512);
    for(int i=1;i<15;i++){
        int u=(i<8?i:i-7)*2-1;
        int rise=(i<8?i-1:14-i)/2;
        for(int j=0;j<9;j++){
            int v=j*15/9;
            int tile=i<8?a:b;
            Pixel p=mix565(texel(tile,u,v),texel(tile,u+1,v),16);
            Pixel q=mix565(texel(tile,u,v+1),texel(tile,u+1,v+1),16);
            dst[(4+rise+j)*16+i]=mix565(mix565(p,q,16),0,i<8?2:9);
        }
        for(int j=4-rise;j<4+rise;j++)dst[j*16+i]=texel(c,i,2*j);
    }
    for(int j=0;j<4;j++)for(int i=4;i<12;i++){
        int end=(i==4||i==11);
        if(!j&&end)continue;
        dst[j*16+i]=j<2?texel(c,i,5+3*j):mix565(texel(pot_tile(0),i,j),0,i<8?3:9);
    }
}
static void fabric_icon(Pixel *dest,Kind k,const Silk *s){
    int shield=shield_item(k);
    int color=fabric_color(k);if(color<0)return;
    memset(dest,0,256*sizeof(Pixel));
    for(int j=0;j<16;j++)for(int i=0;i<16;i++){
        int u=i-4,v=j-1;
        Pixel p=0;
        if(shield){
            int lo=j<14?2:j==14?3:6;
            if(i<lo||i>15-lo)continue;
            if(i==lo||i==15-lo||!j||j>=14){
                p=i>8||j>10?RGB(0x756e67):RGB(0xd0cfc8);
            }else p=fabric_pixel(s,color,2*(i-3)+1,(j*40-17)/13,0);
        }else if(!j&&i>=3&&i<=12)p=RGB(0xb28a58);
        else if(v>=0&&v<13&&(unsigned)u<8)p=fabric_pixel(s,color,(u*5+2)/2,(v*40+18)/13,0);
        else if(j>13&&(i==7||i==8))p=RGB(0x866240);
        dest[j*16+i]=p;
    }
}
static const Silk *visible_silk(const Game *g,Stack s){
    const Silk *known=silk_of(g->world,s);
    if(!known&&s.style&&banner(s.kind)&&(g->menu==WORKBENCH||g->menu==BACKPACK)&&
        g->result.style==s.style&&s.kind==g->result.kind&&silk_valid(&g->loom.pending))return &g->loom.pending;
    return known;
}
/* Orthographic projection of the same local models for both hands,
 * the toolbar and item slots. Collision boxes remain independent. */
typedef struct {Box part[5]; int count,front,end,top,blade;} IconModel;
static int model_parts(IconModel *m,Kind k){
    Box *part=m->part;
    int count=0,join=shape_of(k)->type;
    if(k==STONECUTTER){
        part[count++]=(Box){{0,0,0},{16,9,16}};
        part[count++]=(Box){{1,9,8},{15,16,8}};
    }else if(join==JO_SLAB||join==JO_STAIR){
        int boxes_used=item[k].count;
        if(!boxes_used||boxes_used>5)return 0;
        for(int i=0;i<boxes_used;i++)part[count++]=shaped_box(k,i,0);
    }else if(connects[k]==JO_WALL){
        part[count++]=(Box){{0,0,4},{6,16,12}};
        part[count++]=(Box){{10,0,4},{16,16,12}};
        part[count++]=(Box){{6,0,5},{10,13,11}};
    }else if(connects[k]==JO_WOOD||connects[k]==JO_BRICK){
        for(int x=2;x<=10;x+=8)part[count++]=(Box){{x,0,6},{x+4,16,10}};
        for(int y=6;y<=12;y+=6)part[count++]=(Box){{0,y,7},{16,y+3,9}};
    }else return 0;
    m->count=count;
    m->front=node_tile(k,k==STONECUTTER?0:4);
    m->end=node_tile(k,1);m->top=node_tile(k,3);
    m->blade=k==STONECUTTER?node_tile(k,4):0;
    return 1;
}
/* Integer plane intersections. A ray advances to the nearest texel
 * along X, Y and Z. The larger view foreshortens the side face to
 * 32px and stretches the front to 48px just like a full held block.
 * Depth uses 144 units per Y texel so both projections remain exact. */
static Pixel model_sample(const IconModel *m,int i,int j,int hand,int left){
    int sx=144,sz=144,d=2*i-15,x0=72*(4*j-30+d),z0=72*(4*j-30-d);
    if(hand){
        int u=2*i-63,v=2*j-95;
        sx=150;sz=100;
        x0=3*(5*u+8*v);z0=2*(-5*u+12*v);
    }
    Pixel color=0;
    int nearest=-1;
    for(int p=0;p<m->count;p++){
        const Box *b=m->part+p;
        int a=sx*b->hi[0]-x0,h=144*b->hi[1],c=sz*b->hi[2]-z0;
        int y=a<c?a:c;
        if(y>h)y=h;
        if(y<=nearest||y<=144*b->lo[1])continue;
        int x=x0+y,z=z0+y;
        if(x<sx*b->lo[0]||z<sz*b->lo[2])continue;
        int u=x/sx,v=z/sz,down=(16*144-y)/144;
        if(u>=16)u=15;
        if(v>=16)v=15;
        Pixel q;
        if(m->blade&&p){
            if(y!=c)continue;
            q=texel(m->blade,left?15-u:u,down);
        }else if(y==h){
            q=texel(m->top,left?15-u:u,v);
        }else{
            if(y!=c)u=15-v;
            q=texel(y==c?m->front:m->end,left?15-u:u,down);
            if(q)q=mix565(q,0,y==c?4:10);
        }
        if(q){nearest=y;color=q;}
    }
    return color;
}
static int model_badge(Pixel *dst,Kind k){
    IconModel m;
    if(!model_parts(&m,k))return 0;
    for(int j=0;j<16;j++)for(int i=0;i<16;i++)
        dst[j*16+i]=model_sample(&m,i,j,0,0);
    return 1;
}
static Badge badges[127];
static Badge *badge(int k){
    Badge *b=&badges[k%127];
    if(b->kind==k&&b->detail==scene->detail)return b;
    b->kind=k;b->detail=scene->detail;
    if(k==EMPTY_MAP||k==FILLED_MAP){
        memcpy(b->tile,k==EMPTY_MAP?guide_map_empty:guide_map_filled,sizeof b->tile);
        return b;
    }
    if(crate_base[k]){
        const Pixel *hue=parcel_hues[parcel_row[crate_base[k]-PARCEL_FIRST]];
        for(int i=0;i<256;i++)b->tile[i]=hue[parcel_mask[i]];
        return b;
    }
    if(kit_badge(k,b->tile,0))return b;
    if(k==DECORATED_POT){clay_icon(b->tile,(Stack){.kind=k,.n=1});return b;}
    if(banner(k)||(shield_item(k)&&fabric_color(k)>=0)){fabric_icon(b->tile,k,NULL);return b;}
    int icon=icon_tile(k);int cube=(item[k].flags&NODE)&&!(item[k].flags&PLANT)&&!icon;
    if(cube&&model_badge(b->tile,k))return b;
    if(!icon)icon=node_tile(k,4);
    int a=node_tile(k,4),c=node_tile(k,1),d=node_tile(k,3);
    memset(b->tile,0,sizeof b->tile);
    for(int i=0;i<16;i++)for(int j=0;j<16;j++){
        Pixel color=0;
        if(cube){
            int down=i<8?(7-i)/2:(i-8)/2;
            int top=4-down;
            if(j>=down&&j<4+top)color=texel(d,8+(i-8)-(j-4)*2,(j-4)*2+(i-8)+8);
            else if(j>=4+top&&j<12+top){
                int v=(j-4-top)*2;
                color=texel(i<8?a:c,(i&7)*2,v);
                if(color)color=mix565(color,0,i<8?4:10);
            }
        }else color=texel(icon,i,j);
        b->tile[j*16+i]=color;
    }
    return b;
}
void hud_stamp(int x,int y,int k,int scale){
    if(k<=0||k>=ITEMS)return;
    Badge *b=badge(k);
    if((unsigned)(k-GLASS-1)<16&&(scene->detail&1)){
        Pixel base=filter[k-GLASS-1];
        for(int i=0;i<16;i++)for(int j=0;j<16;j++){
            if(!b->tile[j*16+i])continue;
            int rise=4-(i<8?(7-i)/2:(i-8)/2),side=j>=4+rise;
            Pixel color=side?mix565(base,0,i>=8?10:4):base;
            unsigned a;
            if(side)a=coverage[(j-rise-4)*32+(i&7)*2+(i==7||i==15)];
            else a=(j==4-rise||j==3+rise)?25:13;
            if(j==11+rise)a=24;
            for(int v=0;v<scale;v++)for(int u=0;u<scale;u++){
                unsigned X=x+i*scale+u,Y=y+j*scale+v;
                if(X<400&&Y<240)view[Y*400+X]=mix565(view[Y*400+X],color,a);
            }
        }
        return;
    }
    if(scale==1){sprite(x,y,16,16,b->tile);return;}
    for(int j=0;j<16;j++)for(int i=0;i<16;i++){
        Pixel c=b->tile[16*j+i];if(c)hud_box(x+i*scale,y+j*scale,scale,scale,c);
    }
}
/* Numeric counters are read against moving terrain. A single down-right
 * shadow leaves a channel between neighbouring digits. With five digits
 * the narrow face and its shadow occupy exactly the 20-pixel meter gap.
 * Bit zero of each row is the left edge of the glyph. */
static const uint8_t meter_digit[2][10][7]={
    {
        {14,17,25,21,19,17,14}, {4,6,4,4,4,4,31},
        {14,17,16,12,2,17,31}, {14,17,16,12,16,17,14},
        {8,12,10,9,31,8,8},    {31,1,15,16,16,17,14},
        {12,2,1,15,17,17,14},  {31,17,16,8,4,4,4},
        {14,17,17,14,17,17,14},{14,17,17,30,16,8,6}
    },{
        {7,5,5,5,5,5,7}, {2,3,2,2,2,2,7},
        {7,4,4,7,1,1,7}, {7,4,4,6,4,4,7},
        {5,5,5,7,4,4,4}, {7,1,1,7,4,4,7},
        {7,1,1,7,5,5,7}, {7,4,4,2,2,2,2},
        {7,5,5,7,5,5,7}, {7,5,5,7,4,4,7}
    }
};
static inline int decimal_places(unsigned n){
    return n<10?1:n<100?2:n<1000?3:n<10000?4:5;
}
static void counter(int right,int y,unsigned n,int narrow,Pixel ink,Pixel shade){
    int advance=narrow?4:6;
    do{
        const uint8_t *rows=meter_digit[narrow][n%10];
        right-=advance;
        for(int j=0;j<7;j++)for(unsigned line=rows[j];line;line&=line-1){
            int x=right+1+__builtin_ctz(line);
            pixel(x+1,y+j+1,shade);
            pixel(x,y+j,ink);
        }
        n/=10;
    }while(n);
}
static inline void stack_number(int x,int y,unsigned count){
    if(count>1)counter(x+(count>=10000?17:16),y+9,count,count>=100,WHITE,RGB(0x393939));
}
static void experience_meter(Player *p){
    int lvl=xp_level(p->xp),start=experience(lvl);
    int n=(p->xp-start)*180/(experience(lvl+1)-start);
    /* Match the spacing of the supplied bar at 1x. The top and bottom
     * lips stop one pixel short of the corners. */
    hud_box(110,209,180,1,BLACK);
    hud_box(109,210,182,3,BLACK);
    hud_box(110,213,180,1,BLACK);
    hud_box(110,210,180,3,RGB(0x423e3c));
    hud_box(110,210,180,1,RGB(0x28272b));
    hud_box(110,210,n,3,RGB(0x649235));
    hud_box(110,211,n,1,RGB(0x9edf73));
    for(int j=10;j<180;j+=10)hud_box(110+j,210,1,3,j<n?RGB(0x54812a):RGB(0x262726));
    if(lvl){
        int count=decimal_places(lvl),narrow=count>3;
        counter(199+count*(narrow?2:3),200,lvl,narrow,RGB(0x87ff20),RGB(0x102209));
    }
}
/* The image may change during a held action. Use the real stack for
 * counts, wear and styles even when a stage has different metadata. */
static void item_icon(Game *g,int x,int y,Stack s,Kind image){
    if(!s.kind)return;
    int fabric=s.style&&(banner(s.kind)||shield_item(s.kind));
    if(fabric){
        Pixel icon[256];fabric_icon(icon,s.kind,visible_silk(g,s));sprite(x,y,16,16,icon);
    }else if(s.kind==DECORATED_POT&&pottery(s)){
        Pixel icon[256];clay_icon(icon,s);sprite(x,y,16,16,icon);
    }else hud_stamp(x,y,image,1);
    stack_number(x,y,s.n);
    if(s.style&&item[s.kind].armor&&item[s.kind].slot>=1&&item[s.kind].slot<=4){
        static const Pixel *const mask[4]={gui_helmet_trim,gui_chestplate_trim,gui_leggings_trim,gui_boots_trim};
        const Pixel *art=mask[item[s.kind].slot-1];
        Pixel c=trim_colors[(s.style-1)%MINERAL_COUNT];
        Pixel trimmed[256];
        if(kit_badge(s.kind,trimmed,c))sprite(x,y,16,16,trimmed);
        else for(int i=0;i<256;i++)if(art[i])pixel(x+(i&15),y+(i>>4),mix565(art[i],c,19));
    }
    if(rune(s)){
        Badge *b=badge(image);
        for(int j=0;j<16;j++)for(int i=0;i<16;i++){
            Pixel c=b->tile[16*j+i];if(!c)continue;
            if(s.style&&(item[s.kind].armor||fabric)&&(unsigned)(x+i)<400&&(unsigned)(y+j)<240)c=view[400*(y+j)+x+i];
            pixel(x+i,y+j,kit_glow(c,i*5,j*5,g->ticks));
        }
    }
    if(used(s)&&item[s.kind].uses){
        int n=13*(item[s.kind].uses-used(s))/item[s.kind].uses;
        hud_box(x+1,y+13,14,2,BLACK);
        hud_box(x+1,y+13,n,1,n>8?RGB(0x70ee55):n>4?RGB(0xffdf39):RGB(0xf03444));
    }
}
void hud_item(Game *g,int x,int y,Stack s){item_icon(g,x,y,s,s.kind);}
static Pixel dial_pixel(const Pixel *dial,int i,Kind k){
    Pixel c=dial[i];return c&&k==STONE_COMPASS?mix565(c,RGB(0x952acf),7):c;
}
static void showslot(Game *g,int x,int y,Stack s,Kind image){
    if(!instrument(s.kind)){item_icon(g,x,y,s,image);return;}
    const Pixel *dial=instrument_pixels[instrument_frame(g,s)];
    for(int j=0;j<256;j++){
        Pixel c=dial_pixel(dial,j,s.kind);if(c)pixel(x+(j&15),y+(j>>4),c);
    }
    stack_number(x,y,s.n);
}
/* Keep the scene visible through empty slots. For a full block icon the
 * row copy below still doesn't need to read the background at all. */
static inline Pixel slot_tint(Pixel p){return mix565(p,RGB(0x141414),16);}
static inline void slot_border(int x,int y){
    /* Top and left catch the light. The four divisions meet on a single
     * grid so the highlighted slot can overlap either adjacent bevel. */
    for(int v=0;v<20;v++){
        Pixel *line=view+(y+v)*400+x;
        if(v<2||v>=18){
            Pixel c=v==0?RGB(0xb0b0b0):v==1?RGB(0x555555):v==18?RGB(0x333333):RGB(0x888888);
            for(int u=0;u<20;u++)line[u]=mix565(line[u],c,20);
        }else{
            line[0]=mix565(line[0],RGB(0xa0a0a0),20);
            line[1]=mix565(line[1],RGB(0x585858),20);
            line[18]=mix565(line[18],RGB(0x363636),20);
            line[19]=mix565(line[19],RGB(0x777777),20);
        }
    }
}
static void slot_frame(int y,int selected_slot){
    for(int j=0;j<22;j++){
        Pixel *p=view+(y+j)*400+109;
        if(j==0||j==21)for(int i=0;i<182;i++)p[i]=mix565(p[i],BLACK,23);
        else {p[0]=mix565(p[0],BLACK,23);p[181]=mix565(p[181],BLACK,23);}
    }
    for(int i=0;i<9;i++)if(i!=selected_slot)slot_border(110+20*i,y+1);
    int x=108+20*selected_slot;
    edge(x,y-1,24,24,BLACK);
    edge(x+1,y,22,22,WHITE);
    edge(x+2,y+1,20,20,RGB(0xababab));
    edge(x+3,y+2,18,18,RGB(0x656565));
}
#ifdef BAR_LINES
/* Cache only the row shape. Never hold a badge pointer across another
 * badge lookup because two different items may map to the same tile. */
typedef struct {Kind kind;uint16_t solid;int detail;} SlotShape;
static SlotShape slot_shape[9];
static unsigned opaque_rows(unsigned index,const Badge *b){
    SlotShape *r=slot_shape+index;
    if(r->kind==b->kind&&r->detail==b->detail)return r->solid;
    unsigned mask=0;
    for(int j=0;j<16;j++){
        int x=0;while(x<16&&b->tile[16*j+x])x++;
        if(x==16)mask|=1u<<j;
    }
    *r=(SlotShape){b->kind,mask,b->detail};
    return mask;
}
#endif
static void slot_contents(Game *g,int index,int y,Kind image){
    int x=112+20*index;
    Stack s=g->bag[index];
    Kind k=image;
    int simple=k&&k<ITEMS&&!instrument(k)&&!s.style&&!s.wear&&!rune(s)&&
        !((unsigned)(k-GLASS-1)<16&&(scene->detail&1));
    if(simple){
        Badge *b=badge(k);
#ifdef BAR_LINES
        unsigned solid=opaque_rows(index,b);
#endif
        for(unsigned j=0;j<16;j++){
            Pixel *p=view+(y+j)*400+x;
            const Pixel *tile=b->tile+j*16;
#ifdef BAR_LINES
            if(solid&(1u<<j)){
                /* x is a multiple of four pixels. Every cached icon
                 * begins on a word boundary. */
                _Static_assert(offsetof(Badge,tile)%4==0&&sizeof(Badge)%4==0,"aligned icon rows");
                typedef struct __attribute__((__may_alias__)) {uint32_t w[8];} SolidLine;
                *(SolidLine *)p=*(const SolidLine *)tile;
                continue;
            }
#endif
            for(unsigned i=0;i<16;i++)p[i]=tile[i]?tile[i]:slot_tint(p[i]);
        }
        stack_number(x,y,s.n);
    }else{
        for(int j=0;j<16;j++){
            Pixel *p=view+(y+j)*400+x;
            for(int i=0;i<16;i++)p[i]=slot_tint(p[i]);
        }
        if(k)showslot(g,x,y,s,image);
    }
}
static void paint_bar(Game *g,int y,Kind image){
    slot_frame(y,g->player.slot);
    for(int i=0;i<9;i++)slot_contents(g,i,y+3,i==g->player.slot?image:g->bag[i].kind);
}
void hud_bar(Game *g,int y){paint_bar(g,y,selected(g)->kind);}
static void meter(int x,int y,int points,int reverse,const Pixel *bg,const Pixel *fg){
    for(int i=0;i<10;i++){
        int u=x+8*(reverse?9-i:i);
        sprite(u,y,9,9,bg);
        if(points>=i*2+2)sprite(u,y,9,9,fg);
        else if(points>i*2&&fg==bar_shield)sprite(u,y,9,9,bar_shield_half);
        else if(points>i*2)for(int yy=0;yy<9;yy++)for(int j=0;j<5;j++){
            int dx=reverse?8-j:j;Pixel c=fg[yy*9+dx];
            if(c)pixel(u+dx,y+yy,c);
        }
    }
}
/* Half slots cover columns 0..4 and 5..8. Blink only the lost fill,
 * never the common edge, a neighbouring half or the retained terrain. */
static void hearts_row(int y,int count,int hp,int ink,int old,int fade,int pulse){
    const Pixel *on=heart_ink[ink],*empty=heart_ink[HEART_EMPTY];
    Pixel dim[5]={0,0};
    if(fade)for(int i=2;i<=4;i++)
        dim[i]=mix565(empty[i],mix565(on[i],WHITE,21),fade);
    for(int i=0;i<count;i++){
        int start=2*i;
        const Pixel *left=hp>start?on:(fade&&old>start?dim:empty);
        const Pixel *right=hp>start+1?on:(fade&&old>start+1?dim:empty);
        int lift=i==pulse&&hp>start?2:0;
        Pixel *d=view+(y-lift)*400+109+i*8;
        const uint8_t *shape=heart_shape;
        for(int row=0;row<9;row++,d+=400,shape+=9){
            for(int j=0;j<5;j++)if(shape[j])d[j]=left[shape[j]];
            for(int j=5;j<9;j++)if(shape[j])d[j]=right[shape[j]];
        }
    }
}
/* The empty air cell is transparent. Keep the full Mineclonia
 * highlights, tint the inner surface over the terrain and let just
 * the last bubble break up during its last four ticks. */
static void breath_row(int air,int losing){
    if(air<=0||air>=300)return;
    int x=282;
    for(;air>0;air-=30,x-=8){
        int bursting=losing&&air<=4;
        for(int y=0;y<9;y++){
            Pixel *p=view+(188+y)*400+x;
            static const uint8_t radius[9]={0,2,3,3,3,3,3,2,0};
            for(int i=0;i<9;i++){
                Pixel c=gui_air[9*y+i];
                if(bursting){
                    if(c&&((i+2*y)&3)<air)
                        p[i]=mix565(c,WHITE,air==4?24:13);
                }else if(c){
                    p[i]=i+y<=4?WHITE:y>=7||i>=7?mix565(c,RGB(0x052347),15):c;
                }else if(radius[y]&&abs(i-4)<=radius[y]){
                    p[i]=mix565(p[i],RGB(0x78d4ff),14);
                }
            }
        }
    }
}
static void survival(Game *g){
    Player *p=&g->player;
    int ink=benefit(g,EF_WITHERING)?HEART_WITHER:benefit(g,EF_POISON)?HEART_POISON:HEART_RED;
    int fade=g->damage&&p->hp>0&&p->hp<g->previous_hp?
        limit((UNIT(g->damage)-g->subtick)*27/UNIT(10),0,27):0;
    int beat=benefit(g,EF_REGENERATION)?(int)((g->ticks>>1)%25):-1;
    hearts_row(199,10,p->hp,ink,g->previous_hp,fade,beat);
    meter(210,199,p->hunger,1,bar_food_off,g->vitals.hunger?bar_spoiled:bar_food);
    int armor=0;
    for(int i=0;i<4;i++)armor+=item[g->armor[i].kind].armor;
    if(g->vitals.absorption){
        int hp=limit(g->vitals.absorption,0,20);
        hearts_row(188,(hp+1)/2,hp,HEART_ABSORB,0,0,-1);
    }
    if(armor){
        int y=g->vitals.absorption?177:188;
        if(y<188)hud_invalidate(109,y,82,10);
        meter(109,y,armor,0,bar_shield_off,bar_shield);
    }
    if(p->air<300)breath_row(p->air,g->underwater==1&&!benefit(g,EF_WATER_BREATHING));
    experience_meter(p);
}
/* The foreground is closer to the eye than the first world texel.
 * Rebuild only the held object's cached colors when the medium changes.
 * The nine inventory slots and their source icons always stay neutral. */
static unsigned hand_filter;
static inline Pixel hand_color(Pixel c){
    if(!hand_filter)return c;
    return mix565(c,(Pixel)hand_filter,hand_filter>>16);
}
#include "wield.h"
/* The held cube translates while walking and swinging. Its texels and
 * directional shade only change when the selected item changes. Cache
 * short opaque runs, including true zero-valued shaded pixels. */
#ifdef HUD_TOOL
/* An angled 16x16 item, including its shadow, occupies at most 97x82
 * pixels. In this projection each texel with its offset shadow has a
 * single interval on each row. Interval scheduling across all sixteen
 * columns and rows gives at most twelve disjoint runs on any scanline. */
typedef struct {
    Pixel art[256],color[82][98];
    uint32_t mask[82][4];
    unsigned char run[82][29];
} FlatHand;
_Static_assert(sizeof(FlatHand)<=88*80*(sizeof(Pixel)+1),"reuse the held cube storage");
#endif
typedef struct {
    Kind kind;int detail;
    union {
        ToolPose pose;
#ifdef HUD_TOOL
        FlatHand flat;
#endif
        struct {
    Pixel color[88][80];
    unsigned char run[88][80];
#ifdef HUD_HAND
    unsigned char first[88],end[88];
#endif
        };
    };
} HandPaint;
static HandPaint held,other;
static Pixel other_art[256];
static void cube_hand(HandPaint *cache,int x,int y,Kind kind){
    const int left=cache==&other;
    int glass=(unsigned)(kind-GLASS-1)<16&&(scene->detail&1);
    int dye=glass?filter[kind-GLASS-1]:0;
    if(cache->kind!=kind||cache->detail!=scene->detail){
        int front=node_tile(kind,4),right=node_tile(kind,left?0:1),top=node_tile(kind,3);
        memset(cache->run,0,sizeof cache->run);
        IconModel model;
        if(model_parts(&model,kind)){
            for(int j=0;j<88;j++)for(int i=0;i<80;i++){
                Pixel q=model_sample(&model,i,j,1,left);
                if(!q)continue;
                int col=left?79-i:i;
                cache->color[j][col]=hand_color(q);
                cache->run[j][col]=1;
            }
        }else for(int i=0;i<80;i++){
            int col=left?79-i:i;
            int side=i>=48,rise=side?((79-i)*5>>3):(i*5/12);
            for(int j=0;j<2*rise;j++){
                int u=8+(i-44)/5+(j-rise)*2/5;
                int v=8-(i-44)/5+(j-rise)*2/5;
                if(left)u=15-u;
                Pixel c=glass?dye:texel(top,u,v);
                if(c){
                    cache->color[20-rise+j][col]=hand_color(c);
                    cache->run[20-rise+j][col]=glass?coverage[limit(v,0,15)*16+limit(u,0,15)]:1;
                }
            }
            for(int j=0;j<48;j++){
                int u=side?(i-48)/2:i/3;
                if(left)u=15-u;
                Pixel c=glass?dye:texel(side?right:front,u,j/3);
                if(c){
                    cache->color[20+rise+j][col]=hand_color(mix565(c,0,side?10:4));
                    cache->run[20+rise+j][col]=glass?coverage[j/3*16+u]:1;
                }
            }
        }
#ifdef HUD_HAND
        /* Exact span of nonzero coverage on each row. Both the alpha
         * table and the opaque run encoder use zero for a hole. */
        for(int j=0;j<88;j++){
            int first=0,end=80;
            while(first<80&&!cache->run[j][first])first++;
            while(end>first&&!cache->run[j][end-1])end--;
            cache->first[j]=first;cache->end[j]=end;
        }
#endif
        if(!glass)for(int j=0;j<88;j++){
            for(int i=0;i<80;){
                int end=i+1;
                while(end<80&&cache->run[j][end]==cache->run[j][i])end++;
                cache->run[j][i]=(end-i)|(cache->run[j][i]?128:0);
                i=end;
            }
        }
        cache->kind=kind;cache->detail=scene->detail;
    }
    int width=limit(400-x,0,80);
#ifdef HUD_HAND
    int track=partial();
#endif
    for(int j=0;j<88&&j+y<240;j++){
        int begin=0,end=width;
#ifdef HUD_HAND
        begin=cache->first[j];
        if(end>cache->end[j])end=cache->end[j];
        if(begin>=end)continue;
        if(track){
            unsigned mask=cover16(x+begin,x+end);
            narrow_needed(y+j,mask);
            scene->dirty[y+j]|=mask;
        }
#endif
        Pixel *p=view+(y+j)*400+x;
        if(glass){
            for(int i=begin;i<end;i++)if(cache->run[j][i])p[i]=mix565(p[i],cache->color[j][i],cache->run[j][i]);
            continue;
        }
        for(int i=begin;i<end;){
            unsigned char code=cache->run[j][i];int n=code&127;
            if(code&128)memcpy(p+i,&cache->color[j][i],2*(i+n<=end?n:end-i));
            i+=n;
        }
    }
}
/* Draw the flag at its foot. The map pointer goes on top. The preview
 * uses the same north-up projection and the same rounded zoom cells. */
static void survey_stamps(const Chart *map,Pixel *out,int stride,int small,int zoom){
    if(!map)return;
    int shift=chart_scale(map)+zoom;
    if(chart_village(map)){
        int side=sizeof guide_village/sizeof guide_village[0]==64?8:6;
        int center=64>>small;
        for(int j=0;j<side;j++)for(int i=0;i<side;i++){
            Pixel p=guide_village[j*side+i];
            if(p)out[(center-side/2+j)*stride+center-side/2+i]=p;
        }
    }
    static const char large[8][8]={"###### ","#++++##","#CCCC+#","#CCCC+#","#C#### ","##     ","##     ","##     "};
    static const char tiny[5][6]={"#### ","#CC+#","#CC# ","##   ","##   "};
    static const char dot[3][4]={"###","#C#","#  "};
    int wide=small>1?3:small?5:7,high=small>1?3:small?5:8,size=128>>small;
    for(int i=0;i<CHART_PINS&&map->pins[i].dye;i++){
        const MapPin *m=map->pins+i;
        if(m->dye>16)continue;
        int u=(64+(m->x>>shift))>>small,v=(63-(m->z>>shift))>>small;
        Pixel c=cloth_colors[m->dye-1].rgb;
        Pixel edge=m->dye==1||m->dye==2||m->dye==6?0xd6da:0x1082;
        Pixel lit=c+(((0xffff-c)>>2)&0x39e7);
        int a=limit(u,0,size-wide),b=limit(v-high+1,0,size-high);
        for(int j=0;j<high;j++){
            const char *line=small>1?dot[j]:small?tiny[j]:large[j];
            Pixel *dst=out+(b+j)*stride+a;
            for(int k=0;k<wide;k++)if(line[k]!=' ')
                dst[k]=line[k]=='#'?edge:line[k]=='+'?lit:c;
        }
    }
}
static void chart_flags(const Chart *map,int x,int y,int small,int zoom){
    survey_stamps(map,view+y*400+x,400,small,zoom);
}
/* Sample the same survey at the requested density, then draw the pins
 * at that density. A marker should never drop between two samples. */
void chart_paper(const Chart *map,Pixel *out,unsigned shift){
    unsigned step=1u<<shift,side=128>>shift;
    for(unsigned y=0;y<side;y++){
        unsigned v=(y<<shift)+step/2;
        const Pixel *src=map->ink[v],*bg=guide_map_background+(v+6)*140+6;
        for(unsigned x=0;x<side;x++){
            unsigned u=(x<<shift)+step/2;
            out[y*side+x]=src[u]?src[u]:bg[u];
        }
    }
    survey_stamps(map,out,side,shift,0);
}
/* Half-size view of the player's own survey. A zoom preview draws only
 * the center quarter on the new paper, exactly where its ink will land. */
void chart_preview(const Chart *map,int x,int y,int zoom){
    hud_invalidate(x,y,70,70);
    for(int j=0;j<70;j++){
        Pixel *row=&view[(y+j)*400+x];
        for(int i=0;i<70;i++){
            Pixel color=guide_map_background[j*280+2*i];
            unsigned u=i-3,v=j-3;
            if(map&&u<64&&v<64){
                Pixel sample=0;
                if(!zoom)sample=chart_patch(map,u,v);
                else if(u-16<32&&v-16<32){
                    int a=(u-16)*2,b=(v-16)*2;
                    sample=chart_patch(map,a+1,b+1);
                    if(!sample)sample=chart_patch(map,a,b+1);
                    if(!sample)sample=chart_patch(map,a+1,b);
                    if(!sample)sample=chart_patch(map,a,b);
                }
                if(sample)color=sample;
            }
            if(color)row[i]=color;
        }
    }
    chart_flags(map,x+3,y+3,1,zoom);
}
static void show_chart(Game *g,Stack sheet,int x,int y){
    const Chart *map=chart_for(g,sheet);
    if(!map)return;
    hud_invalidate(x-7,y-7,142,142);
    for(int j=0;j<140;j++){
        Pixel *row=&view[(j+y-6)*400+x-6];
        const Pixel *bg=guide_map_background+j*140;
        if((unsigned)(j-6)>=128){
            for(int u=0;u<140;u++)if(bg[u])row[u]=bg[u];
            continue;
        }
        for(int u=0;u<6;u++){
            if(bg[u])row[u]=bg[u];
            if(bg[u+134])row[u+134]=bg[u+134];
        }
        const Pixel *cells=map->ink[j-6];
        for(int u=0;u<128;u++)row[u+6]=cells[u]?cells[u]:bg[u+6];
    }
    chart_flags(map,x,y,0,0);
    if(g->region!=map->corner.realm)return;
    int a=chart_position(map,g->extra.ox+(g->player.at.x>>16),map->corner.x);
    int b=127-chart_position(map,g->extra.oz+(g->player.at.z>>16),map->corner.z);
    int u=x+limit(a,1,126),v=y+limit(b,1,126);
    if((unsigned)a>=128||(unsigned)b>=128){
        sprite(u-3,v-3,6,6,guide_player_dot);return;
    }
    int sn=sinq(g->player.yaw),cs=cosq(g->player.yaw);
    for(int j=-5;j<=5;j++)for(int i=-5;i<=5;i++){
        int sx=3+((cs*i+sn*j+HALF)>>16),sy=4+((cs*j-sn*i+HALF)>>16);
        if((unsigned)sx>=7||(unsigned)sy>=8)continue;
        Pixel c=guide_player_arrow[sy*7+sx];if(c)pixel(u+i,v+j,c);
    }
}
#define PLAYER_SLEEVE
#include "player_skin.inc"
#undef PLAYER_SLEEVE
/* Project the right sleeve from the same supplied skin as the local
 * avatar. The two trapezoids share one edge from the knuckles to the
 * elbow. A closer wrist gives the sleeve its perspective taper. */
static int arm_line(Pixel *dst,int y,int *end){
    int seam=31+(y*46+41)/82;
    int left=y<16?31-(y*31+8)/16:((y-16)*27+33)/66;
    int right=y<10?31+(y*20+5)/10:51+((y-10)*53+36)/72;
    int shade=limit(6-(15-scene->light)/4,2,6);
    *end=limit(right,0,97);
    for(int side=0;side<2;side++){
        int a=side?seam:left,b=side?right:seam;
        int side_y=side?10:16;
        int level=side?shade-2:shade;
        for(int x=a;x<b&&x<97;x++){
            int u=((2*(x-a)+1)*ONE)/(2*(b-a));
            int v=y<side_y?0:limit(((y-((side?u:ONE-u)*side_y>>16))*ONE)/(82-side_y/2),0,ONE);
            int t=limit(11-((v*12)/(ONE+((ONE-v)>>1))),0,11);
            int index=(t<<2)|(side?3-(u>>14):u>>14);
            Pixel c=player_sleeve[side][index];
            dst[x]=hand_color(level==6?c:mix565(c,0x0823,4*(6-level)));
        }
    }
    return left;
}
/* Exact coverage of one projected source square. Its axes are (4,-1)
 * and (2,4). The five row spans tile the plane without seams. Paint
 * shadows first so one texel cannot stamp a dark dot onto its neighbor. */
static const uint8_t hand_start[5]={2,0,1,1,2},hand_width[5]={2,5,4,5,2};
#ifdef HUD_TOOL
static void stamp_hand(FlatHand *f,int x,int y,Pixel c){
    for(int j=0;j<5;j++){
        int a=x+hand_start[j],n=hand_width[j];
        unsigned shift=a&31,bits=~0u<<(32-n);
        f->mask[y+j][a>>5]|=bits>>shift;
        if(shift+n>32)f->mask[y+j][(a>>5)+1]|=bits<<(32-shift);
        for(int i=0;i<n;i++)f->color[y+j][a+i]=c;
    }
}
static void prepare_hand(FlatHand *f,Kind kind,const Pixel *art){
    if(!kind){
        f->art[0]=(Pixel)(scene->light+32*scene->detail);
        for(int j=0;j<82;j++){
            int r;
            f->run[j][0]=arm_line(f->color[j],j,&r);
            f->run[j][1]=r;f->run[j][2]=255;
        }
        return;
    }
    memset(f->mask,0,sizeof f->mask);
    for(int shadow=1;shadow>=0;shadow--)for(int i=0;i<16;i++)for(int j=0;j<16;j++){
        Pixel c=dial_pixel(art,(j<<4)+i,kind);if(!c)continue;
        c=hand_color(c);
        stamp_hand(f,i*4+j*2+shadow,15+j*4-i+2*shadow,shadow?mix565(c,0,12):c);
    }
    for(int j=0;j<82;j++){
        /* Adjacent coverage transitions alternate start and end. The
         * fourth word includes at least 31 trailing empty pixels. */
        unsigned char *out=f->run[j];
        unsigned carry=0;
        for(int i=0;i<4;i++){
            unsigned mask=f->mask[j][i],edges=mask^((mask>>1)|carry);
            carry=mask<<31;
            while(edges){
                unsigned bit=__builtin_clz(edges);
                *out++=32*i+bit;
                edges^=0x80000000u>>bit;
            }
        }
        *out=255;
    }
}
static int flat_hand(int x,int y,Kind kind,const Pixel *art){
    FlatHand *f=&held.flat;
    /* The cube always carries the nonnegative detail flags. Compare
     * the exact source for dials, decorated pots and custom fabric. */
    if(held.detail==HELD_POSE||held.detail>=0||held.kind!=kind||(kind?memcmp(f->art,art,sizeof f->art):
            f->art[0]!=(Pixel)(scene->light+32*scene->detail))){
        held.kind=kind;
        if(kind)memcpy(f->art,art,sizeof f->art);
        prepare_hand(f,kind,art);
        held.detail=-1;
    }
    int width=limit(400-x,0,97),rows=limit(240-y,0,82),track=partial();
    for(int j=0;j<rows;j++){
        const unsigned char *run=f->run[j];
        for(;run[0]<width;run+=2){
            int l=run[0],r=run[1]<width?run[1]:width;
            if(l==r)continue;
            if(track){
                unsigned bits=cover16(x+l,x+r);
                narrow_needed(y+j,bits);
                scene->dirty[y+j]|=bits;
            }
            memcpy(view+(y+j)*400+x+l,f->color[j]+l,2*(r-l));
        }
    }
    return 1;
}
#endif
static int icon_in_hand(Kind kind){
    return kind&&(kind==DECORATED_POT||icon_tile(kind)||!(item[kind].flags&NODE)||(item[kind].flags&PLANT));
}
static const Pixel *hand_art(Game *g,Stack s,Pixel icon[256]){
    Kind kind=s.kind;
    if(kind==DECORATED_POT){clay_icon(icon,s);return icon;}
    if(s.style&&item[kind].armor&&kit_badge(kind,icon,trim_colors[(s.style-1)%MINERAL_COUNT]))return icon;
    if(s.style&&(banner(kind)||shield_item(kind))){
        fabric_icon(icon,kind,visible_silk(g,s));return icon;
    }
    return instrument(kind)?instrument_pixels[instrument_frame(g,s)]:badge(kind)->tile;
}
#include "guard.inc"
/* Keep the authored model face and fabric resolution. Project the
 * foreshortened rim once into the same row cache used for held items. */
static void guard_pose(Game *g,HandPaint *cache,Stack s,int raised,int sway,int lift){
    enum { GUARD_VIEW=-9 };
    const int left=cache==&other;
    ToolPose *p=&cache->pose;
    static Silk previous[2];
    int dye=fabric_color(s.kind);
    const Silk plain={{0}},*pattern=dye<0?NULL:silk_of(g->world,s);
    if(!pattern)pattern=&plain;
    if(cache->detail!=GUARD_VIEW||cache->kind!=s.kind||p->bank!=scene->detail||
       memcmp(&previous[left],pattern,sizeof *pattern)){
        previous[left]=*pattern;
        p->bank=scene->detail;cache->kind=s.kind;cache->detail=GUARD_VIEW;
        Pixel cloth[40][20];
        if(dye>=0)for(int j=0;j<40;j++)for(int i=0;i<20;i++)
            cloth[j][i]=fabric_pixel(pattern,dye,i,j,0);
        for(int y=0;y<128;y++){
            p->first[y]=128;p->stop[y]=0;
            int start=6+(y>>4);
            for(int x=0;x<111;x++){
                int rise=6+((110-x)>>3);
                if(y<rise)continue;
                int col=left?start+x:127-start-x;
                int u=(x*24)/105,v=((y-rise)*(196+x/4))>>10;
                Pixel c;
                if(x>=105)c=mix565(guard_tile[v/2][0],0,10);
                else if(dye>=0&&u>=2&&u<22&&v>=2&&v<42)c=cloth[v-2][u-2];
                else c=guard_tile[v/2][1+u/2];
                p->color[y][col]=hand_color(c)|1;
                if(col<p->first[y])p->first[y]=col;
                if(col>=p->stop[y])p->stop[y]=col+1;
            }
        }
    }
    int recoil=raised?3*g->shield_hit:0;
    int x=(raised?54:20)+sway+recoil;
    paint_pose(p,left?x:400-x,(raised?186:237)+lift+recoil/2,!!rune(s),g->ticks);
}
/* The opposite hand has its own cached projection. Switching items on
 * one side must not evict the other. Use the exact inventory artwork,
 * including changes to compass headings and banner patterns. */
static void other_hand(Game *g,Stack s,int sway,int lift){
    Kind k=s.kind;
    if(!k)return;
    if(k==FILLED_MAP){show_chart(g,s,12+sway,60+lift);return;}
    if(shield_item(k)){
        guard_pose(g,&other,s,g->blocking&&!shield_item(selected(g)->kind),sway,lift);return;
    }
    int roll=0;
    if(g->left_swing){
        int a=arm_phase(g,1);
        Fx reach=sinq(a),arc=sinq(2*a);
        sway+=times(58,reach);
        lift-=times(17,reach)+times(13,arc);
        roll=times(336,reach)+times(50,arc);
    }
    int eating=g->meal.left&&g->meal.off;
    if(!eating&&!icon_in_hand(k)){
#ifndef HUD_HAND
        hud_invalidate(4+sway,178+lift,80,88);
#endif
        cube_hand(&other,4+sway,178+lift,k);
        return;
    }
    Pixel icon[256];
    const Pixel *art=hand_art(g,s,icon);
    const int tool=!!(item[k].flags&TOOL)&&item[k].dig;
    ToolPose *p=&other.pose;
    int px=41+sway,py=(tool?201:211)+lift,sx=tool?-17:16,sy=tool?25:17;
    if(eating){
        int dx,dy;
        bite_pose(g,&dx,&dy,&sx,&sy,&roll);
        px+=dx;py=196+lift-dy;roll=-roll;
    }else roll+=tool?-110:242;
    if(other.detail!=HELD_POSE||other.kind!=k||p->roll!=roll||p->bank!=scene->detail||
       p->scale_x!=sx||p->scale_y!=sy||
       memcmp(other_art,art,sizeof other_art)){
        memcpy(other_art,art,sizeof other_art);
        if(k==STONE_COMPASS){
            for(int i=0;i<256;i++)icon[i]=dial_pixel(art,i,k);
            art=icon;
        }
        pose_cache(p,art,roll,sx,sy);
        other.kind=k;other.detail=HELD_POSE;
    }
    paint_pose(p,px,py,!!rune(s),g->ticks);
}
/* A two-handed chart shares one sleeve projection. The near wrists
 * sit behind the map corners. The arm cache is invalidated in exactly
 * the same way as the ordinary empty-hand view when the light changes. */
static void chart_sleeves(int sway,int lift){
    int x=238+sway,y=162+lift;
    hud_invalidate(x,y,97,82);
    hud_invalidate(400-x-97+2*sway,y,97,82);
#ifdef HUD_TOOL
    flat_hand(x,y,0,NULL);
#endif
    for(int j=0;j<82&&j+y<240;j++){
#ifdef HUD_TOOL
        const Pixel *src=held.flat.color[j];
        int begin=held.flat.run[j][0],end=held.flat.run[j][1];
#else
        Pixel src[97];int end;
        int begin=arm_line(src,j,&end);
        if(end>begin)memcpy(view+400*(j+y)+x+begin,src+begin,2*(end-begin));
#endif
        Pixel *dst=view+400*(j+y)+399-x+2*sway;
        for(int i=begin;i<end;i++)dst[-i]=src[i];
    }
}
static void hand(Game *g,ChargePose charge){
    unsigned filter_key=g->underwater==2?(10u<<16)|RGB(0xff520a):
        g->underwater?(7u<<16)|scene->horizon[15]:0;
    if(filter_key!=hand_filter){hand_filter=filter_key;other.detail=held.detail=INT_MAX;}
    int x,y;hand_position(g,&x,&y);
    int occupied=g->left_swing||g->extra.pack.offhand.kind;
    if(occupied)other_hand(g,shown_left(g),x-331,172-y);
    if(selected(g)->kind==FILLED_MAP){
        int sway=x-331,lift=y-172;
        if(!occupied&&!benefit(g,EF_INVISIBILITY))chart_sleeves(sway,lift);
        show_chart(g,*selected(g),(occupied?258:136)+sway,60+lift);
        return;
    }
    if(shield_item(selected(g)->kind)){
        guard_pose(g,&held,*selected(g),g->blocking,x-331,y-172);return;
    }
    int angle;hand_motion(g,&x,&y,&angle);
    Kind kind=selected(g)->kind;
    if(kind&&posed(g,kind,charge,&held.pose,held.kind!=charge.icon||held.detail!=HELD_POSE,x,y,angle)){
        held.kind=charge.icon;held.detail=HELD_POSE;return;
    }
    int flat=icon_in_hand(kind);
#if !defined(HUD_TOOL) || !defined(HUD_HAND)
#ifdef HUD_TOOL
    if(kind&&!flat)
#elif defined(HUD_HAND)
    if(!kind||flat)
#endif
        hud_invalidate(x-12,y-16,112,106);
#endif
    if(!kind){
        if(benefit(g,EF_INVISIBILITY))return;
        x-=26;y-=10;
#ifdef HUD_TOOL
        flat_hand(x,y,0,NULL);
#else
        hud_invalidate(x,y,97,82);
        for(int j=0;j<82&&y+j<240;j++){
            Pixel row[97];int r,l=arm_line(row,j,&r);
            r=limit(r,0,400-x);
            if(r>l)memcpy(view+400*(y+j)+x+l,row+l,(size_t)(r-l)*2);
        }
#endif
    }else if(flat){
        Pixel icon[256];
        const Pixel *art=hand_art(g,*selected(g),icon);
        if(item[kind].armor)x-=15;
#ifdef HUD_TOOL
        flat_hand(x-11,y-16,kind,art);
#else
        for(int shadow=1;shadow>=0;shadow--)for(int i=0;i<16;i++)for(int j=0;j<16;j++){
            Pixel c=dial_pixel(art,(j<<4)+i,kind);if(!c)continue;
            int px=x-11+i*4+j*2+shadow,py=y-1+j*4-i+2*shadow;
            c=hand_color(c);
            if(shadow)c=mix565(c,0,12);
            for(int row=0;row<5;row++)hud_box(px+hand_start[row],py+row,hand_width[row],1,c);
        }
#endif
    }else cube_hand(&held,x-9,y,kind);
}

typedef struct {int x,y,ok;} Screen;
static void line(Screen a,Screen b,Pixel c){
    if(!a.ok||!b.ok)return;
#ifdef HUD_LINE
    if((a.x<0&&b.x<0)||(a.x>=400&&b.x>=400)||(a.y<0&&b.y<0)||(a.y>=240&&b.y>=240))return;
    int dx=abs(b.x-a.x),dy=abs(b.y-a.y);
    int sx=a.x<b.x?1:-1,sy=a.y<b.y?1:-1;
    int flat=dx>=dy;
    int major=flat?dx:dy,minor=flat?dy:dx;
    int origin=flat?a.x:a.y,step=flat?sx:sy,width=flat?400:240;
    int start=step>0?-origin:origin-width+1;
    int stop=step>0?width-origin:origin+1;
    if(start<0)start=0;
    if(stop>major+1)stop=major+1;
    if(start>=stop)return;
    /* For either dominant axis the minor advance after n steps is
     * floor((n*minor + floor(major/2)) / major), including ties.
     * Jump to the visible interval with its exact error remainder.
     * A zero-length segment is visible only at start==0. */
    int e=major>>1,delta=0;
    if(start){
        e+=start*minor;
        delta=(unsigned)e/(unsigned)major;
        e-=delta*major;
    }
    int x=a.x+(flat?start:delta)*sx,y=a.y+(flat?delta:start)*sy;
    int track=partial();
    if(flat){
        /* Maximal horizontal intervals. A single tile request precedes
         * all the writes even when the segment travels right to left. */
        for(int i=start;i<stop;y+=sy){
            int begin=x;
            if(!dy){x+=(stop-i)*sx;i=stop;}
            else do{x+=sx;i++;e+=dy;}while(i<stop&&e<dx);
            e-=dx;
            if((unsigned)y>=240)continue;
            int l=sx>0?begin:x+1,r=sx>0?x:begin+1;
            if(track){
                unsigned bits=cover16(l,r);
                narrow_needed(y,bits);
                scene->dirty[y]|=bits;
            }
            Pixel *p=view+y*400;
            do{p[l++]=c;}while(l<r);
        }
    }else{
        for(int i=start;i<stop;i++,y+=sy){
            if((unsigned)x<400){
                if(track){
                    unsigned bit=0x80000000u>>(x>>4);
                    narrow_needed(y,bit);
                    scene->dirty[y]|=bit;
                }
                view[y*400+x]=c;
            }
            e+=dx;
            if(e>=dy){e-=dy;x+=sx;}
        }
    }
#else
    int dx=abs(b.x-a.x),dy=-abs(b.y-a.y),sx=a.x<b.x?1:-1,sy=a.y<b.y?1:-1;
    int e=dx+dy,track=partial();
    for(int i=0;i<1600;i++){
        if(track&&(unsigned)a.y<240&&(unsigned)a.x<400){
            unsigned tile=0x80000000u>>(a.x>>4);
            narrow_needed(a.y,tile);
            scene->dirty[a.y]|=tile;
        }
        pixel(a.x,a.y,c);
        if(a.x==b.x&&a.y==b.y)return;
        int twice=e*2;
        if(twice>=dy){e+=dy;a.x+=sx;}
        if(twice<=dx){e+=dx;a.y+=sy;}
    }
#endif
}
static Screen project_edge(Vec p){
    Fx f=ratio(UNIT(scene->focal),p.z);
    return (Screen){200+(times(p.x,f)>>16),120-(times(p.y,f)>>16),1};
}
static Screen clip_edge(Vec behind,Vec visible){
    Fx t=ratio(ZNEAR-behind.z,visible.z-behind.z);
    return project_edge((Vec){behind.x+times(t,visible.x-behind.x),
        behind.y+times(t,visible.y-behind.y),ZNEAR});
}
static void highlight(Game *g){
    Aim a=g->aim;
    if(!a.valid||a.distance<ZNEAR)return;
    /* A nearer creature receives the click. Do not draw the outline of
     * the block behind it across its body while it moves. */
    if(g->drawn&&aimed_mob(g))return;
    Player camera=g->player;camera.at=eye_at(g);
    Player *p=&camera;Screen v[8];Vec corners[8];
    Fx sy=sinq(p->yaw),cy=cosq(p->yaw),sp=sinq(p->pitch),cp=cosq(p->pitch);
    static const Box full={{0,0,0},{16,16,16}};
    const Box *b=item[a.kind].count==1?boxes+item[a.kind].box:&full;
    Box rotated;
    if(precise_cell(a.kind)){
        Shape s;form_at(g->world,a.x,a.y,a.z,a.kind,&s);
        rotated=s.box[0];
        for(int i=1;i<s.n;i++)for(int j=0;j<3;j++){
            if(rotated.hi[j]<s.box[i].hi[j])rotated.hi[j]=s.box[i].hi[j];
            if(rotated.lo[j]>s.box[i].lo[j])rotated.lo[j]=s.box[i].lo[j];
        }
        b=&rotated;
    }
    int painting=-1;
    if(a.kind==PAINTING){
        int slot,id=picture_at(g->world,a.x,a.y,a.z,&slot);
        if(id>=0){
            Store *s=g->world->stores+slot;coords(g->world,s->pos-1,&a.x,&a.y,&a.z);
            const Picture *pic=collection+id;
            if(s->progress==1)a.z-=pic->width-1;
            if(s->progress==2)a.x-=pic->width-1;
            rotated.hi[s->progress&1?2:0]=16*pic->width;
            rotated.hi[1]=16*pic->height;
            painting=s->progress;
        }
    }
    if(a.kind==ARMOR_STAND){
        int n=store_at(g->world,address(g->world,a.x,a.y,a.z),0);
        int sideways=n>=0&&(g->world->stores[n].heat&1);
        rotated=sideways?(Box){{6,0,2},{10,30,14}}:(Box){{2,0,6},{14,30,10}};
        b=&rotated;
    }
    int desk=-1;
    if(lectern(a.kind)){
        int n=store_at(g->world,address(g->world,a.x,a.y,a.z),0);
        if(n>=0){desk=g->world->stores[n].progress&3;b=&full;}
    }
    /* A camera in the same voxel row can still see the top of a rail or
     * the underside of an upper slab. Cull against the very same planes
     * used to project the outline, in eye-relative Q16.16 coordinates. */
    Fx extent[3][2]={{UNIT(a.x)-p->at.x},{UNIT(a.y)-p->at.y},{UNIT(a.z)-p->at.z}};
    int vis[3];
    for(int j=0;j<3;j++){
        extent[j][1]=extent[j][0]+b->hi[j]*4096;
        extent[j][0]+=b->lo[j]*4096;
        vis[j]=extent[j][0]>0?0:extent[j][1]<=0?1:-1;
    }
    if(painting>=0){
        vis[0]=vis[1]=vis[2]=-1;
        vis[painting&1?0:2]=painting>=2;
    }
    if(desk>=0){
        int x=vis[0],z=vis[2];
        int ix=x<0?-1:x^1,iz=z<0?-1:z^1;
        if(desk==1){vis[0]=iz;vis[2]=x;}
        if(desk==2){vis[0]=ix;vis[2]=iz;}
        if(desk==3){vis[0]=z;vis[2]=ix;}
    }
    for(int i=0;i<8;i++){
        Fx x=extent[0][i&1],y=extent[1][(i>>1)&1],z=extent[2][i>>2];
        if(desk>=0){
            /* Keep the border outside the pages on the tilted desktop.
             * These are the original OBJ's four side corners at 1/4096. */
            static const int16_t rim[4][2]={{2855,-1468},{3801,-1860},{4227,1843},{5173,1451}};
            int u=(i&1?1792:-1792)*16,depth=rim[i>>1][1]*16;
            x=UNIT(a.x)+HALF+(desk==0?u:desk==1?depth:desk==2?-u:-depth)-p->at.x;
            y=UNIT(a.y)+rim[i>>1][0]*16-p->at.y;
            z=UNIT(a.z)+HALF+(desk==0?depth:desk==1?-u:desk==2?-depth:u)-p->at.z;
        }
        Fx d=times(x,sy)+times(z,cy);
        Fx dx=times(x,cy)-times(z,sy),dy=times(y,cp)-times(d,sp),dz=times(d,cp)+times(y,sp);
        corners[i]=(Vec){dx,dy,dz};
        v[i]=dz<ZNEAR?(Screen){0}:project_edge(corners[i]);
    }
    for(int i=0;i<8;i++)for(int j=0;j<3;j++)if(!(i&(1<<j))){
        int o=(j+1)%3,r=(j+2)%3;
        if(vis[o]!=((i>>o)&1)&&vis[r]!=((i>>r)&1))continue;
        int k=i|(1<<j);
        Screen u=v[i],t=v[k];
        if(!u.ok&&!t.ok)continue;
        if(!u.ok)u=clip_edge(corners[i],corners[k]);
        if(!t.ok)t=clip_edge(corners[k],corners[i]);
        line(u,t,RGB(0x353338));
    }
}
static void debug(Game *g){
    char s[100];
    snprintf(s,sizeof s,"Mineclonia  |  %d.%d fps  |  %d blocks",g->fps10/10,g->fps10%10,g->range);
    shadow_box(2,2,measure(s)+6,11,16);hud_text(5,4,s,WHITE,1);
    int dx=(g->player.at.x>>16)+g->extra.ox,dy=g->player.at.y>>16,dz=(g->player.at.z>>16)+g->extra.oz;
    int biome=current_biome(g,g->player.at.x>>16,(g->player.at.y-EYE)>>16,g->player.at.z>>16);
    if(biome>=0)dy=((g->player.at.y-EYE)>>16)+vertical_base(g->world);
    snprintf(s,sizeof s,"%d, %d, %d  %s",dx,dy,dz,
        net_online()?"Classic v7":biome>=0?biome_names[biome]:g->region==NETHER?"Nether":g->region==END?"End":
        g->world->land&&g->world->land->natural==LAND_FLAT?"Flat":
        g->world->land&&g->world->land->natural?
            landscape(g->seed,(g->player.at.x>>16)+g->extra.ox,(g->player.at.z>>16)+g->extra.oz):
            map_names[g->world_id]);
    shadow_box(2,14,measure(s)+6,11,16);hud_text(5,16,s,WHITE,1);
    snprintf(s,sizeof s,"%d meshes  %d faces  %d actors",g->stats.visible,g->stats.faces,g->drawn);
    shadow_box(2,26,measure(s)+6,11,16);hud_text(5,28,s,WHITE,1);
    if(g->slot_prefix[0]&&!net_online()){
        snprintf(s,sizeof s,"Seed %u   FOV %d",g->seed,lens_degrees(g));
        shadow_box(2,38,measure(s)+6,11,16);hud_text(5,40,s,WHITE,1);
    }
    if(g->aim.valid){
        Kind k=g->aim.kind;const char *p=item[shape_id[k]?shape_of(k)->part[0]:k].title;
        int x=396-measure(p);shadow_box(x-3,2,measure(p)+5,11,16);hud_text(x,4,p,WHITE,1);
    }
}
void power_icon(int x,int y,int id){sprite(x,y,12,12,gui_effects[id]);}
void show_effects(Game *g,int inventory){
    int n=0;
    Status haste={.rank=haste_level(g),.time=g->extra.pack.haste&32767};
    Status lift={.rank=1,.time=lift_left(&g->extra.pack)};
    for(int i=0;i<=EF_COUNT+1;i++){
        const Status *s=i>EF_COUNT?&lift:i==EF_COUNT?&haste:g->extra.pack.effect+i;
        if(!s->time)continue;
        if(inventory){
            int x=n<10?2:302,y=10+n%10*21;
            shadow_box(x,y,96,20,25);
            sprite(x+3,y+4,12,12,gui_effects[i]);
            char t[24];int sec=(s->time+19)/20;
            snprintf(t,sizeof t,"%d:%02d   Lv %d",sec/60,sec%60,s->rank);
            flat_text(x+18,y+2,!i?"Dolphin's Grace":i>EF_COUNT?"Levitation":i==EF_COUNT?"Haste":condition_title[i],PAPER,1);
            flat_text(x+18,y+11,t,s->time<200?GOLDEN:RGB(0xadb7bf),1);
        }else{
            int x=381-n%10*18,y=(g->info?43:3)+n/10*18;
            hud_invalidate(x,y,17,17);
            shadow_box(x,y,16,16,22);
            edge(x,y,16,16,s->time<(i?200:40)&&g->ticks&8?GOLDEN:RGB(0x7c7782));
            sprite(x+2,y+2,12,12,gui_effects[i]);
        }
        n++;
    }
}
static void weather(Game *g){
    int what=local_weather(g);
    if(what==SKY_DRY||g->underwater||net_online()||!outside_sky(g->world,g->player.at))return;
    if(what==SKY_SNOW){
        /* Two speeds and a small varying crosswind. Only invalidate
         * the area touched by each flake. All positions are bounded. */
        int yaw=400-((g->player.yaw*400)>>10)%400;
        for(unsigned i=0;i<86;i++){
            unsigned r=dice(482+i);
            int depth=(r>>24)&1;
            int drift=sinq((g->ticks*(19+depth*7)+i*1657)&4095)>>13;
            int x=(int)((r%400+g->ticks*(unsigned)(1+depth)+yaw+400+drift)%400);
            int y=(int)(((r>>9)+g->ticks*(unsigned)(1+depth+(i%3)))%240);
            int size=1+depth;
            hud_invalidate(x,y,size,size);
            for(int j=y;j<y+size&&j<240;j++)for(int a=x;a<x+size&&a<400;a++){
                Pixel *p=&view[400*j+a];
                *p=mix565(*p,RGB(0xf1f9ff),12+depth*6+(r&3));
            }
        }
        return;
    }
    for(unsigned i=0;i<56;i++){
        unsigned bits=dice(i+41);
        int x=(bits+g->ticks*2)%400,y=((bits>>12)+g->ticks*(9+(i&7)))%240;
        int length=4+(i&3);
        hud_invalidate(x,y,3,length);
        for(int j=0;j<length&&y+j<240;j++){
            int dx=x+(j>>2);if(dx>=400)continue;
            Pixel *p=&view[400*(y+j)+dx];
            *p=mix565(*p,RGB(0x8fcbff),10+(i&7));
        }
    }
}
static void music_particles(Game *g){
    Player *eye=&g->player;
    for(int i=0;i<TONES;i++){
        const Tone *t=g->tones+i;
        unsigned age=g->ticks-t->born;
        if(!t->pos||age>=15||t->region!=g->region||t->pitch>=25||t->instrument>=16)continue;
        int X,Y,Z;
        if(!located(g->world,t->pos-1,&X,&Y,&Z)||g->world->blocks[t->pos-1]!=NOTE_BLOCK)continue;
        Fx x=UNIT(X)+HALF-eye->at.x,y=UNIT(Y+1)+14000+age*2850-eye->at.y,z=UNIT(Z)+HALF-eye->at.z;
        Fx sy=sinq(eye->yaw),cy=cosq(eye->yaw),sp=sinq(eye->pitch),cp=cosq(eye->pitch);
        Fx d=times(x,sy)+times(z,cy),dy=times(y,cp)-times(d,sp),dz=times(d,cp)+times(y,sp);
        Fx dx=times(x,cy)-times(z,sy);
        if(dz<HALF||dz>UNIT(20)||(abs(dx)>>8)*scene->focal>(dz>>8)*212||(abs(dy)>>8)*scene->focal>(dz>>8)*134)continue;
        int samples=1+(dz>>14),occluded=0;
        for(int j=1;j<samples;j++){
            if(opaque(block(g->world,(eye->at.x+x*j/samples)>>16,(eye->at.y+y*j/samples)>>16,
                             (eye->at.z+z*j/samples)>>16))){occluded=1;break;}
        }
        if(occluded)continue;
        Fx f=ratio(UNIT(scene->focal),dz);int scale=dz<UNIT(3)?2:1;
        int u=200+(times(dx,f)>>16)-4*scale,v=120-(times(dy,f)>>16)-5*scale;
        if(u<0||u+9*scale>=400||v<0||v+10*scale>=240)continue;
        hud_invalidate(u,v,9*scale+1,10*scale+1);
        Pixel col=mix565(note_colors[t->pitch],WHITE,6);
        for(int k=1;k>=0;k--)for(int b=0;b<10;b++)for(int a=0;a<9;a++)if(note_pixels[b]&(1<<a))
            hud_box(u+a*scale+k,v+b*scale+k,scale,scale,k?RGB(0x1c1020):col);
    }
}
/* Follow the listener's position and yaw after the event. An object almost
 * directly ahead or behind has no useful left/right bearing. Bound the
 * delta before multiplication, including teleports between world columns. */
int subtitle_side(const Game *g,const Subtitle *line){
    if(!line->source)return 0;
    int64_t dx=((int64_t)line->ox-g->extra.ox)*ONE+line->x-g->player.at.x;
    int64_t dz=((int64_t)line->oz-g->extra.oz)*ONE+line->z-g->player.at.z;
    if(dx>UNIT(32)||dx<-UNIT(32)||dz>UNIT(32)||dz<-UNIT(32))return 0;
    int yaw=g->player.yaw+(g->view_active==2?2048:0);
    Fx cs=cosq(yaw),sn=sinq(yaw);
    int64_t side=dx*cs-dz*sn,along=dx*sn+dz*cs;
    if(along<0)along=-along;
    if(side*3>along)return 1;
    if(side*3<-along)return -1;
    return 0;
}
static void show_subtitles(Game *g){
    static const char *const title[SUB_COUNT]={
        [SUB_STEPS]="Footsteps",[SUB_LAND]="Player lands",[SUB_HURT]="Player hurts",
        [SUB_PICKUP]="Item picked up",[SUB_EAT]="Eating",[SUB_DRINK]="Drinking",
        [SUB_DIG]="Block broken",[SUB_PLACE]="Block placed",[SUB_STRUCK]="Mob hurts",
        [SUB_ALERT]="Creeper hisses",[SUB_OPEN]="Door opens",[SUB_CLOSE]="Door closes",
        [SUB_PISTON]="Piston moves",[SUB_NOTE]="Note played"
    };
    int y=200;
    for(int i=0;i<SUB_LINES;i++){
        const Subtitle *line=g->subtitles+i;
        unsigned age=g->ticks-line->born;
        if(!line->id||line->id>=SUB_COUNT||age>=SUB_TICKS)continue;
        const char *caption=title[line->id];
        int side=subtitle_side(g,line);
        int width=measure(caption)+24,x=396-width;
        unsigned fade=age>30?255-6*(age-30):255;
        Pixel color=(Pixel)((fade>>3)<<11|(fade>>2)<<5|(fade>>3));
        hud_invalidate(x,y,width,13);
        shadow_box(x,y,width,13,21);
        hud_text(x+12,y+2,caption,color,1);
        if(side){
            int tip=side<0?x+3:391;
            for(int n=0;n<4;n++){
                hud_box(tip-side*n,y+6-n,2,1,color);
                if(n)hud_box(tip-side*n,y+6+n,2,1,color);
            }
        }
        y-=14;
    }
}
/* Only project occupied name slots, and only trace a sight ray when the
 * projected label is inside the unobstructed play area. No terrain redraw. */
static void creature_names(Game *g){
    if(!g->world||!g->world->personal.name_count||g->view_active||g->telescope)return;
    Vec eye=eye_at(g);
    Fx sy=sinq(g->player.yaw),cy=cosq(g->player.yaw);
    Fx sp=sinq(g->player.pitch),cp=cosq(g->player.pitch);
    for(int i=0;i<MAX_MOBS;i++){
        unsigned id=g->named[i];
        const Mob *m=g->mobs+i;
        if(!id||!m->type||!m->hp)continue;
        int top=creature_top(i);
        if(top<15||top>=240)continue;
        int yaw=m->yaw;
        Vec at=m->type==VILLAGER&&(m->state&SLEEPING)?village_bed(g,i):body_pose(g,i,&yaw);
        Fx x=at.x-eye.x,z=at.z-eye.z;
        Fx y=at.y+body_scale(g,i,mob_height(m->type))+ONE/6-eye.y;
        if(abs(x)>UNIT(12)||abs(z)>UNIT(12)||abs(y)>UNIT(12))continue;
        Fx d=times(x,sy)+times(z,cy);
        Vec p={times(x,cy)-times(z,sy),times(y,cp)-times(d,sp),times(d,cp)+times(y,sp)};
        if(p.z<HALF||p.z>UNIT(12))continue;
        Screen h=project_edge(p);
        if(h.y>top-2)h.y=top-2;
        if(h.x<0||h.x>=400||h.y<13||h.y>=(g->creative?215:184))continue;
        const char *label=name_text(g->world,id);
        if(!*label||!sight(g,m))continue;
        int w=measure(label)+6,u=h.x-w/2,v=h.y-13;
        if(u<0||u+w>400)continue;
        hud_invalidate(u,v,w,12);
        shadow_box(u,v,w,12,16);
        hud_mid(h.x,v+2,label,WHITE,1);
    }
}
void overlay(Game *g){
    menu_world_frame();
    weather(g);
    if(g->note_count)music_particles(g);
    if(g->hud){
#ifdef HUD_BOUNDS
        /* The hotbar fills 22 rows. The selection border is one row
         * taller on each side. Survival meters keep their full area. */
        if(g->creative){
            int left=108+20*g->player.slot;
            hud_invalidate(left,216,24,1);
            hud_invalidate(109,217,182,22);
            hud_invalidate(left,239,24,1);
        }else hud_invalidate(98,187,202,53);
        /* The + sign fits one 16-pixel tile. The mining progress
         * bar is below it and the bow marks its own rectangle. */
        if(!g->view_active||g->telescope)hud_invalidate(196,116,9,9);
        if(g->attack&&!g->creative)hud_invalidate(185,128,30,7);
#else
        hud_invalidate(98,g->creative?216:187,202,g->creative?24:53);
        hud_invalidate(185,115,30,20);
#endif
        if(g->damage){
            int size=g->damage/2+1;
            hud_invalidate(0,0,400,size);
            hud_invalidate(0,240-size,400,size);
            hud_invalidate(0,size,size,240-2*size);
            hud_invalidate(400-size,size,size,240-2*size);
        }
        if(g->info)hud_invalidate(0,0,400,40);
        /* Armor moves up one row while extra hearts are active. Keep
         * the item banner and vehicle hint above the highest meter. */
        creature_names(g);
        int message=g->message_until>msec();
        int banner=g->creative?201:g->vitals.absorption?163:174;
        int vehicle=g->mode==RUN_BENCH||g->extra.riding?-1:ride_target(g,g->aim);
        if(vehicle<0){if(!g->view_active)highlight(g);}
        else{
            const Ride *r=g->extra.rides+vehicle;
            const unsigned char *keys=keys_now();
            int cargo=cargo_slots(r->kind)&&(is_cart(r->kind)||keys[KEY_LEFTSHIFT]||keys[KEY_RIGHTSHIFT]);
            const char *verb=cargo?"Open":is_boat(r->kind)||r->kind==CART?"Ride":"Push";
            char key[20];
            const char *use=binding_label(g,KEY_K,key);
            int gap=measure(use)+9,w=gap+measure(verb),x=200-w/2;
            int y=message&&!g->creative?banner-15:168;
            hud_invalidate(x-1,y-1,w+3,11);
            hud_text(x,y,use,WHITE,1);hud_text(x+gap,y,verb,WHITE,1);
        }
        ChargePose charge=charge_pose(g);
        if(!g->view_active)hand(g,charge);
        if(g->damage){
            int d=g->damage/2+1;
            for(int i=0;i<d;i++)edge(i,i,400-i*2,240-i*2,RGB(0xa71921));
        }
        if(!g->creative)survival(g);
        if(!g->advance_time)show_effects(g,0);
        paint_bar(g,217,charge.icon);
        if(g->extra.pack.offhand.kind){
            hud_invalidate(80,215,25,25);
            edge(81,217,22,22,BLACK);slot_border(82,218);shadow_box(84,220,16,16,16);
            showslot(g,84,220,g->extra.pack.offhand,g->extra.pack.offhand.kind);
        }
        if(g->totem){
            int size=g->totem>=34?2+(40-g->totem)/2:g->totem<10?1+g->totem/3:4;
            hud_invalidate(148,58,104,111);
            hud_stamp(200-8*size,116-8*size,TOTEM,size);
            for(int j=0;j<20;j++){
                int theta=205*j+g->totem*14,r=48-g->totem;
                hud_box(200+(r*sinq(theta)>>16),116+(r*cosq(theta)>>16),2,2,(j&1)?MINT:RGB(0xffdd46));
            }
        }
        if(g->telescope){
            static Pixel row[400];
            hud_invalidate(0,0,400,240);
            /* The central square is magnified in place. Read rows from the
             * middle outwards in the opposite order of expansion. */
            for(int h=0;h<240;h++){
                int y=h<120?h:359-h;
                memcpy(row,view+400*(120+((y-120)>>2)),sizeof row);
                for(int x=0;x<400;x++){
                    int dx=x-200,dy=y-120;
                    view[400*y+x]=dx*dx+dy*dy>13000?BLACK:row[200+(dx>>2)];
                }
            }
        }
        if(!g->view_active||g->telescope)for(int j=-4;j<=4;j++){
            Pixel *a=&view[120*400+200+j],*b=&view[(120+j)*400+200];
            *a^=WHITE;if(j)*b^=WHITE;
        }
        if(g->attack&&g->dig_goal>0&&g->dig_time>0&&!g->creative){
            shadow_box(186,129,28,4,25);
            hud_box(187,130,26*g->dig_time/g->dig_goal,2,WHITE);
        }else if(g->attack_wait>0&&g->recovery_span>0&&!g->view_active){
            hud_invalidate(191,126,18,5);
            shadow_box(191,126,18,4,26);
            int width=16-16*g->attack_wait/g->recovery_span;
            if(width>0)hud_box(192,127,width,2,WHITE);
        }
        if(message){
            int y=banner;
            int w=measure(g->message)+10;
            hud_invalidate(196-w/2,y-3,w+10,14);
            shadow_box(200-w/2,y-3,w,14,17);
            hud_mid(200,y,g->message,!strncmp(g->message,"Now playing",11)?RGB(0x55ffff):WHITE,1);
        }
        if(end_arena(g)&&g->extra.dragon.phase&&g->extra.dragon.phase!=D_CLEAR&&!g->info){
            Dragon *d=&g->extra.dragon;
            hud_invalidate(100,3,200,32);
            hud_mid(200,5,"Ender Dragon",WHITE,1);
            hud_box(109,15,182,6,RGB(0x250032));
            hud_box(110,16,180,4,RGB(0x5b135e));
            int n=(d->hp*9)/10;
            hud_box(110,16,n,4,d->hit?WHITE:RGB(0xcb15b1));
            hud_box(110,16,n,1,RGB(0xed63d7));
            for(int i=0;i<SPIRES;i++){
                int x=167+i*7;
                hud_box(x,23,5,4,BLACK);
                if(d->crystals&(1<<i))hud_box(x+1,24,3,2,d->beam==i+1?WHITE:RGB(0xe78be8));
            }
        }
        if(!g->info){
            int index=wither_visible(g);
            if(index>=0){
                Mob *m=g->mobs+index;
                int y=end_arena(g)&&g->extra.dragon.phase&&g->extra.dragon.phase!=D_CLEAR?31:5;
                int spawning=m->state&W_SPAWN;
                int n=spawning?180*(WITHER_TICKS-m->timer)/WITHER_TICKS:180*wither_health(m)/WITHER_HP;
                hud_invalidate(101,y-1,198,18);
                hud_mid(200,y,"Wither",WHITE,1);
                hud_box(109,y+10,182,6,RGB(0x1c052b));
                hud_box(110,y+11,180,4,RGB(0x370745));
                hud_box(110,y+11,n,4,m->state&(W_HIT|W_WINDUP)?WHITE:RGB(0x9d23ce));
                hud_box(110,y+11,n,1,m->state&W_SHELL?RGB(0x65defa):RGB(0xe478ff));
            }
        }
        if(g->trials.count&&!g->info&&!g->advance_time&&wither_visible(g)<0){
            int dark,kills,total;
            if(trial_focus(g,&dark,&kills,&total)){
                char msg[42];
                snprintf(msg,sizeof msg,"%s Trial   %d / %d",dark?"Ominous":"Combat",kills,total);
                hud_invalidate(97,3,206,20);hud_mid(200,5,msg,WHITE,1);
                int step=144/total;
                hud_box(127,15,146,6,RGB(0x161619));
                for(int i=0;i<total;i++){
                    Pixel color=dark?RGB(0x54edea):RGB(0xff9b35);
                    hud_box(128+i*step,16,step-1,4,i<kills?color:dark?RGB(0x16434a):RGB(0x552615));
                    hud_box(128+i*step,16,step-1,1,i<kills?WHITE:dark?RGB(0x30696f):RGB(0x90492d));
                }
            }
        }
        if(g->trials.omen&&!g->info){
            char msg[32];
            snprintf(msg,sizeof msg,"%s %u:%02u",g->trials.bad?"Bad Omen":"Trial Omen",g->trials.omen/60,g->trials.omen%60);
            hud_invalidate(1,25,124,17);hud_text(5,29,msg,RGB(0x72e4ed),1);
        }
        if(charge.pull){
            int x=g->view_active?294:184,y=g->view_active?226:128;
            hud_invalidate(x-1,y-1,34,7);hud_box(x,y,32,4,BLACK);
            int width=times(30,charge.pull);
            hud_box(x+1,y+1,width,2,width==30?MINT:WHITE);
        }
        if(g->gate_time){
            int r=g->gate_bearing-g->player.yaw;
            int x=200+(sinq(r)*48>>16);
            hud_invalidate(142,22,116,27);
            shadow_box(147,30,106,3,18);hud_box(199,28,2,7,WHITE);
            hud_stamp(x-8,23,END_EYE,1);
            if(cosq(r)<0)hud_mid(200,40,"Turn around",GOLDEN,1);
        }
        if(g->advance_time>0&&g->region!=END&&(unsigned)g->advance_id<CHAPTER_COUNT&&!g->info){
            const Chapter *q=chapters+g->advance_id;
            int width=limit(measure(q->name)+38,148,227);
            int x=400-width;
            int y=wither_visible(g)>=0?28:4;
            hud_invalidate(x,y-1,width,36);
            hud_box(x,y,width,32,BLACK);edge(x+1,y+1,width-2,30,RGB(0x5c5c5c));
            hud_box(x+2,y+2,width-4,28,RGB(0x232323));
            hud_stamp(x+7,y+8,q->icon,1);
            hud_text(x+29,y+6,"Advancement made!",GOLDEN,1);
            hud_text(x+29,y+17,q->name,WHITE,1);
        }
        if(g->visuals&SHOW_SUBTITLES)show_subtitles(g);
        if(g->info)debug(g);
        if(net_online())net_hud(g);
    }
}
void tool_tip(Game *g,const char *s){
    int w=measure(s)+9,h=15;
    int x=limit(g->mouse_x+10,2,398-w),y=limit(g->mouse_y-17,1,223);
    hud_box(x,y,w,h,RGB(0x120716));edge(x+1,y+1,w-2,h-2,RGB(0x39115d));hud_text(x+4,y+4,s,WHITE,1);
}
void game_cursor(Game *g){
    if(!g->pointer)return;
    Stack cursor_stack=bag_cursor(g);
    if(cursor_stack.kind){hud_item(g,g->mouse_x-7,limit(g->mouse_y-(bag_dragging(g)?16:7),0,224),cursor_stack);return;}
    static const uint8_t arrow[12]={1,3,7,15,31,63,127,255,31,27,48,48};
    for(int y=0;y<12;y++)for(int x=0;x<8;x++)if(arrow[y]&(1<<x)){
        int w=y&&y<11&&x&&((arrow[y]>>(x-1)&7)==7)&&(arrow[y+1]&(1<<x))&&(arrow[y-1]&(1<<x));
        pixel(g->mouse_x+x,g->mouse_y+y,w?WHITE:BLACK);
    }
}
