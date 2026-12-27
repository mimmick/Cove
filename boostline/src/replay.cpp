#include "replay.h"
#include <algorithm>

namespace {
constexpr float PLACE = 4, TURN = 32000, ROLL = 10000, SPRING = 6, SIZE = 100;
void put(int16_t (&o)[3], V3 v, float k) {
    const float a[3] = {v.x, v.y, v.z};
    for (int i = 0; i < 3; i++) o[i] = int16_t(lrintf(clampf(a[i] * k, -32767, 32767)));
}
V3 get(const int16_t (&v)[3], float k) { return V3(v[0], v[1], v[2]) * (1 / k); }
// Three numbers for the way something faces and one for its roll, measured from an axis that is never in line with it
V3 facing(const int16_t (&o)[4]) { return norm(V3(o[0], o[1], o[2])); }
V3 zero(V3 f) { return norm(cross(fabsf(f.z) < .9f ? V3(0, 0, 1) : V3(1, 0, 0), f)); }
void put(int16_t (&o)[4], const Basis& b) {
    const float a[3] = {b.f.x, b.f.y, b.f.z};
    for (int i = 0; i < 3; i++) o[i] = int16_t(lrintf(clampf(a[i], -1, 1) * TURN));
    const V3 f = facing(o), r = zero(f);
    o[3] = int16_t(lrintf(atan2f(dot(b.r, cross(f, r)), dot(b.r, r)) * ROLL));
}
Basis get(const int16_t (&o)[4]) {
    Basis b;
    b.f = facing(o);
    const V3 r = zero(b.f), u = cross(b.f, r);
    const float a = o[3] / ROLL;
    b.r = r * cosf(a) + u * sinf(a);
    b.u = cross(b.f, b.r);
    return b;
}
enum { GROUND = 1, BOOST = 2, SONIC = 4, DEMOED = 8, FLIP = 16, AURA = 32, OVERLOAD = 64, REBOOT = 128, KEEPER = 256, DRIFTS = 512, BROKE = 1024 };
}

void Replay::add(const Snapshot& s, const TickEvents& e, CarBits ballCams) {
    pending.ballCams = ballCams;
    if (e.lastTouch >= 0 && e.ballHit * .05f >= pending.force) {
        pending.by = int8_t(e.lastTouch);
        pending.hit = std::max(pending.hit, uint8_t(e.hit));
        pending.force = uint8_t(clampf(e.ballHit * .05f, 0, 255));
    }
    if (e.bumper >= 0) pending.bumper = int8_t(e.bumper);
    pending.demoed |= e.demoed;
    for (int i = 0; i < s.numCars; i++) if (e.broke >> i & 1) pending.cars[i].is = BROKE;
    if (++wait == STEP) write(s);
}

void Replay::write(const Snapshot& s) {
    Frame& o = const_cast<Frame&>(slot(head));
    memcpy(static_cast<void*>(&o), &pending, step);
    o.pads = s.pads;
    put(o.ball, s.ballPos, PLACE);
    put(o.turn, s.ballRot);
    o.holder = s.holder;
    o.dangerBy = s.danger > 0 ? s.dangerBy : int8_t(-1);
    o.hold = uint8_t(s.hold * 50);
    o.boomers = s.boomers;
    o.targets[0] = s.targets[0];
    o.targets[1] = s.targets[1];
    last = s.bumpers;
    for (int i = 0; i < s.numCars; i++) {
        const CarView& c = s.cars[i];
        Car& k = o.cars[i];
        put(k.p, c.pos, PLACE);
        put(k.turn, c.rot);
        for (int w = 0; w < 4; w++) k.wheel[w] = int8_t(clampf(c.wheel[w] * SPRING, -127, 127));
        k.boost = uint8_t(c.boost);
        k.boomer = uint8_t(clampf(c.boomer * 12, 0, 255));
        k.size = uint8_t(c.size * SIZE);
        k.is = uint16_t(k.is | c.onGround * GROUND | c.boosting * BOOST | c.supersonic * SONIC | c.demoed * DEMOED | c.canFlip * FLIP | c.aura * AURA |
                        c.overload * OVERLOAD | (c.reboot > 0) * REBOOT | c.keeper * KEEPER | c.drifts * DRIFTS);
    }
    head = (head + 1) % FRAMES;
    if (n < FRAMES) n++;
    wait = 0;
    pending = {};
    pending.by = pending.bumper = -1;
}

