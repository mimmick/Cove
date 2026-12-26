// Rule-based opponents that rotate as a team, plus aerials at the top two levels.
#include "bot.h"
#include "bot_moves.h"
#include <initializer_list>

using namespace field;

void predictBall(const Snapshot& s, BallPath& o) {
    V3 p = s.ballPos, v = s.ballVel;
    const float dt = BallPath::DT / 2;
    o.goal = -1;
    for (int i = 0; i < BallPath::N * 2; i++) {
        v.z -= 650 * dt;
        v = v * (1 - .03f * dt);
        arcade::bumperShot(p, v, dt);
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
        const float turn = fabsf(atan2f(dot(d, k.rot.r), dot(d, k.rot.f))) * .34f + (k.onGround ? 0 : .25f);
        const float t = (i + 1) * BallPath::DT - turn, full = fmaxf(top - v0, 0) / 1150;
        if (dist < 40 && t > -.1f) return (i + 1) * BallPath::DT;
        if (t <= 0) continue;
        const float reach = t < full ? v0 * t + 1150 * .5f * t * t : (v0 + top) * .5f * full + top * (t - full);
        if (reach >= dist) return (i + 1) * BallPath::DT;
    }
    return BallPath::N * BallPath::DT + len(flat(path.p[BallPath::N - 1] - k.pos)) / 2000;
}
void timeCars(const Snapshot& s, BallPath& path, int skill) {
    for (int i = 0; i < s.numCars; i++) path.reach[i] = s.cars[i].demoed ? 99 : timeToBall(s.cars[i], path, skill >= 2 ? 300 : 240);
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
        for (int k = 1; k < LightWall::N - 6; k++) {  // the oldest will have gone by then
            if (!w.solid(k)) continue;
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
constexpr float COAST = .58f;
// Where the middle of a car belongs when it meets a ball at p that it hits along `way`
static V3 meetAt(Flight f, V3 p, V3 way, float side) {
    if (f == F_PINCH) return p - way * 165 - V3(0, side * 25, 0);  // a little behind it, so that it leaves forwards
    return p - way * (f == F_WHEELS ? 118 : 105);
}

void Bot::think(const Snapshot& s, const BallPath& path, int me, int skill, const Bot* bots) {
    const CarView& c = s.cars[me];
    if (c.demoed) { dodge = air = reverse = flip = hop = kick = parry = 0; out = CarInput(); return; }
    const float side = c.team == 0 ? 1.f : -1.f;  // direction of attack along Y
    const V3 goal(0, side * (Y + 100), 0), own(0, -side * Y, 0);
    auto rnd = [&] { rng = rng * 1664525 + 1013904223; return float(rng >> 16) / 32768.f - 1; };
    rnd();
    out = CarInput();
    // A dangerous ball on its way here: flip just before it lands. The easier levels often miss the moment.
    if (s.danger > 0 && s.dangerBy >= 0 && s.cars[s.dangerBy].team != c.team && !parry && c.canFlip) {
        const V3 gap = s.ballPos - c.pos, rel = s.ballVel - c.vel;
        const float close = -dot(rel, norm(gap)), when = (len(gap) - 140) / fmaxf(close, 1);
        const V3 miss = gap + rel * fmaxf(when, 0);
        static constexpr int NERVE[BOT_SKILLS] = {8, 20, 40, 65};
        if (when < .2f && when > .1f && close > 300 && len(miss) < 260 && int((rng >> 14) % 100) < NERVE[skill]) {
            dodge = air = flip = hop = kick = reverse = 0;
            parry = 1;
            return;
        }
    }
    // A goalkeeper with the ball in its hands: a moment to look, then a flip that throws it up the field to where nobody is
    if (s.holder == me) {
        air = hop = kick = reverse = flip = 0;
        if (dodge) return;
        out.throttle = c.onGround ? clampf(-dot(c.vel, c.rot.f) / 400, -1, 1) : 0;  // stop: outside the box it would lose it
        if (!c.onGround) { out.pitch = clampf(-c.rot.f.z * 1.6f, -1, 1); out.roll = clampf(c.rot.r.z * 2.2f, -1, 1); }  // level first
        if (s.hold > arcade::HOLD_TIME - (skill >= 2 ? .5f : 1.1f) || !c.canFlip) return;
        V3 best(0, side, 0);
        float room = -1;
        for (int k = -2; k <= 2; k++) {
            const V3 way = norm(V3(k * .45f, side, 0));
            float r = 2000 - 150 * fabsf(float(k));
            for (int i = 0; i < s.numCars; i++) {
                const V3 to = flat(s.cars[i].pos - s.ballPos);
                if (i == me || s.cars[i].demoed || dot(to, way) < 0) continue;
                const float wide = len(to - way * dot(to, way));
                if (s.cars[i].team == c.team) r += fmaxf(0, 700 - wide) * .5f; else r = fminf(r, wide);
            }
            if (r > room) { room = r; best = way; }
        }
        const V3 goes = c.rot.f * dot(c.rot.f, best) + c.rot.r * dot(c.rot.r, best);
        if (dot(goes, best) < .75f && s.hold > .5f) return;  // it would go somewhere else
        move = -1;
        dodge = c.onGround ? 1 : 9;  // straight to the flip in the air
        dodgePitch = -dot(c.rot.f, best);
        dodgeYaw = dot(c.rot.r, best);
        return;
    }
    const bool kickoff = len(flat(s.ballPos)) < 5 && len(s.ballVel) < 20;

    // ---- Who goes. A car caught ahead of the ball counts as later, which is what makes the team rotate
    int step = 0, mates = 0, rank = 0;
    const float mine = path.reach[me];
    auto order = [&](int i, float t) {
        const CarView& k = s.cars[i];
        const float ahead = (k.pos.y - s.ballPos.y) * side;
        if (!kickoff) t += clampf(ahead / 900, 0, 1.2f);
        if (bots[i].role == FIRST && !bots[i].human) t -= .12f;                    // finish what you started
        if (k.boomer > 0 && !bots[i].human) t -= 1;                             // make the Boomer count
        if (bots[i].human && len(k.vel) < 150 && !kickoff) t += 1;              // a player who has stopped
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
        if (s.cars[i].team != c.team) { theirs = fminf(theirs, t); continue; }
        mates++;
        if (order(i, t) < my) rank++;
    }
    role = rank == 0 ? FIRST : rank == 1 ? SECOND : THIRD;

    const float speed = dot(c.vel, c.rot.f);
    const bool danger = path.goal == (c.team == 0 ? 0 : 1);
    const V3 ball = flat(s.ballPos), meet = path.p[step];
    const float ballY = ball.y * side, ahead = (c.pos.y - ball.y) * side;  // ballY: -Y is our own goal line
    const float bx = ball.x > 0 ? 1.f : -1.f;
    V3 target;
    V3 shotWay;
    float arrive = 0;        // seconds to arrive in, or 0 for as fast as possible
    bool challenge = false, wait = false;

    // ---- What to do
    const bool shadow = role == FIRST && !kickoff && !danger && skill > 0 && theirs + 2.3f < mine && ballY < 1500 && len(ball - own) > 1500;
    if (kickoff && role != FIRST) {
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
        // bumper up ahead puts it on their backboard faster than any of them can get back
        int back = 0, all = 0;
        for (int i = 0; i < s.numCars; i++) if (s.cars[i].team != c.team) { all++; back += !s.cars[i].demoed && (s.cars[i].pos.y - meet.y) * side > 500; }
        viaBumper = false;
        if (skill && back <= all / 3 && !danger && !kickoff && meet.y * side < 1000)
            for (int i = 0; i < arcade::WALL_BUMPERS; i++) {
                const V3 b = flat(arcade::bumperPos(i)), way = b - flat(meet);
                if (arcade::bumperPos(i).z > 600 || way.y * side < 500 || len(way) > 4600 || dot(norm(way), norm(flat(meet - c.pos))) < .2f) continue;
                if (!viaBumper || len(way) < len(at - flat(meet))) at = b;
                viaBumper = true;
            }
        // The ball keeps some of the way it was going, so the push has to make up for that
        const V3 shot = norm(norm(flat(at - meet)) * 1900 - flat(path.v[step]) * (skill >= 2 ? .8f : 0));
        shotWay = shot;
        if ((rng >> 20) % 10 == 0) aim = rnd() * (skill == 0 ? 90 : skill == 1 ? 110 : skill == 2 ? 80 : 5);
        const V3 lateral(-shot.y, shot.x, 0), to = flat(meet - c.pos);
        const float along = dot(to, shot), across = dot(to, lateral), d = len(to);
        target = meet - shot * 93 + lateral * aim;
        if (kickoff) target = V3(0, -side * 60, 0);
        else if (danger && path.goalTime < .65f) {
            // Get in the way first, and hit it from the goal side
            target = meet + norm(flat(own - meet)) * 80;
        } else if (along < 0) target = meet - shot * 715 - lateral * copysignf(460, across);  // wrong side: loop round
        else target += -shot * clampf(d * .33f - 195, 0, 900);  // line up before arriving
        if (fabsf(target.y) > Y - 100 && fabsf(target.x) > 700) target.y = copysignf(Y - 100, target.y);
    } else if (shadow) {
        // They get there first: stay between the ball and our goal and wait for the touch
        target = lerp(flat(meet), own, clampf(1500 / fmaxf(len(flat(meet) - own), 1), .25f, .7f));
        wait = true;
    } else if (role == SECOND) {
        if (ballY > Y - 3544) target = V3(-bx * 350, side * fminf(ballY - 2350, Y - 3844), 0);     // edge of the box, for the pass
        else if (ballY < 3544 - Y) target = V3(-bx * 750, -side * (Y - 450), 0);              // far post
        else target = V3(ball.x * .4f, ball.y - side * 2350, 0);
        wait = true;
    } else {
        if (ballY < 3644 - Y) target = V3(-bx * 200, -side * (Y - 100), 0);                    // in the goal
        else target = V3(-ball.x * .15f, side * fmaxf(ballY - 4100, -(Y - 500)), 0);
        wait = true;
    }
    // A goalkeeper with a shot coming catches it: straight into its way, with no flip
    const bool grab = skill > 0 && c.keeper && danger && s.holder < 0 && !kickoff && arcade::inBox(c.team, meet);
    if (grab) {
        challenge = true;
        wait = false;
        target = flat(meet);
    }
    // Heading for the ball and roughly the right way: straight through its middle, for one of the practised shots
    static constexpr int PRACTICE[BOT_SKILLS] = {8, 35, 70, 100};
    V3 contact;
    float left = 9, off = 0, close = 0;  // seconds to it, how far off the middle, and how fast they meet
    bool straight = false;
    if (challenge && !grab && !kickoff && c.onGround && speed > 450 && int((rng >> 12) % 100) < PRACTICE[skill]) {
        left = .5f;
        for (int k = 0; k < 4; k++) {
            const float f = clampf(left / BallPath::DT - 1, 0, BallPath::N - 2);
            contact = left < BallPath::DT ? s.ballPos + s.ballVel * left : lerp(path.p[int(f)], path.p[int(f) + 1], f - int(f));
            left = fmaxf(len(flat(contact - c.pos)) - 128, 1) / fmaxf(len(flat(c.vel)), 600);
        }
        const V3 way = norm(flat(c.vel)), to = norm(flat(contact - c.pos));
        off = dot(contact - c.pos, V3(-way.y, way.x, 0));
        close = dot(c.vel - s.ballVel, way);
        straight = left < 1.5f && close > 400 && contact.z < 335 && dot(way, to) > 1 - fminf(.05f + left * left * .3f, .4f) &&
                   dot(to, shotWay) > (danger ? .2f : viaBumper ? .96f : ballY < 0 ? .3f : .65f);
        if (straight) target = contact;
    }
    if (!challenge && !kickoff) {
        // Coming back past the ball: swing out on the far side, clear of team-mates and the play
        if (ahead > -270 && ballY > 2144 - Y) {
            const float lane = skill == 0 ? 0 : -bx * clampf(1300 + fabsf(ball.x) * .35f, 1300, 2400);
            target = V3(lane, ball.y - side * 1100, 0);
            wait = false;
        }
        target.y = clampf(target.y, -(Y - 60), Y - 60);
        // Boost on the way, if it costs little. Big pads are worth it for longer, now that a tank holds 200
        const bool team = skill >= 2;
        if (c.boost < (team ? 130 : 80) && !(danger && path.goalTime < 2)) {
            const float direct = len(flat(target - c.pos));
            float best = (c.boost < 35 ? 1500 : c.boost < 80 ? 650 : 350) * .87f;
            V3 pick = target;
            for (int i = 0; i < CEILING_PADS; i++) {
                if (!(s.pads >> i & 1)) continue;
                const V3 p = physics::padPos(i);
                const bool big = physics::padBig(i);
                if (!big && c.boost >= 80) continue;
                // Never ahead of the play, except for the second car, which takes the boost the other side needs
                const bool steal = team && big && role == SECOND && p.y * side > 100 && ballY > 300 && ballY < Y - 1944 && !danger;
                if ((p.y - ball.y) * side > (steal ? 1800 : ballY > Y - 3544 ? -1200 : -300)) continue;
                float cost = len(flat(p - c.pos)) + len(flat(target - p)) - direct;
                if (big) {
                    cost = cost * .5f - (steal ? 1200 : 200);
                    for (int k = 0; team && k < s.numCars; k++) {  // leave it to a team-mate who needs it more and is about as near
                        const CarView& m = s.cars[k];
                        if (k != me && m.team == c.team && !m.demoed && m.boost + 30 < c.boost && len(flat(p - m.pos)) < len(flat(p - c.pos)) + 700) cost += 900;
                    }
                } else if (dot(norm(flat(p - c.pos)), c.rot.f) < .3f) cost += 500;
                if (cost < best) { best = cost; pick = p; }
            }
            if (len(pick - target) > 1) { target = flat(pick); wait = false; }
        }
    }

    // ---- Driving
    if (flip) return;
    if (!c.onGround) {
        if (air && flight != F_BOOMER) {  // keep the meeting point fresh while flying
            const float f = clampf(airLeft / BallPath::DT - 1, 0, BallPath::N - 2);
            const int k = int(f);
            const V3 p = airLeft < BallPath::DT ? s.ballPos + (path.p[0] - s.ballPos) * fmaxf(airLeft / BallPath::DT, 0) : lerp(path.p[k], path.p[k + 1], f - k);
            if (flight != F_PINCH) airWay = norm(goal + V3(0, 0, 250) - p);
            airTarget = meetAt(flight, p, airWay, side);
        }
        return;
    }
    if (air > 30) air = 0;
    V3 d = target - c.pos;
    float dist = len(flat(d));
    if (wait && dist < 500) { d = ball - c.pos; if (len(flat(d)) > 100) dist = fminf(dist, 500); }  // in place: turn to face the ball
    const float ang = atan2f(dot(d, c.rot.r), dot(d, c.rot.f));
    out.steer = clampf(ang * (straight ? 6 : 3.2f), -1, 1);
    out.throttle = skill == 0 ? .8f : 1;
    if (wait) out.throttle = dist < 500 ? (fabsf(ang) > .3f ? .35f : speed > 400 ? -.2f : .1f) : clampf((dist - 200) / 900 - (speed - 900) / 1500 + .5f, -.4f, 1);
    if (fabsf(ang) > 1.7f && speed > 500 && c.pos.z < 60) out.slide = true;
    if (fabsf(ang) > 1.2f && speed > 1400) out.throttle = .1f;
    bool hurry = challenge ? dist > (skill >= 2 ? 350 : 1200) : dist > (skill >= 2 ? 1800 : 2500);
    if (kickoff && role == FIRST) hurry = true;
    out.boost = skill > 0 && fabsf(ang) < .24f && !c.supersonic && speed < (skill == 1 ? 1700 : 2250) && c.boost > 0 && hurry && out.throttle > .5f;

    if (skill >= 2 && !kickoff && !danger) {
        // Boost is for the play: with little left, save it unless it wins the race to the ball
        if (c.boost < (challenge ? 30 : 60) && (challenge ? theirs > mine + 1 : dist < 6000)) out.boost = false;
        // Boosting on at full speed leaves a light wall. Worth it across an opponent's path, never across a team-mate's.
        if (c.supersonic && fabsf(ang) < .3f && c.boost > (skill == 3 ? 30 : 80) + (challenge ? 0 : 10)) {
            bool cut = false, block = false;
            const V3 way = flat(c.vel) * .9f;
            for (int i = 0; i < s.numCars; i++) {
                const CarView& k = s.cars[i];
                if (i == me || k.demoed) continue;
                const V3 toBall = flat(s.ballPos + s.ballVel * .5f - k.pos);
                const V3 go = len(toBall) > 300 && len(k.vel) > 300 ? norm(norm(flat(k.vel)) + norm(toBall)) * fmaxf(len(flat(k.vel)), 1200) * 2.4f : flat(k.vel) * 2;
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
    // Over light walls. The easier levels do not always see them.
    if ((rng >> 18) % 30 == 0) alert = int((rng >> 9) % 100) < (skill == 0 ? 25 : skill == 1 ? 60 : skill == 2 ? 85 : 100);
    if (alert && !hop && !dodge && !air && !flip && c.canFlip && c.rot.u.z > .9f && speed > 500 && wallAhead(s, me)) { hop = 1; return; }

    if (grab) {
        const V3 soon = s.ballPos + s.ballVel * .3f - (c.pos + c.vel * .3f);
        if (c.onGround && c.rot.u.z > .9f && !dodge && !air && len(flat(soon)) < 260 && soon.z > 150 && soon.z < 420) kick = soon.z > 260 ? 26 : 12;  // a jump up to it
        return;
    }
    // ---- Dodges
    const V3 b = s.ballPos + s.ballVel * .18f - (c.pos + c.vel * .18f);
    const float bAng = atan2f(dot(b, c.rot.r), dot(b, c.rot.f)), near = len(flat(b));
    const bool flatOut = !dodge && !air && !flip && c.canFlip && c.pos.z < 60;
    const bool goodHit = dot(flat(b), flat(goal - s.ballPos)) > 0 || (danger && b.y * side > 0);
    // The easier levels dodge into the ball less often, and so does Legend when nobody is behind it
    const int often = skill == 0 ? 6 : skill == 1 ? 8 : skill == 2 ? 14 : mates ? 100 : 30;
    const bool eager = kickoff || danger || int((rng >> 8) % 100) < often;
    // The practised ones start earlier, once the car is about to run straight into the ball
    if (straight && flatOut && fabsf(c.rot.r.z) < .05f && fabsf(off) < 45) {
        int h = 0, sp = 0;
        for (int i = 1; i < Move::HEIGHTS; i++) if (fabsf(contact.z - Move::HEIGHT[i]) < fabsf(contact.z - Move::HEIGHT[h])) h = i;
        for (int i = 1; i < Move::SPEEDS; i++) if (fabsf(close - Move::SPEED[i]) < fabsf(close - Move::SPEED[sp])) sp = i;
        for (int late = 0; late < 2 && fabsf(contact.z - Move::HEIGHT[h]) < 45; late++)
            if (fabsf(left * TICK_HZ - MOVES[late][h][sp].lead) <= 2.5f) {
                dodge = 1;
                move = int8_t((late * Move::HEIGHTS + h) * Move::SPEEDS + sp);
                dodgeYaw = 0;
                return;
            }
    }
    if (challenge && flatOut && s.ballPos.z < (skill >= 2 ? 320 : 230) && near < (kickoff ? 380 : 210 + fmaxf(0, dot(flat(c.vel - s.ballVel), norm(flat(s.ballPos - c.pos)))) * .11f) &&
        fabsf(bAng) < .85f && goodHit && eager) {
        dodge = 1;
        move = -1;
        dodgePitch = -cosf(bAng);
        dodgeYaw = sinf(bAng);
        return;
    }
    // Front flips for speed, when out of boost with room ahead
    if (skill >= 2 && flatOut && fabsf(ang) < .12f && fabsf(c.rot.r.z) < .05f &&
        c.boost < 12 && dist > 2300 && speed > 1000 && speed < 1900) {
        dodge = 1;
        move = -1;
        dodgePitch = -1;
        dodgeYaw = 0;
        return;
    }
    // Speed flip to the kickoff
    if (skill == 3 && (mates || aim > 0) && flatOut && c.boost > 20 && fabsf(ang) < .12f && fabsf(c.rot.r.z) < .05f && speed > 650 && speed < 1500 &&
        kickoff && role == FIRST && dist > 2300) {
        flip = 1;
        flipSide = ang > 0 ? 1.f : -1.f;
        return;
    }

    // ---- A Boomer: worth a tank of boost while the others have the ball in hand
    if (skill >= 2 && flatOut && !kickoff && !danger && role != FIRST && c.boost > 120 && c.boomer <= 0 && fabsf(speed) < 1500)
        for (int i = 0; i < arcade::BOOMERS; i++) {
            const V3 at = arcade::boomerPos(i);
            const float T = 4, off = len(flat(at - c.pos - c.vel * T));
            if (!(s.boomers >> i & 1) || off > 2600 || len(flat(at - c.pos)) > 2600) continue;
            takeOff(c, F_BOOMER, at, V3(), T);
            return;
        }

    // ---- Aerials: the soonest point in the air this car can fly to. A pinch comes first, then wheels first, then the nose
    if (skill >= 1 && flatOut && !kickoff && c.boost > (skill == 3 ? 24 : 45) && (role == FIRST || (skill == 3 && role == SECOND && danger)) && fabsf(speed) > 300) {
        const int can = int((rng >> 10) % 100);
        for (Flight f : {F_PINCH, F_WHEELS, F_HIT}) {
            if (role != FIRST && !danger && f != F_PINCH) break;
            if (skill == 1 && f != F_PINCH) break;
            if (f != F_HIT && can >= (skill == 1 ? 25 : skill == 2 ? 60 : 97)) continue;
            for (int i = f == F_WHEELS ? 7 : 5; i < 23; i++) {
                const V3 p = path.p[i];
                if (p.z < (f == F_PINCH ? 200 : 330) || p.z > (skill == 3 ? 1700 : 1000)) continue;
                const float T = (i + 1) * BallPath::DT;
                if (T > arrive + (f == F_HIT ? .25f : f == F_WHEELS ? 1 : 1.5f) && !danger) break;  // the ground is quicker
                if (theirs < T - (f == F_WHEELS ? .4f : .7f) && !danger) break;
                V3 way = norm(goal + V3(0, 0, 250) - p);
                if (f == F_PINCH && !wallBy(p, side, way)) continue;
                const V3 at = meetAt(f, p, way, side), to = flat(at - c.pos);
                if (dot(to, c.rot.f) < (f == F_PINCH ? .85f : .93f) * len(to)) continue;
                if (f != F_PINCH && !danger && ((goal.y - p.y) * side < 500 || dot(to, flat(goal - p)) < 0)) continue;
                const V3 free = c.pos + c.vel * T + V3(0, 0, -325 * T * T) + c.rot.u * (580 * T - 45) + V3(0, 0, f == F_WHEELS || p.z < 700 ? 0 : 292 * (T - .22f));
                // It boosts for what is left after pointing the nose and, wheels first, turning over
                const float coast = f == F_WHEELS ? COAST : 0, burn = T - coast - .38f;
                if (burn < .15f) continue;
                const V3 a = (at - free) * (1 / (burn * (burn / 2 + coast)));
                if (len(a) > (skill == 3 ? 950 : 800) || len(a) / 1060 * burn * 33.3f > c.boost - 4) continue;
                const float into = dot(c.vel + a * burn, way);
                if (f == F_PINCH ? into < 850 : f == F_WHEELS && into - dot(path.v[i], way) < 150) continue;
                if (takeOff(c, f, at, way, T)) return;
            }
        }
    }

    if (fabsf(speed) < 90 && !wait) { if (++stuck > 40) { stuck = 0; reverse = 110; } } else stuck = 0;
}

bool Bot::takeOff(const CarView& c, Flight f, V3 at, V3 way, float T) {
    air = 1;
    flight = f;
    airLeft = T;
    airTarget = at;
    airWay = way;
    lastF = c.rot.f;
    lastR = c.rot.r;
    return true;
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
    out.boost = !belly && t > 4 && ((flight == F_PINCH && T < .25f) || len(a) > (belly || T < coast + .3f ? 80 : 180)) && dot(want, c.rot.f) > .88f;
    out.throttle = 1;
    lastF = c.rot.f;
    lastR = c.rot.r;
    if (airLeft < (flight == F_WHEELS ? -.45f : -.25f) || (t > 30 && (c.onGround || (len(a) > 4000 && T > coast + .15f)))) air = 0;
}

void Bot::act(const Snapshot& s, int me) {
    const CarView& c = s.cars[me];
    if (parry) {
        const int t = parry++;
        out = CarInput();
        out.jump = t < 6 || (t > 8 && t < 13);
        if (t > 8 && t < 13) out.pitch = -1;
        if (t > 60 && (c.onGround || t > 200)) parry = 0;
        return;
    }
    if (c.onGround && c.rot.u.z < -.7f) out.throttle = 0;  // a bot does not hang about on the ceiling
    if (kick) {
        out = CarInput();
        out.jump = --kick > 1;
        return;
    }
    if (air) { fly(c, s.ballPos); return; }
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
        out.boost = true;
        if (t <= 6) out.steer = -.35f * flipSide;
        out.jump = (t > 6 && t < 13) || t == 16;
        if (t == 16) { out.pitch = -1; out.yaw = .6f * flipSide; }
        if (t > 16) out.pitch = 1;
        if (t > 95 || (t > 40 && c.onGround)) flip = 0;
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
        out.jump = t < 8 || (t > 11 && t < 16);
        out.boost = false;
        out.pitch = out.yaw = out.roll = 0;
        if (t > 11 && t < 16) { out.pitch = dodgePitch; out.yaw = dodgeYaw; }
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
    if (!c.onGround) {  // land wheels down, facing the way we travel
        out.jump = out.boost = false;
        out.roll = clampf(c.rot.r.z * 2.2f, -1, 1);
        out.pitch = clampf(-c.rot.f.z * 1.6f, -1, 1);
        V3 v = flat(c.vel);
        out.yaw = len(v) > 300 ? clampf(dot(norm(v), c.rot.r) * 1.2f, -1, 1) : 0;
    }
}
