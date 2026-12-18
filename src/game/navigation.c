/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Pocket navigation. No service thread, floating point, full-world pass
 * or OpenGL textures. A chart advances across resident terrain at 20 Hz. */
#include "play.h"
#include "mapcolors.inc"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void free_travel_items(TravelItems *c){
    for(int i=0;i<MAX_CHARTS;i++)free(c->card[i]);
    for(int i=0;i<LIBRARY_SIZE;i++)free(c->volumes[i]);
    for(int i=0;i<SIGN_COUNT;i++)free(c->signs[i]);
    for(int i=0;i<SEALED_LIMIT;i++)free(c->sealed[i]);
    free(c->fabric.v);free(c->names);
    *c=(TravelItems){0};
}
static int east(const Game *g){return g->extra.ox+(g->player.at.x>>16);}
static int north(const Game *g){return g->extra.oz+(g->player.at.z>>16);}
static Waypoint target(const Game *g,Stack s){
    if(s.kind==RECOVERY_COMPASS)return g->trail.grave;
    if(s.kind==STONE_COMPASS){
        if(!s.style||s.style>MAX_STONES)return (Waypoint){0};
        Waypoint p=g->world->personal.link[s.style-1];
        int x=p.x-g->extra.ox,z=p.z-g->extra.oz;
        if(p.realm==g->region&&within(g->world,x,p.y,z)&&address(g->world,x,p.y,z)>=0&&
           block(g->world,x,p.y,z)!=LODESTONE)p.active=0;
        return p;
    }
    Vec spawn=g->spawn[OVERWORLD];
    return (Waypoint){g->extra.home_x+(spawn.x>>16),g->extra.home_z+(spawn.z>>16),
                      (spawn.y-EYE)>>16,OVERWORLD,1};
}
int instrument_frame(const Game *g,Stack s){
    unsigned spin=(g->ticks>>1)*5+(g->ticks>>3)*3;
    if(s.kind==SUN_CLOCK)return (g->region?spin:(g->clock+187)/375+31)&63;
    Waypoint p=target(g,s);
    int dx=p.x-east(g),dz=p.z-north(g);
    unsigned frame=spin;
    if(p.active&&p.realm==g->region&&(dx||dz)){
        int scale=abs(dx)>abs(dz)?abs(dx):abs(dz);
        /* Bring near and far deltas into a useful range before binary search
         * inside one octant. A one-block diagonal must be 45 degrees. */
        while(scale<ONE){scale*=2;dx*=2;dz*=2;}
        /* Opposite world edges can be 60M blocks apart. Scale both axes
         * together before bearing() applies its independent 512-unit caps. */
        while(scale>UNIT(512)){scale>>=1;dx/=2;dz/=2;}
        int direction=bearing(dx,dz)-g->player.yaw;
        frame=(direction+2048+64)>>7;
    }
    return (s.kind==RECOVERY_COMPASS?96:64)+(frame&31);
}
static int replace_unit(Game *g,Stack unit){
    Stack *s=selected(g);
    if(s->n==1)*s=unit;
    else{
        if(!add_stack(g->bag,BAG,unit)){last_message(g,"Free an inventory slot first");return 0;}
        take(s,1);
    }
    g->auto_save=1;play_sfx(FX_CLICK);return 1;
}
static int bind_stone(Game *g,Aim a){
    Waypoint mark={g->extra.ox+a.x,g->extra.oz+a.z,a.y,g->region,1};
    Waypoint *labels=g->world->personal.link;
    int free_index=-1;
    for(int i=0;i<MAX_STONES;i++){
        if(!memcmp(&mark,labels+i,sizeof mark)){free_index=i;break;}
        if(!labels[i].active&&free_index<0)free_index=i;
    }
    if(free_index<0){last_message(g,"No free lodestone links");return 1;}
    if(replace_unit(g,(Stack){.kind=STONE_COMPASS,.n=1,.style=free_index+1})){
        labels[free_index]=mark;last_message(g,"Compass linked to lodestone");
    }
    return 1;
}
/* The export provides alpha as well as color. Follow the height gradient
 * through translucent canopy and water to avoid black shorelines. */
