// Coordinated tactical planners backed by the trained ground and aerial mechanics.
#include "bot.h"
#include "foresight.h"
#include "strike.h"

// Habits that self-play tunes (tests/tune_bots.py): how much of each of these numbers it uses, alone and with team-mates
enum Habit { H_WIDE, H_HOME, H_WHEN, H_VALUE, H_MORE, H_LEAST, H_LED, H_FINE, H_TOUCH, H_SOON, H_BOLD, H_PATIENT, H_COVER, H_ROOM, H_CAUGHT, H_LOOSE, H_LATE,
    H_RUN, H_LOOP, H_ASIDE, H_SETUP, H_GAP, H_PACE, H_LEAD, H_MIND, H_PASS, H_SPACE, HABITS };
static constexpr float HABIT[2][HABITS] = {
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}};
#ifdef BOOSTLINE_TEST
#include <cstdlib>
#ifndef HABIT_ENV
#define HABIT_ENV "HABITS_A"
#endif
static float habit(Habit h, bool lone) {
    static float v[HABITS];
    static const bool set = [] {
        const char* e = getenv(HABIT_ENV);
        if (!e) return false;
        for (int i = 0; i < HABITS; i++) { char* end; v[i] = strtof(e, &end); e = *end ? end + 1 : end; }
        return true;
    }();
    return set ? v[h] : HABIT[!lone][h];
}
#else
static constexpr float habit(Habit h, bool lone) { return HABIT[!lone][h]; }
#endif
#include "bot_moves.h"
#include <algorithm>
#include <initializer_list>

using namespace field;

// Fraction of the original arcade help, shared by all levels and roles.
static constexpr float ASSIST_SHARE = .5f;

// How far the surface of the arena is from p, and the way it faces there. Inside it every edge is round, as in the mesh that the physics
// use: the ramps along the floor, the curve under the ceiling, and the upright corners
static float surface(V3 p, V3& n) {
    const float sx = p.x < 0 ? -1.f : 1.f, sy = p.y < 0 ? -1.f : 1.f, x = p.x * sx, y = p.y * sy;
    // The wall: the nearest of the four, or the round corner between two of them
    int w = 0;
    float wall = 1e9f;
    for (int i = 0; i < 4; i++) { const float d = WALLS[i].d - x * WALLS[i].nx - y * WALLS[i].ny; if (d < wall) { wall = d; w = i; } }
    V3 in(-WALLS[w].nx, -WALLS[w].ny, 0);
    static const struct Corner { float cx, cy, c; } CORNERS[2] = {[] (int i) {
        const Wall &a = WALLS[i], &b = WALLS[i + 1];
        const float det = a.nx * b.ny - a.ny * b.nx, da = a.d - FILLET, db = b.d - FILLET;  // FILLET away from both
        return Corner{(da * b.ny - db * a.ny) / det, (a.nx * db - b.nx * da) / det, 0};
    }(1), [] (int i) {
        const Wall &a = WALLS[i], &b = WALLS[i + 1];
        const float det = a.nx * b.ny - a.ny * b.nx, da = a.d - FILLET, db = b.d - FILLET;
        return Corner{(da * b.ny - db * a.ny) / det, (a.nx * db - b.nx * da) / det, 0};
    }(2)};
    if (wall < 400) for (int k = 0; k < 2; k++) {
        const float dx = x - CORNERS[k].cx, dy = y - CORNERS[k].cy;
        const Wall &a = WALLS[k + 1], &b = WALLS[k + 2];
        if (a.nx * dy - a.ny * dx < 0 || dx * b.ny - dy * b.nx < 0 || dx + dy < 0) continue;  // not between the two
        const float l = sqrtf(dx * dx + dy * dy);
        wall = FILLET - l;
        in = V3(-dx / fmaxf(l, 1), -dy / fmaxf(l, 1), 0);
    }
    in.x *= sx; in.y *= sy;
    const bool low = p.z < H / 2;
    const float level = low ? p.z : H - p.z;
    const float ramp = low ? (w == 0 || w == 1 ? RAMP : w == 2 ? (RAMP + RAMP_BACK) / 2 : lerpf(RAMP_POST, RAMP_BACK, clampf((x - 960) / 384, 0, 1))) : RAMP_TOP;
    const V3 up(0, 0, low ? 1.f : -1.f);
    if (wall < ramp && level < ramp) {
        const float a = ramp - wall, b = ramp - level, l = sqrtf(a * a + b * b);
        n = (in * a + up * b) * (1 / fmaxf(l, 1));
        return ramp - l;
    }
    if (wall < level) { n = in; return wall; }
    n = up;
    return level;
}
// The ball off a surface: it keeps BOUNCE of its speed, and what grips turns some of its slide into spin and back
static void bounce(V3& v, V3& spin, V3 n) {
    constexpr float BOUNCE = .6f, GRIP = .35f, R = 91.25f;
    const float in = -dot(v, n);
    if (in <= 0) return;
    const float back = in > 20 ? BOUNCE : 0, hit = in * (1 + back);
    const V3 slip = v + n * in - cross(spin, n) * R;
    const float fast = len(slip);
    v += n * hit;
    if (fast < 1) return;
    const V3 drag = slip * (-fminf(GRIP * hit, fast * (2 / 7.f)) / fast);
    v += drag;
    spin += cross(n, drag) * (-2.5f / R);
    if (const float s = len(spin); s > 6) spin = spin * (6 / s);
}
void predictBall(const Snapshot& s, BallPath& o) {
    constexpr float R = 91.25f, STEP = BallPath::DT / 2, FINE = STEP / 4;
    V3 p = s.ballPos, v = s.ballVel, spin = s.ballSpin, n;
    o.goal = -1;
    o.goalTime = 0;
    for (int i = 0; i < BallPath::N * 2; i++) {
        float gap = surface(p, n) - R;
        const bool end = fabsf(p.y) > Y - 300 && fabsf(p.x) < GOAL_X + 200 && p.z < GOAL_Z + 200;
        const bool fine = end || gap < len(v) * STEP + 2;  // small steps only where it may touch something
        const float dt = fine ? FINE : STEP;
        for (int k = 0; k < (fine ? 4 : 1); k++) {
            v.z -= 650 * dt;
            v = v * (1 - .0305f * dt);
            arcade::bumperShot(p, v, dt, s.bumpers);
            p += v * dt;
            p.z += 325 * dt * (dt - TICK_DT);  // it falls less at the start of a step than at its end
            if (!fine) continue;
            const float sy = p.y < 0 ? -1.f : 1.f, past = p.y * sy - Y;
            if (fabsf(p.x) < GOAL_X && p.z < GOAL_Z && past > -R) {  // in the mouth of a goal: the floor, and the posts and the bar
                V3 at(p.x, Y * sy, p.z);
                if (GOAL_X - fabsf(p.x) < GOAL_Z - p.z) at.x = copysignf(GOAL_X, p.x); else at.z = GOAL_Z;
                if (past > 0) at.y = p.y;  // and behind them the inside of the goal
                const V3 d = p - at;
                const float far = len(d);
                if (far < R && far > 1) { n = d * (1 / far); p += n * (R - far); bounce(v, spin, n); }
                if (p.z < R) { p.z = R; bounce(v, spin, V3(0, 0, 1)); }
                if (past > 60 && o.goal < 0) { o.goal = p.y > 0; o.goalTime = (i + (k + 1) * .25f) * STEP; }
                if (past > GOAL_Y - Y - R) { p.y = copysignf(GOAL_Y - R, p.y); v = V3(); }
                continue;
            }
            gap = surface(p, n) - R;
            if (gap < 0) { p += n * -gap; bounce(v, spin, n); }
        }
        if (i & 1) { o.p[i / 2] = p; o.v[i / 2] = v; }
    }
}

// Seconds until this car could meet the ball
static float timeToBall(const CarView& k, const BallPath& path, float maxZ) {
    const float top = k.boost > 20 ? 2200 : 1400;
    for (int i = 0; i < BallPath::N; i++) {
        if (path.p[i].z > maxZ) continue;
        V3 d = flat(path.p[i] - k.pos);
        const float length = len(d), dist = fmaxf(length - 150, 0);
        const float when = (i + 1) * BallPath::DT;
        // A car cannot go farther than its maximum ground speed even if it
        // instantly faces the ball. Skip the trigonometry for impossible samples.
        if (dist >= 40 && dist > top * when + 1.f) continue;
        const float v0 = dot(k.vel, length > 1e-6f ? d * (1 / length) : V3(1, 0, 0));
        const float turn = fabsf(atan2f(dot(d, k.rot.r), dot(d, k.rot.f))) * .22f + (k.onGround ? 0 : .29f);
        const float t = (i + 1) * BallPath::DT - turn, full = fmaxf(top - v0, 0) / 1223;
        if (dist < 40 && t > -.1f) return (i + 1) * BallPath::DT;
        if (t <= 0) continue;
        const float reach = t < full ? v0 * t + 1150 * .5f * t * t : (v0 + top) * .5f * full + top * (t - full);
        if (reach >= dist) return (i + 1) * BallPath::DT;
    }
    return BallPath::N * BallPath::DT + len(flat(path.p[BallPath::N - 1] - k.pos)) / 2000;
}
void timeCars(const Snapshot& s, BallPath& path, float level) {
    for (int i = 0; i < s.numCars; i++) path.reach[i] = s.cars[i].demoed ? 99 : timeToBall(s.cars[i], path, level > 1.5f ? 300 : 240);
}

// Where a car gets to in BallPath::SOON seconds: towards `to`, or along the bend that its wheels are turned into, which people let
// go of after a moment
static V3 drive(const CarView& k, const V3* to, float throttle) {
    constexpr float DT = .1f, BEND = .013f;  // how far each radian of the wheels bends its way, per uu
    if (!k.onGround || k.rot.u.z < .7f) {
        V3 p = k.pos + k.vel * BallPath::SOON;
        if (!k.onGround) {
            p += k.rot.f * (k.boosting ? 250.f : 0.f);
            p.z = fmaxf(p.z - 325 * BallPath::SOON * BallPath::SOON, 17);
        }
        return p;
    }
    V3 p = k.pos, f = norm(flat(k.rot.f)), slide = flat(k.vel);
    float v = dot(slide, f);
    slide = slide - f * v;
    for (float t = 0; t < BallPath::SOON - .01f; t += DT) {
        const V3 r(-f.y, f.x, 0);
        const float a = fabsf(v), tight = a < 500 ? .0069f - a * 5.8e-6f : a < 1000 ? .0056f - a * 3.25e-6f : a < 1750 ? .0036f - a * 1.4e-6f : .0018f - a * 4e-7f;
        const float bend = to ? clampf(atan2f(dot(*to - p, r), dot(*to - p, f)) * 3, -1, 1) * tight : k.steer * BEND * clampf(.8f - 2 * t, 0, 1);
        f = norm(f + r * (bend * v * DT));
        v += (k.boosting ? 991.f : 0.f) * DT;
        v += (throttle > 0 ? fmaxf(1600 - fmaxf(v, 0), 0) * throttle : throttle < -.05f ? 3500 * throttle : -525 * copysignf(1, v)) * DT;
        v = clampf(v, -1410, 2300);
        slide = slide * .7f;
        p += (f * v + slide) * DT;
    }
    p.x = clampf(p.x, -halfWidth(p.y), halfWidth(p.y));
    p.y = clampf(p.y, 100 - GOAL_Y, GOAL_Y - 100);
    return p;
}
static float travel(const CarView& c, V3 p);
void sharePlans(const Snapshot& s, BallPath& path, const Bot* bots) {
    // Half of the time lies between 1100 and 1600. Beyond that the bots play against it, until it is back in the middle
    if (s.holder < 0 && len(s.ballVel) > 20) path.tempo += (len(s.ballVel) - path.tempo) * (1 / 180.f);
    if (path.tempo > 2062) path.rush = -1; else if (path.tempo < 1438) path.rush = 1; else if (path.tempo > 1550 && path.tempo < 1900) path.rush = 0;
    for (int i = 0; i < s.numCars; i++) {
        const CarView& k = s.cars[i];
        const V3 ball=path.p[std::clamp(int(path.reach[i]/BallPath::DT)-1,0,BallPath::N-1)], to=flat(ball-k.pos);
        const float off=atan2f(dot(to,k.rot.r),dot(to,k.rot.f)), speed=dot(k.vel,k.rot.f);
        const float visible=k.demoed||fabsf(speed)<150?0:clampf(1.3f-fabsf(off)*1.6f+k.steer*copysignf(.5f,off),0,1)*clampf(speed/600,0,1);
        bool first=true;
        for(int j=0;j<s.numCars;j++)first &= j==i||s.cars[j].team!=k.team||path.reach[j]>path.reach[i]-.1f;
        const V3 on=drive(k,nullptr,k.boosting||speed>300?1:0);
        if(bots[i].human) {
            const V3 there=drive(k,&ball,1);
            path.going[i]+=(visible*(first?1:.5f)-path.going[i])*.1f;
            path.trust[i]+=(visible-path.trust[i])*.08f;
            path.soon[i]=lerp(on,there,path.going[i]);
        } else {
            const bool valid=len(bots[i].aimAt)>1 && s.holder!=i;
            const V3 aimed=valid?norm(flat(bots[i].aimAt-k.pos)):V3();
            const float agreement=valid?clampf(.5f+.5f*dot(aimed,norm(flat(k.vel))),0,1):0;
            path.trust[i]+=(agreement-path.trust[i])*.10f;
            const float announced=valid && bots[i].role==FIRST && len(flat(bots[i].aimAt-ball))<1200 ? 1.f : 0.f;
            path.going[i]+=(fmaxf(visible*(first?1:.6f),announced*path.trust[i])-path.going[i])*.14f;
            const V3 planned=drive(k,valid?&bots[i].aimAt:nullptr,bots[i].out.throttle);
            path.soon[i]=lerp(on,planned,clampf(.45f+.55f*path.trust[i],0,1));
        }
    }
    // Elect one stable goalkeeper for 3v3+; a person keeps their freedom to leave the box.
    // Prefer the actual keeper, then an already-deep bot. Hysteresis avoids changing roles on every look.
    for(int team=0;team<2;team++) {
        const float side=team?-1.f:1.f;
        int count=0;
        for(int i=0;i<s.numCars;i++)count+=s.cars[i].team==team;
        const int prior=path.anchor[team];path.anchor[team]=-1;path.anchorReady[team]=false;
        if(count<3)continue;
        float best=-1e9f;
        for(int i=0;i<s.numCars;i++){
            const CarView& k=s.cars[i];
            if(k.team!=team||k.demoed)continue;
            // Only count on a human goalkeeper who is presently staying in their box.
            if(bots[i].human && (!k.keeper||path.going[i]>.55f||k.vel.y*side>1100))continue;
            const float deep=-k.pos.y*side;
            float q=deep- .22f*fabsf(k.pos.x)+(k.keeper?2500:0)+(i==prior?700:0);
            if(bots[i].human)q-=550;
            if(k.pos.z>350&&!k.keeper)q-=1200;
            if(q>best){best=q;path.anchor[team]=int8_t(i);}
        }
        const int who=path.anchor[team];
        if(who<0)continue;
        const CarView& k=s.cars[who];
        if(!k.keeper||k.demoed||s.holder>=0)continue;
        for(int ix=0;ix<BallPath::N;ix++){
            const V3 p=path.p[ix];const float T=(ix+1)*BallPath::DT;
            if(!arcade::inBox(team,p,-75)||p.z>arcade::KEEP_Z)continue;
            if(path.goal==team && T>path.goalTime+.02f)break;
            const float eta=travel(k,p)+fmaxf(p.z-k.pos.z-150,0)/1500;
            if(eta<T-.05f){path.anchorReady[team]=true;break;}
        }
        if(path.goal!=team && arcade::inBox(team,s.ballPos,-100) && len(k.pos-s.ballPos)<1000)
            path.anchorReady[team]=true;
    }
    // Evaluate the first challenge from one common snapshot, before any car
    // updates its own role. Different policies and human drivers are supported.
    for(int team=0;team<2;team++) {
        int count=0; bool enabled=false;
        for(int i=0;i<s.numCars;i++) if(s.cars[i].team==team) {
            ++count; enabled|=bool(bots[i].squadPlan&1);
        }
        const int prior=path.primary[team];path.primary[team]=-1;
        if(count<3||!enabled)continue;
        const float side=team?-1.f:1.f, by=s.ballPos.y*side;
        const bool danger=path.goal==team;
        const int anchor=path.anchor[team];
        const bool occupied=anchor>=0&&s.cars[anchor].keeper;
        const bool box=danger||by<-1700||(by<0&&occupied&&s.ballVel.y*side<-600);
        const bool ready=anchor>=0&&box&&path.anchorReady[team];
        const bool inBox=arcade::inBox(team,s.ballPos,200);
        float best=1e9f;
        for(int i=0;i<s.numCars;i++) {
            const CarView& k=s.cars[i];const Bot& b=bots[i];
            if(k.team!=team||k.demoed)continue;
            const float ahead=(k.pos.y-s.ballPos.y)*side;
            float q=path.reach[i]+clampf(ahead/838,0,2.73f);
            if(b.ruse==R_BUMP)q+=9;
            if(b.raid)q+=4;
            if(b.gave&&!b.human)q+=count>=4?2.5f:1.7f;
            if(!danger&&k.boost<25&&q>.4f&&!b.human)q+=.35f;
            if(b.human)q+=(len(k.vel)<150?1.f:.2f)*(1-path.going[i])-.7f*path.going[i];
            else q-=.24f*path.going[i];
            if(k.boomer>0&&!b.human)q-=1.01f;
            if(i==prior)q-=.19f;
            if(box&&i==anchor) {
                if(ready&&inBox)q-=danger?8.f:2.8f;
                else if(!danger&&occupied&&by<-1700)q+=.55f;
            }
            // A receiver gets the arriving ball, not automatically the car
            // closest to its present location.
            for(int j=0;j<s.numCars;j++)if(j!=i&&s.cars[j].team==team&&!s.cars[j].demoed&&
                 bots[j].receiveLeft&&bots[j].receiver==i&&!danger) {
                const V3 d=flat(bots[j].given-s.ballPos);
                if(dot(norm(d),norm(flat(s.ballVel)))>.25f||len(d)<800)q-=.65f;
            }
            if(danger&&ready&&inBox&&i!=anchor)q+=.8f;
            if(q<best){best=q;path.primary[team]=int8_t(i);}
        }
    }

}
V3 BallPath::where(const Snapshot& s, const Bot* bots, int team, int i, float t) const {
    const CarView& k = s.cars[i];
    const V3 p = k.pos + k.vel * t;
    if (k.team != team && !bots[i].human) return p;
    return p + (soon[i] - k.pos - k.vel * SOON) * (t * t / (SOON * SOON));
}

// Where two moving things cross on the ground, as shares of the ways a and b
static bool crossing(V3 p, V3 a, V3 q, V3 b, float& t, float& u) {
    const float k = a.x * b.y - a.y * b.x;
    if (fabsf(k) < 1) return false;
    const V3 d = q - p;
    t = (d.x * b.y - d.y * b.x) / k;
    u = (d.x * a.y - d.y * a.x) / k;
    return t > 0 && t < 1 && u > 0 && u < 1;
}
// Whether a light wall stands in the way, just far enough ahead to jump
bool Bot::wallAhead(const Snapshot& s, int me) const {
    const CarView& c = s.cars[me];
    const V3 way = flat(c.vel) * .42f, nose = c.pos + norm(flat(c.vel)) * 60;
    for (int i = 0; i < s.numCars; i++) {
        if (i == me) continue;
        const LightWall& w = physics::wall(i);
        for (uint64_t some = w.standing(LightWall::N - 6); some;) {  // the oldest will have gone by then
            const int k = LightWall::next(some);
            const V3 a = w.p[w.at(k)], b = w.p[w.at(k + 1)];
            float t, u;
            if (fabsf(a.z - c.pos.z) < 80 && crossing(nose, way, a, b - a, t, u)) return t > .28f;
        }
    }
    return false;
}

