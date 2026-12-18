/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The actual hook position is independent of UI scale and frame rate.
 * The landing point follows the current world window. Fit the same
 * free-fall curve through the endpoints after water-surface snapping. */
static Vec float_position(Game *g){
    Vec at=g->cast_at;
    Fx t=g->cast_age+g->subtick,left=g->cast_time-t;
    if(left>0){
        at=plus(at,scale(g->cast_back,ratio(left,g->cast_time)));
        at.y+=times(CAST_FALL,times(t,left));
    }else{
        int phase=(g->ticks*83u+(g->subtick>>10))&4095;
        at.y+=g->hook?-7700+(sinq(phase*6)>>6):1000+(sinq(phase)>>5);
    }
    return at;
}
/* Reconstruct the exact tip of the held icon in view coordinates.
 * Keep the launch clear of the near plane on the first two ticks. */
static Vec cast_anchor(Game *g){
    if(g->view_active)return rod_end;
    int x,y,angle;hand_position(g,&x,&y);hand_motion(g,&x,&y,&angle);
    /* Centre of texel (13,1) in the mirrored 17/4 by 25/4 pose. */
    Fx sn=sinq(110-angle),cs=cosq(110-angle);
    Fx u=UNIT(x+13-200)-(187*cs-325*sn)/8;
    Fx v=UNIT(120-y-23)+(187*sn+325*cs)/8;
    return (Vec){u/lens,v/lens,ONE};
}
/* Draw one pixel of line through the existing depth-tested actor queue.
 * Shape it on screen so the line never gets fatter near the camera.
 * Inverse depth varies linearly with distance along the projected chord.
 * Clip and shade these spans exactly like an ordinary textured face. */
static void cast_trace(Game *g,Vec a,Vec to){
    if((!g->hud&&!g->view_active)||a.z<ZNEAR||abs(a.x)>8*a.z||abs(a.y)>8*a.z)return;
    /* In the front camera the bobber often lands behind the viewer.
     * Keep the visible portion of the line up to the near/guard planes. */
    if(to.z<ZNEAR||abs(to.x)>8*to.z||abs(to.y)>8*to.z){
        Fx t=ONE;
        for(int plane=0;plane<5;plane++){
            Fx u=plane&2?a.y:a.x,v=plane&2?to.y:to.x;
            Fx f=plane==4?a.z-ZNEAR:a.z*8+(plane&1?u:-u);
            Fx b=plane==4?to.z-ZNEAR:to.z*8+(plane&1?v:-v);
            if(b<0){
                if(f<=0)return;
                Fx cut=ratio(f,f-b);
                if(t>cut)t=cut;
            }
        }
        to=plus(a,scale(minus(to,a),t));
        if(to.z<ZNEAR)to.z=ZNEAR;
    }
    Fx ai=lens*inv_pos(a.z),ax=UNIT(200)+times(a.x,ai),ay=UNIT(120)-times(a.y,ai);
    Fx bi=lens*inv_pos(to.z),bx=UNIT(200)+times(to.x,bi),by=UNIT(120)-times(to.y,bi);
    int sag=g->hook?2:g->cast_age<g->cast_time?2:limit((abs(bx-ax)+abs(by-ay))>>19,4,14);
    bank=0;light=3;extra=-1;
    Fx x=ax,y=ay,iz=ai;
    for(int k=1;k<=16;k++){
        Fx nx=ax+(Fx)(((int64_t)(bx-ax)*k)>>4),ny=ay+(Fx)(((int64_t)(by-ay)*k)>>4);
        ny+=sag*1024*k*(16-k);Fx ni=ai+(bi-ai)*k/16;
        Fx ox=abs(nx-x)>abs(ny-y)?0:HALF,oy=ox?0:HALF;
        End ribbon[4]={{{x-ox,0,0,iz},y-oy},{{x+ox,0,0,iz},y+oy},
                       {{nx+ox,0,0,ni},ny+oy},{{nx-ox,0,0,ni},ny-oy}};
        polygon(ribbon,4,177,0);
        x=nx;y=ny;iz=ni;
    }
}
/* Short sprays on entry and at the strike, then a V of pale flecks as
 * the fish approaches. Animation consumes no world random numbers. */
static void float_wake(Game *g){
    Fx age=g->cast_age+g->subtick-g->cast_time;
    if(age<0)return;
    if(g->hook)age=UNIT(27-g->hook)+g->subtick;
    int spray=age<UNIT(8),wake=!g->hook&&g->hook_cd<=22;
    if(!spray&&!wake)return;
    Vec p=g->cast_at;
    if(!begin(p,0,1))return;
    bank=178-NOSE;
    int r=limit((origin.z>>16)/5+1,1,4);
    if(spray){
        Fx a=age>>3;
        int rad=4+times(17,a),height=2+times(35,times(a,ONE-a));
        for(int i=0;i<8;i++){
            int angle=i*512+300;
            box(times(rad,sinq(angle)),height+((i&1)?1:-2),times(rad,cosq(angle)),r,r+1,r,NOSE,0);
        }
    }else{
        Fx a=UNIT(g->hook_cd)-g->subtick;
        int phase=(g->cast_at.x>>6)^(g->cast_at.z>>7);
        Fx dx=sinq(phase),dz=cosq(phase);
        for(int i=0;i<6;i++){
            int d=times(3,a)+5+3*(i>>1);
            int w=((i&1)?1:-1)*(3+(i>>1)*2);
            int x=times(dx,d)+times(dz,w),z=times(dz,d)-times(dx,w);
            if(!water(block(g->world,(p.x+2048*x)>>16,(p.y>>16)-1,(p.z+2048*z)>>16)))continue;
            box(x,2+(sinq(g->ticks*345u+i*760)>>15),z,r+1,r,r+1,NOSE,0);
        }
    }
}
static void draw_float(Game *g){
    Vec at=float_position(g),a=cast_anchor(g);
    float_wake(g);
    if(!begin(at,0,1)||origin.z<ZNEAR){
        /* begin always computes origin even for a culled actor. */
        if(g->view_active&&base_kind(selected(g)->kind)==ROD&&origin.z<=UNIT(g->range+2))
            cast_trace(g,a,origin);
        return;
    }
    {
        Fx time=g->cast_age+g->subtick,duration=limit(g->cast_time,0,UNIT(2));
        if(time<duration&&a.z>=ZNEAR){
            Fx f=ratio(duration-time,duration);
            Vec start=camera(minus(plus(g->cast_at,g->cast_back),eye_at(g)));
            origin=plus(origin,scale(minus(a,start),times(f,f)));
        }
        if(origin.z<ZNEAR)return;
        /* Keep the red body readable in the 400-wide view. Scale the
         * rig about its world position with the same depth test. */
        Fx k=limit(ONE,origin.z*23/lens,origin.z*74/lens);
        ex=scale(ex,k);ey=scale(ey,k);ez=scale(ez,k);
        if(base_kind(selected(g)->kind)==ROD)cast_trace(g,a,local(0,4,0));
        light=6;
        bank=239-NOSE;box(0,0,0,5,5,5,NOSE,0);
        bank=175-NOSE;box(0,3,0,3,4,3,NOSE,0);
    }
}
