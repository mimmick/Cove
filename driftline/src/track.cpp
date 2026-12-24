#include "track.h"
#include <algorithm>

const char* const CUPS[NUM_CUPS] = {"CIRCUIT CUP", "ECLIPSE CUP"};
const TrackInfo TRACKS[NUM_TRACKS] = {
    {"Bitstream Speedway", "Wide, fast and friendly. Learn to drift here.", 1},
    {"Prism Harbor", "Rolling piers, with a high road and a low road.", 1},
    {"Relay Canyon", "Three leaps over the drop. Boost before each one.", 2},
    {"Skyline Exchange", "An overpass, a wall ride and freight in every lane.", 2},
    {"Voltage Foundry", "Presses slam and cores sweep across the line.", 3},
    {"Ghost Sector", "Broken half-pipes in the dark. Ride high for boost.", 3},
    {"Helix Tower", "Up the outside, over the roof upside down, and off the top.", 4},
    {"Eclipse Core", "Two loops, a corkscrew and hardly any walls.", 5}};
const Theme THEMES[NUM_TRACKS] = {
    {0x2a6288, 0x8a2f4a, 0x03040f, 0x14235e, 0x182a6e, 0x0d1233, 0x55e6ff, 0xffa83d, 0xffd21f, 0, 2, 0, 0},
    {0x1f7f8c, 0x3a3fa0, 0x020812, 0x10385a, 0x14446a, 0x0a1c30, 0x5cffd6, 0xb48cff, 0xff8ad8, 1, 1, 3, 1},
    {0x8a4a22, 0x9a2438, 0x0b0508, 0x3a1c38, 0x462242, 0x1d0e18, 0xffa83d, 0xff4f5e, 0x7dffb2, 0, 1, -2, 2},
    {0x274bb0, 0xa0308c, 0x05051a, 0x1a1c52, 0x212464, 0x0f1030, 0x5aa8ff, 0xff5fc4, 0xffe45c, 1, 3, 5, 0},
    {0x8c5a18, 0x7a2a18, 0x0a0604, 0x2a2430, 0x352d3a, 0x16121a, 0xffd21f, 0xff6a2a, 0x55e6ff, 0, 3, -4, 1},
    {0x1c5a40, 0x14384c, 0x010604, 0x102c2c, 0x153838, 0x081716, 0x7dffb2, 0x4fd0e0, 0xd9ff5c, 1, 1, -5, 2},
    {0x4a3cc0, 0xb04a9a, 0x080420, 0x261a5c, 0x30226e, 0x140d34, 0xb79bff, 0xff8ad8, 0x55e6ff, 2, 3, 2, 0},
    {0x35206a, 0xb03a1c, 0x020104, 0x18102e, 0x20163c, 0x0c0818, 0xff7a1a, 0xe9fbff, 0xff4fa8, 3, 0, -7, 2}};

