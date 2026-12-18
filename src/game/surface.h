/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Pure controller compositing. Request final depth only for rows touched
 * by a decal. Reproject the pixel through the actual surface plane and
 * require agreement with visible depth, even in a retained frame. This
 * keeps shadows off cliff walls and mining cracks behind foreground mobs. */
#include "play.h"
#include "actor_math.h"
#include "surface.inc"
typedef struct {
    Rect clip;
    Fx d[3],inverse,radius,normal;
    int axis,stage,strength;
    unsigned mask;
} SurfaceHit;
static SurfaceHit marks[MAX_MOBS+12];
static int mark_count;
#ifdef SHADOW_CLIP
/* For a horizontal receiver the scale is constant on a scanline. Each
 * world coordinate is monotone in screen X. Use the same rounded multiply
 * as darken(), including the half-open edge, to clip without division. */
static int shadow_axis(Fx ray,Fx delta,Fx scale,Fx center,Fx radius,int *l,int *r){
    int reverse=delta<0;
    int left=*l,right=*r;
    if(reverse){
        ray+=399*delta;delta=-delta;
        left=400-*r;right=400-*l;
    }
    Fx low=center-radius,high=center+radius;
    if(times(ray+delta*left,scale)>=high||times(ray+delta*(right-1),scale)<low)return 0;
    int first=left;
    for(int side=0;side<2;side++){
        int end=right;
        Fx edge=side?high:low;
        while(left<end){
            int mid=(left+end)>>1;
            if(times(ray+delta*mid,scale)<edge)left=mid+1;
            else end=mid;
        }
        if(!side)first=left;
    }
    if(first==left)return 0;
    *l=reverse?400-left:first;
    *r=reverse?400-first:left;
    return 1;
}
/* Crossing ZNEAR used to request 240 full depth rows even for a shadow
 * completely below the screen. Bound just the possible shadow pixels
 * before the renderer commits any rows. The final depth test is unchanged. */
