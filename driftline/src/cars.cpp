// The garage: wheels, the boost flame, and the sixteen vehicles of vehicles.h, which Boostline has too.
#include "cars.h"
#include "physics.h"

namespace {
// Radius 15, axle along Y: a dark disc inside a ring of light, with three lit slots to show it turning. `out` says which
// sides are worth a look: on a car only the outer one. Its dark parts are always lit alike, which lets them share corners
constexpr uint32_t TYRE = rgba(0x1b1740, GLOW), SIDE = rgba(0x120f28, GLOW);
void addWheel(MeshBuilder& b, int N, V3 at, float r, float wide, float to, bool both) {  // to: 1 or -1, the side of it that is outside
    auto P = [&](int i, float rad, float y) { const float t = 2 * float(M_PI) * i / N; return at + V3(cosf(t) * rad * r, y * wide, sinf(t) * rad * r); };
    for (int i = 0; i < N; i++) b.quad(P(i, 1, -5.4f), P(i + 1, 1, -5.4f), P(i + 1, 1, 5.4f), P(i, 1, 5.4f), P(i, 1, 0) + P(i + 1, 1, 0) - at * 2, TYRE);
    for (float q : {to, -to}) {
        const V3 n(0, q, 0);
        const bool plain = q != to && !both;
        for (int i = 0; i < N; i++) {
            if (!plain) {
                b.quad(P(i, 1, 5.4f * q), P(i + 1, 1, 5.4f * q), P(i + 1, .84f, 6.6f * q), P(i, .84f, 6.6f * q), n, SIDE);
                b.quad(P(i, .84f, 6.6f * q), P(i + 1, .84f, 6.6f * q), P(i + 1, .66f, 6.6f * q), P(i, .66f, 6.6f * q), n, STRIP);
                if (N % 5 == 0 && i % (N / 5) == 0 && N > 5) b.tri(P(i, .6f, 6.9f * q), P(i + 1, .6f, 6.9f * q), P(i, .12f, 6.9f * q), n, PAINT);
            }
            const float e = plain ? 1 : .66f, y = (plain ? 5.4f : 6.4f) * q;
            if (i > 1) b.tri(P(0, e, y), P(i - 1, e, y), P(i, e, y), n, SIDE);
        }
    }
}
// The same from far away, a few pixels high: a tyre with a ring of light on the side that shows
void addFarWheel(MeshBuilder& b, V3 at, float r, float wide, float to, bool both) {
    constexpr int N = 5;
    auto P = [&](int i, float rad, float y) { const float t = 2 * float(M_PI) * i / N; return at + V3(cosf(t) * rad * r, y * wide, sinf(t) * rad * r); };
    for (int i = 0; i < N; i++) b.quad(P(i, 1.04f, -5.4f), P(i + 1, 1.04f, -5.4f), P(i + 1, 1.04f, 5.4f), P(i, 1.04f, 5.4f), P(i, 1, 0) + P(i + 1, 1, 0) - at * 2, TYRE);
    for (float q : {to, -to}) {
        if (q != to && !both) break;  // that one is under the car
        for (int i = 0; i < N; i++) b.quad(P(i, 1.04f, 5.4f * q), P(i + 1, 1.04f, 5.4f * q), P(i + 1, .7f, 6.6f * q), P(i, .7f, 6.6f * q), {0, q, 0}, STRIP);
        for (int i = 2; i < N; i++) b.tri(P(0, .7f, 6.5f * q), P(i - 1, .7f, 6.5f * q), P(i, .7f, 6.5f * q), {0, q, 0}, SIDE);
    }
}
void buildWheel(MeshBuilder& b, Garage& g) {
    auto wheel = [&](int N, bool both) { b.begin(1 / CAR_SCALE); addWheel(b, N, {}, 15, 1, 1, both); return b.end(); };
    g.wheel = wheel(10, false);
    g.wheelFar = wheel(6, false);  // for cars further off
    g.fullWheel = wheel(10, true);  // a cycle shows both sides
    g.fullWheelFar = wheel(6, true);
    b.begin(1 / CAR_SCALE);  // what a very wide tyre has on its tread, or it would be all black from behind
    for (int i = 0; i < 10; i++) {
        auto P = [](float at, float y) { const float t = 2 * float(M_PI) * at / 10; return V3(cosf(t) * 15.1f, y, sinf(t) * 15.1f); };
        b.quad(P(i + .3f, -4.6f), P(i + .7f, -4.6f), P(i + .7f, 4.6f), P(i + .3f, 4.6f), P(i + .5f, 0), i & 1 ? PAINT3 : STRIP);
    }
    g.bars = b.end();
}
// Boost flame: a white-hot core inside a cone of team colour and magenta, pointing back from the origin
void buildFlame(MeshBuilder& b, Garage& g) {
    b.begin(1 / CAR_SCALE);
    const int N = 6;
    for (int i = 0; i < N; i++) {
        float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float r, float x) { return V3(x, cosf(t) * r, sinf(t) * r); };
        V3 o = P((t0 + t1) / 2, 1, 0);
        for (int k = 0; k < 2; k++) {
            float r = k ? 4.6f : 7.6f, w = k ? 5.2f : 8.8f, mid = k ? -9.f : -12.f, tip = k ? -26.f : -44.f;
            // The core sits just behind the outer cone's mouth, seen from the rear
            uint32_t c = k ? rgba(0xfffbe6, GLOW) : i & 1 ? rgba(0xff4fa8, GLOW) : STRIP;
            float lift = k ? -14.f : 0;
            b.quad(P(t0, r, lift), P(t1, r, lift), P(t1, w, mid + lift), P(t0, w, mid + lift), o, c);
            b.tri(P(t0, w, mid + lift), P(t1, w, mid + lift), {tip + lift * (k ? 1.6f : 1), 0, 0}, o - V3(.3f, 0, 0), c);
        }
    }
    g.flame = b.end();
}
}  // namespace