namespace {
constexpr float M = 100;  // knots are written in units of 100 uu
struct Knot {
    float x, y, z, w;
    float tilt = 0, bowlH = 0, liftH = 0, l = 0, r = 0, ring = 0, side = 0;
    uint8_t flags = 0;
    Knot(float a, float b, float c = 0, float width = 8) : x(a), y(b), z(c), w(width) {}
    Knot& roll(float deg) { tilt = deg; return *this; }        // right side down
    Knot& bowl(float h) { bowlH = h; return *this; }
    Knot& lift(float h) { liftH = h; flags |= TF_SPLIT; return *this; }
    Knot& rough(float left, float right) { l = left; r = right; return *this; }
    Knot& is(int f) { flags |= uint8_t(f); return *this; }      // from here to the next knot
    Knot& loop(float radius, float shift) { ring = radius; side = shift; flags |= TF_MAG; return *this; }  // and comes out `shift` to the right
};
struct Put { FeatureKind kind; float at, lat, w, len, h; };     // at: a knot, and how far towards the next
struct Risk { HazardKind kind; float at, lat, w, len, h, period, phase; };
struct Plan {
    std::vector<Knot> k;
    std::vector<Put> f;
    std::vector<Risk> z;
    void dash(float at, float lat = 0, float w = 2) { f.push_back({FT_DASH, at, lat, w, 3.6f, 0}); }
    void cubes(float at, float lat = 0, float w = 5) { f.push_back({FT_CUBES, at, lat, w, 0, 0}); }
    void ramp(float at, float lat = 0, float w = 3, float len = 9, float h = 2) { f.push_back({FT_RAMP, at, lat, w, len, h}); }
    void charge(float at, float lat = 0, float w = 2.2f) { f.push_back({FT_CHARGE, at, lat, w, 10, 0}); }
    void chamber(float at, float lat = 0, float w = 3, float len = 20) { f.push_back({FT_CHAMBER, at, lat, w, len, 0}); }
    void press(float at, float lat, float w, float period, float phase) { z.push_back({HZ_PRESS, at, lat, w, 4, 7, period, phase}); }
    void sweeper(float at, float w, float period, float phase) { z.push_back({HZ_SWEEPER, at, 0, w, 1.3f, 1.3f, period, phase}); }
    void tanker(float at, float lat, float speed) { z.push_back({HZ_TANKER, at, lat, 1.15f, 4.2f, 2.4f, speed, 0}); }
};

Plan plan(int id) {
    Plan p;
    auto& k = p.k;
    using K = Knot;
    switch (id) {
    case 0:  // Bitstream Speedway
        k = {K(0, 0, 0, 10), K(60, 0, 0, 10), K(112, 6, 1, 10).roll(10), K(144, 45, 3, 10).roll(20), K(126, 88, 2, 10).roll(12), K(84, 98, 0, 9),
             K(46, 80, 0, 9).rough(0, 6), K(6, 86, 3, 9).rough(6, 0), K(-26, 116, 5, 9), K(-68, 120, 3, 9).roll(-6), K(-98, 86, 0, 9).rough(5, 0), K(-94, 40, 0, 9), K(-62, 6, 0, 10), K(-30, 0, 0, 10)};
        p.dash(1.2f, -5); p.dash(1.2f, 5); p.cubes(2.1f); p.dash(4.3f, 4); p.ramp(5.35f, 0, 4); p.cubes(7.2f); p.dash(8.6f, 0, 3); p.ramp(9.7f, -3); p.cubes(11.3f);
        p.charge(6.15f, -4); p.charge(10.4f, 3); p.chamber(12.35f, 4);
        break;
    case 1:  // Prism Harbor
        k = {K(0, 0, 0, 9), K(55, 0, 0, 9), K(100, -8, 4, 9), K(140, 6, 0, 9), K(166, 44, 4, 9).roll(8), K(158, 92, 0, 10), K(120, 120, 0, 12).lift(0), K(76, 122, 2, 12).lift(5),
             K(30, 122, 2, 12).lift(4), K(-8, 120, 0, 11), K(-44, 98, 5, 9).roll(8).rough(0, 7), K(-46, 62, 7, 9).roll(10).rough(0, 7), K(-84, 44, 4, 9).roll(-8), K(-104, 18, 1, 9), K(-76, -4, 0, 9).roll(-10), K(-36, 0, 0, 9)};
        p.cubes(1.3f); p.ramp(1.75f, 4); p.dash(3.4f, -4); p.cubes(5.1f); p.dash(6.75f, 6, 2.5f); p.cubes(7.4f, -6, 3); p.dash(7.7f, 6, 2.5f); p.ramp(8.4f, 6, 3, 9, 2.2f); p.dash(11.4f, 3); p.cubes(12.7f); p.dash(14.6f, 0, 3);
        p.chamber(6.2f, -6); p.charge(10.3f); p.charge(13.3f, 3);
        break;
    case 2:  // Relay Canyon
        k = {K(0, 0, 0, 9), K(50, 0, 0, 9), K(94, 4, 5, 9), K(112, 8, 9, 9).is(TF_GAP), K(140, 20, 4, 11), K(166, 56, 2, 9).roll(14), K(152, 98, 2, 9).roll(10).rough(0, 8), K(112, 104, 5, 9), K(92, 80, 8, 9).roll(-10).rough(8, 0),
             K(60, 58, 12, 9), K(26, 62, 16, 9), K(8, 66, 19, 9).is(TF_GAP), K(-22, 74, 12, 11), K(-58, 92, 6, 9), K(-100, 88, 3, 9).roll(-12), K(-118, 50, 5, 9).roll(-10), K(-104, 18, 8, 9), K(-86, 5, 11, 9).is(TF_GAP), K(-60, 0, 4, 11), K(-28, 0, 0, 9)};
        p.cubes(1.1f); p.dash(2.35f, 0, 6.5f); p.cubes(5.2f); p.dash(6.6f, 5, 2); p.ramp(8.5f, 3); p.cubes(9.4f); p.dash(10.35f, 0, 6.5f); p.cubes(12.8f); p.dash(16.3f, 0, 6.5f);
        p.press(4.5f, -5, 3, 3.6f, 0); p.press(13.4f, 4, 3.4f, 3.2f, 1);
        p.chamber(.4f, -4, 3, 18); p.charge(7.35f, -4); p.charge(14.5f);
        break;
    case 3:  // Skyline Exchange: crosses over itself
        k = {K(0, 0, 0, 10), K(56, 0, 0, 10), K(108, 0, 0, 10), K(150, 18, 2, 10).roll(12), K(160, 62, 6, 10).roll(14), K(124, 86, 10, 10).roll(8), K(78, 66, 14, 10), K(48, 22, 16, 10), K(34, -28, 16, 10),
             K(8, -72, 12, 10).roll(24).is(TF_MAG), K(-36, -90, 8, 9).roll(52).is(TF_MAG), K(-80, -70, 6, 9).roll(52).is(TF_MAG), K(-100, -30, 4, 10).roll(20).is(TF_MAG), K(-82, 0, 1, 10), K(-40, 0, 0, 10)};
        p.dash(.8f, 5); p.cubes(1.6f); p.cubes(4.6f); p.dash(6.2f, 0, 3); p.ramp(7.4f, 4, 3); p.ramp(7.4f, -4, 3); p.cubes(8.4f); p.dash(10.1f, 4); p.dash(10.9f, -4); p.cubes(12.6f); p.dash(13.5f, 5);
        p.charge(5.3f); p.chamber(9.3f); p.charge(11.5f, 3);
        for (int i = 0; i < 6; i++) p.tanker(1.5f + i * 2.3f, i % 3 * 5.f - 5, 9.5f);
        break;
    case 4:  // Voltage Foundry
        k = {K(0, 0, 0, 9), K(50, 0, 0, 9), K(90, 14, 0, 9).roll(10), K(98, 54, 0, 9).roll(8).rough(0, 6), K(62, 76, 0, 10), K(24, 74, 0, 12).lift(0), K(-16, 82, 0, 12).lift(3), K(-50, 104, 0, 11).lift(0), K(-60, 142, 3, 9), K(-96, 162, 5, 9).roll(-10),
             K(-138, 146, 5, 9).roll(-10), K(-146, 104, 3, 9).rough(5, 0), K(-120, 74, 0, 9), K(-122, 34, 0, 9).roll(-8), K(-92, 4, 0, 9).roll(-10), K(-40, 0, 0, 9)};
        p.cubes(1.2f); p.dash(1.7f, 0, 3); p.cubes(3.6f); p.dash(5.6f, 6, 2.5f); p.dash(6.6f, -6, 2.5f); p.ramp(8.5f, 0, 4); p.cubes(9.6f); p.dash(11.5f, -3); p.cubes(13.4f); p.dash(14.5f, 0, 3);
        p.press(4.3f, -5, 4, 3, 0); p.press(4.55f, 5, 4, 3, 1.5f); p.press(6.2f, -6, 3.4f, 2.8f, .5f); p.press(12.3f, 4, 4, 3, .8f); p.press(12.7f, -4, 4, 3, 2.3f);
        p.sweeper(8.2f, 7, 3.4f, 0); p.sweeper(14.9f, 7, 3.8f, 1);
        p.charge(3.1f, 3); p.charge(10.6f, 3); p.chamber(15.15f, 0, 3, 18);
        break;
    case 5:  // Ghost Sector: half-pipes
        k = {K(0, 0, 0, 9), K(52, 0, 0, 9), K(96, 10, -4, 11).bowl(3), K(118, 50, -8, 11).bowl(5).is(TF_MAG), K(96, 90, -8, 11).bowl(5).is(TF_MAG), K(54, 92, -6, 10).bowl(3), K(26, 64, -3, 9).rough(6, 0), K(-10, 54, 0, 9), K(-28, 84, 2, 9).roll(8),
             K(-20, 124, 2, 9).is(TF_OPEN_R), K(-52, 152, 0, 9).roll(-10), K(-98, 146, -3, 11).bowl(4), K(-126, 106, -6, 11).bowl(5).is(TF_MAG), K(-122, 60, -6, 11).bowl(5).is(TF_MAG), K(-102, 20, -3, 10).bowl(3), K(-50, 0, 0, 9)};
        p.cubes(1.2f); p.dash(2.8f, 8, 2); p.dash(3.4f, -8.5f, 2); p.cubes(4.6f); p.ramp(6.6f, -3, 3); p.dash(7.6f, 4); p.cubes(8.8f); p.dash(10.6f, 0, 3); p.dash(11.9f, 8.5f, 2); p.dash(12.6f, -8.5f, 2); p.cubes(13.5f); p.dash(14.6f);
        p.sweeper(5.5f, 7, 4, 0); p.sweeper(9.4f, 6, 3.6f, 1);
        p.charge(8.1f, 3); p.charge(10.95f, -3); p.chamber(15.1f, 0, 3, 18);
        break;
    case 6:  // Helix Tower: up the helix, along the ceiling, and a long way down
        k = {K(0, 0, 0, 9), K(50, 0, 0, 9), K(96, 8, 1, 9).roll(10), K(124, 48, 5, 9).roll(16), K(104, 92, 10, 9).roll(16), K(58, 98, 15, 9).roll(16), K(34, 58, 20, 9).roll(16), K(62, 22, 25, 9).roll(16), K(104, 34, 29, 9).roll(12),
             K(116, 78, 32, 8).is(TF_MAG), K(100, 122, 33, 8).roll(90).is(TF_MAG), K(66, 146, 34, 8).roll(180).is(TF_MAG), K(20, 152, 34, 8).roll(180).is(TF_MAG), K(-24, 146, 34, 8).roll(270).is(TF_MAG), K(-62, 128, 34, 9).roll(360).is(TF_MAG),
             K(-88, 104, 35, 10).roll(360).is(TF_GAP), K(-122, 68, 13, 14).roll(360), K(-140, 24, 8, 11).roll(350), K(-108, -4, 3, 9).roll(345), K(-52, 0, 0, 9).roll(360)};
        p.cubes(1.2f); p.dash(2.5f, 4); p.cubes(4.4f); p.dash(5.5f, 4); p.dash(6.5f, 4); p.cubes(7.6f); p.dash(8.7f, 0, 3); p.dash(11.3f, 0, 3); p.cubes(12.4f, 0, 4); p.dash(14.4f, 0, 7); p.cubes(16.7f); p.dash(18.4f);
        p.charge(10.2f, 0, 3); p.chamber(11.65f, 0, 3.2f); p.charge(17.3f, 3);  // the chamber hangs under the roof
        break;
    default:  // Eclipse Core
        k = {K(0, 0, 0, 9), K(46, 0, 0, 9), K(84, 0, 0, 7).loop(17, 18), K(136, 18, 0, 9).is(TF_OPEN_L), K(176, 40, 3, 9).roll(16).is(TF_OPEN_L), K(182, 88, 8, 9).roll(18).is(TF_OPEN_L), K(140, 114, 13, 9).roll(8).is(TF_OPEN_L | TF_OPEN_R), K(92, 98, 17, 9).is(TF_OPEN_L | TF_OPEN_R),
             K(52, 112, 20, 9).is(TF_MAG), K(16, 134, 22, 8).roll(120).is(TF_MAG), K(-22, 146, 23, 8).roll(240).is(TF_MAG), K(-60, 146, 24, 9).roll(360).is(TF_MAG), K(-84, 138, 27, 9).roll(360).is(TF_GAP), K(-116, 116, 18, 12).roll(360),
             K(-138, 78, 15, 9).roll(345).is(TF_OPEN_L | TF_OPEN_R), K(-126, 38, 12, 9).roll(350).is(TF_OPEN_R), K(-146, 0, 9, 9).roll(350).is(TF_OPEN_R), K(-126, -36, 7, 9).roll(344), K(-84, -40, 5, 7).roll(360).loop(15, 17), K(-44, -14, 2, 9).roll(360), K(-20, 0, 0, 9).roll(360)};
        p.dash(.7f, 0, 4); p.cubes(1.2f); p.dash(1.6f, 0, 4); p.cubes(3.4f); p.dash(5.4f, 4); p.ramp(6.7f, 0, 4); p.cubes(7.5f); p.dash(8.5f, 0, 3); p.cubes(10.5f, 0, 4); p.dash(11.4f, 0, 6.5f); p.cubes(13.6f); p.dash(15.5f, -4); p.cubes(16.5f); p.dash(17.6f, 0, 4);
        p.sweeper(7.2f, 6, 3.6f, 0); p.sweeper(14.5f, 6, 3.4f, 1);
        p.charge(4.3f); p.chamber(9.4f, 0, 3.2f); p.charge(19.3f);
        break;
    }
    return p;
}

struct Raw { V3 p, u, r; float half, l, r2, bowl, lift, knot; uint8_t flags; };
}  // namespace

