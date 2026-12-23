// Simple rule-based opponents: meet the ball, get goal-side of it, hit it at the net.
#include "bot.h"

void predictBall(const Snapshot& s, BallPath& o) {
    V3 p = s.ballPos, v = s.ballVel;
    const float dt = BallPath::DT / 2;
    for (int i = 0; i < BallPath::N * 2; i++) {
        v.z -= 650 * dt;
        v = v * (1 - .03f * dt);
        p += v * dt;
        if (p.z < 93) { p.z = 93; v.z = v.z < -90 ? -v.z * .6f : 0; v.x *= .97f; v.y *= .97f; }
        if (p.z > field::H - 93) { p.z = field::H - 93; v.z = -fabsf(v.z) * .6f; }
        if (fabsf(p.x) > field::X - 93) { p.x = copysignf(field::X - 93, p.x); v.x *= -.6f; }
        if (fabsf(p.y) > field::Y - 93 && (fabsf(p.x) > field::GOAL_X || p.z > field::GOAL_Z)) {
            p.y = copysignf(field::Y - 93, p.y);
            v.y *= -.6f;
        }
        if (i & 1) o.p[i / 2] = p;
    }
}

void Bot::think(const Snapshot& s, const BallPath& path, int me, int skill) {
    const CarView& c = s.cars[me];
    const float side = c.team == 0 ? 1.f : -1.f;  // direction of attack along Y
    const V3 goal(0, side * (field::Y + 100), 200), home(0, -side * (field::Y - 300), 0);
    auto rnd = [&] { rng = rng * 1664525 + 1013904223; return float(rng >> 16) / 32768.f - 1; };
    out = CarInput();

    // Closest player on the team goes for the ball, the rest cover
    int rank = 0;
    auto eta = [&](const CarView& k) {
        float behind = (s.ballPos.y - k.pos.y) * (k.team == 0 ? 1 : -1);
        return len(flat(s.ballPos - k.pos)) + (behind < 0 ? 1500 : 0);
    };
    float mine = eta(c);
    for (int i = 0; i < s.numCars; i++)
        if (i != me && s.cars[i].team == c.team && !s.cars[i].demoed && eta(s.cars[i]) < mine) rank++;

    // Earliest point on the ball's path this car can reach
    float speed = dot(c.vel, c.rot.f), fast = c.boost > 15 && skill > 0 ? 2050 : 1450;
    V3 meet = path.p[BallPath::N - 1];
    for (int i = 0; i < BallPath::N; i++) {
        float t = (i + 1) * BallPath::DT, v = fminf(fast, fmaxf(speed, 300) + 700 * t);
        if (path.p[i].z < 260 && len(flat(path.p[i] - c.pos)) - 130 < (speed + v) * .5f * t) { meet = path.p[i]; break; }
    }

    V3 target;
    bool attacking = rank == 0;
    if (attacking) {
        V3 shot = norm(flat(goal - meet));
        if (rng % 7 == 0) aim = rnd() * (skill == 0 ? 90 : skill == 1 ? 40 : 12);
        V3 lateral(-shot.y, shot.x, 0);
        float along = dot(flat(meet - c.pos), shot), across = dot(flat(meet - c.pos), lateral);
        target = meet - shot * 95 + lateral * aim;
        if (along < 0) {  // wrong side: loop round behind the ball
            target = meet - shot * 700 - lateral * copysignf(420, across);
        } else if (skill > 0) {
            float d = len(flat(meet - c.pos));
            target += -shot * clampf(d * .35f - 150, 0, 900);  // line up before arriving
        }
        if (fabsf(target.y) > field::Y - 100 && fabsf(target.x) > 700) target.y = copysignf(field::Y - 100, target.y);
    } else {
        target = lerp(home, flat(s.ballPos), rank == 1 ? .45f : .2f);
        target.x = clampf(target.x * .6f, -2500, 2500);
        if (c.boost < 45) {
            float best = 2600;
            for (int i = 0; i < NUM_PADS; i++) {
                if (!(s.pads >> i & 1)) continue;
                V3 p = physics::padPos(i);
                float d = len(flat(p - c.pos)) * (physics::padBig(i) ? .5f : 1);
                if (d < best && (p.y - s.ballPos.y) * side < 0) { best = d; target = p; }
            }
        }
    }

    V3 d = target - c.pos;
    float dist = len(flat(d)), ang = atan2f(dot(d, c.rot.r), dot(d, c.rot.f));
    if (!c.onGround) return;  // act() levels the car
    out.steer = clampf(ang * 3.2f, -1, 1);
    out.throttle = skill == 0 ? .8f : 1;
    if (!attacking && dist < 700) out.throttle = clampf(dist / 900 - speed / 2300, -.3f, 1);
    if (fabsf(ang) > 1.7f && speed > 500 && c.pos.z < 60) out.slide = true;
    if (fabsf(ang) > 1.2f && speed > 1500) out.throttle = .1f;
    out.boost = skill > 0 && fabsf(ang) < .22f && !c.supersonic && c.boost > 0 && (attacking ? dist > (skill == 2 ? 350 : 1200) : dist > 2500);

    // Dodge into the ball
    V3 b = s.ballPos + s.ballVel * .18f - (c.pos + c.vel * .18f);
    float bAng = atan2f(dot(b, c.rot.r), dot(b, c.rot.f));
    if (attacking && !dodge && c.canFlip && c.pos.z < 60 && s.ballPos.z < (skill == 2 ? 320 : 230) && len(flat(b)) < 330 &&
        fabsf(bAng) < .8f && (goal.y - c.pos.y) * side > 0 && dot(flat(b), flat(goal - s.ballPos)) > 0 && (skill > 0 || rng % 5 == 0)) {
        dodge = 1;
        dodgePitch = -cosf(bAng);
        dodgeYaw = sinf(bAng);
    } else if (skill == 2 && !dodge && c.pos.z < 60 && c.boost < 5 && dist > 2600 && fabsf(ang) < .1f && speed > 1100 && speed < 1900) {
        dodge = 1;  // dodge forward to gain speed
        dodgePitch = -1;
        dodgeYaw = 0;
    }

    if (fabsf(speed) < 90) { if (++stuck > 40) { stuck = 0; reverse = 110; } } else stuck = 0;
}

void Bot::act(const Snapshot& s, int me) {
    const CarView& c = s.cars[me];
    if (dodge) {
        int t = dodge++;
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