static Pixel sample(const Kind *column,int stride,int h,int *prev){
    int trans=256,r=0,b=0,g=0,y0=-1;
    for(int y=h-1;y>=0;y--){
        Kind k=column[y*stride];
        if(!k)continue;
        uint32_t c=swatch[k];
        if(!c){
            if(!(item[k].flags&SOLID))continue;
            c=0xff85827bu;
        }
        int alpha=(trans*(c>>24)+127)>>8;
        r+=alpha*((c>>16)&255);g+=alpha*((c>>8)&255);b+=alpha*(c&255);
        trans-=alpha;
        if(trans<77&&y0<0)y0=y;
        if(trans<3)break;
    }
    if(y0<0){*prev=-1;return 0;}
    int d=*prev<0?0:limit((y0-*prev)*8,-32,32);*prev=y0;
    r=limit((r>>8)+d,0,255);g=limit((g>>8)+d,0,255);b=limit((b>>8)+d,0,255);
    Pixel p=((r>>3)<<11)|((g>>2)<<5)|(b>>3);
    return p?p:1;
}
/* A cartographer's broad survey. Sample the generator at cell boundaries
 * once when a map changes hands. No columns enter the streaming cache, and
 * no RNG or game ticks advance here. Local exploration overwrites this wash
 * with real surface colors. +Z is up on the chart. */