static int shadow_clip(const Fx *d,Fx radius,Fx inverse,int *l,int *r,int *t,int *b){
    Fx sy=scene->sine_yaw,cy=scene->cosine_yaw;
    Fx sp=scene->sine_pitch,cp=scene->cosine_pitch;
    *l=400;*r=0;*t=240;*b=0;
    for(int y=0;y<240;y++){
        Fx dy=UNIT(120-y)-HALF;
        Fx vertical=sp*scene->focal+times(cp,dy);
        int64_t sweep=((int64_t)vertical*inverse)>>16;
        if(sweep<=0||sweep>UNIT(1024))continue;
        int left=0,right=400;
        Fx scale=inv_pos((Fx)sweep);
        /* With focal <= 214 each ray is below 535 in magnitude. Never
         * assume monotonicity if a near-horizon product could wrap Q16. */
        if((unsigned)scale<=UNIT(60)&&scene->focal<=FOCAL){
            Fx row=cp*scene->focal-times(dy,sp);
            Fx x=times(sy,row)-200*cy+cy/2,z=times(cy,row)+200*sy-sy/2;
            if(!shadow_axis(x,cy,scale,d[0],radius,&left,&right)||
               !shadow_axis(z,-sy,scale,d[2],radius,&left,&right))continue;
        }
        if(left<*l)*l=left;
        if(right>*r)*r=right;
        if(y<*t)*t=y;
        *b=y+1;
    }
    return *b!=0;
}
#endif
static void mark_plane(int axis,Fx x,Fx y,Fx z,Fx radius,int stage,int strength){
    if(mark_count>=(int)(sizeof marks/sizeof *marks))return;
    Fx d[3]={x-scene->pos.x,y-scene->pos.y,z-scene->pos.z};
    Fx sy=scene->sine_yaw,cy=scene->cosine_yaw;
    Fx sp=scene->sine_pitch,cp=scene->cosine_pitch;
    if(abs(d[axis])<256)return;
    int l=400,r=0,t=240,b=0,near=0;
    /* Project the four extremal points. Limit an eye-plane crossing to
     * the viewport. The per-ray containment test still clips exactly. */
    for(int i=0;i<4;i++){
        Fx a[3]={d[0],d[1],d[2]};
        a[(axis+1)%3]+=i&1?radius:-radius;
        a[(axis+2)%3]+=i&2?radius:-radius;
        Fx f=times(sy,a[0])+times(cy,a[2]);
        Fx w=times(cp,f)+times(sp,a[1]);
        if(w<ZNEAR){near++;continue;}
        Fx u=times(cy,a[0])-times(sy,a[2]),v=times(cp,a[1])-times(sp,f);
        Fx k=scene->focal*inv_pos(w);
        int px=200+(times(u,k)>>16),py=120-(times(v,k)>>16);
        if(px<l)l=px;
        if(px>r)r=px;
        if(py<t)t=py;
        if(py>b)b=py;
    }
    if(near==4)return;
    if(near){
        l=0;r=400;t=0;b=240;
#ifdef SHADOW_CLIP
        if(axis==1&&stage<0&&d[1]<0&&!shadow_clip(d,radius,-inv_pos(-d[1]),&l,&r,&t,&b))return;
#endif
    }
    l=limit(l-2,0,400);r=limit(r+3,0,400);t=limit(t-2,0,240);b=limit(b+3,0,240);
    if(l>=r||t>=b)return;
    unsigned mask=cover16(l,r);
    Fx inv=inv_pos(abs(d[axis]));
    marks[mark_count++]=(SurfaceHit){{l,t,r-l,b-t},{d[0],d[1],d[2]},
        d[axis]<0?-inv:inv,radius,inv_pos(radius),axis,stage,strength,mask};
    for(int row=t;row<b;row++){
        scene->glaze[row]|=2;
        scene->actor_mask[row]|=mask;
    }
}
static void shade_contact(const Game *g,Vec p,Fx width,int strength){
    Vec eye=scene->pos;
    if(eye.y<p.y-ONE||abs(p.x-eye.x)>UNIT(9)||abs(p.z-eye.z)>UNIT(9))return;
    int x=p.x>>16,z=p.z>>16,y=(p.y+4096)>>16;
    if(!within(g->world,x,y,z))return;
    /* The grid ray also tests the actual depth of a shallow snow layer.
     * If the actor is over an opening, fade only the nearest support. */
    for(int j=0;j<=2&&y>=0;j++,y--){
        Kind k=block(g->world,x,y,z);
        if(water(k)||magma(k))return;
        if(k!=SNOW_DUST&&!solid(k))continue;
        int top=16;
        if(k==SNOW_DUST)top=2;
        else if(item[k].count==1)top=boxes[item[k].box].hi[1];
        else if(item[k].count)continue;
        Fx ground=UNIT(y)+top*4096;
        if(ground>p.y+10000)continue;
        Fx gap=limit(p.y-ground,0,2*ONE);
        int power=strength-(gap>>13);
        if(power>0&&ground<eye.y-1024){
            Fx radius=limit(width+width/3+4096+(gap>>3),12288,ONE);
            mark_plane(1,p.x,ground,p.z,radius,-1,power);
        }
        return;
    }
}
static void projecting(const Game *g){
    mark_count=0;
    if(g->menu!=PLAY)return;
    if(g->attack&&!g->creative&&g->dig_index>=0&&g->dig_goal>1&&g->dig_time>0){
        int x,y,z;
        if(located(g->world,g->dig_index,&x,&y,&z)){
            Kind k=block(g->world,x,y,z);
            if(k&&solid(k)&&!item[k].count&&!shaped(k)){
                int stage=limit((int)((int64_t)g->dig_time*10/g->dig_goal),0,9);
                Fx center[3]={UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF};
                Fx eye[3]={scene->pos.x,scene->pos.y,scene->pos.z};
                for(int axis=0;axis<3;axis++){
                    Fx plane[3]={center[0],center[1],center[2]};
                    Fx dst=eye[axis]-center[axis];
                    if(abs(dst)<=HALF||abs(dst)>UNIT(8))continue;
                    plane[axis]+=dst>0?HALF:-HALF;
                    mark_plane(axis,plane[0],plane[1],plane[2],HALF,stage,0);
                }
            }
        }
    }
    if(g->view_active&&!benefit(g,EF_INVISIBILITY)){
        Vec feet=g->avatar_eye;feet.y-=EYE;
        shade_contact(g,feet,RADIUS,11);
    }
    for(int i=0;i<MAX_MOBS;i++){
        const Mob *m=&g->mobs[i];
        if(m->type&&!mob_status(g,i,EF_INVISIBILITY)){
            Fx width=mob_width(m->type);
            shade_contact(g,m->at,g->animal[i].growing?width*3/5:width,11);
        }
    }
    for(unsigned i=0;i<sizeof g->fallen/sizeof *g->fallen;i++){
        const Fallen *f=g->fallen+i;
        if(f->body.type&&f->age<15){
            Fx radius=mob_width(f->body.type);
            if(f->coat.growing)radius=times(radius,36045);
            shade_contact(g,fall_center(f,g->subtick),radius,10-f->age/2);
        }
    }
}
/* Intersect at the center of each covered pixel. All rays on a horizontal
 * scanline share one reciprocal on a horizontal receiver. */