float Track::spine(const Sample& k) { return k.flags & TF_SPLIT ? 1 : 0; }

float Track::height(const Sample& k, float lat) {
    const float t = clampf((fabsf(lat) / k.half - .35f) / .65f, 0, 1.4f);
    float h = k.bowl * t * t;
    if (k.lift > 0) h += k.lift * clampf((lat - SPINE + 2) / 2, 0, 1);
    return h;
}
V3 Track::normal(const Sample& k, float lat) const {
    const float d = 30, a = height(k, lat - d), b = height(k, lat + d);
    if (fabsf(b - a) > 100) return k.u;
    return norm(k.u * (2 * d) - k.r * (b - a));
}

void Track::build(int which, bool flip) {
    id = which;
    mirror = flip;
    const Plan pl = plan(id);
    const int N = int(pl.k.size());
    const float side = flip ? -1.f : 1.f;
    struct End { V3 in, out, dir; };  // a loop comes out somewhere else than it goes in
    std::vector<End> e(N);
    for (int i = 0; i < N; i++) e[i].in = e[i].out = V3(pl.k[i].x, pl.k[i].y * side, pl.k[i].z) * M;
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < N; i++) {
            const V3 a = e[(i + N - 1) % N].out, b = e[(i + 1) % N].in, d0 = e[i].in - a, d1 = b - e[i].out;
            const float l0 = len(d0), l1 = len(d1);
            e[i].dir = norm(d0 * (l1 / l0) + d1 * (l0 / l1));  // the nearer neighbour counts for more
            if (pl.k[i].ring > 0) {
                e[i].dir = norm(flat(e[i].dir));
                e[i].out = e[i].in + cross(V3(0, 0, 1), e[i].dir) * (pl.k[i].side * side * M);
            }
        }
    // A jump is a straight line from lip to landing, off a lip that points up a little
    for (int i = 0; i < N; i++)
        if (pl.k[i].flags & TF_GAP) {
            const V3 way = norm(flat(e[(i + 1) % N].in - e[i].out));
            e[i].dir = norm(way + V3(0, 0, .2f));
            e[(i + 1) % N].dir = norm(way - V3(0, 0, .16f));
        }
    // A dense chain of points first
    std::vector<Raw> raw;
    auto frame = [](V3 f, float roll) {
        const V3 r = norm(cross(V3(0, 0, 1), f)), u = cross(f, r);
        const float c = cosf(roll), s = sinf(roll);
        return std::make_pair(u * c + r * s, r * c - u * s);
    };
    const float D = float(M_PI) / 180;
    for (int i = 0; i < N; i++) {
        const Knot &a = pl.k[i], &b = pl.k[(i + 1) % N];
        auto put = [&](V3 p, V3 u, V3 r, float t, float from) {
            const float q = smooth(t);
            Raw o;
            o.p = p; o.u = u; o.r = r;
            o.half = lerpf(a.w, b.w, q) * M;
            o.l = lerpf(a.l, b.l, q) * M;
            o.r2 = lerpf(a.r, b.r, q) * M;
            if (flip) std::swap(o.l, o.r2);
            o.bowl = lerpf(a.bowlH, b.bowlH, q) * M;
            o.lift = lerpf(a.liftH, b.liftH, q) * M;
            o.flags = a.flags;
            o.knot = i + from;
            raw.push_back(o);
        };
        if (a.ring > 0) {
            const V3 f = e[i].dir, z(0, 0, 1), off = e[i].out - e[i].in;
            const float R = a.ring * M;
            const V3 r = cross(z, f);
            for (int j = 0; j < 90; j++) {
                const float t = j / 90.f, q = t * 2 * float(M_PI);
                // Rounder at the top than at the bottom would be kinder still, but a circle is easy to read from afar
                put(e[i].in + f * (R * sinf(q)) + z * (R * (1 - cosf(q))) + off * smooth(t), z * cosf(q) - f * sinf(q), r, 0, 0);
            }
        }
        const V3 p0 = e[i].out, p1 = e[(i + 1) % N].in, m0 = e[i].dir * len(p1 - p0), m1 = e[(i + 1) % N].dir * len(p1 - p0);
        const int steps = int(len(p1 - p0) / 40) + 2;
        float r0 = a.tilt, r1 = b.tilt;
        if (i == N - 1 && r0 > 180) r1 += 360;
        for (int j = 0; j < steps; j++) {
            const float t = float(j) / steps, t2 = t * t, t3 = t2 * t;
            const V3 p = p0 * (2 * t3 - 3 * t2 + 1) + m0 * (t3 - 2 * t2 + t) + p1 * (3 * t2 - 2 * t3) + m1 * (t3 - t2);
            const V3 d = p0 * (6 * t2 - 6 * t) + m0 * (3 * t2 - 4 * t + 1) + p1 * (6 * t - 6 * t2) + m1 * (3 * t2 - 2 * t);
            const auto [u, r] = frame(norm(d), lerpf(r0, r1, smooth(t)) * D * side);
            put(p, u, r, t, t);
        }
    }
    // Then evenly spaced samples along it
    const int R = int(raw.size());
    std::vector<float> run(R + 1, 0.f), knotAt(R + 1);
    for (int i = 0; i < R; i++) { run[i + 1] = run[i] + len(raw[(i + 1) % R].p - raw[i].p); knotAt[i] = raw[i].knot; }
    knotAt[R] = float(N);
    length = run[R];
    const int count = int(length / STEP);
    sample.assign(count, Sample());
    for (int i = 0, j = 0; i < count; i++) {
        const float s = length * i / count;
        while (run[j + 1] < s) j++;
        const Raw &a = raw[j], &b = raw[(j + 1) % R];
        const float t = clampf((s - run[j]) / fmaxf(run[j + 1] - run[j], .01f), 0, 1);
        Sample& k = sample[i];
        k.pos = lerp(a.p, b.p, t);
        k.u = norm(lerp(a.u, b.u, t));
        k.r = norm(lerp(a.r, b.r, t));
        k.half = lerpf(a.half, b.half, t); k.outL = lerpf(a.l, b.l, t); k.outR = lerpf(a.r2, b.r2, t);
        k.bowl = lerpf(a.bowl, b.bowl, t); k.lift = lerpf(a.lift, b.lift, t);
        k.flags = a.flags;
        if (flip) k.flags = uint8_t((k.flags & ~(TF_OPEN_L | TF_OPEN_R)) | (k.flags & TF_OPEN_L ? TF_OPEN_R : 0) | (k.flags & TF_OPEN_R ? TF_OPEN_L : 0));
        k.s = s;
    }
    for (int i = 0; i < count; i++) {
        Sample& k = sample[i];
        k.f = norm(sample[wrap(i + 1)].pos - sample[wrap(i - 1)].pos);
        k.u = norm(k.u - k.f * dot(k.u, k.f));
        k.r = cross(k.u, k.f);
        // Mirroring keeps the high road on the same drawn side, so it moves with everything else
        if (k.outL < 60) k.outL = 0;
        if (k.outR < 60) k.outR = 0;
    }
    lo = hi = sample[0].pos;
    for (const Sample& k : sample) {
        lo = {fminf(lo.x, k.pos.x), fminf(lo.y, k.pos.y), fminf(lo.z, k.pos.z)};
        hi = {fmaxf(hi.x, k.pos.x), fmaxf(hi.y, k.pos.y), fmaxf(hi.z, k.pos.z)};
    }

    auto place = [&](float at) {
        const int j = int(std::lower_bound(knotAt.begin(), knotAt.end(), at) - knotAt.begin());
        return wrapS(run[std::min(j, R)]);
    };
    features.clear(); hazards.clear(); cubes.clear();
    for (const Put& f : pl.f) {
        Feature o{f.kind, place(f.at), f.lat * side * M, f.w * M, f.len * M, f.h * M};
        if (f.kind != FT_CUBES) { features.push_back(o); continue; }
        const int row = std::max(3, int(o.w * 2 / 230));
        for (int i = 0; i < row; i++) {
            const Sample k = at(o.s);
            const float lat = o.lat + o.w * (2.f * i / (row - 1) - 1);
            cubes.push_back({o.s, lat, surface(k, lat) + normal(k, lat) * 85, normal(k, lat)});
        }
    }
    for (const Risk& z : pl.z) hazards.push_back({z.kind, place(z.at), z.lat * side * M, z.w * M, z.len * M, z.h * M, z.kind == HZ_TANKER ? z.period * M : z.period, z.phase});

    // The line: a band pulled tight between the edges, so that it cuts every corner
    std::vector<float> lat(count, 0.f), room(count);
    for (int i = 0; i < count; i++) room[i] = sample[i].half * (sample[i].flags & (TF_OPEN_L | TF_OPEN_R) ? .55f : .68f);
    for (int pass = 0; pass < 260; pass++)
        for (int i = 0; i < count; i++) {
            const Sample &a = sample[wrap(i - 3)], &b = sample[wrap(i + 3)], &k = sample[i];
            const V3 mid = (a.pos + a.r * lat[wrap(i - 3)] + b.pos + b.r * lat[wrap(i + 3)]) * .5f;
            float to = dot(mid - k.pos, k.r);
            if (k.flags & (TF_SPLIT | TF_GAP)) to *= .9f;
            lat[i] = clampf(lerpf(lat[i], to, .8f), -room[i], room[i]);
        }
    for (int i = 0; i < count; i++) {
        const Sample &a = sample[wrap(i - 4)], &b = sample[wrap(i + 4)], &k = sample[i];
        sample[i].line = lat[i];
        const V3 pa = a.pos + a.r * lat[wrap(i - 4)], p = k.pos + k.r * lat[i], pb = b.pos + b.r * lat[wrap(i + 4)];
        const V3 d0 = norm(p - pa), d1 = norm(pb - p);
        sample[i].bend = dot(cross(d0, d1), k.u) / (len(pb - pa) * .5f);
    }
    scatter();
}