// Which wall a ball at p is up against, as the way into it. Those behind the goal it attacks would only send the ball back
static bool wallBy(V3 p, float side, V3& into) {
    const float sx = p.x < 0 ? -1.f : 1.f, sy = p.y < 0 ? -1.f : 1.f;
    for (const Wall& w : WALLS)
        if (p.x * sx * w.nx + p.y * sy * w.ny > w.d - 93 - 130 && (w.ny < .5f || p.y * side < 0) && fabsf(p.y) < Y - 80) {
            into = V3(w.nx * sx, w.ny * sy, 0);
            return true;
        }
    return false;
}
// The first place on a side wall, or up to a car's jump off it, where this car can meet the ball by driving up. Returns the seconds
// until then, or 0. `target` lies in the plane that the car drives in, as if the wall were folded down into it.
static float climbTo(const CarView& c, const BallPath& path, float side, bool danger, float sooner, V3& target, float& gap, V3& into) {
    constexpr float SAVED = (2 - 1.5708f) * RAMP;  // that much shorter is the way through the curve at the foot of the wall
    const float speed = dot(c.vel, c.rot.f);
    for (int i = 1; i < 26; i++) {
        const float T = (i + 1) * BallPath::DT;
        const V3 p = path.p[i];
        if (T > sooner + .35f && sooner > 0) return 0;  // on the ground it is a good deal quicker
        if (p.z < 260 || p.z > H - 600 || fabsf(p.y) > Y - 700 || (!danger && (p.y - c.pos.y) * side < 0)) continue;
        const float sx = p.x < 0 ? -1.f : 1.f, sy = p.y < 0 ? -1.f : 1.f;
        for (int k = 0; k < 2; k++) {
            const Wall& w = WALLS[k];
            const V3 n(w.nx * sx, w.ny * sy, 0), along(-n.y, n.x, 0);
            const float off = w.d - dot(p, n), room = w.d - dot(c.pos, n);
            if (off > 330 || off < 60 || room > 2600 || room < 0) continue;
            const float up = fmaxf(room - (c.rot.u.z > .5f ? SAVED : 17), 0) + p.z - c.pos.z, by = dot(p - c.pos, along);
            const V3 climb = norm(n + V3(0, 0, 1) - c.rot.u * dot(n + V3(0, 0, 1), c.rot.u)), to = along * by + climb * up;
            const float d = len(to), v = clampf(speed * .5f + 800, 1000, 1700);
            const float turn = fabsf(atan2f(dot(to, c.rot.r), dot(to, c.rot.f))) * .35f;
            if ((d - 130) / v + turn > T) continue;
            target = c.pos + to;
            gap = off;
            into = n;
            return T;
        }
    }
    return 0;
}
constexpr float DEG = .01745329f;
constexpr float COAST = .58f, THRUST = 1058;  // what boost adds to the speed in the air, per second
// Passing: nominal ball and receiver speeds for positioning and timing.
constexpr float PASS_SPEED = 1700, RUN = 900;
constexpr int GAVE = 70;
constexpr float FULL = .5f, SPARE = .7f;  // the share of full thrust from which it holds the button, and the least it saves up for a burst
// Where the middle of a car belongs when it meets a ball at p that it hits along `way`
static V3 meetAt(Flight f, V3 p, V3 way, float side) {
    if (f == F_SAVE) return p + way * 40;  // behind it, so that it cannot get past
    if (f == F_PINCH) return p - way * 165 - V3(0, side * 25, 0);  // a little behind it, so that it leaves forwards
    return p - way * (f == F_WHEELS ? 118 : 105);
}

// How promising a shot from p is, about 0 to 1: near the goal and in front of it, with nobody of the other team in the way
static float chance(const Snapshot& s, int team, V3 p) {
    const V3 goal(0, (team ? -1 : 1) * (Y + 100), 0), to = goal - p, way = norm(to);
    const float d = len(to);
    float q = 1 - d / 9580 - fmaxf(0, .6f - fabsf(way.y)) * 1.51f;
    for (int i = 0; i < s.numCars; i++) {
        if (s.cars[i].team == team || s.cars[i].demoed) continue;
        const V3 k = flat(s.cars[i].pos) - p;
        const float along = dot(k, way);
        if (along > 0 && len(k - way * along) < 297 + along * .12f) q -= .18f;
    }
    return q;
}
// How sure a pass from a to b is, 0 to 1: nobody in its way, and nobody of the other team near where it goes
static float lane(const Snapshot& s, const BallPath& path, const Bot* bots, int team, V3 a, V3 b) {
    const V3 way = norm(b - a);
    const float d = len(b - a);
    float q = 1;
    for (int i = 0; i < s.numCars; i++) {
        if (s.cars[i].team == team || s.cars[i].demoed) continue;
        const V3 k = flat(path.where(s, bots, team, i, .3f)) - a;
        const float along = clampf(dot(k, way), 0, d), off = len(k - way * along), free = 260 + along * .22f;
        q = fminf(q, clampf(off / free - .37f, 0, 1));
    }
    return q;
}


// A small, deterministic policy family. Profiles 1-4 are alternative strategies for the offline league,
// not additional difficulty levels. The winning release profile can be changed without touching physics.
struct Tactics {
    float pass, bumper, aggression, spacing, intercept;
};
static constexpr Tactics POLICIES[] = {
    {.22f, .13f, 1.0f, 1.0f, .68f},   // balanced
    {.36f, .17f, 1.0f, .84f, .68f},   // combination play
    {.16f, .09f, 1.2f, .92f, .85f},   // fast pressure
    {.30f, .25f, .92f, 1.10f, .60f},  // bumper and counterattack
    {.25f, .11f, .80f, 1.18f, .88f},  // conservative rotation
    {.22f, .13f, 1.12f, .93f, .90f},  // contact-aware, possession
    {.32f, .15f, 1.12f, .88f, .90f},  // combination, contact-aware
    {.14f, .09f, 1.40f, .82f, 1.0f}, // high-pressure
    {.30f, .20f, .95f, 1.02f, .80f}, // possession and rebound
    {.18f, .10f, 1.0f, .98f, .95f},  // precision
    {.20f, .13f, 1.0f, 1.05f, .70f}, // legacy mechanics and selective new tactics
    {.32f, .18f, 1.08f, .94f, .70f}, // selective combination play
    {.27f, .16f, 1.2f, .90f, .68f},  // selective pressure
    {.25f, .20f, .90f, 1.13f, .70f}, // defensive combinations
    {.23f, .11f, 1.0f, .98f, .68f}, // precision and pass commitment
    {.27f, .16f, 1.2f, .90f, .68f},  // curvature-aware approach
    {.27f, .16f, 1.2f, .90f, .68f},  // approach + short aerials
    {.27f, .16f, 1.2f, .90f, .68f},  // approach + tempo independence
    {.23f, .11f, 1.0f, .98f, .68f},  // approach + aerials + tempo
    {.34f, .20f, 1.12f, .91f, .68f}, // combinations + tempo
    {.23f, .13f, 1.12f, .95f, .68f}, // improved shadow and keeper release
    {.33f, .19f, 1.18f, .91f, .68f}, // improved passing lanes and pinches
    {.29f, .18f, 1.07f, .99f, .68f}, // controlled possession
    {.20f, .12f, 1.12f, .96f, .68f}, // shadow, passing and pinches
    {.36f, .23f, 1.05f, .92f, .68f}, // combination and bumper emphasis
    {.16f, .11f, 1.1f, .96f, .68f}, // solo precision kickoff
    {.16f, .16f, 1.1f, .96f, .68f}, // solo shadow
    {.16f, .13f, 1.2f, .96f, .68f}, // solo pressure
    {.16f, .15f, 1.0f, .96f, .68f}, // solo possession
    {.16f, .20f, 1.05f, .96f, .68f}, // solo backboard
    {.34f, .20f, 1.12f, .91f, .68f}, // adaptive team combination
    {.27f, .20f, 1.05f, .98f, .68f}, // adaptive cover + combination
};
static const Tactics& policy(uint8_t id) {
    return POLICIES[id < sizeof(POLICIES)/sizeof(*POLICIES) ? id : 0];
}

// Monotone, convex skill curve with a usable first step. Higher tiers think ahead more accurately and
// make more demanding decisions, rather than adding artificial ball speed or extra boost.
static float mastery(float level) {
    const float x = clampf(level / 4.f, 0, 1.125f);
    return .10f + .30f*x + .60f*x*x;
}

// Reachability of a point including momentum, entry angle, boost and recovery.
// Cheap enough to evaluate on the TV: no physics clones, heap allocations or neural training at runtime.
static float travel(const CarView& c, V3 p) {
    V3 d = flat(p - c.pos);
    const float length = len(d), far = fmaxf(length - 135, 0);
    const V3 dir = length > 1e-6f ? d * (1 / length) : V3(1, 0, 0);
    const float angle = acosf(clampf(dot(norm(flat(c.rot.f)), dir), -1, 1));
    const float turn = angle * (.19f + .08f * clampf(len(flat(c.vel))/1800,0,1));
    const float initial = clampf(dot(c.vel,dir), -600, 2300);
    const bool boost = c.boost > 16 && c.reboot <= 0;
    const float top = boost ? 2250.f : 1400.f, acc = boost ? 1120.f : 700.f;
    const float start = fminf(initial,top), full = (top-start)/acc;
    const float distance = (start+top)*.5f*full;
    float run = far < distance ? (sqrtf(fmaxf(start*start+2*acc*far,0))-start)/acc : full+(far-distance)/top;
    if (far < 25) run = fminf(run,.1f);
    return fmaxf(0,run) + turn + (!c.onGround ? .22f : 0);
}

// Predict a pass interception along the route, not merely how far a defender is from an infinite line.
// The destination is assessed at the actual estimated ball arrival time.
static float routeClear(const Snapshot& s, int team, V3 a, V3 b, float speed, float delay) {
    const V3 d = flat(b-a);
    const float dist = len(d), duration = dist/fmaxf(speed,500);
    if (dist < 200) return 0;
    float risk = 1;
    for (int i=0;i<s.numCars;i++) {
        const CarView& c=s.cars[i];
        if(c.team==team || c.demoed) continue;
        // Closest projected crossing plus the receiver/end of the route. Avoid square roots on far defenders.
        const float frac=clampf(dot(flat(c.pos+c.vel*fminf(delay+.5f,1.f)-a),d)/dot(d,d),.10f,1.f);
        for(float f : {frac, 1.f}) {
            const V3 p=lerp(a,b,f);
            if(len(flat(c.pos-p))>2300*(delay+duration*f)+600) continue;
            const float slack=travel(c,p)-(delay+duration*f);
            risk=fminf(risk,clampf(.57f+slack*1.10f,0,1));
            if(risk==0) return 0; // no other defender can improve this route
        }
    }
    return risk;
}

struct AttackPlan {
    V3 target;
    float value=-99;
    int receiver=-1, bumper=-1;
};

// Choose a direct shot, a pass into a teammate's run, or a pinball setup using the same risk scale.
// This is a receding-horizon decision, not a forced "shoot whenever closest" rule.
static AttackPlan attackPlan(const Snapshot& s, const BallPath& path, const Bot* bots,
                             int me, V3 contact, float eta, float level, int cover, bool calm) {
    const Bot& self=bots[me];
    const CarView& c=s.cars[me];
    const Tactics& tune=policy(self.profile);
    const bool selective=(self.squadPlan&32)&&s.numCars>=8;
    const float side=c.team?-1.f:1.f, ability=mastery(level);
    const V3 from=flat(contact), run=norm(flat(contact-c.pos));
    const float distToGoal=len(V3(0,side*Y,0)-from);
    const float shotSpeed=clampf(1100+len(flat(c.vel))*.65f+len(flat(s.ballVel))*.15f,1350,2900);
    const float delay=fminf(eta,.8f)*.6f;
    AttackPlan best;
    const float allowed=clampf(.30f+len(flat(contact-c.pos))*.00042f,.30f,1.2f)+.22f*ability;
    auto alignmentOf=[&](V3 to) {return dot(run,norm(flat(to-from)));};
    auto possible=[&](float alignment) {return acosf(clampf(alignment,-1,1))<=allowed;};
    auto offer=[&](V3 to,float q,float alignment,int receiver=-1,int bumper=-1) {
        q-=(1-alignment)*(.27f+.18f*(1-ability));
        if(receiver==self.pass && bumper==self.bumperPlan && len(to-self.planTarget)<800) q+=.06f;
        if(q>best.value){best={to,q,receiver,bumper};}
    };
    // Pick an open corner instead of habitually shooting straight into the goalkeeper.
    for (float x:{-1.f,0.f,1.f}) {
        const V3 to(x*(GOAL_X-175),side*(Y+70),330);
        const float clear=routeClear(s,c.team,from,to,shotSpeed,delay);
        const float direct=clampf(1-distToGoal/10500,.02f,1);
        offer(to,.30f+.55f*direct+.44f*clear+(selective?.16f*direct*clear:0.f),alignmentOf(to));
    }
    if(level<.35f || s.holder>=0) return best;
    // The teammate predicts their own approach as well; lead into open space, not into the current car position.
    for(int i=0;i<s.numCars;i++) {
        const CarView& k=s.cars[i];
        if(i==me||k.team!=c.team||k.demoed||(!cover&&bots[i].last&&from.y*side<0)) continue;
        float d=len(flat(k.pos)-from);
        if(d<700||d>5600) continue;
        const float dur=clampf(d/1900,.35f,2.25f);
        const V3 soon=flat(path.where(s,bots,c.team,i,fminf(dur+delay,1.15f)));
        for(float lead : {0.f, 1.f}) {
            V3 to=soon+V3(0,side*clampf(dur*800,200,1350)*lead,0);
            to.y=clampf(to.y,-Y+700,Y-700);
            to.x=clampf(to.x,-halfWidth(to.y)+500,halfWidth(to.y)-500);
            d=len(to-from);
            if(d<850||d>5200||(to.y-from.y)*side<-1350)continue;
            const float alignment=alignmentOf(to);
            if(!possible(alignment)) continue;
            const float arrival=d/1900+delay;
            float receive=clampf(.78f+(arrival-travel(k,to))*.65f,0,1);
            if(self.profile>=10 && bots[i].human) {
                const float facing=dot(norm(flat(k.rot.f)),norm(flat(to-k.pos)));
                const float moving=dot(flat(k.vel),norm(flat(to-k.pos)));
                receive*=clampf(.60f+.20f*facing+.20f*clampf(moving/700,0,1),.45f,1);
            }
            if(receive<(selective?.54f:.35f))continue;
            const float clear=routeClear(s,c.team,from,to,1900,delay);
            if(clear<(selective?.42f:.26f))continue;
            const float forward=clampf((to.y-from.y)*side/3000,-.5f,1);
            const float quality=clampf(chance(s,c.team,to)+.32f,0,1);
            const float q=.32f+.40f*clear+.26f*receive+.36f*quality+.12f*forward+
                tune.pass*habit(H_PASS,self.lone)*ability+(bots[i].human?.12f:0)+(calm?.05f:0)-
                (selective?.16f*(1-clear)+.10f*(1-receive):0.f);
            offer(to,q,alignment,i);
        }
    }
    // Wall and floor bumpers remain usable when tired, but the smaller disc is less forgiving.
    // Only offer contacts with a plausible vertical trajectory. Aim at the selected bumper's own height.
    if(level>=.65f && contact.z<850 && c.boost>20) for(int i=0;i<arcade::BUMPERS;i++) {
        V3 to=arcade::bumperPos(i);
        const bool floor=i>=arcade::WALL_BUMPERS;
        const float d=len(flat(to-from)), T=d/shotSpeed;
        if(d<550||d>4000||T>1.85f||(to.y-from.y)*side<250) continue;
        if(floor) {if(contact.z>200||from.y*side>Y-3000)continue;to.z=arcade::BALL_R;}
        else {to+=arcade::bumperNormal(i)*95; if((to.z-contact.z)/T+325*T>1200)continue;}
        const float alignment=alignmentOf(to);
        if(!possible(alignment))continue;
        const float clear=routeClear(s,c.team,from,to,shotSpeed,delay);
        if(clear<(selective?.44f:.38f))continue;
        float support=0;
        V3 out=V3(0,side*(Y-1400),0);
        if(!floor) {
            const int aim=s.bumpers.aim[i];
            out=arcade::targetPos(c.team,aim);
        }
        // Look for a teammate in the rebound area, rather than using bumpers just for the effect.
        for(int k=0;k<s.numCars;k++) if(k!=me && s.cars[k].team==c.team&&!s.cars[k].demoed)
            support=fmaxf(support,clampf(1-travel(s.cars[k],flat(out))/3.8f,0,1));
        if(!cover&&from.y*side<-2800&&clear<.7f)continue;
        if(selective && support<.20f && clear<.75f)continue;
        const float tired=arcade::tired(s.bumpers.rest[i]);
        const float q=.34f+.38f*clear+.18f*support+.10f*clampf((Y-from.y*side)/Y,0,1)+tune.bumper*ability-.10f*tired-(floor?.10f:0);
        offer(to,q,alignment,-1,i);
    }
    return best;
}