static Pixel ink_rgb(unsigned color){
    return ((color>>8)&0xf800)|((color>>5)&0x7e0)|((color>>3)&31);
}
void chart_outline(Chart *p,unsigned seed){
    if(!chart_village(p))return;
    enum { STRIDE=4, POINTS=128/STRIDE+1 };
    int grid[2][POINTS],ahead[128]={0};
    int step=1<<chart_scale(p);
    int x0=p->corner.x+64-64*step,z0=p->corner.z+64+64*step;
    for(int row=0;row<POINTS;row++){
        int *south=grid[row&1],*north=grid[(row&1)^1];
        int south_z=z0-row*STRIDE*step;
        for(int col=0;col<POINTS;col++){
            int x=x0+col*STRIDE*step;
            south[col]=climate_height(seed,x,south_z,1)-SURFACE_SEA;
        }
        if(!row)continue;
        for(int j=0;j<STRIDE;j++){
            int v=(row-1)*STRIDE+j,prev=0;
            for(int i=0;i<128;i++){
                int col=i/STRIDE,r=2*(i%STRIDE)+1,t=2*j+1;
                int a=north[col]*(8-r)+north[col+1]*r,b=south[col]*(8-r)+south[col+1]*r;
                int height=((8-t)*a+t*b)*1024;
                int h=height>>16;
                /* Resolve the destination at the actual chart scale. In
                 * particular a 4-cell contour must not drown a small island
                 * village. The central cells use the same sample as stripe. */
                if(i>=59&&i<=68&&v>=59&&v<=68)
                    h=climate_height(seed,x0+i*step+step/2,z0-(v+1)*step+step/2,1)-SURFACE_SEA;
                int n=v?ahead[i]:h,w=i?prev:h;
                prev=ahead[i]=h;
                int x=x0+i*step,z=z0-(v+1)*step;
                if(x< -WORLD_EDGE||x>=WORLD_EDGE||z< -WORLD_EDGE||z>=WORLD_EDGE)continue;
                /* Reserve untouched parchment for the lowlands. */
                unsigned shade=0;
                if((n<0)!=(h<0)||(w<0)!=(h<0))shade=0x856b49;
                else if(h<0)shade=((i+2*v)&7)==0?0xa69c80:h< -12?0xb3a889:0xc8b99a;
                else if(h>=7){
                    int rise=h+h-w-n;
                    if((w/12!=h/12||n/12!=h/12)&&h>=12)shade=0xb39770;
                    else if(rise<=-3)shade=0xc29e78;
                    else if(rise>=3)shade=0xf0dbb9;
                    else shade=h>=24?0xdbc09b:0xe3c6a0;
                }
                if(shade)p->ink[v][i]=ink_rgb(shade);
            }
        }
    }
}
static void stripe(Game *g,Chart *page,unsigned first,int count){
    Level *w=g->world;
    unsigned scale=chart_scale(page);
    int step=1<<scale,offset=64-64*step+step/2;
    int z0=page->corner.z+offset-g->extra.oz,x0=page->corner.x+offset-g->extra.ox;
    if(z0>=w->l||z0+127*step<0)return;
    int start=z0<0?(step-1-z0)>>scale:0;
    /* Generated terrain stops at y=127, leaving build space above the
     * bedrock roof. A player up there can chart those builds normally. */
    int stride=w->land?256:w->layer;
    int roof=w->land&&g->region==NETHER&&g->player.at.y<UNIT(128)+EYE;
    int top=roof&&w->h>128?128:w->h;
    for(int j=0;j<count;j++){
        unsigned u=(first+j)&127;
        int x=x0+(int)u*step;if((unsigned)x>=(unsigned)w->w)continue;
        int prev=-1;unsigned dirty=0;
        for(int v=start,z=z0+start*step;v<128&&z<w->l;v++,z+=step){
            int p=address(w,x,0,z);
            if(p<0){prev=-1;continue;}
            const Kind *stack=w->blocks+p;
            int h=top;
            /* Map the first cavern below the Nether roof. A one-cell
             * fissure is too small to enter. Keep falls and lakes visible
             * and use the bedrock swatch for a solid wall. */
            if(roof)for(int y=h-1,gap=0;y>0;y--){
                Kind k=stack[y*stride];
                gap=(!k||magma(k))?gap+1:0;
                if(gap==2){h=y+2;break;}
            }
            Pixel c=sample(stack,stride,h,&prev);
            Pixel *dst=&page->ink[127-v][u]; /* +Z is north */
            if(c!=*dst){*dst=c;dirty|=1u<<((127-v)>>4);}
        }
        if(dirty){wall_ink_changed(page,u,dirty);g->auto_save=1;}
    }
}
static void erase_pin(Game *g,Chart *p,unsigned i){
    if(i+1<CHART_PINS)memmove(p->pins+i,p->pins+i+1,(CHART_PINS-i-1)*sizeof(MapPin));
    p->pins[CHART_PINS-1]=(MapPin){0};wall_ink_changed(p,-1,0);
    g->auto_save=1;
}
static int find_pin(const Chart *p,int dx,int y,int dz){
    for(int i=0;i<CHART_PINS;i++){
        const MapPin *m=p->pins+i;
        if(!m->dye||(m->x==dx&&m->y==y&&m->z==dz))return i;
    }
    return CHART_PINS;
}
void chart_erase_banner(Game *g,int x,int y,int z){
    for(int j=0;j<MAX_CHARTS;j++){
        Chart *p=g->world->personal.card[j];
        if(!p||p->corner.realm!=g->region||chart_locked(p))continue;
        int index=find_pin(p,g->extra.ox+x-p->corner.x-64,y,g->extra.oz+z-p->corner.z-64);
        if(index<CHART_PINS&&p->pins[index].dye)erase_pin(g,p,index);
    }
}
static int banner_dye(Level *w,int x,int y,int z){
    if(!flag_node(block(w,x,y,z)))return 0;
    int i=store_at(w,address(w,x,y,z),0);
    Kind k=i>=0?w->stores[i].cells[0].kind:0;
    return banner(k)?k-BANNER+1:0;
}
int chart_banner(Game *g,Aim a,Stack sheet){
    Chart *p=chart_for(g,sheet);
    if(!p){last_message(g,"Map unavailable");return 1;}
    if(chart_locked(p)){last_message(g,"Map locked");return 1;}
    int dx=g->extra.ox+a.x-p->corner.x-64,dz=g->extra.oz+a.z-p->corner.z-64;
    int radius=64<<chart_scale(p);
    if(p->corner.realm!=g->region||dx < -radius||dx>=radius||dz < -radius||dz>=radius){
        last_message(g,"Banner outside this map");return 1;
    }
    int dye=banner_dye(g->world,a.x,a.y,a.z);
    if(!dye)return 0;
    int index=find_pin(p,dx,a.y,dz);
    if(index==CHART_PINS){last_message(g,"Map already has 32 markers");return 1;}
    if(p->pins[index].dye==dye){
        erase_pin(g,p,index);last_message(g,"Marker removed");
    }else{
        p->pins[index]=(MapPin){dx,dz,a.y,dye,0};wall_ink_changed(p,-1,0);
        g->auto_save=1;last_message(g,"Banner marked on map");
    }
    play_sfx(FX_CLICK);g->swing=6;return 1;
}
/* Throttle verification to one marker per carried chart per tick. A
 * missing chunk means unknown, not a broken banner. This catches changes
 * such as an explosion without loading distant terrain to check markers. */