// Strings of modules along the bots' line, rows across the road and slants over it, by turns.
// Every jump has a few in the air above it.
void Track::scatter() {
    data.clear();
    auto put = [&](float s, float lat, float up) {
        if (data.size() >= MAX_DATA) return;
        const Sample k = at(s);
        const float room = k.half - (k.flags & (TF_OPEN_L | TF_OPEN_R) ? 330 : 150);
        lat = clampf(lat, -room, room);
        const V3 u = normal(k, lat);
        data.push_back({wrapS(s), lat, surface(k, lat) + u * up, u});
    };
    for (const Feature& f : features)
        if (f.kind == FT_RAMP) {  // along the arc of a car that leaves it at an ordinary speed
            const float go = 1700, rise = go * f.h / f.len;
            for (int j = 1; j <= 3; j++) { const float t = j * .16f; put(f.s + f.len + go * t, f.lat, f.h + rise * t - 325 * t * t + 30); }
        }
    for (int i = 0; i < n(); i++)
        if (sample[i].flags & TF_GAP && !(sample[wrap(i - 1)].flags & TF_GAP)) {
            int e = i;
            while (sample[wrap(e)].flags & TF_GAP) e++;
            for (int j = 1; j <= 3; j++) put(sample[i].s + (e - i) * length / n() * j * .25f, 0, 110);
        }
    auto clear = [&](float from, float to) {
        for (float s = from; s < to; s += STEP) if (at(s).flags & TF_GAP) return false;
        auto hits = [&](float s, float l) { float d = s - from; d -= length * floorf(d / length + .5f); return d < to - from && d + l > 0; };
        for (const Feature& f : features) if (hits(f.s - 200, f.len + (f.kind == FT_RAMP ? 1100 : 400))) return false;
        for (const Hazard& z : hazards) if (z.kind != HZ_TANKER && hits(z.s - 500, 1000)) return false;
        for (const Cube& c : cubes) if (hits(c.s - 350, 700)) return false;
        return true;
    };
    const float side = mirror ? -1.f : 1.f;
    int kind = 0;
    for (float s = 1500; s < length - 2600;) {
        const float span = kind % 3 == 1 ? 120 : 920;
        if (!clear(s, s + span)) { s += 200; continue; }
        const bool split = at(s).flags & TF_SPLIT || at(s + span).flags & TF_SPLIT;
        for (int j = 0; j < 5; j++) {
            const Sample k = at(s + j * 230);
            if (split) { put(k.s, k.half * .5f * (kind & 1 ? 1 : -1) * side, 55); continue; }
            if (kind % 3 == 0) put(k.s, k.line, 55);
            else if (kind % 3 == 1) { if (j < 4) put(s, at(s).line * .4f + (j - 1.5f) * 210, 55); }
            else put(k.s, (j - 2) * 190 * side * (kind & 1 ? 1 : -1), 55);
        }
        kind++;
        s += span + 4200;
    }
}