// A goalkeeper with a shot on its way. On the ground if it can get there like that: then `to` is where, in `in` seconds. If not, a jump
// and a flip across, or a flight on its endless boost, whichever gets a part of the car in the way: it starts that and returns true.
bool Bot::save(const Snapshot& s, const BallPath& path, const CarView& c, V3& to, float& in) {
    constexpr float STEP = .05f, CATCH = 125;  // how near the middle of the car has to come
    const float speed = dot(c.vel, c.rot.f), push = 1 + .5f * fabsf(speed) / 2300;
    const bool ready = c.canFlip && (!dodge || dodge > jumpFor + 34) && !flip && !kick, wheels = c.onGround && c.rot.u.z > .8f;
    float most = -99, least = 9e9f, flyIn = 0, near = CATCH;
    V3 flyTo, flyWay, leap;
    int hold = 0;
    for (float T = STEP; T < path.goalTime + .12f && T < BallPath::N * BallPath::DT; T += STEP) {
        const float f = T / BallPath::DT - 1;
        const int k = std::max(0, int(f));
        const V3 p = f < 0 ? lerp(s.ballPos, path.p[0], T / BallPath::DT) : lerp(path.p[k], path.p[std::min(k + 1, BallPath::N - 1)], f - k);
        if (!arcade::inBox(c.team, p, 0)) continue;
        const V3 gap = flat(p - c.pos - c.vel * T), way = norm(path.v[k]);
        if (wheels && p.z < 190) {
            const V3 d = flat(p - c.pos);
            const float along = dot(d, c.rot.f), v0 = along < 0 ? -speed : speed, turn = atan2f(fabsf(dot(d, c.rot.r)), fabsf(along));
            const float slack = T - fmaxf(len(d) - CATCH, 0) / clampf(v0 + 600 * T, 350, 2200) - len(p - aimAt) * .0003f - turn * .35f * clampf(len(d) / 300 - .4f, 0, 1);
            if (slack > most) { most = slack; to = flat(p); in = T; }
        }
        if (!ready && wheels) continue;
        const V3 across = norm(gap);
        if (!ready) {
        } else if (wheels) for (int h : {6, 14, 22}) {  // a flip: 500 uu/s that way, at the height its jump gave it
            const float up = h * TICK_DT, at = up + 4 * TICK_DT, v = 292 + 808 * up, fall = fmaxf(T - at - .6f, 0);  // a flip does not fall
            if (T < at) continue;
            const float high = c.pos.z + 292 * up + 404 * up * up + v * fminf(T - up, .18f) - 325 * fall * fall;
            const float off = len(V3(len(gap) - 500 * push * (T - at), 0, p.z - high));
            if (off < near) { near = off; leap = across; hold = h; }
        } else if (!c.onGround && T < (air ? .4f : .6f) && len(gap) > 100) {  // in the air already
            const float t = fminf(T, .17f), off = len(V3(len(gap) - 500 * push * T, 0, p.z - (c.pos.z + c.vel.z * t - 325 * t * t)));
            if (off < near) { near = off; leap = across; hold = -1; }
        }
        if (air || (dodge && dodge < jumpFor + 34) || (c.onGround && !wheels)) continue;
        const V3 at = meetAt(F_SAVE, p, way, 0), free = c.pos + c.vel * T + V3(0, 0, -325 * T * T) + c.rot.u * (wheels ? 580 * T - 45 : 0);
        const float turn = acosf(clampf(dot(norm(at - free), c.rot.f), -1, 1)) * .22f, burn = T - turn - (wheels ? .08f : 0);
        if (burn < .08f) continue;
        const float need = fmaxf(len(at - free) - 60, 0) / (burn * burn * .5f);
        if (need < least) { least = need; flyTo = at; flyWay = way; flyIn = T; }
    }
    if (most > 0) return false;
    if (near < CATCH) {
        dodge = hold < 0 ? 9 : 1;
        jumpFor = hold < 0 ? 8 : hold;
        move = -1;
        air = 0;
        dodgePitch = -dot(c.rot.f, leap);
        dodgeYaw = dot(c.rot.r, leap);
        return true;
    }
    if (!air && least < 1500) {
        takeOff(c, F_SAVE, flyTo, flyWay, flyIn);
        if (!wheels) { air = 31; twice = false; }
        dodge = 0;
        return true;
    }
    return false;
}

static float squeezeRun(float far) { return clampf(far * .4f - 100, 0, 500); }  // how far before the ball it lines up

static V3 squeezeWay(V3 to, float side) { return norm(to + V3(-to.y, to.x, 0) * (side * .9f)); }

bool Bot::inTime(const CarView& k, V3 p, V3 in, float T) {
    const float run = squeezeRun(len(flat(p - k.pos)));
    const V3 d = flat(p - in * run - k.pos), way = norm(d);
    const float turn = fabsf(atan2f(dot(d, k.rot.r), dot(d, k.rot.f))), bend = acosf(clampf(dot(way, in), -1, 1));
    const float pace = (len(d) + run - 165) / fmaxf(T - turn * .3f - bend * .1f, .1f);
    return !k.demoed && k.onGround && k.pos.z < 60 && run > 40 && bend < 1.1f && turn < .5f + T * .8f && pace > 450 && pace < fminf(k.boost > 25 ? 2100 : 1400, dot(k.vel, k.rot.f) + 900 * T);
}