static void verify_pin(Game *g,Chart *p,unsigned index){
    MapPin m=p->pins[index];
    if(!m.dye)return;
    int x=p->corner.x+64+m.x-g->extra.ox,z=p->corner.z+64+m.z-g->extra.oz;
    Level *w=g->world;
    if(!within(w,x,m.y,z)||address(w,x,m.y,z)<0)return;
    if(banner_dye(w,x,m.y,z)!=m.dye)erase_pin(g,p,index);
}
static Chart *carried_chart(Game *g,Stack s){
    Chart *map=chart_for(g,s);
    return map&&!chart_locked(map)&&map->corner.realm==g->region?map:NULL;
}
void update_chart(Game *g){
    /* Bound survey work to four columns per tick. Two copies of the
     * same chart share their ink and do not need a second pass. */
    Chart *a=carried_chart(g,*selected(g)),*b=carried_chart(g,g->extra.pack.offhand);
    if(a==b)b=NULL;
    if(!a&&!b)return;
    unsigned width=a&&b?2:4;
    unsigned check=(g->map_line/width)&(CHART_PINS-1);
    if(a)verify_pin(g,a,check);
    if(b)verify_pin(g,b,check);
    if(a)stripe(g,a,g->map_line,width);
    if(b)stripe(g,b,g->map_line,width);
    g->map_line=(g->map_line+width)&127;
}
static int draw_map(Game *g){
    TravelItems *atlas=&g->world->personal;
    int x=east(g),z=north(g);
    int slot=-1;
    for(int i=0;i<MAX_CHARTS;i++){
        Chart *map=atlas->card[i];
        if(!map){if(slot<0)slot=i;continue;}
        if(!map->corner.y&&map->corner.realm==g->region&&abs(map->corner.x+64-x)<=16&&
           abs(map->corner.z+64-z)<=16){slot=i;break;}
    }
    if(slot<0){last_message(g,"Map book full");return 1;}
    Chart *page=atlas->card[slot];
    if(!page){
        page=calloc(1,sizeof *page);
        if(!page){last_message(g,"No room for a new map");return 1;}
        int left=x-64,lower=z-64;
        if(!g->world->land){
            int w=g->world->w,l=g->world->l;
            left=w<=128?(w-128)/2:limit(left,0,w-128);
            lower=l<=128?(l-128)/2:limit(lower,0,l-128);
        }
        page->corner=(Waypoint){left,lower,0,g->region,1};
    }
    if(!replace_unit(g,(Stack){.kind=FILLED_MAP,.n=1,.style=slot+1})){
        if(page!=atlas->card[slot])free(page);
        return 1;
    }
    atlas->card[slot]=page;
    stripe(g,page,60,8);g->map_line=68;
    last_message(g,"Map created");return 1;
}
int navigation_use(Game *g,Aim a){
    Stack s=*selected(g);char text[78];
    if(s.kind==EMPTY_MAP)return draw_map(g);
    if(s.kind==FILLED_MAP){
        Chart *sheet=chart_for(g,s);
        if(!sheet){last_message(g,"Map unavailable");return 1;}
        if(chart_village(sheet)&&!g->region){
            int dx=sheet->corner.x+64-east(g),dz=sheet->corner.z+64-north(g);
            if(abs(dx)<=16&&abs(dz)<=16)snprintf(text,sizeof text,"Village reached");
            else if(!dx)snprintf(text,sizeof text,"Village   %d %s",abs(dz),dz<0?"south":"north");
            else if(!dz)snprintf(text,sizeof text,"Village   %d %s",abs(dx),dx<0?"west":"east");
            else snprintf(text,sizeof text,"Village   %d %s   %d %s",abs(dx),dx<0?"west":"east",abs(dz),dz<0?"south":"north");
        }else snprintf(text,sizeof text,"Map #%u   1:%u%s   X %d   Z %d",s.style,
            1u<<chart_scale(sheet),chart_locked(sheet)?"  Locked":"",east(g),north(g));
    }else if(s.kind==SUN_CLOCK){
        int minute=g->clock*60/1000;
        if(g->region)snprintf(text,sizeof text,"The dial spins here");
        else snprintf(text,sizeof text,"%02d:%02d   %s",minute/60,minute%60,g->night?"Night":"Day");
    }else if(compass(s.kind)){
        if(s.kind!=RECOVERY_COMPASS&&a.valid&&a.kind==LODESTONE)return bind_stone(g,a);
        Waypoint p=target(g,s);
        const char *name=s.kind==STONE_COMPASS?"Lodestone":s.kind==RECOVERY_COMPASS?"Last death":"Home";
        static const char *const realm[]={"Overworld","Nether","End"};
        if(!p.active)snprintf(text,sizeof text,"%s",s.kind==RECOVERY_COMPASS?"No previous death":"Lodestone missing");
        else if(g->region!=p.realm)snprintf(text,sizeof text,"%s   %s",name,realm[p.realm]);
        else snprintf(text,sizeof text,"%s   X %d   Y %d   Z %d",name,p.x,p.y+vertical_base(g->world),p.z);
    }else return 0;
    last_message(g,text);return 1;
}