Sample Track::at(float s) const {
    const float x = wrapS(s) / length * n();
    const int i = int(x) % n(), j = (i + 1) % n();
    const float t = x - int(x);
    const Sample &a = sample[i], &b = sample[j];
    Sample o = a;
    o.pos = lerp(a.pos, b.pos, t);
    o.f = norm(lerp(a.f, b.f, t));
    o.u = norm(lerp(a.u, b.u, t));
    o.r = cross(o.u, o.f);
    o.half = lerpf(a.half, b.half, t); o.outL = lerpf(a.outL, b.outL, t); o.outR = lerpf(a.outR, b.outR, t);
    o.bowl = lerpf(a.bowl, b.bowl, t); o.lift = lerpf(a.lift, b.lift, t);
    o.line = lerpf(a.line, b.line, t); o.bend = lerpf(a.bend, b.bend, t);
    o.s = wrapS(s);
    return o;
}

Track::Place Track::locate(V3 p, int near) const {
    int best = 0;
    float d = 1e18f;
    const int from = near < 0 ? 0 : near - 7, to = near < 0 ? n() : near + 8;
    for (int j = from; j < to; j++) {
        const int i = wrap(j);
        const V3 q = p - sample[i].pos;
        const float e = dot(q, q);
        if (e < d) { d = e; best = i; }
    }
    // Between this sample and the next or the one before
    const Sample& k = sample[best];
    const float along = dot(p - k.pos, k.f), step = length / n();
    Place o;
    o.i = best;
    o.s = wrapS(k.s + clampf(along, -step, step));
    const Sample e = at(o.s);
    const V3 q = p - e.pos;
    o.lat = dot(q, e.r);
    o.up = dot(q, e.u) - height(e, o.lat);
    return o;
}