static float between(const float (&t)[BOT_SKILLS], float level) {
    const float x = clampf(level, -.5f, BOT_SKILLS - .5f);  // a little beyond either end as well
    const int k = std::clamp(int(x), 0, BOT_SKILLS - 2);
    return t[k] + (t[k + 1] - t[k]) * (x - k);
}
static float judge(int learned, const Snapshot& s, const BallPath& path, int team) {
    return learned==3?foresight::valueNew(s,path,team):learned==2?foresight::valueMixed(s,path,team):learned==1?foresight::valueV2(s,path,team):foresight::value(s,path,team);
}
void Bot::think(const Snapshot& s, const BallPath& path, int me, float level, const Bot* bots) {
    const CarView& c = s.cars[me];
    // Everyone defends half a level better than they attack
    guard = c.keeper || path.goal == c.team || s.ballPos.y * (c.team ? -1 : 1) < -Y / 3;
    if (guard) level += .5f;
    grip = clampf(level, 0, BOT_SKILLS - 1);
    strength = clampf(arcade::NUDGE * (1 + level), arcade::NUDGE, arcade::NUDGE_MOST) * ease(c);
    const int skill = std::clamp(int(level + .5f), 0, BOT_SKILLS - 1);
    if(profile==255) {
        int count=0;for(int i=0;i<s.numCars;i++) count+=s.cars[i].team==c.team;
        // Selected by mirrored self-play tournaments; the solo game rewards different habits from 5v5.
        constexpr uint8_t winning[5]={25,22,19,31,19};
        const int mode=std::clamp(count-1,0,4);
        profile=winning[mode];
        learned=3;
        // Re-elected separately in the full-length 4v4/5v5 league. The additional
        // touch choices share the same arcade-assist envelope; no physics changes.
        // Trios elect one challenger and search reachable interception points.
        // Leave corrections on supporting touches disabled for this lineup.
        if(mode==2) squadPlan=1|16|32|64|128;
        if(mode>=3) { squadPlan=240; touchPlan=7; }
    }
    const Tactics& tune = policy(profile);
    const float ability = mastery(level);
    if (planTicks) --planTicks;
    // What it manages or tries, out of 100, somewhere between the tables' two nearest levels
    auto by = [&](const float (&t)[BOT_SKILLS]) { return between(t, level); };
    lone = true;
    for (int i = 0; i < s.numCars; i++) lone &= i == me || s.cars[i].team != c.team;
    if (c.demoed) { dodge = air = reverse = flip = hop = kick = parry = again = dash = recover = raid = tap = 0; squeeze = pass = bumperPlan = receiver = -1; receiveLeft=0; planTicks = 0; out = CarInput(); return; }
    const float side = c.team == 0 ? 1.f : -1.f;  // direction of attack along Y
    const V3 goal(0, side * (Y + 100), 0), own(0, -side * Y, 0);
    auto rnd = [&] { rng = rng * 1664525 + 1013904223; return float(rng >> 16) / 32768.f - 1; };
    rnd();
    if (gave) gave--;
    if (raid) raid--;
    if (raidRest) raidRest--;
    if (tap) tap--;
    if (tapRest) tapRest--;
    if (squeezeRest) squeezeRest--;
    if (pass >= 0 && len(s.ballVel - lastBall) > 260 && len(s.ballPos - c.pos) < 400) { gave = GAVE; pass = -1; planTicks = 0; }
    if (len(s.ballVel - lastBall) > 260) { nerve = uint8_t((rng >> 9) % 100); style = uint8_t((rng >> 20) % 100); style2 = uint8_t((rng >> 14) % 100); }
    lastBall = s.ballVel;
    if (role != FIRST) { pass = -1; planTicks = 0; bumperPlan = -1; viaBumper=false; }
    gain = 0;
    out = CarInput();
    // A dangerous ball on its way here: flip just before it lands. The easier levels often miss the moment.
    if (s.danger > 0 && s.dangerBy >= 0 && s.cars[s.dangerBy].team != c.team && !parry && c.canFlip) {
        const V3 gap = s.ballPos - c.pos, rel = s.ballVel - c.vel;
        const float close = -dot(rel, norm(gap)), when = (len(gap) - 140) / fmaxf(close, 1);
        const V3 miss = gap + rel * fmaxf(when, 0);
        static constexpr float NERVE[BOT_SKILLS] = {8, 20, 40, 65, 85};
        if (when < .2f && when > .1f && close > 300 && len(miss) < 260 && (rng >> 14) % 100 < by(NERVE)) {
            dodge = air = flip = hop = kick = reverse = 0;
            parry = 1;
            return;
        }
    }
    // A goalkeeper with the ball in its hands: a moment to look, then a flip that throws it up the field to where nobody is
    if (s.holder == me) {
        if (kick) return;
        air = hop = kick = reverse = flip = 0;
        if (dodge) return;
        out.throttle = c.onGround ? clampf(-dot(c.vel, c.rot.f) / 400, -1, 1) : 0;  // stop: outside the box it would lose it
        if (c.onGround && c.rot.u.z < .8f) {  // off a wall first, as a flip along it could only go up or down
            kick = lastJump ? 1 : 14;  // let go of the button first
            lastJump = !lastJump;
            return;
        }
        if (!c.onGround) { out.pitch = clampf(-c.rot.f.z * 1.6f, -1, 1); out.roll = clampf(c.rot.r.z * 2.2f, -1, 1); }  // level first
        if (s.hold > arcade::HOLD_TIME - (skill >= 2 ? .5f : 1.1f) || !c.canFlip) return;
        V3 best(0, side, 0);
        float room = -1;
        for (int k = -2; k <= 2; k++) {
            const V3 way = norm(V3(k * .45f, side, 0));
            float r = 2000 - 150 * fabsf(float(k));
            for (int i = 0; i < s.numCars; i++) {
                const V3 to = flat(path.where(s, bots, c.team, i, .7f) - s.ballPos);
                if (i == me || s.cars[i].demoed || dot(to, way) < 0) continue;
                const float wide = len(to - way * dot(to, way));
                if (s.cars[i].team == c.team) r += fmaxf(0, 700 - wide) * (bots[i].human ? 1 : .5f); else r = fminf(r, wide);
            }
            if (r > room) { room = r; best = way; }
        }
        if(profile>=19 && skill>=2) {
            float bestPass=.55f;
            int chosen=-1; V3 chosenTarget;
            for(int j=0;j<s.numCars;j++) {
                const CarView& m=s.cars[j];
                if(j==me||m.team!=c.team||m.demoed)continue;
                const float d=len(flat(m.pos-c.pos));
                if(d<1000||d>6500)continue;
                V3 p=flat(path.where(s,bots,c.team,j,fminf(d/2700,1.15f)))+V3(0,side*500,0);
                if((p.y-c.pos.y)*side<850)continue;
                p.x=clampf(p.x,-halfWidth(p.y)+450,halfWidth(p.y)-450);
                const float clear=routeClear(s,c.team,flat(s.ballPos),p,arcade::FLING,.2f);
                const float receive=clampf(.75f+(d/arcade::FLING-travel(m,p))*.6f,0,1);
                const float q=.65f*clear+.35f*receive;
                const V3 way=norm(flat(p-c.pos));
                if(q>bestPass && len(c.rot.f*dot(c.rot.f,way)+c.rot.r*dot(c.rot.r,way))>.8f)
                    {bestPass=q;chosen=j;chosenTarget=p;best=way;}
            }
            if(chosen>=0){receiver=int8_t(chosen);given=chosenTarget;receiveLeft=3*TICK_HZ;}
        }
        const V3 goes = c.rot.f * dot(c.rot.f, best) + c.rot.r * dot(c.rot.r, best);
        if (dot(goes, best) < .75f && s.hold > .5f) return;  // it would go somewhere else
        move = -1;
        jumpFor = 8;
        dodge = c.onGround ? 1 : 9;  // straight to the flip in the air
        dodgePitch = -dot(c.rot.f, best);
        dodgeYaw = dot(c.rot.r, best);
        return;
    }
    const V3 ball0 = flat(s.ballPos);
    const bool kickoff = len(ball0) < 5 && len(s.ballVel) < 20;

    if (kickoff && opener < 0) {
        int next = -1;
        float least = 1e9f, less = 1e9f;
        for (int i = 0; i < s.numCars; i++) {
            const V3 p = flat(s.cars[i].pos);
            if (s.cars[i].team != c.team || s.cars[i].demoed) continue;
            const float d = len(p) - p.x * side * .02f;  // x * side grows to the left
            if (d < least) { next = opener; less = least; opener = int8_t(i); least = d; } else if (d < less) { next = i; less = d; }
        }
        // Now and then a Spanish one. It takes a bot to wait behind, as a person would not know. The easier levels would only lose
        // the ball, and so would All-out from the sides
        static constexpr float SPANISH[BOT_SKILLS] = {0, 4, 15, 18, 12};
        const bool fromSide = fabsf(c.pos.x) > 1000;
        if (opener == me && next >= 0 && !bots[next].human && level > (fromSide ? 2.5f : 1.5f) && (rng >> 12) % 100 < by(SPANISH)) { ruse = R_MISS; spot = norm(ball0 - flat(c.pos)); }
    }
    if (ruse == R_MISS && (!kickoff || dot(ball0 - c.pos, spot) < 0)) { ruse = R_BUMP; ruseLeft = 50; }
    else if (ruse == R_BUMP && !--ruseLeft) ruse = R_NONE;
    if (!kickoff) opener = -1;

    const bool danger = path.goal == c.team;
    // A keeper is reserved under defensive pressure, not glued to goal on a safe attack.
    // Keep the elected identity separate from the temporary box-reservation state.
    const float defendingY=s.ballPos.y*side;
    const int elected=path.anchor[c.team];
    const bool occupied=elected>=0 && s.cars[elected].keeper;
    const bool holdCentre = level >= 3 && elected >= 0 && defendingY < 6000;
    const bool reserveBox=holdCentre || danger || defendingY < -1700 ||
        (defendingY < 0 && occupied && s.ballVel.y*side < -600);
    const int anchor=reserveBox?path.anchor[c.team]:-1;
    const bool designated=anchor==me;
    const bool keeperReady=anchor>=0 && path.anchorReady[c.team];
    const bool keeperOwnPlay=keeperReady && arcade::inBox(c.team,s.ballPos,200);
    bool immediatePressure=false;
    for(int j=0;j<s.numCars;j++) if(s.cars[j].team!=c.team&&!s.cars[j].demoed&&len(s.cars[j].pos-s.ballPos)<950)immediatePressure=true;
    bool emergency=anchor>=0 && !keeperReady &&
        (danger || (arcade::inBox(c.team,s.ballPos,0)&&
                    (immediatePressure||len(s.cars[anchor].pos-s.ballPos)>1400)));
    if((squadPlan&128)&&s.numCars>=8&&danger&&anchor>=0&&keeperReady&&
       s.cars[anchor].keeper&&path.goalTime<1.35f) {
        for(int j=0;j<s.numCars;j++) if(j!=anchor&&s.cars[j].team==c.team&&!s.cars[j].demoed&&
             path.reach[j]+.22f<path.reach[anchor]&&path.reach[j]<path.goalTime-.10f) emergency=true;
    }
    int helper=-1;
    if(emergency){
        float best=99;
        for(int j=0;j<s.numCars;j++) if(j!=anchor&&s.cars[j].team==c.team&&!s.cars[j].demoed){
            const float q=path.reach[j]+(bots[j].human?.45f*(1-path.going[j]):0);
            if(q<best){best=q;helper=j;}
        }
    }
    const bool mayEnter=anchor<0||!occupied||designated||(emergency&&helper==me);
    // ---- Who goes. A car caught ahead of the ball counts as later, which is what makes the team rotate
    int step = 0, mates = 0, rank = 0;
    const float mine = path.reach[me];
    auto order = [&](int i, float t) {
        const CarView& k = s.cars[i];
        if (bots[i].ruse == R_BUMP) return t + 9;  // on its way to their goal
        if (bots[i].raid) return t + 4;
        if (kickoff) return len(flat(k.pos)) / 1500 - (i == opener ? .6f : 0) + i * .001f;
        if(anchor>=0) {
            if(i==anchor) {
                if(keeperOwnPlay) t-=danger?8.f:2.8f;
                else if(!danger && occupied && defendingY<-1700) t+=.55f;
                else if(k.keeper && danger) t-=.15f;
            } else if(emergency && i==helper)t-=2.f;
            else if(keeperOwnPlay && danger && arcade::inBox(c.team,k.pos,50)) t+=.8f;
        }
        const float ahead = (k.pos.y - s.ballPos.y) * side;
        t += clampf(ahead / 838, 0, 2.73f);
        if (skill && !danger) {
            // Out of boost it is somebody else's turn, and so it is when one is in the best place there is: behind the ball, facing it and their goal
            if (!bots[i].human && k.boost < 25 && t > .4f) t += .35f;
            const V3 on = norm(flat(s.ballPos - k.pos));
            if (s.ballPos.y * side > 500 && ahead < -200 && t < 1.3f && k.boost > 25 && dot(on, k.rot.f) > .8f && dot(on, norm(goal - flat(s.ballPos))) > .75f) t -= (lone ? .31f : .34f);
        }
        if (bots[i].role == FIRST && !bots[i].human) t -= .081f;                    // finish what you started
        if (k.boomer > 0 && !bots[i].human) t -= 1.01f;                             // make the Boomer count
        if (bots[i].human) t += (len(k.vel) < 150 ? 1 : .2f) * (1 - path.going[i]) - .7f * path.going[i];
        else if(profile>=30 && !danger) t -= .24f*path.going[i];         // a player counts for more the surer it is that they go
        if (bots[i].gave && !bots[i].human) t += s.numCars>=8?2.5f:1.7f;
        if (profile>=10 && !danger) {
            for(int j=0;j<s.numCars;j++) if(j!=i && s.cars[j].team==c.team &&
                    bots[j].receiveLeft && bots[j].receiver==i && !s.cars[j].demoed) {
                const V3 toward=norm(flat(bots[j].given-s.ballPos));
                if(dot(toward,norm(flat(s.ballVel)))>.25f || len(flat(s.ballPos-bots[j].given))<800)
                    t-=.55f;
            }
        }               // it has just passed
        const V3 to = flat(k.pos - s.ballPos);                                  // a pass on its way to them is theirs
        if (len(to) > 700 && len(to) < 5000 && len(flat(s.ballVel)) > 700 && dot(norm(to), norm(flat(s.ballVel))) > .93f) t -= .41f;
        return t + i * .001f;
    };
    {  // Where to meet it: the first point this car can be sure to reach, allowing nothing for turning
        const float sp = dot(c.vel, c.rot.f), fast = c.boost > 15 ? 2050 : 1450;
        step = BallPath::N - 1;
        for (int i = 0; i < BallPath::N; i++) {
            float t = (i + 1) * BallPath::DT, v = fminf(fast, fmaxf(sp, 300) + 700 * t);
            if (path.p[i].z < 260 && len(flat(path.p[i] - c.pos)) - 130 < (sp + v) * .5f * t) { step = i; break; }
        }
    }
    float theirs = 99;
    const float my = order(me, mine);
    for (int i = 0; i < s.numCars; i++) {
        if (i == me || s.cars[i].demoed) continue;
        const float t = path.reach[i];
        if (s.cars[i].team != c.team) { theirs = fminf(theirs, t + (bots[i].human ? .3f * (1 - path.going[i]) : 0)); continue; }
        mates++;
        if (order(i, t) < my) rank++;
    }
    const bool shared=(squadPlan&1)&&skill>=2&&mates>=2&&!kickoff&&path.primary[c.team]>=0;
    if(shared) rank=path.primary[c.team]==me?0:std::max(rank,1);
    const bool went = role == FIRST;
    role = rank == 0 ? FIRST : rank == 1 ? SECOND : THIRD;
    // They go round: whoever has had its go comes back to the far post, and once it is behind the ball the one who was there moves
    // up. Otherwise the one farthest back stays there
    const float mineAhead = (c.pos.y - s.ballPos.y) * side;
    if (role == FIRST) home = false;
    else if (went && (mineAhead > -557 || c.boost < 25 || gave)) home = true;
    else if (home && (c.pos.y * side < 1500 - Y || kickoff)) home = false;
    wing = 0;
    if (role != FIRST && (mates > 2 || shared) && !kickoff) {
        // Shared rotation: one goes, one supports, one stays back and the others take the wings. Which is which goes by how far back they are
        int first = -1;
        float least = 1e9f;
        for (int i = 0; i < s.numCars; i++)
            if (i != me && !s.cars[i].demoed && s.cars[i].team == c.team) if (const float t = order(i, path.reach[i]); t < least) { least = t; first = i; }
        if(shared)first=path.primary[c.team];
        auto back = [&](int i) { const bool was = i == me ? last : bots[i].last; return (s.ballPos.y - s.cars[i].pos.y) * side + (was ? 400 : 0) - (bots[i].human ? 900 : 0); };  // nobody counts on a player to stay
        const float mineBack = back(me);
        int deeper = 0;
        for (int i = 0; i < s.numCars; i++)
            if (i != me && i != first && !s.cars[i].demoed && s.cars[i].team == c.team) { const float b = back(i); deeper += b > mineBack || (b == mineBack && i < me); }
        last = deeper == 0;
        wing = last ? 0 : mates - 1 - deeper;  // 1 is the closest to the ball
        role = last ? THIRD : SECOND;
    } else if (role != FIRST && mates == 2 && !kickoff) {
        int first = me, other = -1;
        float least = 1e9f;
        for (int i = 0; i < s.numCars; i++) {
            if (i == me || s.cars[i].demoed || s.cars[i].team != c.team) continue;
            const float t = order(i, path.reach[i]);
            if (t < least) { least = t; first = i; }
        }
        for (int i = 0; i < s.numCars; i++) if (i != me && i != first && !s.cars[i].demoed && s.cars[i].team == c.team) other = i;
        if (other >= 0) {
            const CarView& k = s.cars[other];
            auto coming = [&](const Bot& b, const CarView& v) { return b.home && !b.human && (v.pos.y - s.ballPos.y) * side < -300; };
            const bool I = coming(*this, c), they = coming(bots[other], k);
            const float behind = (k.pos.y - c.pos.y) * side + (last ? 250 : -250);
            last = I != they ? I : behind > 0 || (behind == 0 && me < other);
            role = last ? THIRD : SECOND;
        }
    } else last = role != FIRST && mates == 1;

    if(anchor>=0 && occupied && !kickoff && designated && role!=FIRST && !home) {
        last=true;wing=0;role=THIRD;
    }
    const float speed = dot(c.vel, c.rot.f);
    const V3 ball = flat(s.ballPos);
    // A ball on its way to our end is met where this car can really be by then, turning included, or it rolls past
    const bool chased = skill > 0 && !kickoff && (danger || (s.ballVel.y * side < -600 && ball.y * side < 1500));
    if (!kickoff && skill) {
        // Reach includes the turn; don't aim at a point we already missed.
        const int reachable = std::clamp(int(mine / BallPath::DT+.01f)-1,0,BallPath::N-1);
        if (chased || skill >= 2) step = std::max(step,reachable);
    }
    if (((profile >= 5 && profile < 10)||((squadPlan&64)&&mates>=2)) && skill && !kickoff && role==FIRST && c.onGround && !danger) {
        const int early = std::max(0, std::min(step, int(mine / BallPath::DT)-1)-3);
        float best = 9e9f;
        for (int k=early; k<BallPath::N && k<early+18; k++) {
            const V3 p=path.p[k];
            if(p.z>300) continue;
            const float T=(k+1)*BallPath::DT;
            V3 shoot=norm(flat(goal-p));
            const V3 into=norm(flat(p-c.pos));
            const float behind=dot(shoot,into);
            // Extra setup time is only worthwhile when the opposition cannot get there first.
            const float setup=clampf((1-behind)*.24f,0,.45f);
            const float need=travel(c,p-shoot*118);
            if(need>T+.10f*ability)continue;
            const bool quick=(squadPlan&64)&&mates>=3;
            const float q=T+(1-behind)*tune.intercept*(quick?.28f:.42f)+
                fmaxf(T-theirs+.15f,0)*(quick?1.15f:.8f) + setup*(1-ability);
            if(q<best){best=q;step=k;}
        }
    }
    // In duels cut off the ball before the projected meeting point.
    if (level >= 3 && !mates && !kickoff && role == FIRST && !danger)
        step = std::max(0, step - 3);
    const V3 meet = path.p[step];
    // The others take their places for where the ball is about to be, so that they turn back before it is past them
    const V3 next = role != FIRST && !kickoff && skill ? flat(path.p[7]) : ball;
    const float nextY = next.y * side;
    const float ballY = ball.y * side, ahead = (c.pos.y - ball.y) * side;  // ballY: -Y is our own goal line
    const float bx = ball.x > 0 ? 1.f : -1.f;
    V3 target;
    V3 shotWay;
    float arrive = 0;        // seconds to arrive in, or 0 for as fast as possible
    bool challenge = false, wait = false;
    float pace = -1;         // the speed to keep while shadowing

    // The post away from the ball, where the last one back can see all of it and whoever comes across
    const float backPost = -clampf(next.x * (lone ? .41f : .33f), -780, 780);
    // ---- What to do
    // An opponent has the ball and is coming: stay with it, between the ball and our goal, until a touch gets away from them
    // or the goal is near. With somebody behind to cover, this car can afford to go in sooner.
    int cover = 0;
    for (int i = 0; i < s.numCars; i++) cover += i != me && !s.cars[i].demoed && s.cars[i].team == c.team && (ball.y - s.cars[i].pos.y) * side > 600;
    const bool large=mates>=2&&skill>=2;
    if(large&&(squadPlan&2)&&role==SECOND&&!last&&!designated&&cover>=1&&!danger&&ballY>-3000) {
        home=false; // stay in the attacking rotation when someone already covers
        if(raid&&theirs+.2f<mine)raid=0;
    }
    // It has had its go and somebody covers: now and then it takes a big boost of theirs that is near, or takes out one of them, before it goes back
    static constexpr float RAID[BOT_SKILLS] = {8, 16, 24, 32, 38};
    if (went && role != FIRST && !raidRest && cover && !last && !kickoff && !danger && ballY > 0 && c.onGround) {
        raidRest = 200;
        if ((rng >> 11) % 100 < by(RAID) * (path.rush ? 1.7f : 1) * (large&&(squadPlan&2)? .35f:1.f)) raid = 75;
    }
    if (raid && (danger || !cover || ballY < -1500)) raid = 0;
    const bool independent = (profile>=17 && profile!=20) && skill>=2;
    const bool rush = !independent && path.rush > 0 && skill,
               calm = !independent && path.rush < 0 && skill;
    bool dribble = false;  // roll it along with soft touches while there is time for that, until a pass or a shot is on
    bool shadow = false;
    float loose = 9999;  // how far the ball is from the one on it
    if (role == FIRST && !kickoff && !danger && skill > 0 && ballY < 1800 && s.holder < 0) {
        for (int i = 0; i < s.numCars; i++)
            if (s.cars[i].team != c.team && !s.cars[i].demoed && path.reach[i] < theirs + .1f) loose = fminf(loose, len(s.cars[i].pos - s.ballPos));
        static constexpr float PATIENCE[BOT_SKILLS] = {9, .3f, .1f, -.05f, -.1f};  // how much sooner than us they have to be there
        const float room = len(ball - own);
        shadow = theirs + by(PATIENCE) - (mates ? .15f : .33f) * habit(H_PATIENT, lone) + cover * (lone ? .47f : .53f) * habit(H_COVER, lone) * tune.aggression < mine && room > (mates ? 2341 : 1771) * habit(H_ROOM, lone);
        if (ahead > -(lone ? 175 : 196) && theirs < mine + .56f * habit(H_CAUGHT, lone) && room > 1500) shadow = true;  // caught on the wrong side of it: get back first
        if (theirs > (lone ? 3.47f : 3.05f) || (loose > 1037 && mine < theirs + (lone ? .64f : .76f) * habit(H_LOOSE, lone))) shadow = false;
        if (theirs + (lone ? 2.81f : 3.32f) * habit(H_LATE, lone) < mine && room > 1500) shadow = true;
        // Already facing it, on the line to our goal: meeting them head on beats backing off
        if (ahead < -184 && dot(norm(ball - flat(c.pos)), c.rot.f) > .5f &&
            (profile<20 || mine < theirs+(cover?.75f:.22f))) shadow = false;
        if(profile>=20 && profile!=27 && skill>=2 && !cover && loose<450 && theirs+.25f<mine && room>2200)
            shadow=true;
    }
    // A team pinch: with a team-mate who can come in from the other side at the same moment, both agree on the time
    static constexpr float SQUEEZES[BOT_SKILLS] = {0, 32, 54, 79, 100};
    if (squeeze < 0 && !designated && skill && mates && !kickoff && !danger && !dodge && !flip && !air && s.holder < 0) {
        for (int j = 0; j < s.numCars; j++) if (j != me && !bots[j].human && s.cars[j].team == c.team && bots[j].squeeze == me && bots[j].squeezeIn > 0) { squeeze = int8_t(j); squeezeIn = bots[j].squeezeIn; squeezeSide = -bots[j].squeezeSide; squeezeAt = bots[j].squeezeAt; squeezeDir=bots[j].squeezePeerDir; squeezePeerDir=bots[j].squeezeDir; }
        if (squeeze < 0 && role == FIRST && !squeezeRest && ballY > (mates > 1 ? -3500 : -1500)) {
            squeezeDir=squeezePeerDir=V3();
            if(profile>=30 && skill>=2) {
                float best=-99;
                for(int ix=3;ix<24;ix++) {
                    const V3 p=path.p[ix];const float T=(ix+1)*BallPath::DT;
                    if(p.z>175||T>theirs+.22f)continue;
                    const V3 goalward=norm(flat(goal-p)), mineDir=norm(flat(p-c.pos));
                    if(dot(mineDir,goalward)<.12f)continue;
                    const float mineETA=travel(c,p-mineDir*125);
                    if(mineETA>T+.10f||mineETA<T-.68f)continue;
                    for(int j=0;j<s.numCars;j++){
                        const CarView& k=s.cars[j];
                        if(j==me||j==anchor||k.team!=c.team||k.demoed||bots[j].dodge||bots[j].air||bots[j].flip||
                           bots[j].squeeze>=0||!k.onGround||(bots[j].last&&(ballY<0||mates>1)))continue;
                        const V3 theirDir=norm(flat(p-k.pos));
                        if(dot(theirDir,goalward)<.05f||dot(mineDir,theirDir)>.46f||dot(mineDir,theirDir)<-.75f)continue;
                        const float peerETA=travel(k,p-theirDir*125);
                        if(peerETA>T+.10f||peerETA<T-.68f)continue;
                        if(bots[j].human && (path.going[j]<.72f||fabsf(peerETA-T)>.16f))continue;
                        const float q=1.2f-.42f*T-.65f*fabsf(mineETA-peerETA)+.25f*(dot(mineDir,goalward)+dot(theirDir,goalward));
                        if(q>best){
                            best=q;squeeze=int8_t(j);squeezeAt=p;squeezeIn=int(T*TICK_HZ);
                            squeezeDir=mineDir;squeezePeerDir=theirDir;
                            squeezeSide=dot(mineDir,V3(-goalward.y,goalward.x,0))>0?1.f:-1.f;
                        }
                    }
                }
            }
            for (int i = 3; i < 26 && squeeze < 0; i++) {
                const V3 p = path.p[i], to = norm(flat(goal - p));
                const float T = (i + 1) * BallPath::DT;
                if (p.z > (profile>=21?185:165) || T > theirs + (profile>=21&&cover?.32f:.15f)*ability) continue;
                for (float side : {-1.f, 1.f}) {
                    if (squeeze >= 0 || !inTime(c, p, squeezeWay(to, side), T)) continue;
                    for (int k = 0; k < s.numCars; k++) {
                        if (k == me || k==anchor || s.cars[k].team != c.team || bots[k].human || bots[k].dodge || bots[k].flip || bots[k].air ||
                            (bots[k].last && (ballY < 0 || (profile>=21&&mates>1))) || bots[k].squeeze >= 0 ||
                            !inTime(s.cars[k], p, squeezeWay(to, -side), T)) continue;
                        squeeze = int8_t(k); squeezeIn = int(T * TICK_HZ); squeezeSide = side; squeezeAt = p; squeezeDir=squeezePeerDir=V3();
                        break;
                    }
                }
            }
            if (squeeze >= 0 && (rng >> 12) % 100 >= by(SQUEEZES)) { squeeze = -1; squeezeRest = 60; }
            else if(profile>=30 && squeeze<0) squeezeRest=3;
        }
        // A player who is on the way to it does not have to know: it comes in from the other side as they get there
        for (int j = 0; j < s.numCars && squeeze < 0 && role != FIRST && !(last && ballY < 0) && !squeezeRest; j++) {
            const float T = path.reach[j] - .2f;  // people get there sooner than that
            if (j == me || !bots[j].human || s.cars[j].team != c.team || path.going[j] < .4f || T < .4f || T > 2.5f) continue;
            const V3 p = path.p[int(T / BallPath::DT)], to = norm(flat(goal - p)), way = norm(flat(p - s.cars[j].pos));
            const float side = to.x * way.y - to.y * way.x > 0 ? -1.f : 1.f;
            if (p.z > 165 || dot(way, to) < .1f || dot(way, squeezeWay(to, side)) > .5f || !inTime(c, p, squeezeWay(to, side), T)) continue;
            squeeze = int8_t(j); squeezeIn = int(T * TICK_HZ); squeezeSide = side; squeezeAt = p; squeezeDir=squeezePeerDir=V3();
            if ((rng >> 12) % 100 >= by(SQUEEZES)) { squeeze = -1; squeezeRest = 60; }
        }
    }
    if (squeeze >= 0 && bots[squeeze].human) {  // their pace is the one that counts
        const float T = fmaxf(path.reach[squeeze] - .2f, 0);
        squeezeIn = int(T * TICK_HZ);
        squeezeAt = path.p[std::clamp(int(T / BallPath::DT), 0, BallPath::N - 1)];
        if (path.going[squeeze] < .3f || squeezeAt.z > 200 || path.reach[squeeze] > 3) squeeze = -1;
    }
    if (squeeze >= 0 && (danger || squeezeIn < -(profile>=30 ? arcade::SQUEEZE_LATE : 10) || s.holder >= 0 || s.cars[squeeze].demoed || !c.onGround || s.cars[squeeze].team != c.team || (!bots[squeeze].human && bots[squeeze].squeeze >= 0 && bots[squeeze].squeeze != me))) { squeeze = -1; squeezeRest = 30; }
    const Bot* faker = kickoff && opener >= 0 && bots[opener].ruse ? &bots[opener] : nullptr;
    if (ruse == R_MISS) {
        const V3 aside(-spot.y, spot.x, 0), gap = ball - flat(c.pos);
        const float past = dot(c.vel, aside) * len(gap) / fmaxf(dot(c.vel, spot), 500) - dot(gap, aside);  // the side it would pass on anyway
        target = len(gap) > 1300 ? ball : ball + aside * (past < 0 ? -210.f : 210.f) + spot * 200;
    } else if (ruse == R_BUMP) {
        float back = -1e9f;
        for (int i = 0; i < s.numCars; i++) {
            const CarView& k = s.cars[i];
            if (k.team == c.team || k.demoed || k.pos.y * side < back) continue;
            back = k.pos.y * side;
            target = flat(path.where(s, bots, c.team, i, fminf(len(k.pos - c.pos) / 2200, 1)));
        }
        if (back < -1e8f || back < c.pos.y * side) { ruse = R_NONE; target = V3(0, -side * 1500, 0); }
    } else if (faker && role == SECOND) {
        // Where the other side's hit sends it: from the sides rather wide, else down the middle
        target = fabsf(faker->spot.x) > .3f ? V3(faker->spot.x * 1.25f, faker->spot.y, 0) * -1250 : V3(0, faker->spot.y * -1200, 0);
        wait = true;
    } else if (kickoff && role != FIRST) {
        // Second follows up for the loose ball, third collects a corner boost
        target = role == SECOND ? V3(0, -side * 1500, 0) : V3(c.pos.x > 0 ? 2250 : -2250, -side * .8f * Y, 0);
        wait = role == SECOND;
    } else if (role == FIRST && !shadow) {
        challenge = true;
        arrive = (step + 1) * BallPath::DT;
        V3 at = goal;
        float lift = 0;
        if (!danger && !kickoff && skill) {
            const bool committed = dodge || air;
            if (!committed && (!planTicks || len(flat(meet-planFrom)) > 550 ||
                    (pass >= 0 && s.cars[pass].demoed))) {
                const AttackPlan pick=attackPlan(s,path,bots,me,meet,arrive,level,cover,calm);
                planTarget=pick.target; planFrom=meet; planValue=pick.value;
                pass=int8_t(pick.receiver); bumperPlan=int8_t(pick.bumper);
                toPlayer=pass>=0 && bots[pass].human;
                if(pass>=0) given=flat(planTarget);
                planTicks=uint8_t(std::max(mates>=3?4:2,int(10-8*ability)));
            }
            else if(!planTicks && committed && len(planTarget)<1) planTarget=goal;
            at=planTarget;
            viaBumper=bumperPlan>=0;
            if(viaBumper) lift=bumperPlan>=arcade::WALL_BUMPERS ? 0.f : at.z;
            if(profile>=10 && pass<0 && !viaBumper && !dodge && !air) {
                const float T=(step+1)*BallPath::DT;
                auto place=[&](int k){return k<3 ? V3((k-1)*(GOAL_X-170),side*(Y+40),0) : V3((k==3?-1:1)*2700,meet.y+side*3000,0);};
                auto worth=[&](int k){
                    Snapshot then=s; BallPath p;
                    then.ballPos=meet; then.bumpers.by=int8_t(c.team);
                    const V3 way=norm(norm(flat(place(k)-meet))*1900-flat(path.v[step])*.7f), run=norm(flat(meet-c.pos));
                    then.ballVel=path.v[step]*.5f+way*(1019+(lone?.66f:.56f)*len(flat(c.vel)));
                    then.ballVel.z=250;
                    for(int i=0;i<s.numCars;i++) then.cars[i].pos=i==me?meet-way*130:path.where(s,bots,c.team,i,fminf(T,1.2f));
                    then.cars[me].vel=way*1400;
                    predictBall(then,p);timeCars(then,p,level);
                    return (judge(learned,then,p,c.team))-(lone?.27f:.32f)*habit(H_RUN,lone)*(1-dot(run,way));
                };
                const int k=(look=(look+1)%10)&1?look/2:choice;
                const float q=worth(k);
                if(k==choice)chosen=q;else if(q>chosen+.025f){choice=int8_t(k);chosen=q;}
                at=place(choice);
            } else {choice=1;chosen=-1;}
        } else {
            pass=-1; bumperPlan=-1; viaBumper=false; planTicks=0;
            if (meet.y*side>Y-2144 && fabsf(meet.x)>1700 && mates) at={0,side*(Y-1744),0};
        }
        at=flat(at);
        // The ball keeps some of the way it was going, so the push has to make up for that
        dribble = calm && pass < 0 && !viaBumper && !danger && !kickoff && !chased && theirs > mine + (cover ? -.1f : .1f) && meet.y * side < Y - 2700 && path.p[step].z < 230;
        if(profile==22 || profile==24 || profile==28) dribble |= skill>=2 && pass<0 && !viaBumper && !kickoff && !danger &&
            theirs>mine+.7f && meet.z<140 && len(flat(s.ballVel))<950 && len(flat(meet-c.pos))<1150 &&
            ballY>0 && ballY<Y-2600 && dot(norm(flat(c.vel)),norm(flat(goal-ball)))>.65f;
        const V3 shot = norm(norm(flat(at - meet)) * 2482 - flat(path.v[step]) * clampf(level * .5f - .2f, 0, .8f));
        shotWay = shot;
        intent = pass < 0 && !viaBumper && fabsf(at.y) > Y ? V3(at.x, side * Y, air && airHigh > 1000 ? 1250 : 330) : at + V3(0, 0, lift);
        static constexpr float ASTRAY[BOT_SKILLS] = {100, 74, 43, 11, 0};
        if ((rng >> 20) % 10 == 0) aim = rnd() * fmaxf(by(ASTRAY), 0);
        const V3 lateral(-shot.y, shot.x, 0), to = flat(meet - c.pos);
        const float along = dot(to, shot), across = dot(to, lateral), d = len(to);
        target = meet - shot * 93 + lateral * aim;
        if (kickoff) {
            // With support behind us, approach across the centre of the ball.
            const float offset = level >= 3 && mates >= 2 ? (c.pos.x > 0 ? -75.f : 75.f) : 0.f;
            target = V3(offset, -side * 60, 0);
        }
        else if (danger && path.goalTime < .47f) {
            // Get in the way first, and hit it from the goal side
            target = meet + norm(flat(own - meet)) * 80;
        } else if (chased && (along < 0 || dot(to, c.rot.f) < 0 || dot(c.vel, norm(flat(own - meet))) > 300)) {
            target = meet;  // no time to go round it
            // but past it on the goal's side, so that it does not knock it in itself
            if (dot(norm(to), norm(flat(own - meet))) > .5f && !(path.goal == c.team && path.goalTime < 1)) {
                const V3 home = norm(flat(own - meet)), aside(-home.y, home.x, 0);
                target = meet + aside * copysignf(130, dot(flat(c.pos - meet), aside)) + home * 60;
            }
        } else if (along < 0) {
            // When a defender will reach it first, challenge from the side rather than taking a huge loop.
            if(((profile>=5 && profile<10)||(large&&(squadPlan&(8|64)))) && skill>=2 && theirs<mine+.5f && ballY<Y-900 && (cover||ballY>0))
                target=meet-shot*95-lateral*copysignf(155,across);
            else target=meet-shot*((lone?1277:1151)*habit(H_LOOP,lone))-lateral*copysignf((lone?717:632)*habit(H_ASIDE,lone),across);
        } else {
            float setup=clampf(d*(pass<0?.22f:.33f)*habit(H_SETUP,lone)-(lone?179:199),0,pass<0?(lone?1017:878):1200);
            if(((profile>=5 && profile<10) || profile>=25 || (large&&(squadPlan&(8|64)))) && skill) {
                const float facing=dot(norm(flat(c.rot.f)),norm(to));
                setup*=clampf(.72f+.28f*(1-facing),.58f,1.20f);
                if(theirs<arrive+.18f) setup*=.45f;
                // At contact, steer at the ball's actual reachable side rather than an offset that can go past it.
                if(d<450 && facing>.65f) setup*=.25f;
            }
            target=target-shot*setup;
        }
        if (dribble) pace = clampf(dot(s.ballVel, shot) + 220 + fmaxf(d - 250, 0) * 1.1f, 500, 2000);
        if (fabsf(target.y) > Y - 100 && fabsf(target.x) > 700) target.y = copysignf(Y - 100, target.y);
    } else if (shadow) {
        // They get there first: stay between the ball and our goal and wait for the touch
        const V3 at = flat(path.p[3]), post(clampf(at.x * .3f, -500, 500), own.y, 0), back = norm(post - at);
        const float coming = dot(flat(s.ballVel), back);
        const float gap = fminf(clampf((profile>=25 ? 850.f : 638.f) * habit(H_GAP, lone) + coming * (profile==26?.55f:.71f),
            650, (lone ? (profile==26?2000:2940) : 2598)), len(post - at) * .77f);
        target = at + back * gap;
        pace = coming + dot(target - c.pos, back) * (lone ? 1.94f : 1.68f) * habit(H_PACE, lone);  // as fast as the ball, plus what it takes to be in place
        if (dot(c.vel, back) > 300 || pace > 500) {  // keep rolling back with it instead of turning round
            target = target + back * clampf(pace * .5f, 600, 900);
            if (fabsf(target.y) > Y - 80) target.y = copysignf(Y - 80, target.y);
        } else wait = true;
    } else if (role == SECOND) {
        if (nextY > Y - 3544) target = V3(-bx * 452, side * fminf(nextY - 2672, Y - 3844), 0);     // edge of the box, for the pass
        else if (last && nextY < 0) target = V3(backPost, -side * fminf(Y - 400, 4318 - nextY), 0);
        else if (nextY < 3544 - Y) target = V3(-bx * 500, -side * (Y - 2100), 0);              // where a clearance goes, as somebody has the far post
        else if (mates == 2 && !last) {
            // Give the challenger a diagonal outlet on the weak side. Leave the
            // deep defender free to cover the goal if possession changes.
            target = V3(-bx * 1300, next.y - side * (2700 * tune.spacing * habit(H_SPACE, lone) - 600 * ability), 0);
        }
        else target = V3(last ? backPost * clampf(1.2f - nextY / 3000, 0, 1) : next.x * .41f, next.y - side * (3817 * tune.spacing * habit(H_SPACE, lone) - 600 * ability), 0);
        if(large&&(squadPlan&4)&&!danger&&!last&&cover>0&&ballY>-2500&&wing<=1) {
            const float gap=2000+500*(1-ability);
            target=V3(next.x*.40f,next.y-side*gap,0);
            target.y=clampf(target.y,-Y+1100,Y-1250);
        }
        if (wing > 1 && fabsf(nextY) < Y - 2100) {  // the wings: the far one first, then the near one, each deeper than the one before
            const float out = wing == 2 ? -bx : bx;
            target = V3(out * 2300, next.y - side * (1900 + 900 * (wing - 1)), 0);
            target.y = clampf(target.y, 500 - Y, Y - 500);
        }
        // While its own side has the ball: wherever around it a pass can come through and a shot can follow
        float ours = 99;
        for (int i = 0; i < s.numCars; i++) if (s.cars[i].team == c.team && !s.cars[i].demoed) ours = fminf(ours, path.reach[i]);
        if (skill && ours < theirs - (calm ? .15f : .3f) && !danger && ballY > (last ? -871 : -3739)) {
            const V3 from = flat(path.p[std::clamp(int(ours / BallPath::DT), 0, 12)]);
            const bool covered = mates > 1;
            int on = -1;  // who has it, and roughly which way they will send it
            for (int i = 0; i < s.numCars; i++) if (i != me && s.cars[i].team == c.team && !s.cars[i].demoed && path.reach[i] <= ours) on = i;
            const V3 run = on < 0 ? V3(0, side, 0) : norm(norm(from - flat(s.cars[on].pos)) + V3(0, side * .3f, 0));
            float best = -9;
            V3 pick;
            for (int k = 0; k < 15; k++) {
                static constexpr float OUT[5] = {-2600, -1500, 0, 1500, 2600}, ON[3] = {700, -850, -1800};
                V3 p = k ? V3(from.x + OUT[k % 5], from.y + side * ON[k / 5] * tune.spacing * habit(H_SPACE, lone), 0) : spot;
                if (!covered) p.y = side * fminf(p.y * side, from.y * side - 700 - 500*(1-ability));  // nobody behind: not past the ball
                const float d = len(p - from);
                if (fabsf(p.x) > halfWidth(p.y) - 550 || fabsf(p.y) > Y - 900 || d < 1100 || d > 4600) continue;
                const V3 to = p + V3(0, side * clampf(RUN * d / PASS_SPEED, 350, 1800), 0);  // where it would run onto the ball
                float q = chance(s, c.team, to) * (.35f + .65f * lane(s, path, bots, c.team, from, to)) - len(p - flat(c.pos)) / 12919 - (1 - dot(run, norm(to - from))) * .25f;
                if (!k) q += .08f;  // stick with it
                if(large&&(squadPlan&4)&&wing>1) {
                    const float desired=wing==2?-bx:bx;
                    q+=.18f*clampf(p.x*desired/2300,-1,1);
                }
                for (int i = 0; i < s.numCars; i++) if (i != me && s.cars[i].team == c.team && len(flat(path.where(s, bots, c.team, i, 1)) - p) < 1503) q -= .16f;
                if (q > best) { best = q; pick = p; }
            }
            if (best > -9) target = spot = pick;
        } else spot = V3(9999, 0, 0);
        wait = true;
        // A pass is about to come this way: off already, to be there when the ball is
        for (int i = 0; i < s.numCars; i++)
            if (i != me && bots[i].pass == me && s.cars[i].team == c.team && path.reach[i] < 1) {
                target = flat(bots[i].given);
                pace = clampf(len(target - flat(c.pos)) / (path.reach[i] + len(target - flat(s.ballPos)) / PASS_SPEED), 300, 2200);
                wait = false;
            }
    } else {
        target = V3(backPost, side * fmaxf(nextY - 5880, -(Y - 400)), 0);
        wait = true;
    }
    // Keep one keeper in the protected box, with field defenders screening outside it.
    // The keeper can leave its post for a genuine catch or save; other cars enter only on emergency.
    if(anchor>=0 && !kickoff && !ruse) {
        const bool ballInBox=arcade::inBox(c.team,s.ballPos,60);
        if(designated && role!=FIRST && !(danger || (keeperReady&&ballInBox)) && (last||occupied)) {
            // Stay within reach of both posts until a shot requires a save.
            if (holdCentre) target = V3(clampf(next.x * .15f, -550, 550), -side * (Y - 1100), 0);
            else target=V3(backPost, -side*(Y-(ballY> -2300?1550.f:750.f)),0);
            role=THIRD;last=true;home=false;
            challenge=shadow=false;wait=true;pace=-1;
            pass=-1;viaBumper=false;bumperPlan=-1;raid=0;squeeze=-1;
        } else if(!designated && !mayEnter) {
            const bool blockingKeeper=arcade::inBox(c.team,target,100);
            if(blockingKeeper && occupied) {
                const float screenY=side*(arcade::KEEP_DEPTH+arcade::KEEP_POINT+320-Y);
                const float x=clampf(role==FIRST ? ball.x*.65f : mates>=3 ? target.x : -bx*1700.f,-2180,2180);
                target=V3(x,screenY,0); challenge=false;shadow=false;wait=true;pace=-1;
                pass=-1;viaBumper=false;bumperPlan=-1;squeeze=-1;
            }
        }
    }
    // A committed pass overrides generic support/boost routes, but not emergency defense.
    bool receiving = false;
    if(!danger && !kickoff && role!=FIRST && !raid && !home && !designated)
        for(int k=0;k<s.numCars;k++) if(k!=me && s.cars[k].team==c.team && !s.cars[k].demoed &&
                ((bots[k].pass==me && path.reach[k]<1.5f) || (profile>=10 && bots[k].receiver==me && bots[k].receiveLeft)) && (!last||cover||ballY>500)) {
            target=flat(bots[k].given);
            if(!mayEnter && arcade::inBox(c.team,target,200)) continue;
            if(bots[k].receiveLeft && bots[k].receiver==me && dot(norm(flat(s.ballVel)),norm(flat(bots[k].given-s.ballPos)))>.35f) {
                const int ix=std::clamp(int(path.reach[me]/BallPath::DT)-1,0,BallPath::N-1);
                if(len(flat(path.p[ix]-target))<1800) target=flat(path.p[ix]);
            }
            const float duration=path.reach[k]+len(flat(target-s.ballPos))/PASS_SPEED;
            pace=clampf(len(flat(target-c.pos))/fmaxf(duration,.1f),300,2200);
            wait=false; receiving=true; break;
        }
    // Caught on the wrong side of the ball, or about to be: back as fast as it can, boosting through the turn already
    const float past = fmaxf(ahead, (c.pos.y - next.y) * side);
    const bool attackSupport = (profile>=21 || (large&&(squadPlan&4))) && skill>=2 && !last && !home && cover>0 &&
        role==SECOND && !danger && ballY>-2500 && spot.x<9000 && len(flat(spot-s.ballPos))<4800;
    const bool late = skill && !designated && role != FIRST && !kickoff && !raid && !receiving && !attackSupport && past > -640 && ballY > 1350 - Y && s.holder < 0, race = late && c.boost > 25;
    if (raid) {
        float best = cover > 1 || mates == 1 ? 2600 : 1900;  // further with another one on the way
        V3 to;
        bool steal = false;
        for (int i = 0; i < WALL_PADS && c.boost < 150; i++) {
            const V3 p = flat(physics::padPos(i));
            const float d = len(p - flat(c.pos)) * (dot(norm(p - flat(c.pos)), c.rot.f) < 0 ? 1.5f : 1);
            if (s.pads >> i & 1 && physics::padBig(i) && physics::padPos(i).z < 200 && p.y * side > 500 && d < best) { best = d; to = p; steal = true; }
        }
        for (int i = 0; i < s.numCars && !steal && c.boost > 40; i++) {
            const CarView& k = s.cars[i];
            const V3 at = flat(path.where(s, bots, c.team, i, fminf(len(k.pos - c.pos) / 2300, 1))), way = at - flat(c.pos);
            const float d = len(way) * (1.6f - .6f * dot(norm(way), c.rot.f));
            if (k.team != c.team && !k.demoed && k.pos.z < 150 && d < best) { best = d; to = at; }
        }
        if (len(to) > 1) { target = to; wait = false; pace = -1; } else raid = 0;
    }
    // A double tap: the ball is about to come back off their backboard, high up. With boost to spare it drives to where that will be, as
    // fast as it takes, and flies up to knock it in
    static constexpr float TAPS[BOT_SKILLS] = {0, 25, 54, 81, 100};
    int tapAt = -1;
    if (skill && role == FIRST && !kickoff && !danger && s.holder < 0 && c.onGround && !dodge && !flip && c.boost > 40) {
        int back = -1;
        for (int i = 0; i < BallPath::N - 1 && back < 0; i++)
            if (path.p[i].y * side > Y - 700 && path.p[i].z > GOAL_Z - 150 && (i ? path.v[i - 1] : s.ballVel).y * side > 200 && path.v[i].y * side < 0) back = i;
        float best = 9;
        for (int i = std::max(back, 3); back >= 0 && i < BallPath::N; i++) {
            const V3 p = path.p[i];
            const float T = (i + 1) * BallPath::DT, d = len(flat(p - c.pos));
            if (p.z < 280 || p.z > 1500 || (goal.y - p.y) * side < 260) continue;
            const float need = d / fmaxf(T - .15f, .1f), turn = fabsf(atan2f(dot(p - c.pos, c.rot.r), dot(p - c.pos, c.rot.f)));
            if (need > (c.boost > 70 ? 2150 : 1900) || turn > 1.2f + T * .3f) continue;
            const float worth = fabsf(p.z - 650) / 900 + fabsf((goal.y - p.y) * side - 900) / 1800 + T * .25f + fabsf(p.x) / 2500;
            if (worth < best) { best = worth; tapAt = i; }
        }
        if (tapAt >= 0 && !tap && !tapRest) { if ((rng >> 10) % 100 < by(TAPS)) tap = 120; else tapRest = 90; }
    }
    if (tapAt < 0 || !tap) tapAt = -1;
    else {
        const V3 p = path.p[tapAt], at = meetAt(F_HIT, p, norm(goal + V3(0, 0, 250) - p), side);
        const float T = (tapAt + 1) * BallPath::DT;
        target = flat(at);
        intent = V3(0, side * Y, 330);
        pace = clampf(len(flat(target - c.pos)) / T, 500, 2300);
        challenge = shadow = wait = false;
    }
    // A goalkeeper with a shot coming catches it: straight into its way, with no flip
    static constexpr float INSTINCT[BOT_SKILLS] = {25, 60, 85, 100, 100};
    const bool grab = mayEnter && nerve < by(INSTINCT) && danger && s.holder < 0 && !kickoff && (c.keeper || (cover == 0)) && arcade::inBox(c.team, c.pos, 500);
    bool backwards = false;
    // The last one back, with the ball coming up from behind: ahead of it into the box, stop in its way there and catch it
    float brake = -1;
    if (chased && role == FIRST && !cover && s.holder < 0 && ahead < -100 && dot(norm(ball - flat(c.pos)), c.rot.f) < .5f) {
        V3 stop;
        float when = -1;
        const float line = Y - 850;
        for (int i = 0; i < BallPath::N && when < 0; i++) if (path.p[i].y * side < -line) { stop = path.p[i]; when = (i + 1) * BallPath::DT; }
        if (when < 0) {  // later than it looked ahead, if it keeps rolling
            const V3 p = path.p[BallPath::N - 1], v = path.v[BallPath::N - 1];
            if (v.y * side < -600) { const float t = (-line - p.y * side) / (v.y * side); stop = p + v * t; when = BallPath::N * BallPath::DT + t; }
        }
        if (when > 0 && fabsf(stop.x) < arcade::KEEP_X && stop.z < 420) {
            challenge = true;
            shadow = wait = false;
            pace = -1;
            target = flat(stop);
            brake = when;
        }
    }
    if (grab && brake < 0) {
        challenge = true;
        wait = false;
        target = flat(path.p[std::clamp(int(path.goalTime / BallPath::DT) - 1, 0, BallPath::N - 1)]);  // where it goes in, if it gets to nothing sooner
        float in = 0;
        if (save(s, path, c, target, in)) return;
        if (in > 0) {  // as fast as it takes. Boost costs nothing here
            const float far = len(flat(target - c.pos));
            pace = far < 80 ? 0 : clampf(far / fmaxf(in - .1f, .05f) * 1.2f, 300, 2300);
        }
        backwards = dot(target - c.pos, c.rot.f) < -60 && len(flat(target - c.pos)) < 900 && speed < 900;
    }
    // Heading for the ball and roughly the right way: straight through its middle, for one of the practised shots
    static constexpr float TRICKS[BOT_SKILLS] = {8, 25, 49, 75, 100};  // how often it would rather make a shot with a colour of its own
    V3 contact;
    float left = 9, off = 0, close = 0;  // seconds to it, how far off the middle, and how fast they meet
    bool straight = false;
    // Experienced bots keep the planned intercept. The late straight-line
    // override pulls them off their approach and commits them to an early flip.
    if (level < 3 && challenge && !grab && !dribble && c.onGround && speed > 450 && (kickoff ? style < .6f * by(TRICKS) : style < by(TRICKS))) {
        left = .5f;
        for (int k = 0; k < 4; k++) {
            const float f = clampf(left / BallPath::DT - 1, 0, BallPath::N - 2);
            contact = left < BallPath::DT ? s.ballPos + s.ballVel * left : lerp(path.p[int(f)], path.p[int(f) + 1], f - int(f));
            left = fmaxf(len(flat(contact - c.pos)) - 128, 1) / fmaxf(len(flat(c.vel)), 600);
        }
        const V3 way = norm(flat(c.vel)), to = norm(flat(contact - c.pos));
        off = dot(contact - c.pos, V3(-way.y, way.x, 0));
        close = dot(c.vel - s.ballVel, way);
        straight = (pass < 0 || dot(way, norm(flat(shotWay))) > .9f) && left < 1.5f && close > 400 && contact.z < 335 && dot(way, to) > 1 - fminf(.05f + left * left * .3f, .4f) &&
                   dot(to, shotWay) > (danger ? .2f : viaBumper ? .96f : ballY < 0 ? .2f : profile>=25 ? .62f : .3f);
        if (straight) target = contact;
    }
    if (!designated && !challenge && !kickoff && !shadow && !ruse && !raid && !receiving && tapAt < 0) {
        // Coming back past the ball: swing out on the far side, clear of team-mates and the play
        if (!attackSupport && past > -270 && ballY > 2144 - Y) {
            const float lane = skill == 0 ? 0 : -bx * clampf(1300 + fabsf(ball.x) * .35f, 1300, 2400);
            target = V3(lane, next.y - side * 1300, 0);
            wait = false;
        }
        target.y = clampf(target.y, -(Y - 60), Y - 60);
        // Boost on the way, if it costs little. Big pads are worth it for longer, now that a tank holds 200
        const bool team = skill >= 2;
        if (!attackSupport && !(last&&mates>=3&&theirs<mine+.4f) && c.boost < (team ? 121 : 80) && !(danger && path.goalTime < 2)) {
            const float direct = len(flat(target - c.pos));
            float best = (c.boost < 35 ? 1142 : c.boost < 80 ? (lone ? 765 : 675) : 352) * .87f;
            V3 pick = target;
            for (int i = 0; i < WALL_PADS; i++) {
                if (!(s.pads >> i & 1)) continue;
                const V3 p = physics::padPos(i);
                const bool big = physics::padBig(i);
                if (!big && c.boost >= 80) continue;
                // Never ahead of the play, except for the second car, which takes the boost the other side needs
                const bool steal = team && big && role == SECOND && p.y * side > 100 && ballY > 300 && ballY < Y - 1944 && !danger;
                if ((p.y - ball.y) * side > (steal ? 1800 : ballY > Y - 3544 ? -1200 : -300)) continue;
                float cost = len(flat(p - c.pos)) + len(flat(target - p)) - direct;
                if (big) {
                    cost = cost * .46f - (steal ? 1421 : 178);
                    for (int k = 0; team && k < s.numCars; k++) {  // leave it to a team-mate who needs it more and is about as near
                        const CarView& m = s.cars[k];
                        if (k != me && m.team == c.team && !m.demoed && m.boost + 30 < c.boost && len(flat(p - m.pos)) < len(flat(p - c.pos)) + 700) cost += 900;
                        // or has said that it is on its way there
                        else if (k != me && m.team == c.team && !m.demoed && !bots[k].human && len(flat(bots[k].aimAt - p)) < 60 && len(flat(p - m.pos)) < len(flat(p - c.pos))) cost += 900;
                    }
                } else if (dot(norm(flat(p - c.pos)), c.rot.f) < .3f) cost += 500;
                if (cost < best) { best = cost; pick = p; }
            }
            if (len(pick - target) > 1) { target = flat(pick); wait = false; }
        }
    }

    // A ball on a side wall or just off it: up there on the wheels, which costs no boost
    float offWall = 0;  // how far off the wall the ball will be
    V3 inWall;          // and the way into that wall
    bool climb = false;
    if (skill && role == FIRST && challenge && !grab && !kickoff && !dodge && brake < 0 && c.onGround && s.holder < 0) {
        const float T = climbTo(c, path, side, danger, arrive, target, offWall, inWall);
        climb = T > 0;
        if (climb) { pace = clampf(len(target - c.pos) / T * 1.15f, 700, 2000); straight = wait = false; }
    }

    // In dense teams, offset overlapping support destinations rather than forcing
    // every supporter into a predetermined lane. Never derail an active receiver.
    if(mates>=3 && !kickoff && role==SECOND && !receiving && !home && !raid && !danger && !designated) {
        V3 away;
        const float gap=mates>=4?1650.f:1400.f;
        for(int j=0;j<s.numCars;j++) {
            if(j==me||s.cars[j].team!=c.team||s.cars[j].demoed||j==anchor||bots[j].role==FIRST)continue;
            const V3 other=flat(path.where(s,bots,c.team,j,.65f));
            const V3 delta=flat(target-other);
            const float d=len(delta);
            if(d<gap)away+=(d>50?delta*(1/d):V3(j<me?1.f:-1.f,0,0))*(gap-d);
        }
        target=target+away*.70f;
        target.x=clampf(target.x,-halfWidth(target.y)+400,halfWidth(target.y)-400);
    }

    // Final lane guard after boost-pad and recovery routing.
    if(anchor>=0 && !mayEnter && !kickoff && s.holder!=me && arcade::inBox(c.team,target,125)) {
        target.y=side*(arcade::KEEP_DEPTH+arcade::KEEP_POINT+340-Y);
        target.x=clampf(target.x,-2200,2200);
        challenge=false;wait=!arcade::inBox(c.team,c.pos,0);pace=wait?-1:1450;climb=false;straight=false;
    }
    // ---- Driving
    if (flip || again) return;
    if (dash) return;
    if (squeeze >= 0) {  // to the ball at the agreed moment, from its own side
        auto when = [&](float T) {
            const float f = clampf(T / BallPath::DT - 1, 0, BallPath::N - 2);
            const int i = int(f);
            return T < BallPath::DT ? s.ballPos + s.ballVel * fmaxf(T, 0) : lerp(path.p[i], path.p[i + 1], f - i);
        };
        if (len(when(squeezeIn * TICK_DT) - squeezeAt) > (profile>=30 && squeezeIn<=12?560:300)) { squeeze = -1; squeezeRest = 20; return; }  // somebody else hit it
        // The proposer and receiver share one deadline. Do not independently postpone it every look.
        float most = travel(c, squeezeAt);
        if(profile>=21 && !bots[squeeze].human && squeezeIn>14) {
            const float peer=travel(s.cars[squeeze],squeezeAt);
            const float need=fmaxf(most,peer);
            if(need > squeezeIn*TICK_DT && need < squeezeIn*TICK_DT+.16f)
                squeezeIn=std::min(squeezeIn+8,int(need*TICK_HZ));
        }
        if (!bots[squeeze].human && bots[squeeze].squeeze == me)
            squeezeIn = std::min(squeezeIn, bots[squeeze].squeezeIn);
        const float T = fmaxf(squeezeIn * TICK_DT, .02f);
        const V3 p = squeezeAt = when(T), to = norm(flat(goal - p));
        const V3 mineTo = flat(p - c.pos), in = len(squeezeDir)>.5f ? squeezeDir : squeezeWay(to, squeezeSide);
        const float far = len(mineTo);
        const V3 d = flat(p) - in * (len(squeezeDir)>.5f ? clampf(far*.35f-130,0,400) : squeezeRun(far)) - flat(c.pos);
        const float ang = atan2f(dot(d, c.rot.r), dot(d, c.rot.f));
        const bool sprint = most > T - .07f;  // hang back, then go in as fast as the other one
        const float fast = sprint ? 2300 : clampf((far - 135) / T*(profile>=21? .87f:1.f),350,2200);
        aimAt = c.pos + d;
        gain = 5;
        out.steer = clampf(ang * gain, -1, 1);
        out.throttle = far < 260 ? 1 : clampf((fast - speed) / 120, -1, 1);
        out.boost = c.boost > 0 && fabsf(ang) < .3f && !c.supersonic && sprint;
        return;
    }
    if (air && flight == F_SAVE && (!danger || s.holder >= 0)) air = 0;  // no longer needed
    if (!c.onGround) {
        aimAt = target;
        if (air && flight != F_BOOMER) {  // keep the meeting point fresh while flying
            const float f = clampf(airLeft / BallPath::DT - 1, 0, BallPath::N - 2);
            const int k = int(f);
            const V3 p = airLeft < BallPath::DT ? s.ballPos + (path.p[0] - s.ballPos) * fmaxf(airLeft / BallPath::DT, 0) : lerp(path.p[k], path.p[k + 1], f - k);
            if (flight == F_SAVE) airWay = norm(path.v[k]);
            else if (flight != F_PINCH) airWay = norm((pass>=0 || viaBumper ? intent : goal + V3(0, 0, airHigh)) - p);
            airTarget = meetAt(flight, p, airWay, side);
            // The ball does not always do as expected. When this can no longer work, it looks for another moment to meet it
            if (skill >= 2 && (flight == F_HIT || flight == F_SAVE) && air > 24 && airLeft > .15f && (air >> 2) % 2 == 0 && !foresee(c, path, s.ballPos, flight, airWay, airLeft, false).r.hit)
                for (int k = 1; k < 13; k++) {
                    const float T = airLeft + (k & 1 ? 1 : -1) * ((k + 1) / 2) * .1f;
                    if (T < .15f || T > 3) continue;
                    const V3 at = path.p[std::clamp(int(T / BallPath::DT) - 1, 0, BallPath::N - 1)], way = norm(goal + V3(0, 0, airHigh) - at);
                    if (at.z < 200 || !foresee(c, path, s.ballPos, flight, way, T, false).r.hit) continue;
                    airLeft = T;
                    airWay = flight == F_SAVE ? norm(path.v[std::clamp(int(T / BallPath::DT) - 1, 0, BallPath::N - 1)]) : way;
                    airTarget = meetAt(flight, at, airWay, side);
                    break;
                }
        }
        // Still up there with boost to spare: on to the next place where the ball can be met
        if (!air && skill >= 2 && (role == FIRST || danger) && c.boost > 12 && c.pos.z > 250 && s.holder < 0 && theirs > .4f)
            for (int i = 2; i < 16; i++) {
                const V3 p = path.p[i], way = norm(goal + V3(0, 0, 250) - p), at = meetAt(F_HIT, p, way, side);
                const float T = (i + 1) * BallPath::DT;
                if (p.z < 330 || (goal.y - p.y) * side < 300) continue;
                const V3 push = (at - (c.pos + c.vel * T + V3(0, 0, -325 * T * T))) * (2 / (T * T));
                const float turn = acosf(clampf(dot(norm(push), c.rot.f), -1, 1)) * .3f, burn = T - turn;
                if (burn < .1f || dot(push, push) * T * T > 900 * 900 * burn * burn || len(push) / THRUST * T * 33.3f > c.boost) continue;
                if (dot(c.vel + push * T - path.v[i], way) < 100) continue;
                takeOff(c, F_HIT, at, way, T);
                airHigh = 250;
                air = 31;  // past the jump
                twice = false;
                break;
            }
        return;
    }
    if (air > 30) air = 0;
    if (!kickoff) {  // in and out of a goal through the middle of its mouth, clear of the posts
        const float end = c.pos.y + (fabsf(c.pos.y) < Y - 60 ? target.y : 0) > 0 ? 1.f : -1.f, from = c.pos.y * end - Y, to = target.y * end - Y;
        if ((from > -60 && to < 0 && fabsf(c.pos.x) < GOAL_X + 40) || (from < 0 && to > 60)) {
            const float across = lerpf(c.pos.x, target.x, clampf((from + 150) / (from - to), 0, 1));
            if (fabsf(across) > GOAL_X - 170) target = {clampf(across, 230 - GOAL_X, GOAL_X - 230), end * (Y - 260), 0};
        }
    }
    V3 d = target - c.pos;
    float dist = len(flat(d));
    if (wait && dist < 500) { d = ball - c.pos; if (len(flat(d)) > 100) dist = fminf(dist, 500); }  // in place: turn to face the ball
    const float ang = atan2f(dot(d, c.rot.r), dot(d, c.rot.f));
    aimAt = c.pos + d;
    gain = straight ? 9.18f : profile>=5 && profile<10 && skill>=2 ? 2.65f : 2.09f;
    out.steer = clampf(ang * gain, -1, 1);
    static constexpr float PEDAL[BOT_SKILLS] = {.90f, .96f, 1, 1, 1}, TOP[BOT_SKILLS] = {1250, 1650, 1980, 2180, 2250}, SOON[BOT_SKILLS] = {1800, 1100, 650, 350, 220}, LATER[BOT_SKILLS] = {2900, 2400, 1900, 1400, 1000};
    out.throttle = fminf(by(PEDAL), 1);
    bool hasten = false;
    if (wait) out.throttle = dist < 500 ? (fabsf(ang) > .3f ? .35f : speed > 400 ? -.2f : .1f) : clampf((dist - 200) / 900 - (speed - 900) / 1500 + .5f, -.4f, 1);
    if (pace >= 0 && !wait && fabsf(ang) < 1.2f) {
        out.throttle = clampf((pace - speed) / 250, -1, 1);
        if (speed < pace - 350) hasten = true;
    }
    if (brake > 0) {
        const float most = sqrtf(2 * 1400 * dist), need = dist / fmaxf(brake - .25f, .1f);
        backwards = fabsf(ang) > 1.9f && dist < 700;
        out.throttle = dist < 60 ? clampf(-speed / 300, -1, 1) : clampf((fminf(most, 2300) - speed) / 200, -1, 1);
        out.boost = out.boost && speed < most - 200 && need > speed - 200;
        if (dist < 60) { gain = 0; out.steer = 0; }
    }
    if (backwards && (brake < 0 || dist > 60)) {
        gain = 0;
        out.throttle = -1;
        out.steer = clampf(-atan2f(dot(d, c.rot.r), -dot(d, c.rot.f)) * 3, -1, 1);
        out.boost = false;
    }
    bool hurry = dist > (challenge ? by(SOON) * (lone ? .61f : .72f) : by(LATER) * 1.74f) * (rush ? .6f : 1);
    if ((kickoff && role == FIRST) || ruse || raid) hurry = true;
    if (race) hurry = true;
    if (pace >= 0 && !wait) hurry = hasten;
    if(((profile>=5 && profile<10)||(large&&(squadPlan&64))) && skill>=2 && challenge && !dribble && !receiving && (danger || theirs < mine+.38f))
        hurry |= fabsf(ang)<.28f && dist>250 && speed<1900;
    out.boost = (skill > 0 || (challenge && dist>2200)) && fabsf(ang) < (race ? 1 : (lone ? .29f : .26f)) && !c.supersonic && speed < fminf(by(TOP), 2250) && c.boost > 0 && hurry && out.throttle > .5f;
    if (grab && c.keeper && !backwards && pace > speed + 80 && fabsf(ang) < .5f) out.boost = true;

    if (skill >= 2 && !kickoff && !danger && !raid) {
        // Boost is for the play: with little left, save it unless it wins the race to the ball
        if (!race && c.boost < (challenge ? 19.2f : 50) && (challenge ? theirs > mine + 1 : dist < 6000)) out.boost = false;
        // Boosting on at full speed leaves a light wall. Worth it across an opponent's path, never across a team-mate's.
        if (c.supersonic && fabsf(ang) < .3f && c.boost > (skill >= 3 ? 30 : 80) + (challenge ? 0 : 10)) {
            bool cut = false, block = false;
            const V3 way = flat(c.vel) * .9f;
            for (int i = 0; i < s.numCars; i++) {
                const CarView& k = s.cars[i];
                if (i == me || k.demoed) continue;
                const V3 toBall = flat(s.ballPos + s.ballVel * .5f - k.pos);
                const V3 go = k.team == c.team || bots[i].human ? flat(path.soon[i] - k.pos) * 2.4f : len(toBall) > 300 && len(k.vel) > 300 ? norm(norm(flat(k.vel)) + norm(toBall)) * fmaxf(len(flat(k.vel)), 1200) * 2.4f : flat(k.vel) * 2;
                const V3 back = flat(k.pos - c.pos);
                float t, u;
                bool meets = crossing(c.pos, way, k.pos, go, t, u) && u * 2.4f > t * .9f + .08f && fabsf(k.pos.z - c.pos.z) < 300;
                // or it is following close behind
                meets |= len(back) < 1800 && dot(back, c.rot.f) < -.9f * len(back) && dot(k.vel, c.rot.f) > 900;
                (k.team == c.team ? block : cut) |= meets;
            }
            if (cut && !block) out.boost = true;
        }
    }
    if(profile>=15 && skill>=1 && !climb && !kickoff && !backwards && !grab && brake<0 && !wait && c.rot.u.z>.7f) {
        // In a tight turn, accelerating blindly creates a larger circle and a missed interception.
        // RocketSim's curvature falls roughly from .004 to .001 at high speed.
        const float curve=2*fabsf(sinf(ang))/fmaxf(dist,120);
        if(curve>.0011f && fabsf(ang)>.50f && dist<2600 && speed>650) {
            const float cap=clampf(2080-(curve-.0011f)*275000,650,2080);
            const float wanted=lerpf(2300,cap,ability);
            if(speed>wanted+120) {out.throttle=clampf((wanted-speed)/500,-.8f,.35f);out.boost=false;}
        }
        // A short reverse reach is faster than looping when the ball is immediately behind us.
        // Use it only if the contact is not going to push the ball toward our goal.
        if(challenge && dist<430 && fabsf(ang)>2.6f && fabsf(speed)<420 &&
           dot(norm(flat(ball-c.pos)),norm(flat(goal-ball)))>.65f && s.ballPos.z<170) {
            gain=0;out.throttle=-1;out.steer=clampf(-atan2f(dot(d,c.rot.r),-dot(d,c.rot.f))*3,-1,1);out.boost=false;
        }
    }
    if (climb) {
        gain = 5;
        out.steer = clampf(ang * gain, -1, 1);
        out.boost = fabsf(ang) < .3f && speed < fminf(pace - 200, 1500) && c.boost > 20;  // a little on the way there, if it would be late
        if (c.rot.u.z < .5f && !dodge && !air && c.canFlip && offWall > 150) {  // a jump off the wall for one that is not quite on it
            const float t = (dot(inWall, c.pos - s.ballPos) - 100) / 560;
            const V3 miss = s.ballPos + s.ballVel * t + V3(0, 0, -325 * t * t) - (c.pos + c.vel * t + V3(0, 0, -325 * t * t));
            if (t > 0 && t < .7f && len(miss - inWall * dot(miss, inWall)) < 120) { kick = t > .35f ? 26 : 12; return; }
        }
        if (c.boost < 120 || c.pos.z > 60) return;
    }
    // Over light walls. The easier levels do not always see them.
    static constexpr float WATCH[BOT_SKILLS] = {25, 60, 85, 100, 100}, OFTEN[BOT_SKILLS] = {6, 9, 15, 100, 100};
    if ((rng >> 18) % 30 == 0) alert = (rng >> 9) % 100 < by(WATCH);
    if (alert && !hop && !dodge && !air && !flip && c.canFlip && c.rot.u.z > .9f && speed > 500 && wallAhead(s, me)) { hop = 1; return; }

    if (grab || brake > 0) {
        const V3 soon = s.ballPos + s.ballVel * .3f - (c.pos + c.vel * .3f);
        if (c.onGround && c.rot.u.z > .9f && !dodge && !air && len(flat(soon)) < 260 && soon.z > 150 && soon.z < 420) kick = soon.z > 260 ? 26 : 12;  // a jump up to it
        return;
    }
    // How good the game looks for its team once it has hit the ball like that
    auto prospect = [&](const strike::Result& r) {
        Snapshot then = s; BallPath p;
        then.ballPos = r.at; then.ballVel = r.ball; then.bumpers.by = int8_t(c.team);
        for (int i = 0; i < s.numCars; i++) then.cars[i].pos = i == me ? r.at - norm(flat(r.ball)) * 130 : path.where(s, bots, c.team, i, r.when);
        then.cars[me].vel = flat(r.ball) * .6f;
        predictBall(then, p); timeCars(then, p, level);
        return judge(learned,then,p,c.team);
    };
    // ---- Dodges
    // The flip should land just as the car gets there, so it goes by the time left, and holds the jump for longer under a high ball
    V3 b = path.p[1] - (c.pos + c.vel * .2f);  // the ball in .2 s, bounces and all
    const float bAng = atan2f(dot(b, c.rot.r), dot(b, c.rot.f));
    const V3 gap = flat(s.ballPos - c.pos);
    const float closing = fmaxf(dot(flat(c.vel - s.ballVel), norm(gap)), 1), touch = fmaxf(len(gap) - 150, 0) / closing;
    const float high = s.ballPos.z + s.ballVel.z * touch - 325 * touch * touch * (s.ballPos.z > 110);  // of the ball by then
    const int hold = high > 215 ? 22 : high > 165 ? 14 : 8;
    const V3 missed = gap + flat(s.ballVel - c.vel) * touch;
    const bool flatOut = !dodge && !air && !flip && c.canFlip && c.pos.z < 60;
    const V3 mate = pass >= 0 ? s.cars[pass].pos : goal;
    const bool gentle = dribble || pass >= 0 && len(flat(mate - s.ballPos)) < 2600;  // near enough to just roll it to them
    const bool goodHit = !gentle && dot(flat(b), flat(mate - s.ballPos)) > 0 || (danger && b.y * side > 0);
    // The easier levels dodge into the ball less often, and so does Legend when nobody is behind it
    const float often = (mates ? by(OFTEN) * 1.18f : fminf(by(OFTEN) * 1.18f, profile==27 ? 65 : 30)) * (rush ? 2.5f : 1);
    const bool eager = kickoff || danger || (rng >> 8) % 100 < (calm && ballY < Y - 2700 ? often * .3f : often);
    // The practised ones start earlier, once the car is about to run straight into the ball
    bool soon = false;  // one of them is still to come, so no plain flip before that, unless somebody else is about to get there
    if (straight && flatOut && !gentle && fabsf(c.rot.r.z) < .05f && fabsf(off) < 65) {
        int h = 0, sp = 0;
        for (int i = 1; i < Move::HEIGHTS; i++) if (fabsf(contact.z - Move::HEIGHT[i]) < fabsf(contact.z - Move::HEIGHT[h])) h = i;
        for (int i = 1; i < Move::SPEEDS; i++) if (fabsf(close - Move::SPEED[i]) < fabsf(close - Move::SPEED[sp])) sp = i;
        for (int late = 0; late < 2 && fabsf(contact.z - Move::HEIGHT[h]) < 55; late++) {
            const float early = left * TICK_HZ - MOVES[late][h][sp].lead;
            soon |= early > 0 && (theirs > .3f || kickoff);
            if (fabsf(early) > 2.5f) continue;
            dodge = 1;
            move = int8_t((late * Move::HEIGHTS + h) * Move::SPEEDS + sp);
            dodgeYaw = 0;
            return;
        }
    }
    // The best of them try the flip in their head first: several ways and moments, and driving on as well, each followed until it
    // meets the ball. They make it once no later one looks better, and only if it sends the ball where they want it
    if (challenge && flatOut && !gentle && !kickoff && skill >= 2 && !climb && touch < .62f * habit(H_TOUCH, lone) && closing > 250 && c.boomer <= 0 && len(flat(intent - s.ballPos)) > 200 &&
        (level >= 3 || int(rng >> 15) % 100 < 40 + 50 * (level - 2)) && s.holder < 0) {
        const CarShape shape = physics::shape(c.body);
        const V3 half = shape.size * .5f;
        const V3 want = norm(flat(intent - s.ballPos)), across(-want.y, want.x, 0);
        const float deep = fabsf(intent.y - s.ballPos.y), mouth = pass < 0 && !viaBumper ? clampf((GOAL_X - 150) / fmaxf(deep, 600), .05f, .7f) : .12f;
        // How much of the ball's new speed goes the right way. At a goal anything between the posts is right
        auto worth = [&](const strike::Result& r) {
            if (!r.hit) return -900.f;
            const V3 v = flat(r.ball);
            const float go = dot(v, want), wide = fmaxf(fabsf(dot(v, across)) - mouth * fmaxf(go, 0), 0), home = v.y * side < 0 ? -v.y * side : 0;
            return go - .9f * habit(H_WIDE, lone) * wide - .5f * habit(H_HOME, lone) * home - 250 * habit(H_WHEN, lone) * r.when - (r.ball.z > 1100 ? r.ball.z - 1100 : 0)
                + 8000 * habit(H_VALUE, lone) * prospect(r);
        };
        const float on = worth(strike::imagine(c, half, shape.offset, s.ballPos, s.ballVel, {}, out.steer, .62f * habit(H_TOUCH, lone)));
        float best = -1e9f, later = -1e9f, led = on;
        // Which side of the ball to drive into
        const V3 off = norm(flat(s.ballPos + s.ballVel * touch - c.pos)), beside(-off.y, off.x, 0);
        strike::Plan line;
        for (int k = -3; k <= 3; k++) {
            strike::Plan p; p.led = true; p.to = flat(s.ballPos + s.ballVel * touch) + beside * (k * 32.f);
            const float q = worth(strike::imagine(c, half, shape.offset, s.ballPos, s.ballVel, p, 0, .62f * habit(H_TOUCH, lone)));
            if (q > led + 40 * habit(H_LED, lone)) { led = q; line = p; }
        }
        if (line.led) { aimAt = line.to; gain = 3.5f; out.steer = clampf(atan2f(dot(aimAt - c.pos, c.rot.r), dot(aimAt - c.pos, c.rot.f)) * gain, -1, 1); }
        strike::Plan pick;
        const int lift = high > 215 ? 22 : high > 165 ? 14 : 8;
        for (int k = 0; k < 21; k++) {
            const float a = bAng + (k % 7 - 3) * .33f;
            if (fabsf(a) > 1.45f) continue;
            strike::Plan p; p.flip = true; p.hold = k < 7 ? lift : k < 14 ? (lift == 8 ? 14 : 8) : lift == 22 ? 14 : 22; p.pitch = -cosf(a); p.yaw = sinf(a);
            const float q = worth(strike::imagine(c, half, shape.offset, s.ballPos, s.ballVel, p, out.steer, .62f * habit(H_TOUCH, lone)));
            if (q > best) { best = q; pick = p; }
        }
        for (int wait : {5, 10, 18}) { strike::Plan p = pick; p.wait = wait; later = fmaxf(later, worth(strike::imagine(c, half, shape.offset, s.ballPos, s.ballVel, p, out.steer, .62f * habit(H_TOUCH, lone)))); }
        if (best > led + 120 * habit(H_MORE, lone) && best > 300 * habit(H_LEAST, lone) && best >= later - 20) {
            dodge = 1;
            jumpFor = pick.hold;
            move = -1;
            dodgePitch = pick.pitch;
            dodgeYaw = pick.yaw;
            return;
        }
        if ((later > led + 120 * habit(H_MORE, lone) && later > 300 * habit(H_LEAST, lone)) || led > 900 * habit(H_FINE, lone)) return;  // it will be better in a moment, or needs no flip
    }
    // Over a low ball a quick, early flip brings the tail round into it
    if (challenge && flatOut && !soon && !kickoff && !danger && style < by(TRICKS) && high < 130 && theirs > touch && closing > 500 && touch < 46 * TICK_DT &&
        touch > 36 * TICK_DT && len(missed) < 120 && fabsf(bAng) < .5f && goodHit) {
        dodge = 1;
        jumpFor = 4;
        move = -1;
        dodgePitch = -cosf(bAng);
        dodgeYaw = sinf(bAng);
        return;
    }
    // In doubles keep the wheels down longer to adjust to a late touch.
    const int flipLead = level >= 3 && mates == 1 && !kickoff ? 20 :
                         profile>=5 && profile<10 && skill>=2 ? 27 : lone ? 59 : 47;
    if (challenge && flatOut && !soon && high < (skill >= 2 ? 320 : 230) &&
        touch < (hold + flipLead * habit(H_LEAD, lone)) * TICK_DT && closing > 114 && len(missed) < (profile>=5 && profile<10 && skill>=2 ? 230 : 332) &&
        fabsf(bAng) < .85f && goodHit && eager) {
        dodge = 1;
        jumpFor = hold;
        move = -1;
        dodgePitch = -cosf(bAng);
        dodgeYaw = sinf(bAng);
        return;
    }
    // Diagonal flips: to the kickoff, and for speed when there is room ahead and nothing to do on the way. They are worth half a tank of
    // boost, and it goes on boosting through them
    const bool straightOn = flatOut && fabsf(ang) < .12f && fabsf(c.rot.r.z) < .05f && speed > (kickoff ? 650 : 900);
    static constexpr float FLIPS[BOT_SKILLS] = {0, 28, 53, 78, 100};
    if (straightOn && (kickoff ? (profile!=25 && profile!=27 && profile!=29) && role == FIRST && speed < 1500 && dist > 2300 && nerve < by(FLIPS) * 1.04f
                           : speed < 1750 && dist > (late ? 1800 : 3000) && (!danger || late) && !raid && !wait && out.throttle > .8f && (hurry || c.boost < 12) && s.holder != me && (role != FIRST || (mine > 1.7f && s.ballPos.z < 600)) &&
                             len(flat(s.ballPos + s.ballVel - c.pos - c.vel)) > (late ? 900 : 1500) && (rng >> 13) % 100 < by(FLIPS) * 1.04f)) {
        flip = 1;
        flipSide = ang > 0 ? 1.f : -1.f;
        return;
    }

    // ---- A Boomer: worth a tank of boost while the others have the ball in hand
    if (skill >= 2 && flatOut && !designated && !kickoff && !danger && (role == THIRD || !mates) && ballY > 1000 && c.boost > 120 && c.boomer <= 0 && fabsf(speed) < 1500)
        for (int i = 0; i < arcade::BOOMERS; i++) {
            const V3 at = arcade::boomerPos(i);
            const float T = 4, off = len(flat(at - c.pos - c.vel * T));
            if (!(s.boomers >> i & 1) || off > 2600 || len(flat(at - c.pos)) > 2600) continue;
            takeOff(c, F_BOOMER, at, V3(), T);
            return;
        }

    // ---- Up to the double tap, once it takes a good push to get there in time
    if (tapAt >= 0 && c.canFlip && c.pos.z < 60 && !air && !hop) {
        for (int i = std::max(tapAt - 2, 3); i < std::min(tapAt + 3, BallPath::N); i++) {
            const V3 p = path.p[i], way = norm(goal + V3(0, 0, 250) - p), at = meetAt(F_HIT, p, way, side);
            const float T = (i + 1) * BallPath::DT, burn = T - .38f;
            if (burn < .1f || p.z < 280) continue;
            const V3 a = (at - (c.pos + c.vel * T + V3(0, 0, -325 * T * T) + c.rot.u * (580 * T - 45) + V3(0, 0, p.z < 700 ? 0 : 292 * (T - .22f)))) * (2 / (burn * burn));
            if (len(a) > 1000 || len(a) / 1060 * burn * 33.3f > c.boost || (len(a) < 420 && T > .9f)) continue;
            takeOff(c, F_HIT, at, way, T);
            airHigh = 250;
            return;
        }
        return;
    }
    // Stationary and slow cars can launch a vertical/short aerial when waiting beneath a bounce.
    // The earlier controller required 300 uu/s ground speed, even when the best contact was overhead.
    if((profile==16||profile>=18) && skill>=3 && flatOut && !kickoff && !grab && role==FIRST &&
       c.boost>30 && s.holder<0 && fabsf(speed)<900 && len(flat(ball-c.pos))<1100) {
        for(int k=4;k<16;k++){
            const V3 p=path.p[k];const float T=(k+1)*BallPath::DT;
            if(p.z<330||p.z>1350||(!danger&&T>theirs+.12f))continue;
            const V3 way=norm(goal+V3(0,0,250)-p);
            const V3 at=meetAt(danger?F_SAVE:F_HIT,p,way,side);
            const V3 free=c.pos+c.vel*T+V3(0,0,-325*T*T)+c.rot.u*(580*T-45);
            const float burn=T-.30f;
            const V3 needed=(at-free)*(2/fmaxf(burn*burn,.02f));
            const float turn=acosf(clampf(dot(norm(needed),c.rot.f),-1,1));
            if(len(needed)>830||turn>1.85f||len(needed)/THRUST*burn*33.3f>c.boost-8)continue;
            takeOff(c,danger?F_SAVE:F_HIT,at,way,T);airHigh=250;return;
        }
    }
    // ---- Aerials: the soonest point in the air this car can fly to. A pinch comes first, then wheels first, then the nose
    if (skill >= 1 && flatOut && !kickoff && c.boost > (skill >= 3 ? 24 : 40) && (role == FIRST || (skill >= 3 && role == SECOND && danger && mine < theirs+.2f)) && fabsf(speed) > 300) {
        // It goes for balls that it is only fairly sure to reach, too, more so the better it is
        static constexpr float BOLD[BOT_SKILLS] = {0, .34f, .66f, 1.02f, 1.22f}, WINGS[BOT_SKILLS] = {0, 22, 55, 82, 100};
        const float bold = habit(H_BOLD, lone) * by(BOLD) * (1.1f+.17f*tune.aggression);
        // With somebody in goal and boost left for a second touch, now and then off the backboard, to follow it up
        int inGoal = 0;
        for (int i = 0; i < s.numCars; i++) inGoal += s.cars[i].team != c.team && !s.cars[i].demoed && s.cars[i].pos.y * side > Y - 2200;
        airHigh = skill >= 2 && inGoal && c.boost > 119 && ballY < Y - 2500 && style % 10 < 5 ? 1250 : 250;
        for (Flight f : {F_PINCH, F_WHEELS, F_HIT}) {
            if (role != FIRST && !danger && f != F_PINCH && theirs < 1) break;
            if (climb && f != F_PINCH) continue;
            if (f == F_HIT ? nerve >= by(WINGS) * 1.07f : style >= by(TRICKS)) continue;
            float most = -1e9f, bestT = 0;
            V3 bestAt, bestWay;
            int seen = 0;
            for (int i = f == F_WHEELS ? 7 : 5; i < 23; i++) {
                const V3 p = path.p[i];
                if (p.z < (f == F_PINCH ? 200 : 310) || p.z > (skill >= 3 ? 1750 : skill == 2 ? 1100 : 800)) continue;
                const float T = (i + 1) * BallPath::DT;
                if (T > arrive + (f == F_HIT ? .22f + .42f * bold : 1.65f) && !danger) break;  // the ground is quicker
                if (theirs < T - .84f - .2f * bold && !danger) break;
                V3 way = norm(goal + V3(0, 0, airHigh) - p);
                if (f == F_PINCH && !wallBy(p, side, way)) continue;
                const V3 at = meetAt(f, p, way, side), to = flat(at - c.pos);
                if (dot(to, c.rot.f) < (f == F_PINCH ? .85f : .9f) * len(to)) continue;
                if (f != F_PINCH && !danger && ((goal.y - p.y) * side < 500 || dot(to, flat(goal - p)) < 0)) continue;
                const V3 free = c.pos + c.vel * T + V3(0, 0, -325 * T * T) + c.rot.u * (580 * T - 45) + V3(0, 0, f == F_WHEELS || p.z < 700 ? 0 : 292 * (T - .22f));
                // It boosts for what is left after pointing the nose and, wheels first, turning over
                const float coast = f == F_WHEELS ? COAST : 0, burn = T - coast - .38f;
                if (burn < .15f) continue;
                const V3 a = (at - free) * (1 / (burn * (burn / 2 + coast)));
                if (len(a) > 670 + 230 * bold || len(a) / 1060 * burn * 33.3f > c.boost - 4 + 4 * bold) continue;
                const float into = dot(c.vel + a * burn, way);
                if (f == F_PINCH ? into < 850 : f == F_WHEELS && into - dot(path.v[i], way) < 150) continue;
                if (f == F_HIT) {  // only if it gets there, and to the place from where the hit does the most good
                    const strike::Result r = foresee(c, path, s.ballPos, f, way, T, true).r;
                    if (!r.hit) continue;
                    const float q = prospect(r) - .1f * habit(H_SOON, lone) * T;
                    if (q > most) { most = q; bestT = T; bestAt = at; bestWay = way; }
                    if (++seen < 6) continue;
                    break;
                }
                if (takeOff(c, f, at, way, T)) return;
            }
            if (bestT > 0) { takeOff(c, f, bestAt, bestWay, bestT); return; }
        }
    }

}

