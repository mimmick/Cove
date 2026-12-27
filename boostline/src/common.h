// Small shared math and constants. Units are "uu" (1 uu = 1 cm), Z is up, and
// the axes are left-handed (X forward, Y right), the same as the physics.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

constexpr int   TICK_HZ = 120;
constexpr float TICK_DT = 1.f / TICK_HZ;
constexpr int   MAX_CARS = 10;
using CarBits = uint16_t;  // one for each car
constexpr int   NUM_PADS = 48;       // 8 big and 32 small on the floor, 2 on the side walls, then 6 on the ceiling
constexpr int   NUM_BODIES = 16;     // the cars to choose from
constexpr int   FIRST_CYCLE = 6, FIRST_ODD = 10;  // two wheels, and then whatever they came with
constexpr float WHEEL = 1.2f;  // how much bigger every wheel is drawn than the one the physics roll on, from the ground up
constexpr bool  slim(int body) { return body >= FIRST_CYCLE && body <= FIRST_ODD; }  // all its wheels stand in one line, so it leans. The first oddity has only one
constexpr int   WALL_PADS = 40, CEILING_PADS = 42;  // the first of those
constexpr float MAX_BOOST = 200;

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

// Facing along f, upright
inline Basis lookAlong(V3 f) {
    Basis b;
    b.f = norm(f);
    b.r = norm(cross(V3(0, 0, 1), b.f));
    b.u = cross(b.f, b.r);
    return b;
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

// Arena shape. Original geometry built in code from a few round numbers. It is a fifth
// longer and a third taller than the standard arena, with goals a third taller.
namespace field {
// Fourteen walls. The middle third of each side wall is flat, and beyond it (FLAT) the wall leans in by 6 degrees. The end
// walls beside the goals lean in by 8 degrees from BEND outwards, and a corner wall at 45 degrees (x + y = CORNER) joins them
constexpr float X = 3590, Y = 7066, H = 2180, CORNER = 8950, BEND = 1100, FLAT = Y / 3;
constexpr float SIDE_TAN = .105104f, SIDE_C = .994522f, SIDE_S = .104528f;  // of 6 degrees
constexpr float END_TAN = .140541f, END_C = .990268f, END_S = .139173f;     // of 8 degrees
constexpr float halfWidth(float y) { return y < 0 ? halfWidth(-y) : y < FLAT ? X : X - SIDE_TAN * (y - FLAT); }
constexpr float GOAL_X = 893, GOAL_Z = 855, GOAL_Y = Y + 880;
// Curve radii measured from the standard arena: side ramps, back wall ramps, the
// ramps beside the goal posts, ceiling edges and the upright corner edges
// The slanting walls of the quarter where x and y are positive. A point is inside while x * nx + y * ny < d
struct Wall { float nx, ny, d; };
constexpr Wall WALLS[4] = {{1, 0, X}, {SIDE_C, SIDE_S, X * SIDE_C + FLAT * SIDE_S}, {.707107f, .707107f, CORNER * .707107f}, {END_S, END_C, BEND * END_S + Y * END_C}};
constexpr float GRID = Y / 8;  // between the lights across the field
constexpr float RAMP = 256, RAMP_BACK = 160, RAMP_POST = 96, RAMP_TOP = 512, FILLET = 874;
constexpr float GOAL_RAMP = 220;  // every edge inside a goal, so a car can drive up its walls and along its roof
}