void buildGarage(MeshBuilder& b, Garage& g) {
    buildWheel(b, g);
    buildFlame(b, g);
    for (Mesh* m : {&g.hoop, &g.hoopFar}) {
        b.begin(1 / CAR_SCALE);
        buildHoop(b, m == &g.hoop ? 12 : 6);
        *m = b.end();
    }
    for (int level = 0; level < VEHICLE_LEVELS; level++)
        for (int i = 0; i < NUM_BODIES; i++) {
            b.begin(1 / CAR_SCALE);
            Mesh m = buildVehicle(b, i, level);
            if (level == VEHICLE_LEVELS - 1) {  // from far away its wheels are part of it
                if (i >= FIRST_ODD) {
                    for (const OddWheel& o : ODD[i - FIRST_ODD]) if (o.rad) addFarWheel(b, {o.x, o.y, o.rad - 17}, o.rad, o.wide, 1, true);
                } else if (i >= FIRST_CYCLE) {
                    const CycleWheels& c = CYCLES[i - FIRST_CYCLE];
                    addFarWheel(b, {c.frontX, 0, c.frontRad - 17}, c.frontRad, c.frontWide, 1, true);
                    addFarWheel(b, {c.backX, 0, c.backRad - 17}, c.backRad, c.backWide, 1, true);
                } else {
                    const CarShape s = physics::shape(i);
                    for (float q : {-1.f, 1.f}) {
                        addFarWheel(b, {s.frontWheel.x, q * (s.size.y / 2 - 5.5f), s.frontRad - 17}, s.frontRad, s.frontRad / 15, q, false);
                        addFarWheel(b, {s.backWheel.x, q * (s.size.y / 2 - 5.5f), s.backRad - 17}, s.backRad, s.backRad / 15, q, false);
                    }
                }
                for (size_t k = m.first + m.count; k < b.out.size(); k++) b.out[k].nx = b.out[k].ny = b.out[k].nz = 0;
                m.count = int(b.out.size()) - m.first;
            }
            g.body[level][i] = m;
        }
}