static void darken(const SurfaceHit *a){
    int axis=a->axis;
    Fx sy=scene->sine_yaw,cy=scene->cosine_yaw;
    Fx sp=scene->sine_pitch,cp=scene->cosine_pitch;
    Rect c=a->clip;
    int x0=c.x,x1=x0+c.w;
    for(int y=c.y;y<c.y+c.h;y++){
        Fx dy=UNIT(120-y)-HALF,row=cp*scene->focal-times(dy,sp);
        Fx ray[3]={times(sy,row)+cy*(x0-200)+cy/2,sp*scene->focal+times(cp,dy),
                   times(cy,row)-sy*(x0-200)-sy/2};
        /* A plane can pass almost through the camera. Keep the scanline
         * accumulator wide until the near-clip test bounds its value. */
        int64_t sweep=((int64_t)ray[axis]*a->inverse)>>16;
        Fx step=axis==1?0:times(axis==0?cy:-sy,a->inverse);
        if(!step&&(sweep<=0||sweep>UNIT(1024)))continue;
        Fx scale=step?0:inv_pos((Fx)sweep);
        unsigned epoch=scene->epochs[y];
        Pixel *dst=scene->surface+400*y;
        const uint32_t *depth=scene->through[y];
        narrow_needed(y,a->mask);
        for(int x=x0;x<x1;x++,ray[0]+=cy,ray[2]-=sy,sweep+=step){
            if(sweep<=0||sweep>UNIT(1024))continue;
            Fx inv=(Fx)sweep;
            int key=inv>>10;
            int actual=(int)(depth[x]>>12)-(int)epoch;
            if(actual<=0||abs(key-actual)>2+(key>>9))continue;
            Fx f=step?inv_pos(inv):scale;
            int ua=axis?0:2,va=axis==1?2:1;
            Fx u=times(ray[ua],f)-a->d[ua],v=times(ray[va],f)-a->d[va];
            if(u< -a->radius||u>=a->radius||v< -a->radius||v>=a->radius)continue;
            int alpha;
            if(a->stage>=0){
                int col=(u+HALF)>>12,row_id=(v+HALF)>>12;
                if(axis!=1)row_id=15-row_id;
                alpha=crack_alpha[a->stage][row_id*16+col];
            }else{
                int du=times(u,a->normal)>>8,dv=times(v,a->normal)>>8;
                int n=ONE-du*du-dv*dv;
                if(n<=0)continue;
                alpha=(n*a->strength+HALF)>>16;
            }
            if(alpha)dst[x]=mix565(dst[x],0,alpha);
        }
        scene->dirty[y]|=a->mask;
        scene->glaze[y]&=1;
    }
}
static void composite_marks(void){
    for(int i=0;i<mark_count;i++)darken(marks+i);
    if(mark_count)for(int y=0;y<240;y++)scene->glaze[y]&=1;
}
