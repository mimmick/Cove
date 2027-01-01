#pragma once
#include "../src/physics.h"
// An independent, deliberately heterogeneous teammate: no shared passing/rotation protocol.
// This is a player proxy, not a claim that a simulation measures actual human performance.
static CarInput playerProxy(const Snapshot& s,int i,int tick,int seed) {
    const CarView& c=s.cars[i];CarInput out;
    if(c.demoed)return out;
    const float side=c.team?-1.f:1.f;
    const int style=(seed+i%(s.numCars/2))%3;
    const V3 ball=s.ballPos+s.ballVel*.25f;
    V3 to=flat(ball-c.pos);
    if(style==1 && (c.pos.y-ball.y)*side>300)
        to=V3(-clampf(ball.x*.5f,-1700,1700),ball.y-side*1600,0)-flat(c.pos);
    if(style==2 && (tick/480+seed)%7==0)return out;  // intermittently hesitant
    const float ang=atan2f(dot(to,c.rot.r),dot(to,c.rot.f));
    out.steer=clampf(ang*2.5f,-1,1);
    out.throttle=len(to)<180?.15f:1.f;
    out.boost=c.boost>15 && fabsf(ang)<.24f && len(to)>950 && !c.supersonic;
    out.slide=fabsf(ang)>.9f && len(c.vel)>500;
    if(c.onGround && c.canFlip && fabsf(ang)<.32f && len(to)<450 && ball.z>130 && ball.z<330)
        {out.jump=(tick%43)<9||(tick%43>=12&&tick%43<15);out.pitch=-1;}
    if(!c.onGround){out.pitch=clampf(-c.rot.f.z*2,-1,1);out.roll=clampf(c.rot.r.z*2,-1,1);}
    return out;
}
