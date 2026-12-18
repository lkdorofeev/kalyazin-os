/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* First-person item transforms, using the current icon in the supplied
 * Mineclonia atlas. Each pose is an extruded, angled cutout. Reuse the
 * cube cache while an item is held. Walking translates the cached rows. */
typedef struct {
    int roll,scale_x,scale_y,bank;
    uint8_t first[128],stop[128];
    Pixel color[128][128];
} ToolPose;
enum { HELD_POSE=-8 };
static void pose_cache(ToolPose *p,const Pixel *art,int roll,int sx,int sy){
    p->roll=roll;p->scale_x=sx;p->scale_y=sy;p->bank=scene->detail;
    /* Invert the two screen axes once. Scale denominators are quarter
     * pixels per texel. Negative X puts the grip in the right hand. */
    Fx cs=cosq(roll),sn=sinq(roll);
    Fx du=-4*cs/sx,dv=-4*sn/sy,ru=-4*sn/sx,rv=4*cs/sy;
    int width=limit(1+((abs(cs*sx)+abs(sn*sy))>>15),1,61);
    int height=limit(1+((abs(sn*sx)+abs(cs*sy))>>15),1,61);
    memset(p->first,128,sizeof p->first);
    memset(p->stop,0,sizeof p->stop);
    int x0=64-width,x1=64+width;
    for(int j=64-height;j<=65+height;j++)
        memset(&p->color[j][x0],0,(x1-x0+3)*sizeof(Pixel));
    for(int j=64-height;j<64+height;j++){
        Fx u=UNIT(8)+(j-64)*ru-width*du+((du+ru)>>1);
        Fx v=UNIT(8)+(j-64)*rv-width*dv+((dv+rv)>>1);
        Pixel *row=p->color[j];
        for(int x=x0;x<x1;x++,u+=du,v+=dv){
            if((unsigned)(u|v)>=UNIT(16))continue;
            Pixel c=art[((v>>12)&240)|(u>>16)];
            if(!c)continue;
            c=hand_color(c);
            Pixel edge_color=mix565(c,0,13)|1;
            row[x]=c;row[x+1]=edge_color;
            p->color[j+1][x]=p->color[j+1][x+1]=p->color[j+1][x+2]=edge_color;
            p->color[j+2][x+1]=p->color[j+2][x+2]=edge_color;
            for(int t=j;t<=j+2;t++){
                if(x<p->first[t])p->first[t]=x;
                if(x+3>p->stop[t])p->stop[t]=x+3;
            }
        }
    }
}
static void paint_pose(ToolPose *p,int x,int y,int shine,uint32_t ticks){
    x-=64;y-=64;
    int last=limit(240-y,0,128),limit_x=limit(400-x,0,128);
    for(int j=limit(-y,0,128);j<last;j++){
        int a=p->first[j],b=p->stop[j];
        if(a+x<0)a=-x;
        if(b>limit_x)b=limit_x;
        if(a>=b)continue;
        hud_invalidate(x+a,y+j,b-a,1);
        const Pixel *src=p->color[j];
        Pixel *dst=view+(y+j)*400+x+a;
        if(!shine){
            for(int i=a;i<b;i++,dst++)if(src[i])*dst=src[i];
        }else for(int i=a;i<b;i++,dst++)if(src[i]){
            *dst=kit_glow(src[i],i,j,ticks);
        }
    }
}
/* Both hands share the same eating cadence and tilt. The contact point
 * moves toward the mouth from the side that actually holds the item. */
static void bite_pose(Game *g,int *x,int *y,int *sx,int *sy,int *roll){
    int elapsed=UNIT(g->meal.ticks-g->meal.left)+g->subtick;
    int remaining=UNIT(g->meal.ticks)-elapsed;
    Fx lift=limit((elapsed<remaining?elapsed:remaining)/4,0,ONE);
    lift=times(lift,2*ONE-lift);
    Fx bounce=times(lift,sinq(elapsed>>7));
    *x=times(138,lift);
    *y=times(31,lift)-times(5,bounce);
    *sx=15+times(5,lift);*sy=17+times(4,lift);
    *roll=-234-times(g->meal.drink?429:77,lift)+times(37,bounce);
}
static int posed(Game *g,Kind k,ChargePose charge,ToolPose *p,int changed,int x,int y,int angle){
    Kind base=base_kind(k);
    int bow=base==BOW||base==CROSSBOW||base==CROSS_LOADED;
    int tool=(item[k].flags&TOOL)&&(item[k].dig||base==TRIDENT||base==MACE||base==ROD||bow);
    int eating=g->meal.left&&!g->meal.off;
    if(!tool&&!eating)return 0;
    int sx=17,sy=25,roll=110-angle;
    int cx=x+13,cy=y+23;
    if(eating){
        int dx,dy;
        bite_pose(g,&dx,&dy,&sx,&sy,&roll);
        cx=x+27-dx;cy=y+24-dy;
    }else if(bow){
        cx-=times(76,charge.pull);cy-=times(19,charge.pull);
        roll+=times(177,charge.pull);sy-=2;
    }else if(base==TRIDENT){
        cx-=times(36,charge.pull);cy-=times(42,charge.pull);
        roll-=times(196,charge.pull);
    }
    int cast=g->casting&&base==ROD;
    int key=scene->detail|(cast<<16);
    if(changed||p->roll!=roll||p->scale_x!=sx||p->scale_y!=sy||p->bank!=key){
        const Pixel *art=badge(charge.icon)->tile;
        Pixel shaft[256];
        if(cast){
            /* Only the loose line and hanging float are removed from
             * the supplied rod icon. Inventory art stays untouched. */
            memcpy(shaft,art,sizeof shaft);
            for(int v=2;v<16;v++)for(int u=10;u<16;u++)
                if(loose_hook_texel(u,v))shaft[v*16+u]=0;
            art=shaft;
        }
        pose_cache(p,art,roll,sx,sy);p->bank=key;
    }
    paint_pose(p,cx,cy,!!rune(*selected(g)),g->ticks);
    return 1;
}
