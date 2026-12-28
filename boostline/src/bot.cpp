// Rule-based opponents that rotate as a team, plus aerials at the top two levels.
#include "bot.h"
#include "foresight.h"
#include "bot_moves.h"
#include <algorithm>
#include <initializer_list>

using namespace field;

void predictBall(const Snapshot& s, BallPath& o) {
    V3 p = s.ballPos, v = s.ballVel;
    const float dt = BallPath::DT / 2;
    o.goal = -1;
    for (int i = 0; i < BallPath::N * 2; i++) {
        v.z -= 650 * dt;
        v = v * (1 - .03f * dt);
        arcade::bumperShot(p, v, dt, s.bumpers);
        p += v * dt;
        if (p.z < 93) { p.z = 93; v.z = v.z < -90 ? -v.z * .6f : 0; v.x *= .97f; v.y *= .97f; }
        if (p.z > H - 93) { p.z = H - 93; v.z = -fabsf(v.z) * .6f; }
        const float sx = p.x < 0 ? -1.f : 1.f, sy = p.y < 0 ? -1.f : 1.f;
        for (const Wall& w : WALLS) {
            const float over = p.x * sx * w.nx + p.y * sy * w.ny - (w.d - 93), in = v.x * sx * w.nx + v.y * sy * w.ny;
            if (over <= 0 || fabsf(p.y) > Y - 93) continue;  // in the goal they no longer count
            p.x -= over * w.nx * sx; p.y -= over * w.ny * sy;
            if (in > 0) { v.x -= 1.6f * in * w.nx * sx; v.y -= 1.6f * in * w.ny * sy; }
        }
        if (fabsf(p.y) > Y - 93) {
            if (fabsf(p.x) > GOAL_X - 60 || p.z > GOAL_Z - 60) {
                p.y = copysignf(Y - 93, p.y);
                v.y *= -.6f;
            } else if (fabsf(p.y) > Y + 60 && o.goal < 0) {
                o.goal = p.y > 0;
                o.goalTime = (i + 1) * dt;
            }
            if (fabsf(p.y) > GOAL_Y - 93) { p.y = copysignf(GOAL_Y - 93, p.y); v = V3(); }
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
        const float dist = fmaxf(len(d) - 150, 0), v0 = dot(k.vel, norm(d));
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
void sharePlans(const Snapshot& s, BallPath& path, const Bot* bots) {
    // Half of the time lies between 1100 and 1600. Beyond that the bots play against it, until it is back in the middle
    if (s.holder < 0 && len(s.ballVel) > 20) path.tempo += (len(s.ballVel) - path.tempo) * (1 / 180.f);
    if (path.tempo > 2062) path.rush = -1; else if (path.tempo < 1438) path.rush = 1; else if (path.tempo > 1550 && path.tempo < 1900) path.rush = 0;
    for (int i = 0; i < s.numCars; i++) {
        const CarView& k = s.cars[i];
        if (!bots[i].human) {
            path.soon[i] = drive(k, len(bots[i].aimAt) > 1 && s.holder != i ? &bots[i].aimAt : nullptr, bots[i].out.throttle);
            continue;
        }
        const V3 ball = path.p[std::clamp(int(path.reach[i] / BallPath::DT), 0, BallPath::N - 1)], to = flat(ball - k.pos);
        const float off = atan2f(dot(to, k.rot.r), dot(to, k.rot.f)), speed = dot(k.vel, k.rot.f);
        // Facing the ball or turning to it, and moving, makes it likely that they go. A few looks have to agree
        const float sure = k.demoed || fabsf(speed) < 150 ? 0 : clampf(1.3f - fabsf(off) * 1.6f + k.steer * copysignf(.5f, off), 0, 1) * clampf(speed / 600, 0, 1);
        bool first = true;  // with a team-mate nearer to it, less so
        for (int j = 0; j < s.numCars; j++) first &= j == i || s.cars[j].team != k.team || path.reach[j] > path.reach[i] - .1f;
        path.going[i] += (sure * (first ? 1 : .5f) - path.going[i]) * .1f;
        const V3 on = drive(k, nullptr, k.boosting || speed > 300 ? 1 : 0), there = drive(k, &ball, 1);
        path.soon[i] = lerp(on, there, path.going[i]);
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
// Passing. The nearer the ball already is, the less a car can still come round for a pass: TURN at once, plus TURN_ON for each uu,
// up to TURN_MOST radians. The one it is for gets RUN uu/s to run onto it
constexpr float PASS_SPEED = 1700, RUN = 900, TURN = .35f, TURN_ON = .0004f, TURN_MOST = .8f;
constexpr int GAVE = 70;
constexpr float FRIEND = .22f, WIDER = .17f;  // how much better a pass looks when a person is waiting for it, and how much further it turns for one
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
void Bot::think(const Snapshot& s, const BallPath& path, int me, float level, const Bot* bots) {
    const CarView& c = s.cars[me];
    // Everyone defends half a level better than they attack
    guard = c.keeper || path.goal == c.team || s.ballPos.y * (c.team ? -1 : 1) < -Y / 3;
    if (guard) level += .5f;
    grip = clampf(level, 0, BOT_SKILLS - 1);
    strength = clampf(arcade::NUDGE * (1 + level), arcade::NUDGE, arcade::NUDGE_MOST) * ease(c);
    const int skill = std::clamp(int(level + .5f), 0, BOT_SKILLS - 1);
    // What it manages or tries, out of 100, somewhere between the tables' two nearest levels
    auto by = [&](const float (&t)[BOT_SKILLS]) { return between(t, level); };
    lone = true;
    for (int i = 0; i < s.numCars; i++) lone &= i == me || s.cars[i].team != c.team;
    if (c.demoed) { dodge = air = reverse = flip = hop = kick = parry = again = dash = recover = raid = tap = 0; squeeze = -1; out = CarInput(); return; }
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
    if (pass >= 0 && len(s.ballVel - lastBall) > 260 && len(s.ballPos - c.pos) < 400) { gave = GAVE; pass = -1; }
    if (len(s.ballVel - lastBall) > 260) { nerve = uint8_t((rng >> 9) % 100); style = uint8_t((rng >> 20) % 100); style2 = uint8_t((rng >> 14) % 100); }
    lastBall = s.ballVel;
    if (role != FIRST) pass = -1;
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
        static constexpr float SPANISH[BOT_SKILLS] = {0, 0, 30, 22, 22};
        const bool fromSide = fabsf(c.pos.x) > 1000;
        if (opener == me && next >= 0 && !bots[next].human && level > (fromSide ? 2.5f : 1.5f) && (rng >> 12) % 100 < by(SPANISH)) { ruse = R_MISS; spot = norm(ball0 - flat(c.pos)); }
    }
    if (ruse == R_MISS && (!kickoff || dot(ball0 - c.pos, spot) < 0)) { ruse = R_BUMP; ruseLeft = 50; }
    else if (ruse == R_BUMP && !--ruseLeft) ruse = R_NONE;
    if (!kickoff) opener = -1;

    const bool danger = path.goal == c.team;
    // ---- Who goes. A car caught ahead of the ball counts as later, which is what makes the team rotate
    int step = 0, mates = 0, rank = 0;
    const float mine = path.reach[me];
    auto order = [&](int i, float t) {
        const CarView& k = s.cars[i];
        if (bots[i].ruse == R_BUMP) return t + 9;  // on its way to their goal
        if (bots[i].raid) return t + 4;
        if (kickoff) return len(flat(k.pos)) / 1500 - (i == opener ? .6f : 0) + i * .001f;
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
        if (bots[i].human) t += (len(k.vel) < 150 ? 1 : .2f) * (1 - path.going[i]) - .7f * path.going[i];         // a player counts for more the surer it is that they go
        if (bots[i].gave && !bots[i].human) t += 2.5f;               // it has just passed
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
    const bool went = role == FIRST;
    role = rank == 0 ? FIRST : rank == 1 ? SECOND : THIRD;
    // They go round: whoever has had its go comes back to the far post, and once it is behind the ball the one who was there moves
    // up. Otherwise the one farthest back stays there
    const float mineAhead = (c.pos.y - s.ballPos.y) * side;
    if (role == FIRST) home = false;
    else if (went && (mineAhead > -557 || c.boost < 25 || gave)) home = true;
    else if (home && (c.pos.y * side < 1500 - Y || kickoff)) home = false;
    wing = 0;
    if (role != FIRST && mates > 2 && !kickoff) {
        // Four or five of them: one goes, one supports, one stays back and the others take the wings. Which is which goes by how far back they are
        int first = -1;
        float least = 1e9f;
        for (int i = 0; i < s.numCars; i++)
            if (i != me && !s.cars[i].demoed && s.cars[i].team == c.team) if (const float t = order(i, path.reach[i]); t < least) { least = t; first = i; }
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

    const float speed = dot(c.vel, c.rot.f);
    const V3 ball = flat(s.ballPos);
    // A ball on its way to our end is met where this car can really be by then, turning included, or it rolls past
    const bool chased = skill > 0 && !kickoff && (danger || (s.ballVel.y * side < -600 && ball.y * side < 1500));
    if (chased) step = std::clamp(int(mine / BallPath::DT), step, BallPath::N - 1);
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
    // It has had its go and somebody covers: now and then it takes a big boost of theirs that is near, or takes out one of them, before it goes back
    static constexpr float RAID[BOT_SKILLS] = {10, 25, 35, 45, 50};
    if (went && role != FIRST && !raidRest && cover && !kickoff && !danger && ballY > 0 && c.onGround) {
        raidRest = 200;
        if ((rng >> 11) % 100 < by(RAID) * (path.rush ? 1.7f : 1)) raid = 75;
    }
    if (raid && (danger || !cover || ballY < -1500)) raid = 0;
    const bool rush = path.rush > 0 && skill, calm = path.rush < 0 && skill;
    bool dribble = false;  // roll it along with soft touches while there is time for that, until a pass or a shot is on
    bool shadow = false;
    float loose = 9999;  // how far the ball is from the one on it
    if (role == FIRST && !kickoff && !danger && skill > 0 && ballY < 1800 && s.holder < 0) {
        for (int i = 0; i < s.numCars; i++)
            if (s.cars[i].team != c.team && !s.cars[i].demoed && path.reach[i] < theirs + .1f) loose = fminf(loose, len(s.cars[i].pos - s.ballPos));
        static constexpr float PATIENCE[BOT_SKILLS] = {9, .3f, .1f, -.05f, -.1f};  // how much sooner than us they have to be there
        const float room = len(ball - own);
        shadow = theirs + by(PATIENCE) - .15f - (mates ? 0 : .18f) + cover * (lone ? .47f : .53f) < mine && room > (mates ? 2341 : 1771);
        if (ahead > -(lone ? 175 : 196) && theirs < mine + .56f && room > 1500) shadow = true;  // caught on the wrong side of it: get back first
        if (theirs > (lone ? 3.47f : 3.05f) || (loose > 1037 && mine < theirs + (lone ? .64f : .76f))) shadow = false;
        if (theirs + (lone ? 2.81f : 3.32f) < mine && room > 1500) shadow = true;
        // Already facing it, on the line to our goal: meeting them head on beats backing off
        if (ahead < -184 && dot(norm(ball - flat(c.pos)), c.rot.f) > .5f) shadow = false;
    }
    // A team pinch: with a team-mate who can come in from the other side at the same moment, both agree on the time
    static constexpr float SQUEEZES[BOT_SKILLS] = {0, 30, 75, 100, 100};
    if (squeeze < 0 && skill && mates && !kickoff && !danger && !dodge && !flip && s.holder < 0) {
        for (int j = 0; j < s.numCars; j++) if (j != me && !bots[j].human && bots[j].squeeze == me) { squeeze = int8_t(j); squeezeIn = bots[j].squeezeIn; squeezeSide = -bots[j].squeezeSide; squeezeAt = bots[j].squeezeAt; }
        if (squeeze < 0 && role == FIRST && !squeezeRest && ballY > (mates > 1 ? -3500 : -1500)) {
            for (int i = 4; i < 26 && squeeze < 0; i++) {
                const V3 p = path.p[i], to = norm(flat(goal - p));
                const float T = (i + 1) * BallPath::DT;
                if (p.z > 165 || T > theirs + .15f) continue;
                for (float side : {-1.f, 1.f}) {
                    if (squeeze >= 0 || !inTime(c, p, squeezeWay(to, side), T)) continue;
                    for (int k = 0; k < s.numCars; k++) {
                        if (k == me || s.cars[k].team != c.team || bots[k].human || bots[k].dodge || bots[k].flip || (bots[k].last && ballY < 0) || bots[k].squeeze >= 0 || !inTime(s.cars[k], p, squeezeWay(to, -side), T)) continue;
                        squeeze = int8_t(k); squeezeIn = int(T * TICK_HZ); squeezeSide = side; squeezeAt = p;
                        break;
                    }
                }
            }
            if (squeeze >= 0 && (rng >> 12) % 100 >= by(SQUEEZES)) { squeeze = -1; squeezeRest = 60; }
        }
        // A player who is on the way to it does not have to know: it comes in from the other side as they get there
        for (int j = 0; j < s.numCars && squeeze < 0 && role != FIRST && !(last && ballY < 0) && !squeezeRest; j++) {
            const float T = path.reach[j] - .2f;  // people get there sooner than that
            if (j == me || !bots[j].human || s.cars[j].team != c.team || path.going[j] < .4f || T < .4f || T > 2.5f) continue;
            const V3 p = path.p[int(T / BallPath::DT)], to = norm(flat(goal - p)), way = norm(flat(p - s.cars[j].pos));
            const float side = to.x * way.y - to.y * way.x > 0 ? -1.f : 1.f;
            if (p.z > 165 || dot(way, to) < .1f || dot(way, squeezeWay(to, side)) > .5f || !inTime(c, p, squeezeWay(to, side), T)) continue;
            squeeze = int8_t(j); squeezeIn = int(T * TICK_HZ); squeezeSide = side; squeezeAt = p;
            if ((rng >> 12) % 100 >= by(SQUEEZES)) { squeeze = -1; squeezeRest = 60; }
        }
    }
    if (squeeze >= 0 && bots[squeeze].human) {  // their pace is the one that counts
        const float T = fmaxf(path.reach[squeeze] - .2f, 0);
        squeezeIn = int(T * TICK_HZ);
        squeezeAt = path.p[std::clamp(int(T / BallPath::DT), 0, BallPath::N - 1)];
        if (path.going[squeeze] < .3f || squeezeAt.z > 200 || path.reach[squeeze] > 3) squeeze = -1;
    }
    if (squeeze >= 0 && (danger || squeezeIn < -10 || s.holder >= 0 || s.cars[squeeze].demoed || !c.onGround)) { squeeze = -1; squeezeRest = 30; }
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
        // Shoot, or centre it from the corners
        V3 at = goal;
        if (meet.y * side > Y - 2144 && fabsf(meet.x) > 1700 && mates) at = V3(0, side * (Y - 1744), 0);
        // When the others are overcommitted, with one of three or none at all left between the ball and their goal, a wall
        // bumper up ahead puts it on their backboard faster than any of them can get back. Out of its own half, with the boost
        // to follow it up, it takes one with two of three back, too
        int back = 0, all = 0;
        for (int i = 0; i < s.numCars; i++) if (s.cars[i].team != c.team) { all++; back += !s.cars[i].demoed && (s.cars[i].pos.y - meet.y) * side > 500; }
        viaBumper = false;
        float lift = 0;
        const bool dash = (skill >= 2 || rush) && meet.y * side < 0 && c.boost > (rush ? 35 : 60);
        if (skill && back <= all / 3 + dash + rush && !danger && !kickoff && meet.y * side < 1186)
            for (int i = 0; i < arcade::WALL_BUMPERS; i++) {
                const V3 b = flat(arcade::bumperPos(i)), way = b - flat(meet);
                if (arcade::bumperPos(i).z > (dash ? 1000 : 600) || way.y * side < 500 || len(way) > 4600 || dot(norm(way), norm(flat(meet - c.pos))) < (back > all / 3 ? .6f : .2f)) continue;
                if (!viaBumper || len(way) < len(at - flat(meet))) at = b;
                viaBumper = true;
                lift = arcade::bumperPos(i).z;
            }
        // Or a pass, to a team-mate who is better placed for a shot
        const int8_t before = pass;
        pass = -1;
        if (dodge) pass = before;  // too late to change it
        else if (c.onGround && skill && mates && !viaBumper && !danger && !kickoff) {
            const V3 from = flat(meet), run = norm(from - flat(c.pos));
            const float turn = cosf(fminf(TURN + len(from - flat(c.pos)) * TURN_ON, TURN_MOST));  // the nearer it is, the less it can still come round for it
            static constexpr float KEEN[BOT_SKILLS] = {-1, .18f, .25f, .28f, .3f};
            float best = chance(s, c.team, from) - by(KEEN) * .73f - (calm ? .12f : 0);
            for (int i = 0; i < s.numCars; i++) {
                const CarView& k = s.cars[i];
                if (i == me || k.team != c.team || k.demoed) continue;
                const float T = len(flat(k.pos) - from) / PASS_SPEED;
                V3 to = flat(path.where(s, bots, c.team, i, .7f)) + V3(0, side * clampf(RUN * T, 350, 1800), 0);  // ahead of them, to run onto
                to.x = clampf(to.x, -halfWidth(to.y) + 500, halfWidth(to.y) - 500);
                to.y = clampf(to.y, 500 - Y, Y - 500);
                const V3 way = to - from;
                const float d = len(way);
                if (d < 1100 || d > 4800 || dot(run, norm(way)) < turn - (bots[i].human ? WIDER : 0) || way.y * side < -800) continue;
                const float clear = lane(s, path, bots, c.team, from, to);
                const float q = chance(s, c.team, to) * (.35f + .65f * clear) + (before == i ? (lone ? .079f : .088f) : 0) + (bots[i].human ? FRIEND * clear : 0);
                if (q > best) { best = q; pass = int8_t(i); toPlayer = bots[i].human; at = given = to; }
            }
        }
        // Where a shot is best sent: it imagines the hit, with everybody where they will be by then, for either side of the goal and
        // for the open sides of the field. One of them is looked at each time, and what it has settled on again now and then
        if (skill && pass < 0 && !viaBumper && !danger && !kickoff && !dodge && !air) {
            const float T = (step + 1) * BallPath::DT;
            auto place = [&](int k) { return k < 3 ? V3((k - 1) * (GOAL_X - 170), side * (Y + 40), 0) : V3((k == 3 ? -1 : 1) * 2700, meet.y + side * 3000, 0); };
            auto worth = [&](int k) {
                Snapshot then = s;
                BallPath p;
                then.ballPos = meet;
                const V3 way = norm(norm(flat(place(k) - meet)) * 1900 - flat(path.v[step]) * .7f), run = norm(flat(meet - c.pos));
                then.ballVel = path.v[step] * .5f + way * (1019 + (lone ? .66f : .56f) * len(flat(c.vel)));
                then.ballVel.z = 250;
                for (int i = 0; i < s.numCars; i++) then.cars[i].pos = i == me ? meet - way * 130 : path.where(s, bots, c.team, i, fminf(T, 1.2f));
                then.cars[me].vel = way * 1400;
                predictBall(then, p);
                timeCars(then, p, level);
                return foresight::value(then, p, c.team) - (lone ? .27f : .32f) * (1 - dot(run, way));
            };
            const int k = (look = (look + 1) % 10) & 1 ? look / 2 : choice;
            const float q = worth(k);
            if (k == choice) chosen = q; else if (q > chosen + (lone ? .025f : .021f)) { choice = int8_t(k); chosen = q; }
            at = place(choice);
        } else choice = 1, chosen = -1;
        // The ball keeps some of the way it was going, so the push has to make up for that
        dribble = calm && pass < 0 && !viaBumper && !danger && !kickoff && !chased && theirs > mine + (cover ? -.1f : .1f) && meet.y * side < Y - 2700 && path.p[step].z < 230;
        const V3 shot = norm(norm(flat(at - meet)) * 2482 - flat(path.v[step]) * clampf(level * .5f - .2f, 0, .8f));
        shotWay = shot;
        intent = pass < 0 && !viaBumper && fabsf(at.y) > Y ? V3(at.x, side * Y, air && airHigh > 1000 ? 1250 : 330) : at + V3(0, 0, lift);
        static constexpr float ASTRAY[BOT_SKILLS] = {110, 90, 65, 5, 0};
        if ((rng >> 20) % 10 == 0) aim = rnd() * fmaxf(by(ASTRAY), 0);
        const V3 lateral(-shot.y, shot.x, 0), to = flat(meet - c.pos);
        const float along = dot(to, shot), across = dot(to, lateral), d = len(to);
        target = meet - shot * 93 + lateral * aim;
        if (kickoff) target = V3(0, -side * 60, 0);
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
        } else if (along < 0) target = meet - shot * (lone ? 1277 : 1151) - lateral * copysignf((lone ? 717 : 632), across);  // wrong side: loop round
        else target += -shot * clampf(d * (pass < 0 ? .22f : .33f) - (lone ? 179 : 199), 0, pass < 0 ? (lone ? 1017 : 878) : 1200);  // line up before arriving
        if (dribble) pace = clampf(dot(s.ballVel, shot) + 220 + fmaxf(d - 250, 0) * 1.1f, 500, 2000);
        if (fabsf(target.y) > Y - 100 && fabsf(target.x) > 700) target.y = copysignf(Y - 100, target.y);
    } else if (shadow) {
        // They get there first: stay between the ball and our goal and wait for the touch
        const V3 at = flat(path.p[3]), post(clampf(at.x * .3f, -500, 500), own.y, 0), back = norm(post - at);
        const float coming = dot(flat(s.ballVel), back);
        const float gap = fminf(clampf(638 + coming * .71f, 650, (lone ? 2940 : 2598)), len(post - at) * .77f);
        target = at + back * gap;
        pace = coming + dot(target - c.pos, back) * (lone ? 1.94f : 1.68f);  // as fast as the ball, plus what it takes to be in place
        if (dot(c.vel, back) > 300 || pace > 500) {  // keep rolling back with it instead of turning round
            target = target + back * clampf(pace * .5f, 600, 900);
            if (fabsf(target.y) > Y - 80) target.y = copysignf(Y - 80, target.y);
        } else wait = true;
    } else if (role == SECOND) {
        if (nextY > Y - 3544) target = V3(-bx * 452, side * fminf(nextY - 2672, Y - 3844), 0);     // edge of the box, for the pass
        else if (last && nextY < 0) target = V3(backPost, -side * fminf(Y - 400, 4318 - nextY), 0);
        else if (nextY < 3544 - Y) target = V3(-bx * 500, -side * (Y - 2100), 0);              // where a clearance goes, as somebody has the far post
        else target = V3(last ? backPost * clampf(1.2f - nextY / 3000, 0, 1) : next.x * .41f, next.y - side * 3817, 0);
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
                static constexpr float OUT[5] = {-2600, -1500, 0, 1500, 2600}, ON[3] = {-900, -1600, -2300};
                V3 p = k ? V3(from.x + OUT[k % 5], from.y + side * ON[k / 5], 0) : spot;
                if (!covered) p.y = side * fminf(p.y * side, from.y * side - 1300);  // nobody behind: not past the ball
                const float d = len(p - from);
                if (fabsf(p.x) > halfWidth(p.y) - 550 || fabsf(p.y) > Y - 900 || d < 1100 || d > 4600) continue;
                const V3 to = p + V3(0, side * clampf(RUN * d / PASS_SPEED, 350, 1800), 0);  // where it would run onto the ball
                float q = chance(s, c.team, to) * (.35f + .65f * lane(s, path, bots, c.team, from, to)) - len(p - flat(c.pos)) / 12919 - (1 - dot(run, norm(to - from))) * .25f;
                if (!k) q += .08f;  // stick with it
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
    // Caught on the wrong side of the ball, or about to be: back as fast as it can, boosting through the turn already
    const float past = fmaxf(ahead, (c.pos.y - next.y) * side);
    const bool late = skill && role != FIRST && !kickoff && !raid && past > -640 && ballY > 1350 - Y && s.holder < 0, race = late && c.boost > 25;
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
    static constexpr float TAPS[BOT_SKILLS] = {0, 35, 80, 100, 100};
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
    const bool grab = nerve < by(INSTINCT) && danger && s.holder < 0 && !kickoff && (c.keeper || (cover == 0)) && arcade::inBox(c.team, c.pos, 500);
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
    static constexpr float TRICKS[BOT_SKILLS] = {8, 40, 80, 100, 100};  // how often it would rather make a shot with a colour of its own
    V3 contact;
    float left = 9, off = 0, close = 0;  // seconds to it, how far off the middle, and how fast they meet
    bool straight = false;
    if (challenge && !grab && !dribble && c.onGround && speed > 450 && (kickoff ? style < .6f * by(TRICKS) : style < by(TRICKS))) {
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
                   dot(to, shotWay) > (danger ? .2f : viaBumper ? .96f : ballY < 0 ? .2f : .3f);
        if (straight) target = contact;
    }
    if (!challenge && !kickoff && !shadow && !ruse && !raid && tapAt < 0) {
        // Coming back past the ball: swing out on the far side, clear of team-mates and the play
        if (past > -270 && ballY > 2144 - Y) {
            const float lane = skill == 0 ? 0 : -bx * clampf(1300 + fabsf(ball.x) * .35f, 1300, 2400);
            target = V3(lane, next.y - side * 1300, 0);
            wait = false;
        }
        target.y = clampf(target.y, -(Y - 60), Y - 60);
        // Boost on the way, if it costs little. Big pads are worth it for longer, now that a tank holds 200
        const bool team = skill >= 2;
        if (c.boost < (team ? 121 : 80) && !(danger && path.goalTime < 2)) {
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

    // ---- Driving
    if (flip || again) return;
    if (dash) return;
    if (squeeze >= 0) {  // to the ball at the agreed moment, from its own side
        auto when = [&](float T) {
            const float f = clampf(T / BallPath::DT - 1, 0, BallPath::N - 2);
            const int i = int(f);
            return T < BallPath::DT ? s.ballPos + s.ballVel * fmaxf(T, 0) : lerp(path.p[i], path.p[i + 1], f - i);
        };
        if (len(when(squeezeIn * TICK_DT) - squeezeAt) > 300) { squeeze = -1; squeezeRest = 20; return; }  // somebody else hit it
        float most = 0;  // the least time this one needs
        for (int k : {me, int(squeeze)}) {  // both wait for the later one
            const CarView& w = s.cars[k];
            const float left = len(flat(squeezeAt - w.pos)) - 165, v = fmaxf(len(w.vel), 500), top = w.boost > 5 ? 2200 : 1410;
            const float gainT = fmaxf(top - v, 0) / 1100, gone = (v + top) * .5f * gainT;
            const float need = left <= gone ? left / ((v + top) * .5f) : gainT + (left - gone) / top;
            if (k == me) most = need;
            squeezeIn = std::clamp(int(need * TICK_HZ), squeezeIn, squeezeIn + 12);
        }
        const float T = fmaxf(squeezeIn * TICK_DT, .02f);
        const V3 p = squeezeAt = when(T), to = norm(flat(goal - p));
        const V3 mineTo = flat(p - c.pos), in = squeezeWay(to, squeezeSide);
        const float far = len(mineTo);
        const V3 d = flat(p) - in * squeezeRun(far) - flat(c.pos);
        const float ang = atan2f(dot(d, c.rot.r), dot(d, c.rot.f));
        const bool sprint = most > T - .07f;  // hang back, then go in as fast as the other one
        const float fast = sprint ? 2300 : fmaxf(fmaxf(far - 165, 0) / T * .7f, 400);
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
            else if (flight != F_PINCH) airWay = norm(goal + V3(0, 0, airHigh) - p);
            airTarget = meetAt(flight, p, airWay, side);
        }
        // Still up there with boost to spare: on to the next place where the ball can be met
        if (!air && skill >= 2 && c.boost > 12 && c.pos.z > 250 && s.holder < 0 && theirs > .4f)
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
    gain = straight ? 9.18f : 2.09f;
    out.steer = clampf(ang * gain, -1, 1);
    static constexpr float PEDAL[BOT_SKILLS] = {.85f, 1, 1, 1, 1}, TOP[BOT_SKILLS] = {0, 1850, 2250, 2250, 2250}, SOON[BOT_SKILLS] = {1500, 800, 350, 350, 250}, LATER[BOT_SKILLS] = {2600, 2300, 1800, 1800, 1500};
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
    out.boost = skill > 0 && fabsf(ang) < (race ? 1 : (lone ? .29f : .26f)) && !c.supersonic && speed < fminf(by(TOP), 2250) && c.boost > 0 && hurry && out.throttle > .5f;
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
    const float often = (mates ? by(OFTEN) * 1.18f : fminf(by(OFTEN) * 1.18f, 30)) * (rush ? 2.5f : 1);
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
    if (challenge && flatOut && !soon && high < (skill >= 2 ? 320 : 230) && touch < (hold + (lone ? 59 : 47)) * TICK_DT && closing > 114 && len(missed) < 332 &&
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
    static constexpr float FLIPS[BOT_SKILLS] = {0, 45, 85, 100, 100};
    if (straightOn && (kickoff ? role == FIRST && speed < 1500 && dist > 2300 && nerve < by(FLIPS) * 1.04f
                           : speed < 1750 && dist > (late ? 1800 : 3000) && (!danger || late) && !raid && !wait && out.throttle > .8f && (hurry || c.boost < 12) && s.holder != me && (role != FIRST || (mine > 1.7f && s.ballPos.z < 600)) &&
                             len(flat(s.ballPos + s.ballVel - c.pos - c.vel)) > (late ? 900 : 1500) && (rng >> 13) % 100 < by(FLIPS) * 1.04f)) {
        flip = 1;
        flipSide = ang > 0 ? 1.f : -1.f;
        return;
    }

    // ---- A Boomer: worth a tank of boost while the others have the ball in hand
    if (skill >= 2 && flatOut && !kickoff && !danger && (role == THIRD || !mates) && ballY > 1000 && c.boost > 120 && c.boomer <= 0 && fabsf(speed) < 1500)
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
    // ---- Aerials: the soonest point in the air this car can fly to. A pinch comes first, then wheels first, then the nose
    if (skill >= 1 && flatOut && !kickoff && c.boost > (skill >= 3 ? 24 : 40) && (role == FIRST || (skill >= 3 && role == SECOND && (danger || cover))) && fabsf(speed) > 300) {
        // It goes for balls that it is only fairly sure to reach, too, more so the better it is
        static constexpr float BOLD[BOT_SKILLS] = {0, .5f, .8f, 1, 1.15f}, WINGS[BOT_SKILLS] = {0, 18, 80, 100, 100};
        const float bold = by(BOLD) * 1.27f;
        // With somebody in goal and boost left for a second touch, now and then off the backboard, to follow it up
        int inGoal = 0;
        for (int i = 0; i < s.numCars; i++) inGoal += s.cars[i].team != c.team && !s.cars[i].demoed && s.cars[i].pos.y * side > Y - 2200;
        airHigh = skill >= 2 && inGoal && c.boost > 119 && ballY < Y - 2500 && style % 10 < 5 ? 1250 : 250;
        for (Flight f : {F_PINCH, F_WHEELS, F_HIT}) {
            if (role != FIRST && !danger && f != F_PINCH && theirs < 1) break;
            if (climb && f != F_PINCH) continue;
            if (f == F_HIT ? nerve >= by(WINGS) * 1.62f : style >= by(TRICKS)) continue;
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
                if (takeOff(c, f, at, way, T)) return;
            }
        }
    }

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
    push = push * clampf(1 - dot(norm(a), c.rot.f), 0, 1);  // boost does what lies ahead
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
    if (ev.ballHit < 60 || ev.hit == HIT_TEAM || ev.bumper >= 0 || ev.flung >= 0 || s.holder >= 0 || (air && flight == F_PINCH) || role != FIRST) return;
    if (!rest) {  // by how many degrees it can still correct its shot. More than anything else, this is what sets the levels apart
        static constexpr float BEND[BOT_SKILLS] = {2.5f, 6, 13, 23, 35};
        const float most = between(BEND, level);
        bend = ((pass >= 0 && toPlayer) || tap || viaBumper ? fminf(2 * most, fmaxf(most, 20)) : most) * ease(s.cars[ev.lastTouch]);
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
    const bool meant = sent(intent, best, turn);
    // Then it looks ahead: what would become of the ball if it went for a corner of the goal, a team-mate or an open side instead?
    static constexpr float AHEAD[BOT_SKILLS] = {0, 45, 75, 100, 100};
    if (fresh && bend > 1 && style2 < between(AHEAD, level)) {
        const int me = ev.lastTouch, team = s.cars[me].team;
        const float side = team ? -1.f : 1.f;
        Snapshot then = s;
        BallPath path;
        auto worth = [&](V3 vel) {
            then.ballVel = vel;
            predictBall(then, path);
            timeCars(then, path, level);
            return foresight::value(then, path, team);
        };
        float most = worth(best) + (!meant ? 0 : pass >= 0 && toPlayer ? .12f : .021f);  // a reason to change its mind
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
    bend -= turn;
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
