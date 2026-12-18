/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Display slots use the same sparse, checksummed Store records as chests.
 * Coordinates stay in the physical column namespace across an LRU shift. */
#include "play.h"
#include <stdlib.h>
void find_displays(Level *w){
    if(w->displays.valid&&w->displays.stamp==w->stamp)return;
    w->displays.valid=1;w->displays.stamp=w->stamp;w->displays.n=0;
    for(int i=0;i<MAX_STORES;i++){
        int p=w->stores[i].pos-1;
        if((unsigned)p<(unsigned)w->count&&(w->blocks[p]==ARMOR_STAND||w->blocks[p]==BEACON||lectern(w->blocks[p])||mounted(w->blocks[p])))
            w->displays.index[w->displays.n++]=i;
    }
}
int set_rack(Game *g,int x,int y,int z){
    Level *w=g->world;
    if(!within(w,x,y+1,z)||!solid(block(w,x,y-1,z))||block(w,x,y+1,z)||
       !(item[block(w,x,y,z)].flags&BUILD_OVER))return 0;
    int i=address(w,x,y,z);if(i<0)return 0;
    int slot=store_at(w,i,1);
    if(slot<0){last_message(g,"Too many containers nearby");return 0;}
    if(!place(w,x,y,z,ARMOR_STAND)){w->stores[slot]=(Store){0};return 0;}
    w->stores[slot].heat=((g->player.yaw+512)>>10)&3;
    if(!g->creative)take(selected(g),1);
    g->auto_save=1;g->swing=6;play_sfx(FX_WOOD);return 1;
}
int use_rack(Game *g,Aim a,int sneak){
    if(!a.valid||a.kind!=ARMOR_STAND)return 0;
    Level *w=g->world;int p=address(w,a.x,a.y,a.z);
    int n=store_at(w,p,1);if(n<0)return 0;
    Store *s=w->stores+n;Stack *held=selected(g);
    int i=item[held->kind].slot-1;
    if(base_kind(held->kind)==DRIVER){
        s->heat=(s->heat+(sneak?3:1))&3;
        wear_tool(g);
    }else if(i>=0){
        if(!equip_single(s->cells+i,held)){last_message(g,"Empty the armor slot first");return 1;}
    }else{
        if(sneak&&held->kind)return 0;
        int height=eye_at(g).y+times(a.distance,sinq(g->player.pitch))-UNIT(a.y);
        i=height>23*4096?0:height>12*4096?1:height>7*4096?2:3;
        if(!held->kind&&!sneak&&s->cells[i].kind){*held=s->cells[i];s->cells[i]=(Stack){0};}
        else{g->active_store=n;go_menu(g,CONTAINER);return 1;}
    }
    mark_column(w,p);g->auto_save=1;g->swing=6;play_sfx(FX_CLICK);return 1;
}
static int cut_range(Fx start,Fx vel,Fx lo,Fx hi,Fx *enter,Fx *leave,int *axis,int d){
    if(abs(vel)<64)return start>=lo&&start<=hi;
    Fx a=ratio((vel>0?lo:hi)-start,vel),b=ratio((vel>0?hi:lo)-start,vel);
    if(a>*enter){*enter=a;*axis=d;}
    if(b<*leave)*leave=b;
    return *enter<*leave;
}
Aim display_aim(const Game *g,Aim a){
    Level *w=g->world;find_displays(w);if(!w->displays.n)return a;
    Vec o=eye_at(g);Fx cp=cosq(g->player.pitch);
    Vec d={times(sinq(g->player.yaw),cp),sinq(g->player.pitch),times(cosq(g->player.yaw),cp)};
    for(unsigned j=0;j<w->displays.n;j++){
        Store *s=w->stores+w->displays.index[j];int x,y,z;
        if(!located(w,s->pos-1,&x,&y,&z))continue;
        Kind k=w->blocks[s->pos-1];
        if(k!=ARMOR_STAND&&!flag_node(k))continue;
        Vec p={o.x-UNIT(x),o.y-UNIT(y),o.z-UNIT(z)};
        if(abs(p.x)>UNIT(7)||abs(p.y)>UNIT(8)||abs(p.z)>UNIT(7))continue;
        if(flag_node(k)){
            /* The fabric extends into the neighboring voxel, which stays
             * free of a phantom block. Test both ends in pole coordinates. */
            int turn=heading(w,s->pos-1),hanging=k==HANGING_FLAG;
            Fx mid=hanging?HALF-6144:-4096;
            Fx x0=HALF+(turn==1?mid:turn==3?-mid:0),z0=HALF+(turn==0?mid:turn==2?-mid:0);
            Fx u=turn&1?4096:20480,v=turn&1?20480:4096;
            Fx near=0,far=a.valid?a.distance:UNIT(6);int axis=-1;
            if(!cut_range(p.x,d.x,x0-u,x0+u,&near,&far,&axis,0)||
               !cut_range(p.z,d.z,z0-v,z0+v,&near,&far,&axis,2)||
               !cut_range(p.y,d.y,hanging?-20480:HALF,hanging?ONE:118784,&near,&far,&axis,1)||axis<0)continue;
            a=(Aim){x,y,z,x+(axis==0?(d.x>0?-1:1):0),y+(axis==1?(d.y>0?-1:1):0),
                         z+(axis==2?(d.z>0?-1:1):0),1,k,near};
            continue;
        }
        for(int base=0;base<=1;base++){
            int t=s->heat&1;
            Fx u=base?HALF:(t?2:6)*4096,v=base?HALF:(t?6:2)*4096;
            Fx near=0,far=a.valid?a.distance:UNIT(6);int axis=-1;
            if(!cut_range(p.x,d.x,HALF-u,HALF+u,&near,&far,&axis,0)||
               !cut_range(p.z,d.z,HALF-v,HALF+v,&near,&far,&axis,2)||
               !cut_range(p.y,d.y,0,base?4096:30*4096,&near,&far,&axis,1)||axis<0)continue;
            a=(Aim){x,y,z,x+(axis==0?(d.x>0?-1:1):0),y+(axis==1?(d.y>0?-1:1):0),
                         z+(axis==2?(d.z>0?-1:1):0),1,ARMOR_STAND,near};
        }
    }
    return a;
}