int Track::columns(const Sample& k, float* lat, float* h) {
    int c = 0;
    auto put = [&](float x) { lat[c] = x; h[c] = height(k, x); c++; };
    put(-k.half - k.outL);
    put(-k.half);
    put(-k.half + KERB);
    put(-k.half * .72f);
    put(-k.half * .46f);
    put(-SPINE);
    put(-10);
    put(10);
    put(SPINE);
    put(k.half * .46f);
    put(k.half * .72f);
    put(k.half - KERB);
    put(k.half);
    put(k.half + k.outR);
    if (k.lift > 0) { h[8] = k.bowl * 0 + k.lift; h[6] = h[7] = 0; }
    return c;
}

void Track::collision(TrackMesh& m) const {
    m.verts.clear();
    m.tris.clear();
    auto vert = [&](V3 p) { m.verts.push_back(p); return uint16_t(m.verts.size() - 1); };
    auto quad = [&](uint16_t a, uint16_t b, uint16_t c, uint16_t d) { m.tris.push_back({a, b, c}); m.tris.push_back({a, c, d}); };
    constexpr int V = COLS + 4;  // the road, two wall tops and the barrier's
    const int N = n();
    for (const Sample& k : sample) {
        float lat[COLS], h[COLS];
        columns(k, lat, h);
        for (int c = 0; c < COLS; c++) vert(k.pos + k.r * lat[c] + k.u * h[c]);
        vert(k.pos + k.r * lat[0] + k.u * (h[0] + CATCH));
        vert(k.pos + k.r * lat[COLS - 1] + k.u * (h[COLS - 1] + CATCH));
        vert(k.pos + k.u * (k.lift + 130) - k.r * 12);
        vert(k.pos + k.u * (k.lift + 130) + k.r * 12);
    }
    for (int i = 0; i < N; i++) {
        const Sample &k = sample[i], &q = sample[wrap(i + 1)];
        if (k.flags & TF_GAP) continue;
        const int a = i * V, b = wrap(i + 1) * V;
        auto strip = [&](int x, int y) { quad(uint16_t(a + x), uint16_t(a + y), uint16_t(b + y), uint16_t(b + x)); };
        const bool split = k.flags & TF_SPLIT;
        for (int c = 0; c + 1 < COLS; c++) {
            if (split && c >= 5 && c < 8) continue;
            if (c == 0 && k.outL + q.outL < 1) continue;
            if (c == COLS - 2 && k.outR + q.outR < 1) continue;
            strip(c, c + 1);
        }
        if (!(k.flags & TF_OPEN_L)) strip(COLS, 0);
        if (!(k.flags & TF_OPEN_R)) strip(COLS - 1, COLS + 1);
        if (split) {
            strip(5, COLS + 2); strip(COLS + 2, COLS + 3); strip(COLS + 3, 8);
            auto cap = [&](int at) {  // the ends slope, so that a car glances off
                const Sample& e = sample[wrap(at)];
                const int o = wrap(at) * V;
                const V3 tip = e.pos + e.f * (at == i ? -420.f : 420.f);
                const uint16_t t = vert(tip);
                m.tris.push_back({uint16_t(o + 5), t, uint16_t(o + COLS + 2)});
                m.tris.push_back({uint16_t(o + COLS + 2), t, uint16_t(o + COLS + 3)});
                m.tris.push_back({uint16_t(o + COLS + 3), t, uint16_t(o + 8)});
            };
            if (!(sample[wrap(i - 1)].flags & TF_SPLIT)) cap(i);
            if (!(q.flags & TF_SPLIT)) cap(i + 1);
        }
    }
    // Ramps stand on the road
    for (const Feature& f : features)
        if (f.kind == FT_RAMP) {
            const Sample k0 = at(f.s), k1 = at(f.s + f.len);
            uint16_t v[6];
            int j = 0;
            for (float q : {-1.f, 1.f}) {
                v[j++] = vert(surface(k0, f.lat + q * f.w));
                v[j++] = vert(surface(k1, f.lat + q * f.w));
                v[j++] = vert(surface(k1, f.lat + q * f.w) + k1.u * f.h);
            }
            quad(v[0], v[2], v[5], v[3]);
            m.tris.push_back({v[0], v[1], v[2]});
            m.tris.push_back({v[3], v[5], v[4]});
            quad(v[1], v[4], v[5], v[2]);
        }
}