void Replay::at(float t, Snapshot& o) const {
    if (n < 2) return;
    const float x = clampf(t / DT, 0, n - 1.001f);
    const int i = int(x);
    const float k = x - i;
    const Frame &a = frame(i), &b = frame(i + 1), &near = k < .5f ? a : b;
    auto mix = [&](const int16_t (&p)[3], const int16_t (&q)[3], V3& pos, V3& vel) {
        const V3 v = get(p, PLACE), w = get(q, PLACE);
        const bool jumped = len(w - v) > 400;  // back at its own end after a demolition
        pos = jumped ? k < .5f ? v : w : lerp(v, w, k);
        vel = jumped ? V3() : (w - v) * (1 / DT);
    };
    mix(a.ball, b.ball, o.ballPos, o.ballVel);
    o.ballRot = lerp(get(a.turn), get(b.turn), k);
    o.pads = near.pads;
    o.holder = near.holder;
    o.hold = near.hold / 50.f;
    o.dangerBy = near.dangerBy;
    o.danger = near.dangerBy >= 0 ? 1 : 0;
    o.boomers = near.boomers;
    o.targets[0] = near.targets[0];
    o.targets[1] = near.targets[1];
    for (int c = 0; c < o.numCars; c++) {
        const Car &p = a.cars[c], &q = b.cars[c], &m = near.cars[c];
        CarView& v = o.cars[c];
        mix(p.p, q.p, v.pos, v.vel);
        v.rot = lerp(get(p.turn), get(q.turn), k);
        for (int w = 0; w < 4; w++) v.wheel[w] = lerpf(p.wheel[w], q.wheel[w], k) / SPRING;
        v.boost = m.boost;
        v.boomer = m.boomer / 12.f;
        v.size = m.size / SIZE;
        v.onGround = m.is & GROUND;
        v.boosting = m.is & BOOST;
        v.supersonic = m.is & SONIC;
        v.demoed = m.is & DEMOED;
        v.canFlip = m.is & FLIP;
        v.aura = m.is & AURA;
        v.overload = m.is & OVERLOAD;
        v.reboot = m.is & REBOOT ? 1 : 0;
        v.keeper = m.is & KEEPER;
        v.drifts = m.is & DRIFTS;
    }
}

void Replay::tired(float t, arcade::Bumpers& o) const {
    bool later[arcade::BUMPERS] = {};
    for (int i = 0; i < arcade::BUMPERS; i++) o.rest[i] = last.rest[i];
    for (int i = n - 1; i >= 0; i--) {  // the newest first. One that is hit later was fresh before, as far as the recording knows
        const int k = frame(i).bumper;
        if (k < 0 || (later[k] && o.rest[k] > 0)) continue;
        later[k] = true;
        o.rest[k] = i * DT <= t ? arcade::TIRED_TIME - (t - i * DT) : 0;
    }
    for (int i = 0; i < arcade::BUMPERS; i++)
        if (!later[i] && o.rest[i] > 0 && (o.rest[i] += length() - t) > arcade::TIRED_TIME) o.rest[i] = 0;
}

float Replay::lastTouch(int car, float before) const {
    for (int i = std::min(n - 1, int(before / DT)); i >= 0; i--) if (frame(i).by == car) return i * DT;
    return -1;
}
static_assert(offsetof(Replay::Frame, cars) == 36 && sizeof(Replay::Car) == 24);
