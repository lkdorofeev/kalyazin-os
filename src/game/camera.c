/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Keep reach, collision and action origins at the player's real eye.
 * The extra viewpoints only borrow the render transform for one frame. */
#include "hud.h"

static int clear_camera(const Level *w,Vec p){
    for(int j=0;j<8;j++){
        int x=(p.x+((j&1)?8192:-8192))>>16;
        int y=(p.y+((j&2)?8192:-8192))>>16;
        int z=(p.z+((j&4)?8192:-8192))>>16;
        if(!within(w,x,y,z)||solid(block(w,x,y,z)))return 0;
    }
    return 1;
}
int render_play(Game *g){
    g->view_active=0;
    if(!g->perspective){draw_actors(g);return session_render(g);}
    if(g->world->land&&frontier_step(g,0))return -1;
    Player original=g->player;
    int front=g->perspective==2;
    int yaw=(original.yaw+(front?2048:0))&4095;
    int pitch=front?-original.pitch:original.pitch;
    Fx cp=cosq(pitch);
    Vec f={times(sinq(yaw),cp),sinq(pitch),times(cosq(yaw),cp)};
    /* Check the same offset and crouch height the renderer will use.
     * Keep the player model on the same fractional stride as the camera. */
    Vec anchor=visual_position(g),camera=original.at;
    Vec offset={g->eye_dx,g->eye_dy-g->eye_drop,g->eye_dz};
    int i=1;
    for(;i<=32;i++){
        Vec p={original.at.x-((i*f.x)>>3),original.at.y-((i*f.y)>>3),original.at.z-((i*f.z)>>3)};
        if(!clear_camera(g->world,(Vec){p.x+offset.x,p.y+offset.y,p.z+offset.z}))break;
        camera=p;
    }
    /* Inside a tight tunnel avoid projecting the inside of the head. */
    if(i<=6){draw_actors(g);return session_render(g);}
    g->avatar_eye=anchor;g->avatar_yaw=original.yaw;g->avatar_pitch=original.pitch;
    g->view_active=g->perspective;
    g->player.at=camera;g->player.yaw=yaw;g->player.pitch=pitch;
    /* Third person can put the lens and the lungs on opposite sides
     * of the waterline. Only the draw calls borrow the camera medium. */
    int lungs=g->underwater;
    Vec lens=eye_at(g);
    Kind k=block(g->world,lens.x>>16,lens.y>>16,lens.z>>16);
    g->underwater=magma(k)?2:water(k)||wet_plant(k);
    draw_actors(g);
    int result=session_render(g);
    g->player=original;g->underwater=lungs;
    if(!result)g->aim=ray(g);
    return result;
}