// Follows a flight to the end in its head: whether it gets to the ball, and what the ball does then
strike::Flown Bot::foresee(const CarView& c, const BallPath& path, V3 ball, Flight f, V3 way, float T, bool jumps) const {
    const CarShape shape = physics::shape(c.body);
    const V3 df = (c.rot.f - lastF) * float(TICK_HZ);
    const V3 w = jumps || len(df) > 8 ? V3() : cross(c.rot.f, df);
    const float side = c.team == 0 ? 1.f : -1.f;
    const V3 at = path.p[std::clamp(int(T / BallPath::DT) - 1, 0, BallPath::N - 1)];
    const bool two = jumps && meetAt(f, at, way, side).z - c.pos.z - c.vel.z * T + 325 * T * T > 750 * T;
    return strike::flown(c, w, shape.size * .5f, shape.offset, path, ball, [&](V3 p, V3 v) { return meetAt(f, p, f == F_SAVE ? norm(v) : way, side); }, T, jumps, two, strength, FULL);
}
bool Bot::takeOff(const CarView& c, Flight f, V3 at, V3 way, float T) {
    air = 1;
    flight = f;
    airLeft = T;
    airTarget = at;
    airWay = way;
    feather = 0;
    lastF = c.rot.f;
    lastR = c.rot.r;
    return true;
}
// Boost for a share of the time: bursts as short as the engine can make them, spaced so that they add up to it
void Bot::puff(float share) {
    constexpr float BURST = .1f * TICK_HZ;
    if (feather >= 0) feather += share;
    else feather++;                       // counts up to 0 while a burst lasts
    if (feather >= BURST * SPARE) feather = -BURST;
    out.boost = feather < 0;
}
// Points the nose along the push still needed to reach the target, and boosts when it is lined up
void Bot::fly(const CarView& c, V3 ball) {
    const int t = air++;
    airLeft -= TICK_DT;
    out = CarInput();
    if (t == 1) twice = flight != F_WHEELS && airTarget.z - c.pos.z - c.vel.z * airLeft + 325 * airLeft * airLeft > 750 * airLeft;  // too high for one
    out.jump = t < 24 || (twice && t > 25 && t < 30);
    const float T = fmaxf(airLeft, .08f), coast = flight == F_WHEELS ? COAST : 0;  // the end of a flight that is spent turning over
    V3 miss = airTarget - (c.pos + c.vel * T + V3(0, 0, -325 * T * T)), a = miss * (2 / (T * T));
    if (T > coast + .1f) a = miss * (1 / ((T - coast) * (T + coast) / 2));
    if (t < 24) a = a - V3(0, 0, 1458 * (24 - t) * TICK_DT / T);
    V3 want = norm(len(a) > 120 ? a : airTarget - c.pos);
    push = a - c.rot.f * dot(a, c.rot.f);
    if (len(push) > strength) push = norm(push) * strength;
    push = push * ASSIST_SHARE * clampf(1 - dot(norm(a), c.rot.f), 0, 1);  // boost does what lies ahead
    // Turning rates come from how the axes moved since the last tick
    const V3 df = (c.rot.f - lastF) * float(TICK_HZ), dr = (c.rot.r - lastR) * float(TICK_HZ);
    float roll = clampf(c.rot.r.z * 2 + dot(dr, c.rot.u) * .2f, -1, 1);
    const V3 d = ball - c.pos;
    const bool belly = flight == F_WHEELS && T <= coast;
    if (belly) {  // wheels to the ball: the shortest way round
        const V3 n = norm(lerp(airWay, norm(d), .6f));
        want = norm(c.rot.f - n * dot(c.rot.f, n));
        roll = clampf(dot(n, c.rot.r) * -4 + dot(dr, c.rot.u) * .3f, -1, 1);
        if (dot(n, c.rot.u) > .5f) want = norm(c.rot.u * -1 + c.rot.f * .3f);
        const float down = -dot(d, c.rot.u);
        if (t > 30 && c.canFlip && down > 60 && down < 132 && len(d + c.rot.u * down) < 74) { kick = 6; air = 0; return; }  // and off it
    }
    const float up = atan2f(dot(want, c.rot.u), dot(want, c.rot.f)), right = atan2f(dot(want, c.rot.r), dot(want, c.rot.f));
    out.pitch = clampf(up * 5 - dot(df, c.rot.u) * 1.2f, -1, 1);
    out.yaw = clampf(right * 5 - dot(df, c.rot.r) * 1.4f, -1, 1);
    out.roll = roll;
    if (twice && t > 25 && t < 30) out.pitch = out.yaw = out.roll = 0;  // a second jump and not a flip
    if (belly || t <= 4 || dot(want, c.rot.f) < .88f) out.boost = false;
    else if ((flight == F_PINCH && T < .25f) || len(a) > THRUST * FULL) out.boost = true;  // the early push is the one that carries furthest
    else puff(len(a) / THRUST);
    out.throttle = 1;
    lastF = c.rot.f;
    lastR = c.rot.r;
    if (airLeft < (flight == F_WHEELS ? -.45f : flight == F_SAVE ? -.05f : -.25f) || (t > 30 && (c.onGround || (len(a) > 4000 && T > coast + .15f)))) air = 0;
}

