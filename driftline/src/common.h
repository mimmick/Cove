// Small shared math and constants. Units are "uu" (1 uu = 1 cm), Z is up, and
// the axes are left-handed (X forward, Y right), the same as the physics.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

constexpr float MAX_BOOST = 100;
// The game advances TICK_RATE times a second. The physics has a second of its own, which passes `tempo` times as fast as ours. That is
// what makes the game fast: every speed goes up by the same factor, and a car still takes every bend, ramp and gap on
// the same path. The slower speed classes have a slower tempo, so everything on the track slows down with the cars.
// What moves the cars counts in TICK_DT. What a person sees on a clock or reacts to counts in realDt.
constexpr float TEMPOS[3] = {1.25f, 1.45f, 1.6f};
#ifdef TICK_TEST
#include <cstdlib>
inline const int TICK_RATE = getenv("RATE") ? atoi(getenv("RATE")) : 60;
inline const float realDt = 1.f / TICK_RATE;
#else
constexpr int   TICK_RATE = 60;
constexpr float realDt = 1.f / TICK_RATE;
#endif
inline float tempo = TEMPOS[2], TICK_DT = realDt * TEMPOS[2], TICK_HZ = 1 / TICK_DT;
inline void setTempo(int speedClass) { tempo = TEMPOS[speedClass]; TICK_DT = realDt * tempo; TICK_HZ = 1 / TICK_DT; }
constexpr int   THINK = 3;           // what is slow to change is looked at every third tick only
constexpr int   MAX_CARS = 16;
constexpr int   NUM_BODIES = 16;     // Boostline's six cars, four light cycles, then six oddities
constexpr int   FIRST_CYCLE = 6, FIRST_ODD = 10;
constexpr bool slim(int body) { return body >= FIRST_CYCLE && body <= FIRST_ODD; }  // all its wheels stand in one line, so it leans. The first oddity has only one

struct V3 {
    float x = 0, y = 0, z = 0;
    V3() = default;
    constexpr V3(float a, float b, float c) : x(a), y(b), z(c) {}
    V3 operator+(V3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(V3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(float s) const { return {x * s, y * s, z * s}; }
    V3 operator-() const { return {-x, -y, -z}; }
    V3& operator+=(V3 o) { x += o.x; y += o.y; z += o.z; return *this; }
};
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V3 a) { return sqrtf(dot(a, a)); }
inline V3 norm(V3 a) { float l = len(a); return l > 1e-6f ? a * (1 / l) : V3(1, 0, 0); }
inline V3 flat(V3 a) { return {a.x, a.y, 0}; }
inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline V3 lerp(V3 a, V3 b, float t) { return a + (b - a) * t; }

// Orientation as three axes (columns).
struct Basis {
    V3 f{1, 0, 0}, r{0, 1, 0}, u{0, 0, 1};
};
inline Basis lerp(const Basis& a, const Basis& b, float t) {
    Basis o;
    o.f = norm(lerp(a.f, b.f, t));
    o.r = norm(cross(lerp(a.u, b.u, t), o.f));
    o.u = cross(o.f, o.r);
    return o;
}

struct M4 { float m[16]; };
inline M4 mul(const M4& a, const M4& b) {
    M4 o;
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++)
            o.m[c * 4 + r] = a.m[r] * b.m[c * 4] + a.m[4 + r] * b.m[c * 4 + 1] +
                             a.m[8 + r] * b.m[c * 4 + 2] + a.m[12 + r] * b.m[c * 4 + 3];
    return o;
}
inline M4 model(V3 p, const Basis& b, float s) {
    return {{b.f.x * s, b.f.y * s, b.f.z * s, 0, b.r.x * s, b.r.y * s, b.r.z * s, 0,
             b.u.x * s, b.u.y * s, b.u.z * s, 0, p.x, p.y, p.z, 1}};
}

inline float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
// Turns v by an angle round a unit axis. Positive goes from forward to right when the axis is up
inline V3 turn(V3 v, V3 axis, float a) { const float c = cosf(a), s = sinf(a); return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1 - c)); }
inline Basis facing(V3 f, V3 u) { Basis b; b.r = norm(cross(u, f)); b.f = norm(cross(b.r, u)); b.u = u; return b; }
