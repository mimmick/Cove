// The garage: wheels, the boost flame, and the ten vehicles of vehicles.h, which Boostline has too.
#include "cars.h"

namespace {
// Radius 15, axle along Y: a dark disc inside a ring of light, with three lit slots to show it turning
void buildWheel(MeshBuilder& b, Garage& g) {
    const uint32_t tyre = rgba(0x15122f), tread = rgba(0x241e54);
    auto wheel = [&](int N, int slot) {
        b.begin(1 / CAR_SCALE);
        for (int i = 0; i < N; i++) {
            const float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
            auto P = [&](float t, float r, float y) { return V3(cosf(t) * r, y, sinf(t) * r); };
            b.quad(P(t0, 15, -5.4f), P(t1, 15, -5.4f), P(t1, 15, 5.4f), P(t0, 15, 5.4f), P((t0 + t1) / 2, 1, 0), tread);
            for (float q : {-1.f, 1.f}) {
                const V3 n(0, q, 0);
                b.quad(P(t0, 15, 5.4f * q), P(t1, 15, 5.4f * q), P(t1, 12.6f, 6.7f * q), P(t0, 12.6f, 6.7f * q), n, tyre);
                b.quad(P(t0, 12.6f, 6.7f * q), P(t1, 12.6f, 6.7f * q), P(t1, 9.8f, 6.7f * q), P(t0, 9.8f, 6.7f * q), n, STRIP);
                b.tri({0, 5.2f * q, 0}, P(t0, 9.8f, 6.7f * q), P(t1, 9.8f, 6.7f * q), n, i % slot ? tyre : PAINT);
            }
        }
        return b.end();
    };
    g.wheel = wheel(12, 4);
    g.wheelFar = wheel(6, 2);  // for cars a long way off
}
// Boost flame: a white-hot core inside a cone of team colour and magenta, pointing back from the origin
void buildFlame(MeshBuilder& b, Garage& g) {
    b.begin(1 / CAR_SCALE);
    const int N = 8;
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
        buildHoop(b, m == &g.hoop ? 18 : 9);
        *m = b.end();
    }
    for (int i = 0; i < NUM_BODIES; i++) {
        b.begin(1 / CAR_SCALE);
        VEHICLES[i].build(b);
        g.body[i] = b.endOutlined();
    }
}