// The share of its help that a bot gets: all of it in defence, else less the faster it is and the higher up
float Bot::ease(const CarView& c) const {
    return guard ? 1 : fmaxf(1 - .45f * len(c.vel) / 2300 - .45f * c.pos.z / 1800, .15f);
}
void Bot::finish(Snapshot& s, const TickEvents& ev, float level) {
    if (ev.ballHit < 60 || ev.hit == HIT_TEAM || ev.bumper >= 0 || ev.flung >= 0 || s.holder >= 0 || (air && flight == F_PINCH) || (role != FIRST && !(touchPlan&4))) return;
    if (!rest) {  // by how many degrees it can still correct its shot. More than anything else, this is what sets the levels apart
        static constexpr float BEND[BOT_SKILLS] = {2.5f, 6, 13, 23, 35};
        const float most = between(BEND, level);
        bend = ASSIST_SHARE * ((pass >= 0 && toPlayer) || tap || viaBumper ? fminf(2 * most, fmaxf(most, 20)) : most) * ease(s.cars[ev.lastTouch]);
    }
    const bool fresh = !rest;
    rest = TICK_HZ / 3;
    const V3 v = s.ballVel;
    const float speed = len(v), pace = len(flat(v));
    if (speed < 300) return;
    const V3 now = norm(v);
    // Which way the ball goes if this touch means `to`, as far as it can still be bent. False when that is not what it could have meant
    auto sent = [&](V3 to, V3& out, float& turn) {
        const V3 d = to - s.ballPos;
        const float T = len(flat(d)) / fmaxf(pace, 1);
        if (len(flat(d)) < 300) return false;
        V3 want = norm(flat(d)) * pace;
        want.z = to.z > 0 && T < 2.5f ? d.z / T + 325 * T : v.z;  // so that it drops to that height on the way
        want = norm(want);
        const float off = acosf(clampf(dot(now, want), -1, 1)) / DEG;
        if (off > 75) return false;
        turn = off < .1f ? 0 : fminf(off, bend);
        out = off < .1f ? v : (now * cosf(turn * DEG) + norm(want - now * dot(now, want)) * sinf(turn * DEG)) * speed;
        return true;
    };
    V3 best = v;
    float turn = 0;
    const bool meant = role==FIRST && sent(intent, best, turn);
    // Then it looks ahead: what would become of the ball if it went for a corner of the goal, a team-mate or an open side instead?
    static constexpr float AHEAD[BOT_SKILLS] = {0, 32, 58, 83, 100};
    if (fresh && bend > 1 && style2 < between(AHEAD, level) && (profile>=5 || !(meant && (pass>=0 || viaBumper)))) {
        const int me = ev.lastTouch, team = s.cars[me].team;
        const float side = team ? -1.f : 1.f;
        Snapshot then = s;
        BallPath path;
        auto worth = [&](V3 vel) {
            then.ballVel = vel;
            then.bumpers.by = int8_t(team);
            predictBall(then, path);
            timeCars(then, path, level);
            const float neural=judge(learned,then,path,team);
            if(profile<5 || profile==255) return neural;
            const float theirGoal=path.goal==1-team ? 1.f : path.goal==team ? -1.f : 0;
            float ours=9, theirs=9;
            for(int i=0;i<then.numCars;i++) if(!then.cars[i].demoed) {
                float t=path.reach[i];
                if(then.cars[i].team==team) ours=fminf(ours,t); else theirs=fminf(theirs,t);
            }
            const float possession=clampf((theirs-ours)*.45f,-.8f,.8f);
            const V3 p=path.p[std::min(20,BallPath::N-1)];
            const float progress=clampf((p.y-s.ballPos.y)*side/4200,-1,1);
            // Direct scoring threat, territory and first access all matter. Especially avoid gifts in our own half.
            const float threat=theirGoal>0 ? .58f*clampf(.55f+(theirs-path.goalTime)*.55f,.15f,1.3f) :
                theirGoal<0 ? -.80f*clampf(.55f+(ours-path.goalTime)*.55f,.2f,1.3f) : 0;
            if(touchPlan&2) {
                // Prioritize a real open shot and the race to the next touch. Do not
                // reward territory if the other team reaches the ball first.
                const float end=clampf(p.y*side/Y,-1,1);
                const float open=path.goal==1-team?clampf((theirs-path.goalTime)*1.4f+.25f,0,1):0;
                const float danger=path.goal==team?clampf((ours-path.goalTime)*1.4f+.4f,.15f,1):0;
                return .36f*neural+.61f*possession+.12f*progress+.12f*end+1.05f*open-1.35f*danger;
            }
            if(squadPlan&16) return .72f*neural+.36f*possession+.16f*progress+1.15f*threat;
            return .56f*neural+.28f*possession+.23f*progress+threat;
        };
        float most = worth(best) + habit(H_MIND, lone) * (!meant ? 0 : pass >= 0 && toPlayer ? .12f : profile>=5 && pass>=0 ? .10f : profile>=5 && viaBumper ? .08f : .021f);  // a reason to change its mind
        if(touchPlan&1) {
            // Sometimes the physical hit is already better than the planned
            // correction. Consider leaving it alone, and search the *same*
            // angular budget available to the normal arcade assist.
            if(const float q=worth(v);q>most){most=q;best=v;turn=0;}
            const V3 h=norm(flat(now)), tangent(-h.y,h.x,0);
            if(len(h)>.1f) {
                const V3 pitch=norm(V3(0,0,1)-now*now.z);
                for(float f:{-.98f,-.5f,.5f,.98f}) {
                    const float a=bend*DEG*f;
                    const V3 w=(now*cosf(a)+tangent*sinf(a))*speed;
                    if(const float q=worth(w);q>most){most=q;best=w;turn=fabsf(a)/DEG;}
                }
                for(float f:{-.8f,.8f}) {
                    const float a=bend*DEG*f;
                    const V3 w=(now*cosf(a)+pitch*sinf(a))*speed;
                    if(const float q=worth(w);q>most){most=q;best=w;turn=fabsf(a)/DEG;}
                }
            }
        }
        auto consider = [&](V3 to) {
            V3 w;
            float t;
            if (!sent(to, w, t)) return;
            if (const float q = worth(w); q > most) { most = q; best = w; turn = t; }
        };
        for (float x : {-1.f, 0.f, 1.f}) for (float z : {130.f, GOAL_Z - 150}) consider({x * (GOAL_X - 150), side * (Y + 40), z});
        for (float x : {-1.f, 1.f}) consider({x * 2600, s.ballPos.y + side * 3000, 100});
        for (int i = 0; i < s.numCars; i++) if (i != me && s.cars[i].team == team && !s.cars[i].demoed) consider(flat(s.cars[i].pos + s.cars[i].vel * .8f) + V3(0, side * 700, 100));
    }
    bend = fmaxf(0, bend - turn);
    if(profile>=10 && profile!=255 && fresh && pass>=0 && pass<s.numCars && meant &&
       dot(norm(flat(best)), norm(flat(given-s.ballPos)))>.75f){
        receiver=pass; receiveLeft=uint16_t(TICK_HZ*std::clamp(len(flat(given-s.ballPos))/fmaxf(pace,700)+.6f,.6f,3.0f));
        gave=GAVE;
    }
    if (turn <= 0) return;
    s.ballVel = best;
    physics::turnBall(s.ballVel);
}

