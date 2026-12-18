/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Indexed armor and wearable layers compiled from Mineclonia. */
#include "kit.inc"
const Pixel *kit_slot(int n){return kit_empty[n];}
Pixel kit_glow(Pixel c,int x,int y,unsigned tick){
    unsigned u=(x+tick*2)&127,v=(y+tick)&127;
    unsigned gain=kit_shine[(v<<7)|u];
    return mix565(c,RGB(0xad78f5),gain);
}
int kit_badge(Kind k,Pixel *tile,Pixel trim){
    int handle=kit_entry[base_kind(k)];
    if(!handle)return 0;
    int slot=item[k].armor?item[k].slot:0;
    const uint8_t *source=kit_icons[handle-1];
    for(int at=0;at<256;at++){
        Pixel c=kit_icons_rgb[source[at]];
        if(c&&trim&&slot){
            int x=at&15,y=at>>4;
            int q=slot==2?plate_mask[at]:0;
            /* Other armor slots have no overlay texture in these
             * packs. Follow the silhouette on the raised band. */
            if((slot==1&&y==7)||(slot==3&&y==5)||(slot==4&&y==8))
                if(x&&x<15&&source[at-1]&&source[at+1])q=4;
            if(q)c=mix565(trim,q>=4?0xffff:0,q>=4?2*q-6:10-2*q);
        }
        tile[at]=c;
    }
    return 1;
}
/* The palette is shared with the original terrain rasterizer. Index
 * zero is transparent. Compute one lookup per source color, not per
 * texel, and retain the RGB565 data for the inventory and hands. */
static uint8_t wear_index[sizeof kit_wear_rgb/sizeof *kit_wear_rgb];
static unsigned kit_nearest(Pixel p){
    int best=24000,index=1;
    for(int i=1;i<256;i++){
        int q=scene->palette[i];
        int r=(p>>11)-(q>>11),g=((p>>5)&63)-((q>>5)&63),b=(p&31)-(q&31);
        int score=3*r*r+g*g+2*b*b;
        if(score<best){best=score;index=i;}
    }
    return index;
}
static uint8_t rack_glow[2][256];
static void forget_cloth(void);
void kit_tiles(void){
    forget_cloth();
    uint8_t entries[sizeof kit_icons_rgb/sizeof *kit_icons_rgb]={0};
    for(unsigned i=1;i<sizeof entries;i++)entries[i]=kit_nearest(kit_icons_rgb[i]);
    for(unsigned i=1;i<sizeof wear_index;i++)wear_index[i]=kit_nearest(kit_wear_rgb[i]);
    for(int i=1;i<256;i++)for(int j=0;j<2;j++)
        rack_glow[j][i]=kit_nearest(mix565(scene->palette[i],RGB(0xad78f5),j?15:6));
    for(Kind k=1;k<ITEMS;k++)if(kit_entry[k]){
        int tile=icon_tile(k);
        if(tile<=128||tile>FIRST_INLAY)continue;
        uint8_t *out=scene->textures[tile-1];
        const uint8_t *in=kit_icons[kit_entry[k]-1];
        for(int i=0;i<256;i++)out[i]=entries[in[i]];
    }
}