void Bot::fresh(const Snapshot& s, int me) {
    const CarView& c = s.cars[me];
    dodge = air = flip = hop = kick = reverse = 0;
    again = 1;
    lastJump = true;
    const V3 goal(0, (c.team ? -1 : 1) * (Y + 100), 0), to = s.ballPos - c.pos;
    const V3 shot = norm(flat(goal - s.ballPos)), at = flat(to);
    againWay = norm(len(at) > 60 && dot(norm(at), shot) > -.2f ? norm(at) + shot * .5f : shot);  // through the ball, or over it towards the goal
}
constexpr float DASH_FALL = 200, DASH_UP = .25f, DASH_AT = .05f;
// Whether the car slides another way than it faces, though that way is where it wants to go
bool Bot::astray(const CarView& c) const {
    const V3 v = flat(c.vel), to = flat(aimAt - c.pos);
    return len(v) > 500 && dot(norm(v), norm(to)) > .6f && dot(norm(v), norm(flat(c.rot.f))) < .9f;
}
void Bot::act(const Snapshot& s, int me) {
    const CarView& c = s.cars[me];
    if (c.onGround && !down) {  // just landed. The easier levels do not always think of it
        rng = rng * 1664525 + 1013904223;
        recover = (rng >> 16) % 100 < 40 + 20 * grip ? 60 : 0;
    }
    down = c.onGround;
    play(s, me);
    // Less experienced drivers choose a more conservative ground pace. This
    // changes their controls, never car physics, boost supply or ball speed.
    // A convex ceiling makes the last tier a noticeably larger step; defending
    // retains the small skill bonus and the keeper can still make an urgent save.
    if(profile!=255 && grip<3.95f && c.onGround && !c.demoed && !dodge && !flip && !dash &&
       !kick && !parry && !reverse && s.holder!=me && !(c.keeper&&guard)) {
        static constexpr float cruise[BOT_SKILLS]={800,960,1220,1490,2300};
        const float limit=between(cruise,grip);
        const float forward=dot(c.vel,c.rot.f);
        if(out.throttle>0 && forward>limit-180) {
            out.throttle=fminf(out.throttle,clampf((limit-forward)/180,-.35f,1));
            out.boost=false;
        }
    }
    // Going nowhere though it wants to: first back out of it, and if that does not help, hop off towards the middle
    const bool still = s.holder == me || c.demoed || fabsf(out.throttle) < (c.onGround ? .3f : -1) || (len(flat(s.ballPos)) < 5 && len(s.ballVel) < 20);
    if (still || len(c.pos - stuckAt) > 110) { stuckAt = c.pos; stuck = 0; }
    else if (len(c.vel) < 160 && ++stuck == 32 && c.onGround) reverse = 95;
    else if (stuck >= (c.onGround ? 120 : 40) && !dodge) {
        stuck = -40;
        const V3 way = norm(V3(c.pos.x * .2f, copysignf(fminf(fabsf(c.pos.y), Y - 600), c.pos.y), 0) - flat(c.pos) - norm(flat(c.rot.f)) * 500);  // and away from what its nose is against
        air = hop = kick = reverse = flip = dash = recover = 0;
        move = -1;
        jumpFor = 10;
        dodge = 1;
        dodgePitch = -dot(c.rot.f, way);
        dodgeYaw = dot(c.rot.r, way);
    }
    slip = clampf(slip + (out.slide ? 5 : -2) * TICK_DT, 0, 1);
    lastF = c.rot.f;
    lastR = c.rot.r;
}
void Bot::play(const Snapshot& s, int me) {
    const CarView& c = s.cars[me];
    if (rest) rest--;
    if(receiveLeft && !--receiveLeft) receiver=-1;
    if (squeeze >= 0) squeezeIn--;
    if (parry) {
        const int t = parry++;
        out = CarInput();
        out.jump = t < 6 || (t > 8 && t < 13);
        if (t > 8 && t < 13) out.pitch = -1;
        if (t > 60 && (c.onGround || t > 200)) parry = 0;
        return;
    }
    if (again) {  // off the ball first if the wheels are still on it, then the flip
        const int t = again++;
        const bool on = c.onGround && t < 10;
        out = CarInput();
        out.throttle = 1;
        if (t < 2 || (on && t == 6)) return;
        if (on) { out.jump = t < 6; return; }
        if (!c.canFlip || t > 24) { again = 0; return; }
        out.jump = !lastJump;
        if (out.jump) { out.pitch = -dot(c.rot.f, againWay); out.yaw = dot(c.rot.r, againWay); }
        lastJump = out.jump;
        return;
    }
    if (c.onGround && c.rot.u.z < -.7f) out.throttle = 0;  // a bot does not hang about on the ceiling
    if (kick) {
        out = CarInput();
        out.jump = --kick > 1;
        return;
    }
    if (air) {
        fly(c, s.ballPos);
        if (out.boost) physics::nudge(me, push);
        return;
    }
    if (dash) {
        const int t = dash++;
        out = CarInput();
        out.throttle = 1;
        out.jump = t < 3;
        out.pitch = t < 3 ? -1 : 0;
        out.slide = t > 2;
        if (t > 60 || (t > 12 && c.onGround)) dash = 0;
        return;
    }
    if (hop) {  // over a light wall and straight on
        const int t = hop++;
        out.jump = t < 14;
        out.boost = false;
        out.throttle = 1;
        out.steer = 0;
        out.pitch = clampf(-c.rot.f.z * 1.6f, -1, 1);
        out.roll = clampf(c.rot.r.z * 2.2f, -1, 1);
        out.yaw = 0;
        if (t > 150 || (t > 24 && c.onGround)) hop = 0;
        return;
    }
    if (flip) {  // speed flip: a diagonal dodge, cancelled by pulling back, boosting throughout
        const int t = flip++;
        out = CarInput();
        out.throttle = 1;
        out.boost = !c.supersonic;  // more would only leave a light wall across everybody's way
        // The timing is the best of ten thousand tried on the real physics. It gains 300 to 600 uu within 1.4 seconds
        if (t <= 6) out.steer = -flipSide;
        out.jump = (t > 6 && t <= 18) || t == 21;
        if (t == 21) { out.pitch = -1; out.yaw = .45f * flipSide; }
        else if (t > 22 && t < 98) { out.pitch = 1; out.roll = out.yaw = flipSide; }
        else if (t >= 98) {  // wheels down, facing the way it goes
            const V3 v = norm(flat(c.vel));
            out.roll = clampf(c.rot.r.z * 2.2f, -1, 1);
            out.pitch = clampf(-c.rot.f.z * 1.6f, -1, 1);
            out.yaw = clampf(dot(v, c.rot.r) * 1.5f, -1, 1);
            out.boost = !c.supersonic && c.rot.f.z < .3f && dot(v, c.rot.f) > .9f;
        }
        if (t > 200 || (t > 40 && c.onGround)) { flip = 0; recover = 36; }  // and a short slide if it lands at an angle
        return;
    }
    if (dodge) {
        int t = dodge++;
        if (move >= 0) {
            const Move& m = MOVES[move / (Move::HEIGHTS * Move::SPEEDS)][move / Move::SPEEDS % Move::HEIGHTS][move % Move::SPEEDS];
            out.boost = out.slide = false;
            out.steer = out.roll = 0;
            out.throttle = 1;
            m.play(t - 1, dodgeYaw, out);
            if (t > m.lead + 30 && (c.onGround || t > 150)) { dodge = 0; out.jump = false; }
            return;
        }
        const int f = t - jumpFor;
        out.jump = f < 0 || (f > 3 && f < 8);
        out.boost = false;
        out.pitch = out.yaw = out.roll = 0;
        if (f > 3 && f < 8) { out.pitch = dodgePitch; out.yaw = dodgeYaw; }
        if (t > 100 || (t > 30 && c.onGround)) { dodge = 0; out.jump = false; }
        return;
    }
    if (reverse > 0) {
        reverse--;
        out.throttle = -1;
        out.steer = -out.steer;
        out.boost = false;
        return;
    }
    if (c.onGround && gain > 0) {
        const V3 d = aimAt - c.pos;
        const float ang = atan2f(dot(d, c.rot.r), dot(d, c.rot.f));
        if (len(d) > 60) out.steer = clampf(ang * gain, -1, 1);
        // The drift button in taps: the tyres let go just enough for the bend, so that the car turns far tighter and still pulls.
        // The harder levels start sooner and dare more
        if (len(s.ballPos - c.pos) < 1300) out.slide = fabsf(ang) > 1.15f && dot(c.vel, c.rot.f) > 500 && c.pos.z < 60;  // no fiddling just before a shot
        else out.slide = c.rot.u.z > .7f && len(d) > 60 && dot(c.vel, c.rot.f) > 300 && slip < clampf((fabsf(ang) - .75f + .133f * grip) * .5f, 0, .35f + .067f * grip);
    }
    if (recover) {  // held down after an awkward landing, it keeps its speed while the nose comes round
        recover = c.onGround && astray(c) ? recover - 1 : 0;
        if (recover) { out.slide = true; out.throttle = 1; }
    }
    if (!c.onGround) {  // land wheels down, facing the way we travel
        out.jump = out.boost = false;
        out.roll = clampf(c.rot.r.z * 2.2f, -1, 1);
        out.pitch = clampf(-c.rot.f.z * 1.6f, -1, 1);
        V3 v = flat(c.vel);
        out.yaw = len(v) > 300 ? clampf(dot(norm(v), c.rot.r) * 1.2f, -1, 1) : 0;
        const float fall = -c.vel.z, left = (c.pos.z - 17) / fmaxf(fall, 1);  // seconds until it lands
        out.slide = fall > 0 && left < .2f && astray(c);
        if (c.keeper && s.holder != me && c.pos.z > 450) {  // a goalkeeper that is done up there boosts straight back to its post
            const V3 want = norm(aimAt - c.pos), df = (c.rot.f - lastF) * float(TICK_HZ);
            out.pitch = clampf(atan2f(dot(want, c.rot.u), dot(want, c.rot.f)) * 5 - dot(df, c.rot.u) * 1.2f, -1, 1);
            out.yaw = clampf(atan2f(dot(want, c.rot.r), dot(want, c.rot.f)) * 5 - dot(df, c.rot.r) * 1.4f, -1, 1);
            out.boost = dot(want, c.rot.f) > .8f && fall < 900;
            return;
        }
        // With a flip left and going the right way, it lands on the back wheels and flips forward at that moment: a wave dash
        if (grip > .5f && fall > DASH_FALL && left < .5f && c.canFlip && s.holder != me && c.rot.u.z > .5f && len(v) < 1900 && c.boomer <= 0 &&
            dot(norm(flat(c.rot.f)), norm(flat(aimAt - c.pos))) > .85f && len(flat(aimAt - c.pos)) > 900) {
            out.pitch = clampf((DASH_UP - c.rot.f.z) * 4, -1, 1);
            if (left < DASH_AT && c.rot.f.z > DASH_UP * .5f) dash = 1;
        }
    }
}
