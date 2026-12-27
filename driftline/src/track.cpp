#include "track.h"
#include <algorithm>
// Samples lie so close together that what is between two of them is all but a unit long: one step towards it is exact enough
static V3 unit(V3 v) { return v * (1.5f - .5f * dot(v, v)); }

const char* const CUPS[NUM_CUPS] = {"CIRCUIT CUP", "ECLIPSE CUP", "ARCADE CUP", "FINAL LEVEL CUP"};
const TrackInfo TRACKS[NUM_TRACKS] = {
    {"Bitstream Speedway", "The drift school: three half-turns, each one long drift.", 1},
    {"Prism Harbor", "Water: a spiral, a slide with currents, and a pier with ferries.", 1},
    {"Relay Canyon", "Three leaps over the drop, on ground that falls to pieces.", 2},
    {"Skyline Exchange", "The busiest road in the city. Ride the wall to get past.", 2},
    {"Voltage Foundry", "The assembly line: moving floors, presses and logic bombs.", 3},
    {"Ghost Sector", "Half-pipes in the dark, tricks off every rim, boxes that lie.", 3},
    {"Helix Tower", "One endless drift up, over the roof, and a leap off the top.", 4},
    {"Eclipse Core", "A loop, bare bridges, a corkscrew, and pieces of the sun.", 5},
    {"Toybox Boulevard", "Playtime: tumbling dice, beach balls and a drawbridge.", 1},
    {"Lava Cache", "Surf the molten light, and leap it on decks adrift.", 2},
    {"Tilt Table", "A pinball machine from the inside. Mind the flippers.", 3},
    {"Titan Yard", "Hammers and rising ramps, at the feet of the giants.", 3},
    {"Cloud Save", "Islands in the air, three leaps, and hardly a wall.", 3},
    {"Gear Grinder", "Round cog after cog, past every hand of the clock.", 4},
    {"Wireframe Woods", "A level nobody finished: bare edges and a road up a wall.", 4},
    {"Unbeatable", "The last level. A loop, a road on its back, and all the rest.", 5}};
const Theme THEMES[NUM_TRACKS] = {
    {0x2a6288, 0x8a2f4a, 0x03040f, 0x14235e, 0x182a6e, 0x0d1233, 0x55e6ff, 0xffa83d, 0xffd21f, 0, 2},
    {0x1f7f8c, 0x3a3fa0, 0x020812, 0x10385a, 0x14446a, 0x0a1c30, 0x5cffd6, 0xb48cff, 0xff8ad8, 1, 1},
    {0x8a4a22, 0x9a2438, 0x0b0508, 0x3a1c38, 0x462242, 0x1d0e18, 0xffa83d, 0xff4f5e, 0x7dffb2, 0, 1},
    {0x274bb0, 0xa0308c, 0x05051a, 0x1a1c52, 0x212464, 0x0f1030, 0x5aa8ff, 0xff5fc4, 0xffe45c, 1, 3},
    {0x8c5a18, 0x7a2a18, 0x0a0604, 0x2a2430, 0x352d3a, 0x16121a, 0xffd21f, 0xff6a2a, 0x55e6ff, 0, 3},
    {0x1c5a40, 0x14384c, 0x010604, 0x102c2c, 0x153838, 0x081716, 0x7dffb2, 0x4fd0e0, 0xd9ff5c, 1, 1},
    {0x4a3cc0, 0xb04a9a, 0x080420, 0x261a5c, 0x30226e, 0x140d34, 0xb79bff, 0xff8ad8, 0x55e6ff, 2, 3},
    {0x35206a, 0xb03a1c, 0x020104, 0x18102e, 0x20163c, 0x0c0818, 0xff7a1a, 0xe9fbff, 0xff4fa8, 3, 0},
    {0x3a56c8, 0xb8488a, 0x0a0628, 0x24266e, 0x2c2e80, 0x14153e, 0x3ee0ff, 0xffc22e, 0xff5fb0, 4, 2},
    {0x9a3a14, 0xb8661c, 0x100406, 0x2c1a34, 0x382040, 0x3a1410, 0xff8a2a, 0xffd23f, 0x48e8ff, 5, 1},
    {0x6a2ac0, 0xc03a7a, 0x0a0420, 0x221a58, 0x2c226c, 0x120e32, 0xff4fc0, 0x4ff0e0, 0xffe13f, 4, 2},
    {0x2a7a86, 0xa8542a, 0x040a10, 0x1c2a44, 0x243452, 0x0f1626, 0x4fe8ff, 0xff7a2e, 0xb8ff3f, 5, 2},
    {0x4a78d8, 0xd87aa0, 0x0c1040, 0x283a82, 0x324694, 0x161e4c, 0x9fe8ff, 0xffb0dc, 0xfff07a, 4, 0},
    {0x8a6a1c, 0x5a2a7a, 0x0a0610, 0x2a2046, 0x362a56, 0x181228, 0xffb82e, 0xb07aff, 0x4ff0c0, 5, 2},
    {0x1c7a4a, 0x1c4a8a, 0x010a08, 0x0c2430, 0x10303c, 0x081a1c, 0x6dff8a, 0x6ab8ff, 0xf2ff6a, 4, 0},
    {0x7a1c5a, 0xd0481c, 0x0c0210, 0x1e1238, 0x281848, 0x120a22, 0xff3a6a, 0xffb02e, 0x5af0ff, 5, 1}};

namespace {
constexpr float EASY = 48;  // no bend is rounder than this only for being easier
constexpr float M = 100;  // tracks are written in units of 100 uu
struct Knot {  // a corner of the way round, seen from above, and how wide a circle rounds it off. Without one the way runs straight through
    float x, y, z, bend, w;
    float tilt = 999, bowlH = 0, l = 0, r = 0, ring = 0, side = 0;
    uint8_t flags = 0;
    float sway = 0, hill = 0, waves = 1, start = 0, stop = 1;
    Knot(float a, float b, float c = 0, float radius = 0, float width = 13.5f) : x(a), y(b), z(c), bend(radius), w(width) {}
    Knot& roll(float deg) { tilt = deg; return *this; }        // right side down. Left alone, a corner banks a little by itself
    Knot& bowl(float h) { bowlH = h; return *this; }
    Knot& rough(float left, float right) { l = left; r = right; return *this; }
    Knot& is(int f) { flags |= uint8_t(f); return *this; }      // from here to the next knot
    // The straight from here to the next one swings from side to side, by `s` to the left first, and goes over hills. How often,
    // and over which part of it
    Knot& wave(float s, float h = 0, float often = 1, float from = 0, float to = 1) { sway = s; hill = h; waves = often; start = from; stop = to; return *this; }
    Knot& loop(float radius, float shift) { ring = radius; side = shift; flags |= TF_MAG; return *this; }  // and comes out `shift` to the right
};
// at: a knot, and how far towards the next. On another way than the road (`way`) it is how far along that, 0 to 1
struct Put {
    FeatureKind kind; float at, lat, w, len, h;
    int way; float swing = 0, period = 1, other = 0; int laps = 7;
    bool outer = false, box = false; int bend = -1;
    Put& slide(float by, float seconds) { swing = by; period = seconds; return *this; }
    Put& swap(float by) { other = by; return *this; }           // where else it is in the second lap
    Put& in(int which) { laps = which; return *this; }          // only in these laps: 1 the first, 2 the second, 4 the third, or a sum of them
};
struct Risk { HazardKind kind; float at, lat, w, len, h, period, phase; int way; int laps = 7; Risk& in(int which) { laps = which; return *this; } };
// Another way: it leaves the road on one side and comes back to it on the same one, straight across whatever bends lie between.
// far: how long it keeps the direction it leaves in, as a share of the distance. up: how high it climbs on its way
struct Way { float from, to; int side; float half, far, up; int laps; bool route; };
struct Plan {
    std::vector<Knot> k;
    std::vector<Put> f;
    std::vector<Risk> z;
    std::vector<Way> c;
    int way = -1;                                           // what follows is put here
    void road() { way = -1; }
    void backdoor(float from, float to, int side, float far, int laps = 7) { c.push_back({from, to, side, 2.7f, far, 0, laps, false}); way = int(c.size()) - 1; }  // side: 1 is right
    void route(float from, float to, int side, float far, float up = 0, int laps = 7) { c.push_back({from, to, side, 7.5f, far, up, laps, true}); way = int(c.size()) - 1; }
    Put& put(FeatureKind kind, float at, float lat, float w, float len, float h) { f.push_back({kind, at, lat, w, len, h, way}); return f.back(); }
    Risk& risk(HazardKind kind, float at, float lat, float w, float len, float h, float period, float phase) { z.push_back({kind, at, lat, w, len, h, period, phase, way}); return z.back(); }
    Put& dash(float at, float lat = 0, float w = 2.4f) { return put(FT_DASH, at, lat, w, 3.6f, 0); }
    // Pads on the outside of the bend that comes next, along the outside of a bend, and from side to side down a straight
    Put& outer(float at, float lat = 6, float w = 2.4f) { Put& o = dash(at, lat, w); o.outer = true; return o; }
    void arc(float mid, float reach, int n, float lat) { for (int j = 0; j < n; j++) outer(mid + reach * (2.f * j / (n - 1) - 1), lat, 2).bend = int(floorf(mid + .5f)); }
    void zigzag(float from, float to, int n, float lat) { for (int j = 0; j < n; j++) dash(lerpf(from, to, float(j) / (n - 1)), j & 1 ? lat : -lat, 2); }
    Put& cubes(float at, float lat = 0, float w = 7) { return put(FT_CUBES, at, lat, w, 0, 0); }
    Put& ramp(float at, float lat = 0, float w = 3.4f, float len = 9, float h = 2) { return put(FT_RAMP, at, lat, w, len, h); }
    Put& charge(float at, float lat = 0, float w = 2.6f) { return put(FT_CHARGE, at, lat, w, 10, 0); }
    Put& sludge(float at, float lat, float w = 4, float len = 14) { return put(FT_SLUDGE, at, lat, w, len, 0); }
    Put& chamber(float at, float lat = 0, float w = 3.2f, float len = 20) { return put(FT_CHAMBER, at, lat, w, len, 0); }
    void kicks(float at, bool boxes = false) { const bool left = f.size() & 1; kick(at, -1, boxes && left); kick(at, 1, boxes && !left); }  // one on each edge
    Put& kick(float at, float edge, bool box = false) { Put& o = put(FT_KICK, at, edge, 1.7f, 5, 0); o.box = box; return o; }  // and a Mystery Box up where it throws a car
    Put& belt(float at, float lat, float w, float len, float speed) { return put(FT_BELT, at, lat, w, len, speed); }
    Risk& press(float at, float lat, float w, float period, float phase) { return risk(HZ_PRESS, at, lat, w, 4, 7, period, phase); }
    Risk& sweeper(float at, float w, float period, float phase) { return risk(HZ_SWEEPER, at, 0, w, 1.3f, 1.3f, period, phase); }
    Risk& firewall(float at, float swing, float period, float phase) { return risk(HZ_FIREWALL, at, 0, swing, .4f, 2.6f, period, phase); }
    Risk& worm(float at, float swing, float period, float phase) { return risk(HZ_WORM, at, 0, swing, 3.4f, .6f, period, phase); }
    Risk& corrupt(float at, float lat, float w, float len, float period, float phase) { return risk(HZ_CORRUPT, at, lat, w, len, 0, period, phase); }
    Risk& popup(float at, float period, float phase) { return risk(HZ_POPUP, at, 0, 2.3f, .5f, 2.6f, period, phase); }
    Risk& trojan(float at, float lat) { return risk(HZ_TROJAN, at, lat, .5f, .5f, .8f, 4, 0); }
    Risk& rotor(float at, float r, float period, float lat = 0) { return risk(HZ_ROTOR, at, lat, r, 1.25f, 1.2f, period, 0); }  // period below 0: the other way round
    Risk& slider(float at, float swing, float period, float phase) { return risk(HZ_SLIDER, at, 0, swing, 5.2f * PLATE, 1.15f * PLATE, period, phase); }
    Risk& lift(float at, float lat, float period, float phase) { return risk(HZ_LIFT, at, lat, DECKS[0].w / M, DECKS[0].x[3] / M, 2.44f, period, phase); }
    void lifts(float at, float apart, float period) { for (int j = 0; j < 3; j++) lift(at, (j - 1) * apart, period, period * j / 3); }  // three beside each other, one after another
    Risk& flap(float at, float period, float phase) { return risk(HZ_FLAP, at, 0, 6.4f, 8, 2.32f, period, phase); }
    Risk& tilt(float at, float period, float lat = 0) { return risk(HZ_TILT, at, lat, 4.3f, 9.8f, 1.28f, period, 0); }
    Risk& hammer(float at, float period, float phase) { return risk(HZ_HAMMER, at, 0, 1.55f, 1.3f, 0, period, phase); }
    Risk& wiper(float at, float r, float period, float lat = 0) { return risk(HZ_WIPER, at, lat, r, .5f, 0, period, 0); }  // period below 0: the other way round
    Risk& die(float at, float swing, float period, float phase) { return risk(HZ_DIE, at, 0, swing, 1.25f, 2.5f, period, phase); }
    Risk& ball(float at, float swing, float period, float phase) { return risk(HZ_BALL, at, 0, swing, 1.2f, 2.4f, period, phase); }
    void ring(float at, float period) { risk(HZ_RING, at, 0, 0, 1.2f, 0, period, 0); }
};

Plan plan(int id) {
    Plan p;
    auto& k = p.k;
    using K = Knot;
    switch (id) {
    case 0:  // Bitstream Speedway. The drift school: three half-turns that are one long drift each, wide straights between them, and nothing nasty
        k = {K(0, 0, 0, 0, 15).wave(12, 0, 1, .2f), K(130, 0, 0, 0, 14.5f), K(250, 0, 0, 46).bowl(4), K(250, 100, 2, 46).bowl(4), K(110, 104, 4, 0), K(-25, 108, 6, 42), K(-25, 200, 9, 42), K(95, 204, 10, 0).wave(9), K(235, 204, 9, 44).bowl(4), K(235, 298, 6, 44).bowl(4), K(80, 300, 5, 0, 14.5f).wave(-9, 2, 1, .24f), K(-130, 300, 3, 0, 14.5f), K(-290, 300, 2, 62), K(-290, 150, 1, 0), K(-290, 0, 0, 62), K(-180, 0, 0, 0, 14.5f), K(-90, 0, 0, 0, 15)};
        // Paths: across both half-turns, and a hatch between them. The second one opens after the first lap
        p.route(1.34f, 3.52f, 1, 1.4f); p.dash(.2f, 0, 3); p.cubes(.5f); p.dash(.75f, 0, 3);
        p.backdoor(4.6f, 6.47f, -1, 1.4f);
        p.route(10.95f, 13.05f, 1, 1.05f, 12, 6); p.dash(.12f, 0, 3); p.ramp(.3f, 0, 3.6f); p.cubes(.5f); p.chamber(.66f, 0, 3.4f);
        p.road();
        // Jumps: boxes over the rims of the banked turns, and one plain ramp
        p.kicks(2.5f, true); p.kicks(8.5f, true); p.ramp(13.05f, 0, 4.4f); p.ring(4.05f, 14); p.ring(10.5f, -14);
        // Pads: outside before every turn, a zigzag down each straight, one that slides
        p.zigzag(1.05f, 1.45f, 4, 6); p.outer(1.8f, 8); p.arc(3, .2f, 3, 6); p.outer(4.6f, 7); p.arc(5.5f, .55f, 5, 7); p.dash(7.2f, 0, 3).slide(7, 5); p.outer(7.62f, 8); p.zigzag(10.2f, 10.8f, 4, 6); p.outer(11.65f, 8); p.arc(14, .3f, 3, 7); p.dash(15.5f, 0, 3).slide(7, 6);
        // Items, and the only two things in the way
        p.cubes(.7f); p.cubes(3.7f); p.cubes(6.6f); p.cubes(9.6f); p.cubes(12.5f); p.charge(7.35f, 7); p.chamber(11.25f, 0, 3.4f); p.corrupt(1.55f, 5, 4, 6, 5, 0).in(5); p.sludge(13.5f, 6);
        // In between, so that there is always something to go for
        p.kicks(.4f); p.kicks(3.52f, true); p.ramp(3.93f, 0, 4); p.kicks(7.2f); p.kicks(9.5f); p.dash(10.47f, 0, 3); p.kicks(10.95f, true); p.ramp(12.1f, 0, 4.4f); p.kicks(14.4f, true); p.ramp(14.85f, 0, 4.4f); p.ramp(15.25f, 0, 4.4f);
        break;
    case 1:  // Prism Harbor. Water: currents that carry you, ferries that cross the pier, and serpents in the way
        k = {K(0, 0, 0, 0, 14).wave(9, 0, 1, .2f), K(110, 0, 1, 0), K(190, 0, 2, 38), K(196, 82, 6, 38), K(118, 84, 10, 38), K(116, 4, 18, 38), K(194, -60, 20, 34), K(270, -40, 18, 32), K(285, 60, 13, 40).bowl(4.5f), K(245, 150, 8, 40).bowl(5), K(285, 240, 3, 40).bowl(4.5f), K(200, 290, 0, 44), K(80, 290, 0, 0, 15).wave(-7), K(-60, 290, 0, 0, 15), K(-180, 290, 0, 42),
             K(-200, 200, 3, 36).rough(0, 8), K(-110, 170, 6, 36), K(-100, 80, 9, 38), K(-190, 70, 10, 34), K(-215, 150, 8, 30), K(-290, 140, 5, 36), K(-300, 0, 1, 46).bowl(4), K(-160, 0, 0, 0).wave(-14, 0, 1, 0, .85f)};
        // Paths: a jetty from the pier straight to the next bay, and a channel under the cliff
        p.route(12.89f, 16.24f, 1, 1.05f); p.belt(.2f, 0, 4.4f, 24, 700); p.cubes(.48f); p.ramp(.66f, 0, 3.4f);
        p.backdoor(18.25f, 20.5f, 1, 1.4f);
        p.road();
        // Jumps: a wave to start with, and the walls of the slide
        p.ramp(1.4f, 0, 4.4f); p.kicks(9, true); p.kicks(9.55f); p.kicks(10.3f, true); p.kicks(21.35f, true); p.ramp(15.35f, -6, 3.2f);
        // Pads: along the spiral, then the current does the work
        p.outer(1.8f, 8); p.arc(3.5f, .5f, 4, 6); p.outer(5.62f, 7); p.dash(6.5f).slide(6, 5); p.belt(8.45f, 0, 5.5f, 34, 800); p.belt(9.8f, 0, 5.5f, 30, 800); p.dash(11.55f, 0, 3).swap(-8); p.zigzag(12.15f, 12.45f, 3, 6); p.outer(14.55f, 7); p.arc(18.5f, .5f, 4, 6); p.outer(20.5f, 7); p.zigzag(22.45f, 22.8f, 3, 6); p.belt(16.55f, -6, 4, 24, 700).swap(1); p.belt(16.55f, 6, 4, 24, -500).swap(1);
        // Items
        p.cubes(.7f); p.cubes(5.35f); p.cubes(11.3f); p.cubes(15.62f, 5, 5); p.cubes(19.5f); p.charge(17.6f, 5); p.chamber(13.35f, 0);
        // Hazards: ferries and serpents
        p.slider(12.75f, 6, 7, 1); p.worm(12.02f, 4.5f, 6, 0); p.worm(22.15f, 4.5f, 6.5f, 1); p.sludge(19.62f, 5);
        // In between, so that there is always something to go for
        p.kicks(.38f); p.kicks(7.62f, true); p.ramp(12.45f, 0, 4); p.kicks(13.05f); p.kicks(18.68f, true); p.ramp(20.55f, 0, 4); p.kicks(21.92f);
        break;
    case 2:  // Relay Canyon. Leaps: three gaps that everybody has to clear, walls of rock on both sides, and ground that falls to pieces
        k = {K(0, 0, 0, 0, 15).wave(8, 0, 1, .2f), K(110, 0, 0, 0), K(170, 0, 4, 0).is(TF_GAP), K(197, 0, 0, 0, 15), K(290, 0, 2, 40), K(285, -85, 4, 40), K(180, -80, 7, 32), K(175, -160, 9, 32), K(260, -170, 12, 34), K(290, -260, 14, 42).bowl(5), K(180, -290, 15, 40).bowl(4), K(130, -215, 16, 32), K(60, -215, 17, 32), K(20, -290, 17, 34),
             K(-55, -290, 18, 0).is(TF_GAP), K(-81, -290, 14, 0, 15), K(-175, -290, 9, 44).rough(9, 0), K(-190, -190, 10, 40), K(-90, -170, 13, 34), K(-80, -85, 14, 34), K(-160, -70, 16, 0).is(TF_GAP), K(-186, -70, 12, 0, 15), K(-290, -70, 6, 34).bowl(4), K(-290, 0, 3, 34).bowl(4), K(-190, 0, 1, 0, 14).wave(16, 0, 1, 0, .82f)};
        // Paths: a high road past the switchbacks, and a crack in the rock
        p.route(4.68f, 8.67f, 1, 1.05f); p.dash(.2f, 0, 3); p.cubes(.42f); p.ramp(.6f, 0, 3.6f); p.dash(.8f, 0, 3);
        p.backdoor(15.35f, 17.72f, -1, 1.4f);
        p.road();
        // Jumps: every gap has a pad over the whole road, a straight before it and a wide landing. More ramps in between
        p.dash(1.6f, 0, 9); p.dash(13.65f, 0, 9); p.dash(19.72f, 0, 9); p.kicks(9.3f, true); p.kicks(9.7f, true); p.kicks(22.5f, true); p.ramp(18.5f, 0, 4.4f); p.ramp(11.55f, 6, 3.4f);
        // Pads
        p.outer(3.68f, 8); p.dash(5.5f).slide(6, 4.5f); p.arc(7, .2f, 3, 6); p.outer(8.62f, 7); p.outer(10.68f, 7); p.dash(11.55f, -6); p.outer(12.55f, 7); p.arc(17, .22f, 3, 6); p.outer(21.65f, 7); p.zigzag(23.65f, 24.05f, 4, 6);
        // Items
        p.cubes(.62f); p.cubes(4.42f); p.cubes(8.42f); p.cubes(12.15f); p.cubes(15.4f); p.cubes(21.3f); p.charge(10.45f, 5); p.chamber(24.55f);
        // Hazards: broken ground, and shards that shoot up out of it
        p.corrupt(3.55f, -5, 5, 7, 4.4f, 0); p.popup(6.52f, 4, 0); p.corrupt(16.15f, 5, 5, 7, 4.4f, 1.5f); p.popup(17.6f, 4, 1); p.corrupt(24.2f, 0, 5, 7, 4.8f, 0).in(6); p.sludge(10.35f, -6);
        // In between, so that there is always something to go for
        p.kicks(.35f); p.dash(1.1f, 0, 3); p.dash(7.68f, 0, 3); p.dash(17.76f, 0, 3); p.kicks(23.9f, true);
        break;
    case 3:  // Skyline Exchange. Traffic: the busiest road in the city, which crosses over itself, with walls to ride on to get past
        k = {K(0, 0, 0, 0, 15).wave(-12, 0, 1, .2f), K(140, 0, 0, 0, 14), K(255, 0, 1, 46), K(262, 105, 4, 46), K(150, 105, 12, 40), K(130, -90, 14, 36), K(205, -115, 13, 36), K(212, -210, 11, 44).rough(8, 0), K(90, -215, 9, 0, 14), K(0, -215, 9, 34), K(-20, -130, 11, 34), K(-100, -125, 13, 34), K(-112, -215, 13, 36), K(-240, -215, 12, 44).roll(-68).is(TF_MAG), K(-245, -110, 12, 44).roll(-62).is(TF_MAG),
             K(-165, -60, 13, 36), K(-150, 95, 13, 44), K(-262, 105, 6, 44), K(-272, 0, 0, 44).bowl(4.5f), K(-140, 0, 0, 0, 14).wave(12, 0, 1, 0, .85f)};
        // Paths: a flyover past the narrow streets, one across the first bend that opens after the first lap, and an alley
        p.route(8.87f, 12.07f, 1, 1.05f); p.dash(.2f, 0, 3); p.cubes(.45f); p.chamber(.64f, 0, 3.4f);
        p.route(1.35f, 3.7f, 1, 1.4f, 0, 6); p.dash(.25f, 0, 3); p.ramp(.6f, 0, 3.6f);
        p.backdoor(5.27f, 7.67f, -1, 1.05f);
        p.road();
        // Jumps
        p.ramp(4.3f, 0, 4.4f); p.kicks(17.72f, true); p.kicks(18.2f); p.ramp(15.6f, 5, 3.4f); p.ring(2.55f, 12);
        // Pads
        p.dash(1.2f, -6, 3).swap(12); p.outer(1.72f, 8); p.arc(2.5f, .42f, 4, 7); p.outer(5.45f); p.outer(6.7f, 7); p.zigzag(8.1f, 8.5f, 4, 6); p.arc(10, .2f, 3, 6); p.dash(12.5f, 0, 3); p.dash(13.5f, 0, 3); p.outer(14.62f, 6); p.outer(16.52f, 7); p.zigzag(19.1f, 19.5f, 4, 6);
        // Items
        p.cubes(.7f); p.cubes(3.5f); p.cubes(7.4f); p.cubes(10.5f); p.cubes(15.05f, 0, 5); p.cubes(18.62f); p.charge(8.75f); p.chamber(19.75f, 0, 3.6f);
        // Hazards: only one that is not on wheels. The rest is traffic, twice as much as anywhere else
        p.slider(19.32f, 7, 6, 0); p.firewall(6.42f, 6, 4.4f, 0).in(6);
        // In between, so that there is always something to go for
        p.kicks(.45f); p.kicks(1.6f); p.kicks(4.7f, true); p.ramp(5.72f, 0, 4); p.arc(13, .28f, 3, 5); p.arc(14, .28f, 4, -5); p.kicks(14.8f, true); p.kicks(18.98f);
        break;
    case 4:  // Voltage Foundry. The assembly line: floors that run with you and against you, presses, and bombs on their way to the furnace
        k = {K(0, 0, 0, 0, 15).wave(-8, 0, 1, .2f), K(100, 0, 0, 0), K(170, 0, 0, 34), K(175, 75, 0, 34), K(255, 85, 1, 34), K(280, 180, 3, 40), K(200, 230, 4, 36), K(210, 310, 4, 34), K(110, 320, 3, 40), K(60, 240, 2, 38), K(-60, 240, 1, 0, 14), K(-190, 240, 0, 42).rough(0, 7), K(-200, 140, 4, 42), K(-105, 135, 8, 42), K(-100, 232, 13, 42), K(-190, 330, 14, 40),
             K(-290, 320, 11, 44).bowl(5), K(-290, 210, 8, 0).bowl(5), K(-290, 100, 5, 0).bowl(5), K(-290, 0, 1, 44).bowl(4), K(-180, 0, 0, 0, 14).wave(-15, 0, 1, 0, .82f)};
        // Paths: a gantry with a press of its own, and a hatch beside the furnace that opens after the first lap
        p.route(5.78f, 9.05f, 1, 1.05f); p.belt(.2f, 0, 4.4f, 26, 750); p.cubes(.45f); p.press(.6f, 0, 3, 3, 0); p.dash(.78f, 0, 3);
        p.backdoor(17.97f, 19.96f, 1, 1.05f, 6);
        p.road();
        // Jumps
        p.kicks(16.45f, true); p.kicks(17.35f); p.kicks(18.2f, true); p.ramp(4.5f, 0, 4); p.ramp(14.5f, 0, 4.4f);
        // Moving floors: three lanes, one with the race and two against it, which all turn round for the second lap
        p.belt(1.15f, 0, 4, 30, 750).swap(1); p.belt(1.15f, 8.4f, 4, 30, -500).swap(1); p.belt(1.15f, -8.4f, 4, 30, -500).swap(1); p.belt(9.98f, 0, 5, 26, 800); p.belt(9.98f, -9, 3.6f, 26, -500); p.belt(9.98f, 9, 3.6f, 26, -500); p.belt(17.7f, 0, 5, 30, 800);
        // Pads
        p.outer(2.6f); p.outer(4.72f, 7); p.arc(7, .22f, 3, 6); p.outer(8.55f, 7); p.outer(10.88f, 8); p.arc(12.5f, .55f, 5, 6); p.dash(15.5f, 0, 3).slide(6, 4); p.zigzag(20.05f, 20.45f, 4, 6);
        // Items
        p.cubes(.6f); p.cubes(3.6f); p.cubes(8.35f); p.cubes(11.5f); p.cubes(15.65f); p.cubes(18.7f); p.charge(6.5f, -5); p.chamber(19.65f, 0, 3.6f);
        // Hazards: presses in pairs, one up while the other is down, and logic bombs
        p.press(9.3f, 0, 4, 3, 0); p.press(9.5f, -5.2f, 4, 3, 0); p.press(9.66f, 5.2f, 4, 3, 1.5f); p.sweeper(10.42f, 8, 3.6f, 0); p.sweeper(14.12f, 7, 3.6f, 1); p.press(20.62f, -5.2f, 4, 3, 0); p.press(20.7f, 5.2f, 4, 3, 1.5f);
        // In between, so that there is always something to go for
        p.kicks(.35f); p.dash(9.8f, 0, 3); p.ramp(10.62f, 0, 4); p.dash(13.68f, 0, 3); p.kicks(17.02f, true); p.kicks(20.3f);
        break;
    case 5:  // Ghost Sector. Half-pipes in the dark: one trick after another off the rims, boxes that lie, and a pier with one open edge
        k = {K(0, 0, 0, 0, 14).wave(-8, 0, 1, .2f), K(110, 0, -2, 0).bowl(2), K(220, 0, -6, 46).bowl(6), K(230, -110, -9, 46).bowl(6), K(110, -120, -10, 36).bowl(4), K(110, -205, -8, 36), K(220, -215, -5, 38), K(215, -310, 0, 42).bowl(5), K(95, -310, 4, 40).bowl(5), K(70, -220, 7, 34), K(0, -200, 8, 34), K(-20, -290, 9, 36), K(-120, -300, 7, 0, 14).is(TF_OPEN_R), K(-230, -300, 4, 44).is(TF_OPEN_R), K(-250, -190, 0, 44).rough(8, 0),
             K(-130, -170, -4, 36), K(-120, -90, -6, 34).bowl(3), K(-200, -85, -6, 30).bowl(6), K(-290, -85, -4, 38).bowl(6), K(-295, 0, -2, 40).bowl(5), K(-190, 0, 0, 0, 14).wave(16, 0, 1, 0, .82f)};
        // Paths: a balcony past the second bowl, and a hole in the fence
        p.route(7.94f, 11.21f, 1, 1.05f); p.dash(.2f, 0, 3); p.cubes(.45f); p.ramp(.62f, 0, 3.4f); p.dash(.8f, 0, 3);
        p.backdoor(3.53f, 5.53f, 1, 1.4f, 5);
        p.road();
        // Jumps: rims, rims and more rims, half of them with a box above
        p.kicks(1.85f, true); p.kicks(2.35f); p.kicks(2.8f, true); p.kicks(3.35f); p.kicks(7.2f, true); p.kicks(7.7f); p.kicks(16.6f, true); p.kicks(17.35f); p.kicks(18.1f, true); p.kicks(18.75f); p.ramp(10.5f, 0, 4.4f);
        // Pads: low in the bowls, to climb from
        p.zigzag(.95f, 1.35f, 3, 6); p.dash(2.58f, 0, 3); p.dash(3.6f, 0, 3); p.outer(4.62f, 6); p.dash(5.5f, 5).swap(-10); p.outer(6.62f, 7); p.dash(7.45f, 0, 3); p.arc(10, .24f, 3, 6); p.outer(11.6f, 6); p.dash(12.3f, 0, 3).slide(5, 5); p.outer(14.62f, 7); p.dash(17.7f, 0, 3); p.zigzag(20.4f, 20.75f, 3, 6);
        // Items. One in each set may be a trojan
        p.cubes(.7f); p.cubes(4.4f); p.trojan(4.4f, 9.5f); p.cubes(8.5f); p.trojan(8.5f, -9.5f); p.cubes(11.42f); p.cubes(14.85f); p.trojan(14.85f, 9.5f); p.cubes(19.4f); p.trojan(19.4f, 0); p.charge(15.5f, 5); p.chamber(19.8f);
        // Hazards: broken sectors, some of them only in some laps
        p.corrupt(6.35f, 0, 5, 7, 4.4f, 0).in(5); p.corrupt(9.5f, -5, 5, 7, 4.4f, 2).in(6); p.corrupt(12.62f, 5, 5, 7, 4.4f, 1); p.corrupt(20.15f, 0, 5, 7, 4.4f, 0); p.sludge(15.5f, -6);
        // In between, so that there is always something to go for
        p.kicks(.35f); p.ramp(12.02f, 0, 4); p.dash(12.85f, -3, 3); p.arc(13, .28f, 3, -5); p.ramp(13.52f, -3, 3.4f); p.arc(14, .28f, 4, 6); p.kicks(17.55f); p.kicks(20.28f);
        break;
    case 6:  // Helix Tower. The climb: one endless drift up the spiral, the ceiling, a leap off the top and a corkscrew all the way down
        k = {K(0, 0, 0, 0, 14).wave(8, 0, 1, .2f), K(110, 0, 0, 0), K(200, 0, 2, 42).rough(0, 6), K(200, 95, 7, 42), K(105, 95, 12, 42), K(105, 0, 18, 42), K(200, 0, 25, 42), K(200, 100, 30, 40), K(120, 180, 33, 40), K(140, 280, 35, 46).roll(55).is(TF_MAG), K(20, 300, 36, 0).roll(180).is(TF_MAG), K(-120, 300, 36, 0).roll(180).is(TF_MAG), K(-260, 290, 35, 46).roll(75).is(TF_MAG),
             K(-270, 185, 34, 0).roll(0), K(-272, 145, 34, 0).is(TF_GAP), K(-273, 112, 27, 0, 15), K(-275, 45, 24, 38).bowl(4), K(-185, 45, 21, 36).bowl(4), K(-170, 135, 18, 36), K(-90, 140, 16, 34), K(-75, 40, 15, 34), K(-165, -70, 9, 42), K(-285, -70, 4, 32).bowl(4), K(-285, 0, 0, 32).bowl(3), K(-180, 0, 0, 0, 14).wave(-15, 0, 1, 0, .82f)};
        // Paths: an inner stair at the bottom of the leap, and a shaft inside the spiral
        p.route(17.18f, 19.99f, -1, 1.4f); p.dash(.2f, 0, 3); p.cubes(.48f); p.dash(.72f, 0, 3);
        p.backdoor(4.42f, 6.5f, 1, 1.4f);
        p.road();
        // Jumps: off the top, with a pad over the whole road, and off the rims further down
        p.dash(13.45f, 0, 9); p.kicks(16, true); p.kicks(16.5f); p.kicks(22.5f, true); p.ramp(20.95f, 0, 4.2f); p.ramp(7.35f, 0, 4.2f); p.ring(10.5f, 10); p.ring(11.35f, -10);
        // Pads: an arc on every floor of the spiral
        p.outer(1.68f, 8); p.arc(3, .3f, 3, 7); p.arc(4.5f, .3f, 3, 6); p.arc(6, .3f, 3, 7); p.outer(7.68f, 7); p.dash(8.5f).slide(6, 4); p.dash(9.55f, 0, 3); p.zigzag(10.85f, 11.2f, 4, 5); p.arc(18.5f, .4f, 4, 6); p.outer(20.6f, 7); p.zigzag(23.55f, 23.9f, 3, 6); p.dash(24.5f, 0, 3).swap(7);
        // Items
        p.cubes(.7f); p.cubes(4.85f); p.cubes(8.3f); p.cubes(10.25f); p.cubes(12.55f, 0, 5); p.cubes(17.62f); p.cubes(21.4f); p.charge(5.5f, 5); p.chamber(10.6f, 0, 3.6f);
        // Hazards: the hands of the clock at every level, and a gate
        p.rotor(1.4f, 8.4f, 8).in(6); p.firewall(6.6f, 6, 5, 0).in(5); p.rotor(11.6f, 7.6f, -8); p.rotor(20.45f, 7.6f, 7);
        // In between, so that there is always something to go for
        p.kicks(.35f); p.arc(9, .25f, 3, 5); p.dash(10.02f, 0, 3); p.dash(11.9f, -5, 3); p.arc(12, .25f, 4, 6); p.dash(12.35f, 5, 3); p.dash(19.72f, 0, 3); p.kicks(23.95f, true); p.ramp(24.42f, 0, 4);
        break;
    case 7:  // Eclipse Core. The last one: a loop, waves of half-pipe, a bare bridge, a corkscrew over the void, and pieces of the sun on the road
        k = {K(0, 0, 0, 0, 14).wave(8, 0, 1, .15f, .75f), K(140, 0, 0, 0, 12).loop(29, 27), K(225, 27, 0, 46), K(290, 95, 4, 44).bowl(5), K(230, 180, 9, 42).bowl(5), K(270, 280, 13, 44), K(160, 310, 16, 44), K(110, 210, 18, 40), K(10, 210, 20, 40).is(TF_OPEN_L | TF_OPEN_R), K(-10, 310, 22, 42), K(-110, 300, 24, 42), K(-150, 210, 26, 44), K(-250, 200, 28, 46), K(-260, 90, 28, 46).roll(20).is(TF_MAG), K(-140, 85, 28, 0).roll(180).is(TF_MAG), K(-70, 85, 28, 0).roll(180).is(TF_MAG),
             K(60, 85, 18, 36).roll(372), K(60, 165, 14, 36), K(10, 165, 15, 0).is(TF_GAP), K(-17, 165, 11, 0, 15), K(-160, 115, 6, 36), K(-285, 60, 3, 40).bowl(5), K(-275, 0, 0, 30).bowl(4).wave(-13), K(-120, 0, 0, 0, 14).wave(0, 3, 1, 0, .7f)};
        // Paths: a bridge past the bridges, one inside the last bends that opens after the first lap, and a crack in the second wave
        p.route(7.87f, 11.08f, 1, 1.05f); p.dash(.18f, 0, 3); p.cubes(.4f); p.ramp(.56f, 0, 3.6f); p.dash(.76f, 0, 3);
        p.route(20.1f, 22.64f, 1, 1.05f, 0, 6); p.dash(.3f, 0, 3); p.cubes(.6f);
        p.backdoor(4.33f, 6.49f, 1, 1.4f);
        p.road();
        // Jumps
        p.kicks(2.62f); p.kicks(3.2f, true); p.kicks(3.8f); p.kicks(4.35f, true); p.dash(17.5f, 0, 9); p.kicks(21.3f, true); p.ramp(20.4f, 0, 4.4f);
        // Pads
        p.dash(.7f, 0, 3); p.dash(1.55f, 0, 3); p.outer(2.42f, 8); p.dash(3.5f, 0, 3).slide(6, 4); p.arc(6, .22f, 3, 6); p.outer(7.6f, 7); p.dash(8.35f, 0, 3); p.dash(9.5f, 5).swap(-10); p.arc(11, .2f, 3, 6); p.outer(12.7f, 7); p.arc(16.5f, .35f, 4, 6); p.outer(20.68f, 7); p.zigzag(22.6f, 22.9f, 3, 6); p.dash(23.6f, 0, 3).swap(7);
        // Items
        p.cubes(.45f); p.cubes(2.2f); p.cubes(4.62f); p.cubes(7.35f); p.cubes(10.5f); p.cubes(13.35f); p.cubes(17.62f, 0, 5); p.cubes(20.2f); p.charge(12.45f, 5); p.chamber(14.35f, 0, 3.4f); p.ring(14.7f, 9); p.ring(8.6f, -11);
        // Hazards: flares that sweep across, and the arms of the core
        p.sweeper(6.55f, 8, 3.6f, 0); p.sweeper(12.2f, 8, 3.8f, 1); p.rotor(22.35f, 8, 6.5f); p.sweeper(23.25f, 8, 3.4f, 0); p.corrupt(19.5f, 0, 5, 7, 4.4f, 0);
        // In between, so that there is always something to go for
        p.kicks(.3f); p.ramp(1.3f, 0, 4); p.dash(4.24f, 0, 3); p.dash(8.98f, 0, 3); p.arc(13, .25f, 3, 5); p.dash(13.9f, 0, 3); p.dash(15.25f, 0, 3); p.dash(15.7f, 0, 3); p.kicks(19.72f, true); p.dash(20, 0, 3); p.kicks(22.7f);
        break;
    case 8:  // Toybox Boulevard. Playtime: dice, beach balls and a drawbridge, on wide roads that cross over the start
        k = {K(0, 0, 0, 0, 15).wave(9, 0, 1, .2f), K(150, 0, 0, 0, 14.5f), K(290, 15, 0, 58).bowl(4), K(250, 150, 3, 54).bowl(4), K(125, 112, 7, 50), K(62, -118, 13, 56), K(-82, -108, 11, 44), K(-130, -215, 9, 48), K(0, -272, 7, 62), K(125, -196, 5, 50),
             K(242, -262, 4, 48).bowl(3), K(172, -348, 3, 44), K(-60, -345, 1, 0).wave(-9), K(-268, -318, 0, 60).bowl(4), K(-292, -140, 0, 90), K(-268, 0, 0, 56).bowl(4), K(-140, 0, 0, 0, 14.5f).wave(-10, 0, 1, 0, .85f)};
        // Paths: a toy railway over the playground, and a loose board in the fence
        p.route(5.37f, 7.75f, 1, 1.4f, 3); p.dash(.15f, 0, 3); p.cubes(.36f); p.chamber(.5f, 0, 3.4f); p.ramp(.7f, 0, 3.6f);
        p.backdoor(9.38f, 11.19f, -1, 1.05f);
        p.road();
        // Jumps: the drawbridge, a row of pop-up ramps, and the rims
        p.flap(11.55f, 6, 0); p.lifts(14.55f, 4.5f, 5); p.ramp(4.78f, 0, 4.2f); p.ramp(9.45f, 0, 4.2f); p.kicks(2.5f, true); p.kicks(3.55f, true); p.kicks(13.4f, true); p.kicks(15.4f, true); p.ring(4.25f, 13);
        // Pads
        p.zigzag(.3f, .75f, 3, 6); p.outer(1.72f, 8); p.arc(2.6f, .5f, 4, 7); p.outer(3.72f, 7); p.dash(5.5f, 0, 3).slide(6, 4.5f); p.outer(6.6f); p.arc(8, .3f, 3, 6); p.outer(9.7f, 6); p.arc(10.5f, .5f, 4, 6); p.dash(12.72f, 0, 3); p.outer(14.86f, 7); p.zigzag(16.2f, 16.7f, 3, 6);
        // Items
        p.cubes(.62f); p.cubes(3.4f); p.cubes(5.4f); p.cubes(8.25f); p.cubes(10.6f); p.cubes(13.6f); p.cubes(15.7f); p.charge(7.5f, 5); p.chamber(13.85f, 0, 3.4f);
        // In the way: whatever was left lying about
        p.die(4.48f, 7, 6.4f, 0); p.ball(8.55f, 6, 7, 0); p.die(12.3f, 7, 6.4f, 2); p.ball(16.45f, 6.5f, 6.5f, 1); p.ball(1.35f, 6, 7, 2).in(6);
        // In between, so that there is always something to go for
        p.kicks(.42f); p.kicks(9.05f, true); p.kicks(5.72f); p.kicks(16.8f);
        break;
    case 9:  // Lava Cache. Two leaps over molten light with decks adrift in it, waves to ride, and hot ground that slows whoever cuts across
        k = {K(0, 0, 0, 0, 15).wave(-9, 0, 1, .2f), K(120, 0, 0, 0), K(245, 25, 4, 58), K(258, 138, 8, 46).bowl(4), K(152, 170, 10, 0).is(TF_GAP), K(125, 178.5f, 5, 0, 15), K(8, 216, 5, 52), K(-70, 128, 7, 48), K(-184, 158, 10, 46), K(-206, 262, 13, 42),
             K(-305, 262, 14, 42), K(-309, 130, 13, 0).is(TF_GAP), K(-310, 101, 7.5f, 0, 15), K(-314, -70, 7, 62).wave(0, 4, 1, .1f, .9f), K(-215, -172, 5, 58).bowl(4), K(-85, -186, 4, 54), K(22, -108, 3, 48).rough(0, 6), K(-105, -78, 1, 0), K(-238, -76, 0, 37).bowl(4), K(-238, 0, 0, 37).bowl(4), K(-130, 0, 0, 0, 14)};
        // Paths: a crust across the lava, and a tube through it
        p.route(8.29f, 10.68f, 1, 1.4f); p.dash(.2f, 0, 3); p.cubes(.48f); p.dash(.72f, 0, 3);
        p.backdoor(14.76f, 16.98f, 1, 1.4f, 5);
        p.road();
        // Jumps: a pad over the whole road before each of the two leaps, and a deck adrift in both
        p.dash(3.66f, 0, 9); p.dash(10.62f, 0, 9); p.kicks(2.5f, true); p.kicks(13.92f, true); p.kicks(18.6f, true); p.ramp(17.55f, 0, 4.2f); p.ramp(1.4f, 0, 4.4f);
        // Rocks that rock
        p.tilt(20.4f, 7); p.lifts(16.55f, 4.4f, 5);
        // Pads
        p.zigzag(.35f, .8f, 3, 6); p.outer(1.78f, 8); p.arc(2.6f, .45f, 4, 6); p.dash(5.45f, 0, 3); p.outer(6.6f, 7); p.dash(7.5f).slide(6, 4.5f); p.arc(9.5f, .5f, 4, 6); p.dash(12.3f, 0, 3); p.dash(12.82f, 0, 3); p.outer(13.7f, 7); p.arc(15, .4f, 4, 6); p.outer(17.72f, 7); p.dash(19.6f, 0, 3);
        // Items
        p.cubes(.62f); p.cubes(3.35f); p.cubes(6.2f); p.cubes(8.6f); p.cubes(12.55f); p.cubes(15.45f); p.cubes(18.4f); p.charge(8.4f, 5); p.chamber(20.82f, 0, 3.6f);
        // Hazards: hot ground, sparks that jump out of it, and what lives in there
        p.sludge(5.75f, 6, 4, 16); p.sludge(7.3f, -6, 4, 14); p.sludge(17.2f, 6, 4, 16); p.sludge(13.5f, -5, 4, 14); p.corrupt(6.65f, 0, 5, 7, 4.4f, 0); p.corrupt(14.62f, 4, 5, 7, 4.4f, 2).in(6); p.worm(17.35f, 4.5f, 7.5f, 0); p.ball(8.52f, 6, 6, 0); p.ball(1.72f, 6, 6.4f, 1).in(6);
        // In between, so that there is always something to go for
        p.kicks(.45f); p.kicks(5.35f); p.kicks(7.68f, true); p.kicks(12.95f);
        break;
    case 10:  // Tilt Table. A pinball machine from the inside: flippers that throw you, bowls that swallow you, and balls everywhere
        k = {K(0, 0, 0, 0, 15).wave(8, 0, 1, .2f), K(120, 0, 0, 0), K(252, 8, 0, 56).bowl(5), K(232, 134, 5, 54).bowl(5), K(108, 92, 9, 42), K(38, 192, 12, 48), K(162, 252, 14, 48).bowl(4), K(112, 348, 15, 46).bowl(4), K(-62, 312, 14, 90), K(-212, 346, 12, 50).bowl(2.5f), K(-272, 222, 9, 54).bowl(2.5f), K(-130, 172, 6, 48), K(-152, 78, 4, 40),
             K(-290, 96, 2, 40).bowl(4), K(-306, 0, 0, 40).bowl(4), K(-170, 0, 0, 0, 14).wave(-11, 0, 1, 0, .82f)};
        // Paths: the plunger lane, and a drain that leads somewhere after all
        p.route(3.11f, 5.99f, -1, 1.05f); p.chamber(.2f, 0, 3.4f); p.cubes(.48f); p.ramp(.66f, 0, 3.6f);
        p.backdoor(10.54f, 12.55f, -1, 1.4f);
        p.road();
        // Jumps: flippers over half the road and more, and the rims of the bowls
        p.flap(.66f, 5, 0); p.flap(8.42f, 5, 2); p.flap(15.35f, 5, 1); p.kicks(1.9f); p.kicks(2.5f, true); p.kicks(3.2f, true); p.kicks(6.5f, true); p.kicks(8.92f, true); p.kicks(10.2f); p.kicks(13.5f, true); p.ramp(10.62f, 0, 4.2f); p.ring(7.42f, -12);
        // Pads: low in the bowls, to climb from
        p.dash(.35f, 0, 3); p.outer(1.62f, 8); p.dash(2.55f, 0, 3); p.outer(3.72f, 6); p.dash(4.5f, 0, 3).slide(6, 4); p.arc(5, .25f, 3, 6); p.dash(6.52f, 0, 3); p.dash(7.75f, 0, 3); p.outer(8.8f, 7); p.dash(9.7f, 0, 3); p.outer(11.6f, 6); p.dash(12.72f, 0, 3); p.zigzag(15.6f, 15.85f, 3, 6);
        // Items
        p.cubes(.48f); p.cubes(2.75f); p.cubes(5.35f); p.cubes(7.3f); p.cubes(9.25f); p.cubes(11.15f); p.cubes(13.75f); p.charge(4.72f, -5); p.chamber(8.08f, 0, 3.4f);
        // Hazards: three balls in play, bumpers, and a spinner
        p.ball(3.6f, 6, 6, 0); p.ball(5.6f, 6, 6, 1); p.ball(10.45f, 6.5f, 6, 2); p.ball(12.45f, 6, 5.6f, 0); p.rotor(7.6f, 7.4f, 7); p.wiper(15.62f, 8, 7.5f); p.sweeper(8.72f, 8, 3.6f, 0).in(6);
        // In between, so that there is always something to go for
        p.kicks(.28f); p.kicks(4.35f, true); p.kicks(12.88f, true); p.kicks(15.12f);
        break;
    case 11:  // Titan Yard. The arena of the giants: hammers, presses and ramps that shoot up out of the ground, between feet as large as houses
        k = {K(0, 0, 0, 0, 15).wave(-9, 0, 1, .2f), K(150, 0, 0, 0), K(293, -12, 0, 60).bowl(4), K(280, -160, 4, 60).bowl(4), K(128, -148, 9, 50), K(86, 62, 14, 100), K(149, 178, 13, 50).rough(0, 6), K(49, 268, 10, 56).bowl(4), K(-58, 186, 8, 54), K(-165, 266, 6, 52), K(-282, 228, 4, 50), K(-226, 104, 3, 46), K(-310, 60, 1, 38), K(-299, 0, 0, 34), K(-169, 0, 0, 0, 14.5f).wave(12, 0, 1, 0, .82f)};
        // Paths: along a giant's arm, and between his feet
        p.route(10.78f, 14.15f, 1, 1.05f); p.dash(.2f, 0, 3); p.cubes(.42f); p.ramp(.58f, 0, 3.6f); p.dash(.78f, 0, 3);
        p.backdoor(2.35f, 3.6f, -1, 1.05f, 6);
        p.road();
        // Jumps: ramps on pistons, three beside each other, and one after another
        p.lifts(3.55f, 4.6f, 5); p.lifts(14.3f, 4.6f, 5); p.ramp(5.62f, 0, 4.2f); p.ramp(8.42f, 0, 4.2f); p.kicks(2.3f, true); p.kicks(2.75f); p.kicks(7, true); p.kicks(12.5f, true); p.ring(4.12f, 13);
        // Pads
        p.zigzag(.28f, .5f, 3, 6); p.outer(1.68f, 8); p.arc(2.5f, .5f, 4, 7); p.outer(3.78f, 7); p.dash(4.85f, 0, 3); p.outer(5.72f, 7); p.arc(7, .3f, 3, 6); p.dash(8.62f, 0, 3).slide(6, 4); p.arc(10, .3f, 3, 6); p.dash(11.5f, 0, 3); p.outer(12.4f, 6); p.zigzag(14.55f, 14.85f, 3, 6);
        // Items
        p.cubes(.62f); p.cubes(3.32f); p.cubes(5.3f); p.cubes(7.4f); p.cubes(9.35f); p.cubes(11.35f); p.cubes(13.45f); p.charge(8.25f, 5); p.chamber(14.72f, 0, 3.4f);
        // Hazards: they are not trying to hit anybody. They just never look down
        p.hammer(1.4f, 5, 0); p.hammer(4.4f, 5, 0); p.hammer(4.62f, 5, 1.25f); p.hammer(9.22f, 5.2f, 0); p.press(6.55f, -5.2f, 4, 3, 0); p.press(6.63f, 5.2f, 4, 3, 1.5f); p.die(5.45f, 7, 6.2f, 1); p.press(11.6f, 0, 4, 3.2f, 0).in(6);
        // In between, so that there is always something to go for
        p.kicks(.42f); p.kicks(5.15f); p.kicks(8.75f, true); p.kicks(14.88f);
        break;
    case 12:  // Cloud Save. Islands in the air: three leaps between them, decks that drift in between, and hardly a wall anywhere
        k = {K(0, 0, 0, 0, 15).wave(8, 0, 1, .15f), K(99, 0, 0, 0), K(142, 0, 4, 0).is(TF_GAP), K(168, 0, -1, 0, 15), K(280, 18, 2, 56), K(261, 144, 7, 52), K(153, 118, 11, 46), K(114, 222, 15, 46), K(45, 222, 17, 0).is(TF_GAP), K(19, 222, 12, 0, 15), K(-84, 222, 13, 50).is(TF_OPEN_L), K(-96, 118, 16, 46), K(50, 84, 19, 54), K(79, -112, 21, 52).is(TF_OPEN_L | TF_OPEN_R), K(-17, -126, 21, 0), K(-47, -130, 21, 0).is(TF_GAP), K(-74, -134, 15.5f, 0, 15),
             K(-186, -152, 13, 50).bowl(4), K(-165, -264, 10, 46), K(-277, -278, 7, 52).is(TF_OPEN_L), K(-298, -130, 3, 120), K(-282, 0, 0, 54), K(-155, 0, 0, 0, 14).wave(-12, 0, 1, 0, .82f)};
        // Paths: a rainbow across the first bend, and a gap in the clouds
        p.route(3.31f, 5.73f, 1, 1.4f); p.chamber(.22f, 0, 3.4f); p.cubes(.52f); p.dash(.72f, 0, 3);
        p.backdoor(9.36f, 11.43f, 1, 1.4f);
        p.road();
        // Jumps: a pad over the whole road before each leap, and a deck adrift in every one of them
        p.dash(1.55f, 0, 9); p.dash(7.62f, 0, 9); p.dash(14.4f, 0, 9); p.kicks(4.5f, true); p.kicks(17.4f, true); p.kicks(21.4f, true); p.ramp(18.5f, 0, 4.2f);
        // The ground is not quite steady either
        p.tilt(22.42f, 8); p.flap(12.55f, 6, 0); p.lifts(20.35f, 4.4f, 5.4f);
        // Pads
        p.zigzag(.35f, .8f, 3, 6); p.dash(3.4f, 0, 3); p.arc(5, .3f, 3, 6); p.outer(6.6f, 7); p.dash(9.45f, 0, 3); p.arc(11, .25f, 3, 5); p.dash(12.3f, 0, 3); p.dash(12.82f, 0, 3); p.dash(16.5f, 0, 3); p.outer(17.75f, 6); p.dash(19.55f, -4, 3); p.outer(20.7f, 7); p.zigzag(22.65f, 22.9f, 3, 6);
        // Items
        p.cubes(.62f); p.cubes(3.6f); p.cubes(6.45f); p.cubes(9.65f, 0, 6); p.cubes(11.6f); p.cubes(13.5f, 0, 6); p.cubes(16.7f); p.cubes(19.4f, 0, 5); p.charge(6.62f, 5); p.chamber(21.8f, 0, 3.4f);
        // Hazards: the wind, more or less
        p.wiper(5.55f, 8, 7.5f); p.ball(11.75f, 6, 6.5f, 0); p.wiper(18.35f, 8, -7.5f).in(6); p.sweeper(13.85f, 7, 3.8f, 0).in(5);
        // In between, so that there is always something to go for
        p.kicks(.45f); p.kicks(3.78f); p.kicks(7.3f, true); p.kicks(16.35f, true);
        break;
    case 13:  // Gear Grinder. Clockwork: the road runs round one cog after another, and every hand of the clock is out to get you
        k = {K(0, 0, 0, 0, 15).wave(-8, 0, 1, .2f), K(115, 0, 0, 0), K(267, 0, 1, 62).bowl(4), K(269, 134, 5, 62).bowl(4), K(152, 138, 9, 58), K(99, -132, 15, 54), K(-27, -88, 16, 50), K(-58, -204, 14, 46).bowl(4), K(73, -254, 11, 50), K(19, -348, 9, 42), K(-113, -292, 7, 60), K(-214, -344, 6, 44), K(-278, -232, 5, 46), K(-170, -178, 4, 42), K(-196, -92, 3, 36), K(-285, -88, 2, 38), K(-289, 0, 0, 42).bowl(4), K(-159, 0, 0, 0, 14).wave(13, 0, 1, 0, .82f)};
        // Paths: along the great hand, and a gap in the teeth
        p.route(11.97f, 15.12f, 1, 1.05f); p.dash(.2f, 0, 3); p.cubes(.4f); p.chamber(.54f, 0, 3.4f); p.dash(.78f, 0, 3);
        p.backdoor(7.5f, 9.43f, -1, 1.4f, 6);
        p.road();
        // Jumps
        p.kicks(2.4f, true); p.kicks(3.2f, true); p.kicks(6.75f, true); p.kicks(16.4f, true); p.ramp(5.5f, 0, 4.2f); p.ramp(9.62f, 0, 4.2f); p.lifts(17.32f, 4.6f, 5); p.lift(13.5f, 0, 4.6f, 0); p.ring(4.2f, 11); p.ring(4.75f, -11);
        // Moving floors
        p.belt(10.62f, 0, 5, 26, 800); p.belt(10.62f, -9, 3.6f, 26, -500).swap(1); p.belt(10.62f, 9, 3.6f, 26, -500).swap(1);
        // Pads
        p.zigzag(.35f, .8f, 3, 6); p.outer(1.7f, 8); p.arc(2.5f, .5f, 4, 7); p.outer(3.78f, 7); p.dash(4.55f, 0, 3); p.outer(5.75f, 7); p.arc(7, .28f, 3, 6); p.dash(8.5f, 0, 3).slide(6, 4); p.arc(10, .3f, 3, 6); p.arc(12, .3f, 3, 6); p.outer(13.7f, 6); p.dash(15.5f, 0, 3); p.zigzag(17.6f, 17.88f, 3, 6);
        // Items
        p.cubes(.62f); p.cubes(3.55f); p.cubes(5.3f); p.cubes(7.45f); p.cubes(9.7f); p.cubes(11.5f); p.cubes(13.3f); p.cubes(15.68f); p.charge(6.5f, -5); p.chamber(17.72f, 0, 3.4f);
        // Hazards: the hands, the pendulums and the escapement
        p.wiper(1.38f, 8.4f, 7); p.hammer(4.4f, 5, 0); p.hammer(4.62f, 5, 1.25f); p.rotor(7.62f, 7.8f, 7.5f); p.wiper(9.25f, 8, -7); p.hammer(11.38f, 5, 0); p.rotor(12.55f, 7.6f, -7.5f).in(6); p.press(14.5f, 0, 4, 3, 0);
        // In between, so that there is always something to go for
        p.kicks(.45f); p.kicks(8.05f, true); p.kicks(12.72f, true); p.kicks(17.12f);
        break;
    case 14:  // Wireframe Woods. A level that nobody has finished: bare edges, trees without leaves, a road that rides up the wall, and hills like a drawing
        k = {K(0, 0, 0, 0, 14).wave(8, 0, 1, .2f), K(98, 0, 1, 0), K(208, -28, 4, 50), K(217, -134, 9, 46), K(312, -192, 12, 46), K(254, -294, 14, 48), K(114, -232, 15, 60).is(TF_OPEN_L | TF_OPEN_R), K(9, -292, 16, 54).is(TF_OPEN_L), K(-84, -192, 18, 50), K(-189, -264, 18, 50), K(-295, -168, 16, 56).roll(56).is(TF_MAG), K(-245, -52, 14, 0).roll(0).wave(0, 4, 1, .1f, .9f), K(-172, 114, 9, 50), K(-56, 160, 8, 46), K(-101, 264, 6, 48), K(-245, 232, 4, 56).bowl(4), K(-301, 100, 2, 90), K(-290, 0, 0, 50).bowl(4), K(-159, 0, 0, 0, 14).wave(-14, 0, 1, 0, .82f)};
        // Paths: a treetop walk, and a way through the undergrowth
        p.route(12.25f, 14.62f, 1, 1.4f); p.dash(.2f, 0, 3); p.cubes(.42f); p.ramp(.6f, 0, 3.4f); p.dash(.78f, 0, 3);
        p.backdoor(3.46f, 5.38f, -1, 1.4f);
        p.road();
        // Jumps: logs that rock, stumps that rise, and the rims
        p.tilt(18.4f, 7.5f); p.lifts(16.4f, 4.4f, 5); p.kicks(2.45f, true); p.kicks(5.15f, true); p.kicks(15, true); p.kicks(17.3f, true); p.ramp(3.55f, 0, 4.2f); p.ramp(8.5f, 0, 4.2f); p.flap(11.95f, 6, 0).in(7);
        // Pads
        p.zigzag(.35f, .8f, 3, 6); p.outer(1.75f, 7); p.arc(2.7f, .4f, 3, 6); p.dash(5.45f, 0, 3); p.dash(6.4f, 4, 3); p.dash(7.5f, 0, 3).slide(5, 5); p.outer(8.72f, 6); p.arc(10, .28f, 4, -5); p.dash(11.5f, 0, 3); p.outer(12.75f, 6); p.arc(14, .3f, 3, 6); p.dash(15.5f, 0, 3); p.outer(16.8f, 7); p.zigzag(18.65f, 18.9f, 3, 6);
        // Items
        p.cubes(.62f); p.cubes(3.35f); p.cubes(5.65f); p.cubes(8.3f); p.cubes(11.3f); p.cubes(13.5f); p.cubes(15.65f); p.cubes(17.5f); p.charge(12.45f, 5); p.chamber(18.75f, 0, 3.4f);
        // Hazards: things that swing from the trees, bugs, and ground that is not there yet
        p.hammer(1.45f, 5.2f, 0); p.hammer(14.32f, 5.2f, 0); p.worm(5.62f, 4.5f, 7.5f, 0).in(6); p.ball(9.5f, 6, 6.5f, 1); p.corrupt(3.3f, 5, 5, 7, 4.4f, 0); p.corrupt(8.62f, -5, 5, 7, 4.4f, 1).in(6); p.corrupt(15.6f, 4, 5, 7, 4.4f, 2); p.die(12.42f, 6.5f, 6, 0); p.popup(16.72f, 4, 0).in(5);
        // In between, so that there is always something to go for
        p.kicks(.45f); p.kicks(3.82f); p.kicks(13.6f, true); p.kicks(16.1f);
        break;
    case 15:  // Unbeatable. The last level, which nobody is supposed to finish: walls, a loop, a road on its back, a leap, and all that the others had
        k = {K(0, 0, 0, 0, 14).wave(-8, 0, 1, .2f), K(116, 0, 0, 0), K(237, -8, 2, 56).roll(-52).is(TF_MAG), K(286, -130, 6, 62).roll(-58).is(TF_MAG), K(205, -232, 9, 50).roll(-12), K(106, -234, 10, 0, 12).loop(29, 30), K(-39, -262, 11, 0), K(-166, -256, 13, 50).bowl(4), K(-158, -140, 18, 46).roll(20).is(TF_MAG), K(-8, -135, 22, 0).roll(180).is(TF_MAG), K(37, -134, 22, 0).roll(180).is(TF_MAG), K(147, -132, 17, 40).roll(372), K(137, 112, 19, 54), K(48, 114, 18, 0).is(TF_GAP), K(19, 115, 13.5f, 0, 15),
             K(-95, 118, 12, 50), K(-124, 244, 8, 52).bowl(2.5f), K(-280, 236, 4, 54).bowl(2.5f), K(-318, 110, 1, 110), K(-295, 0, 0, 52).bowl(4), K(-154, 0, 0, 0, 14).wave(0, 3, 1, 0, .75f)};
        // Paths: a bridge over the last great bend, and a way that is not on the map
        p.route(15.24f, 17.63f, 1, 1.05f, 7); p.dash(.14f, 0, 3); p.cubes(.34f); p.chamber(.48f, 0, 3.4f); p.dash(.72f, 0, 3);
        p.backdoor(18.25f, 19.61f, 1, 1.05f, 6);
        p.road();
        // Jumps: the leap, with a deck adrift in it, and whatever moves
        p.dash(12.62f, 0, 9); p.flap(6.42f, 5.5f, 0); p.lifts(20.3f, 4.6f, 5); p.lift(11.42f, 0, 4.6f, 0); p.kicks(7.1f, true); p.kicks(16.5f, true); p.kicks(17.3f, true); p.kicks(19.3f, true); p.ramp(18.45f, 0, 4.2f);
        // Pads
        p.dash(.55f, 0, 3); p.dash(1.6f, 0, 3); p.arc(2.5f, .5f, 4, 5); p.outer(3.7f, 6); p.dash(4.72f, 0, 3); p.dash(5.8f, 0, 3); p.outer(6.75f, 7); p.outer(7.72f, 6); p.dash(9.5f, -4, 3); p.dash(10.6f, 0, 3); p.outer(11.8f, 7); p.dash(14.4f, 0, 3); p.outer(15.6f, 7); p.dash(16.5f, 0, 3); p.outer(18.62f, 7); p.zigzag(20.55f, 20.85f, 3, 6);
        // Items
        p.cubes(.42f); p.cubes(3.4f); p.cubes(6.15f); p.cubes(7.5f); p.cubes(9.2f, 0, 5); p.cubes(11.25f); p.cubes(14.55f); p.cubes(17.5f); p.cubes(19.5f); p.charge(15.4f, 5); p.chamber(20.68f, 0, 3.4f); p.ring(9.45f, 10); p.ring(10.4f, -10);
        // Hazards: one of everything
        p.die(.72f, 7, 6, 0); p.hammer(11.65f, 5, 0); p.ball(14.7f, 6, 6, 0); p.wiper(16.35f, 7.6f, 6.5f); p.rotor(18.2f, 7.8f, 7); p.firewall(7.02f, 6, 4.6f, 0).in(6); p.sweeper(18.75f, 8, 3.6f, 0);
        // In between, so that there is always something to go for
        p.kicks(.3f); p.kicks(5.95f); p.kicks(14.3f, true); p.kicks(20.12f);
        break;
    }
    return p;
}

struct Raw { V3 p, u, r; float half, l, r2, bowl, knot; uint8_t flags; };
}  // namespace

float Track::height(const Sample& k, float lat) {
    const float t = clampf((fabsf(lat) / k.half - .35f) / .65f, 0, 1.4f);
    return (k.bowl + fmaxf(0, lat < 0 ? -k.rim : k.rim)) * t * t;
}
V3 Track::normal(const Sample& k, float lat) const {
    const float d = 30, a = height(k, lat - d), b = height(k, lat + d);
    return norm(k.u * (2 * d) - k.r * (b - a));
}

void Track::build(int which, bool flip) {
    id = which;
    mirror = flip;
    Plan pl = plan(id);
    const int N = int(pl.k.size());
    const float side = flip ? -1.f : 1.f;
    const float D = float(M_PI) / 180;
    // First the way round as seen from above: straights, and arcs that touch them. A loop comes out beside where it goes in
    struct End { V3 in, out, f0, f1; float cut, turn; };
    std::vector<End> e(N);
    for (int i = 0; i < N; i++) e[i].in = e[i].out = V3(pl.k[i].x, pl.k[i].y * side, 0) * M;
    for (int i = 0; i < N; i++)
        if (pl.k[i].ring > 0) e[i].out = e[i].in + cross(V3(0, 0, 1), norm(e[i].in - e[(i + N - 1) % N].out)) * (pl.k[i].side * side * M);
    for (int i = 0; i < N; i++) {
        e[i].f0 = norm(e[i].in - e[(i + N - 1) % N].out);
        e[i].f1 = norm(e[(i + 1) % N].in - e[i].out);
        e[i].turn = pl.k[i].ring > 0 ? 0 : atan2f(cross(e[i].f0, e[i].f1).z, dot(e[i].f0, e[i].f1));
        e[i].cut = pl.k[i].bend * M * tanf(fabsf(e[i].turn) / 2);  // where its arc begins and ends
    }
    // Tight corners open up as far as there is straight left on both sides of them: nobody should have to brake
    for (int pass = 0; pass < 8; pass++)
        for (int i = 0; i < N; i++) {
            Knot& k = pl.k[i];
            const int a = (i + N - 1) % N, b = (i + 1) % N;
            if (k.bend <= 0 || k.bend >= EASY || k.flags & TF_MAG || pl.k[a].flags & (TF_MAG | TF_GAP) || fabsf(e[i].turn) < .1f) continue;
            const float room = fminf(len(e[i].in - e[a].out) - e[a].cut, len(e[b].in - e[i].out) - e[b].cut) - 1200;
            const float next = fminf(k.bend + 1, EASY), cut = next * M * tanf(fabsf(e[i].turn) / 2);
            if (cut <= room) { k.bend = next; e[i].cut = cut; }
        }
    struct Dot { V3 p; float knot; };
    std::vector<Dot> way;
    for (int i = 0; i < N; i++) {  // from the middle of one corner to the middle of the next
        const int j = (i + 1) % N;
        const float r0 = pl.k[i].bend * M, r1 = pl.k[j].bend * M, a0 = fabsf(e[i].turn) / 2 * r0, a1 = fabsf(e[j].turn) / 2 * r1;
        const float straight = fmaxf(0, len(e[j].in - e[i].out) - e[i].cut - e[j].cut), all = a0 + straight + a1;
        const int steps = int(all / 40) + 2;
        auto arc = [&](const End& c, V3 at, V3 f, float r, float s, float way) {  // s along an arc that begins at a place in a direction. way: 1 forwards
            const float sign = c.turn < 0 ? -1.f : 1.f, a = s / r;
            return at + f * (way * r * sinf(a)) + cross(V3(0, 0, 1), f) * (sign * r * (1 - cosf(a)));
        };
        for (int q = 0; q < steps; q++) {
            const float s = all * q / steps;
            V3 p;
            if (s < a0) p = arc(e[i], e[i].out + e[i].f1 * e[i].cut, e[i].f1, r0, a0 - s, -1);
            else if (s <= a0 + straight) {
                p = e[i].out + e[i].f1 * (e[i].cut + s - a0);
                if (const Knot& w = pl.k[i]; w.sway != 0) {
                    const float x = clampf(((s - a0) / straight - w.start) / (w.stop - w.start), 0, 1);
                    p += cross(e[i].f1, V3(0, 0, 1)) * (w.sway * .8f * side * M * sinf(2 * float(M_PI) * w.waves * x) * smooth(clampf(fminf(x, 1 - x) * 4 * w.waves, 0, 1)));
                }
            }
            else p = arc(e[j], e[j].in - e[j].f0 * e[j].cut, e[j].f0, r1, s - a0 - straight, 1);
            way.push_back({p, i + float(q) / steps});
        }
    }
    // Then smoother: a bend begins little by little
    const int W = int(way.size());
    for (int pass = 0; pass < 3; pass++) {
        std::vector<Dot> from = way;
        for (int i = 0; i < W; i++) {
            V3 sum;
            bool whole = true;
            for (int j = -7; j <= 7; j++) { const V3 p = from[(i + j + W) % W].p; whole &= len(p - from[i].p) < 700; sum += p; }
            if (whole) way[i].p = sum * (1 / 15.f);
        }
    }
    // How high it is: a smooth line through the corners' heights. A jump is a straight line from lip to landing, off a lip that points up a little
    std::vector<int> begin(N + 1, W);
    for (int i = W - 1; i >= 0; i--) begin[int(way[i].knot)] = i;
    std::vector<float> run(1, 0.f), slope(N), arrive(N);
    for (int i = 0; i < W; i++) { const float d = len(way[(i + 1) % W].p - way[i].p); run.push_back(run[i] + (d > 700 ? 0 : d)); }
    auto between = [&](int i) { return run[begin[i + 1]] - run[begin[i]]; };
    for (int i = 0; i < N; i++) {
        const int a = (i + N - 1) % N, b = (i + 1) % N;
        const float l0 = between(a), l1 = between(i), s0 = (pl.k[i].z - pl.k[a].z) * M / l0, s1 = (pl.k[b].z - pl.k[i].z) * M / l1;
        slope[i] = s0 * s1 <= 0 ? 0 : 2 * s0 * s1 / (s0 + s1);  // never beyond either of them
        arrive[i] = slope[i];
    }
    for (int i = 0; i < N; i++)
        if (pl.k[i].flags & TF_GAP) { slope[i] = arrive[i] = .2f; slope[(i + 1) % N] = arrive[(i + 1) % N] = -.16f; }
    float turned = 0;  // whole turns that the road has made about itself
    std::vector<float> tilt(N);
    for (int i = 0; i < N; i++) {
        if (pl.k[i].tilt < 900) { tilt[i] = pl.k[i].tilt; turned = 360 * floorf(tilt[i] / 360 + .5f); continue; }
        const float bank = pl.k[i].bowlH > 0 || pl.k[i].bend <= 0 ? 0 : fminf(13, fabsf(e[i].turn) / D * .2f) * (e[i].turn * side < 0 ? -1.f : 1.f);
        tilt[i] = turned + bank;
    }
    auto frame = [](V3 f, float roll) {
        const V3 r = norm(cross(V3(0, 0, 1), f)), u = cross(f, r);
        const float c = cosf(roll), s = sinf(roll);
        return std::make_pair(u * c + r * s, r * c - u * s);
    };
    std::vector<Raw> raw;
    for (int w = 0; w < W; w++) {
        const int i = int(way[w].knot), n = (i + 1) % N;
        const Knot &a = pl.k[i], &b = pl.k[n];
        const float l = between(i), t = (run[w] - run[begin[i]]) / l, t2 = t * t, t3 = t2 * t, q = smooth(t);
        auto put = [&](V3 p, V3 u, V3 r, float at) {
            Raw o;
            o.p = p; o.u = u; o.r = r;
            o.half = lerpf(a.w, b.w, q) * M;
            o.l = lerpf(a.l, b.l, q) * M;
            o.r2 = lerpf(a.r, b.r, q) * M;
            if (flip) std::swap(o.l, o.r2);
            o.bowl = lerpf(a.bowlH, b.bowlH, q) * M;
            o.flags = a.flags;
            o.knot = at;
            raw.push_back(o);
        };
        if (w == begin[i] && a.ring > 0) {
            const V3 f = e[i].f0, z(0, 0, 1), off = e[i].out - e[i].in, from = e[i].in + z * (a.z * M);
            const float R = a.ring * M;
            const V3 r = cross(z, f);
            for (int j = 0; j < 90; j++) {
                const float t = j / 90.f, q = t * 2 * float(M_PI);
                // Rounder at the top than at the bottom would be kinder still, but a circle is easy to read from afar
                put(from + f * (R * sinf(q)) + z * (R * (1 - cosf(q))) + off * smooth(t), z * cosf(q) - f * sinf(q), r, float(i));
            }
        }
        V3 p = way[w].p, f = way[(w + 1) % W].p - way[(w + W - 1) % W].p;
        if (len(f) > 900) f = e[i].f1;
        p.z = a.z * M * (2 * t3 - 3 * t2 + 1) + slope[i] * l * (t3 - 2 * t2 + t) + b.z * M * (3 * t2 - 2 * t3) + arrive[n] * l * (t3 - t2);
        const float up = (a.z * M * (6 * t2 - 6 * t) + b.z * M * (6 * t - 6 * t2)) / l + slope[i] * (3 * t2 - 4 * t + 1) + arrive[n] * (3 * t2 - 2 * t);
        const float x = clampf((t - a.start) / (a.stop - a.start), 0, 1) * a.waves * float(M_PI);
        p.z += a.hill * M * sinf(x) * sinf(x);
        const float climb = up + a.hill * M * sinf(2 * x) * a.waves * float(M_PI) / ((a.stop - a.start) * l);
        const float r1 = n ? tilt[n] : tilt[n] + turned;
        const auto [u, r] = frame(norm(norm(flat(f)) + V3(0, 0, climb)), lerpf(tilt[i], r1, q) * D * side);
        put(p, u, r, way[w].knot);
    }
    // Then evenly spaced samples along it
    const int R = int(raw.size());
    std::vector<float> knotAt(R + 1);
    run.assign(R + 1, 0.f);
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
        k.bowl = lerpf(a.bowl, b.bowl, t);
        k.rim = 0;
        k.flags = a.flags;
        if (flip) k.flags = uint8_t((k.flags & ~(TF_OPEN_L | TF_OPEN_R)) | (k.flags & TF_OPEN_L ? TF_OPEN_R : 0) | (k.flags & TF_OPEN_R ? TF_OPEN_L : 0));
        k.s = s;
    }
    for (int i = 0; i < count; i++) {
        Sample& k = sample[i];
        k.f = norm(sample[wrap(i + 1)].pos - sample[wrap(i - 1)].pos);
        k.u = norm(k.u - k.f * dot(k.u, k.f));
        k.r = cross(k.u, k.f);
        if (k.outL < 60) k.outL = 0;
        if (k.outR < 60) k.outR = 0;
    }
    // The slow ground inside a bend must stop well short of the middle of the bend
    std::vector<float> tight(count);
    for (int i = 0; i < count; i++) {
        const Sample &a = sample[wrap(i - 5)], &k = sample[i], &b = sample[wrap(i + 5)];
        tight[i] = dot(cross(norm(k.pos - a.pos), norm(b.pos - k.pos)), k.u) / (len(b.pos - a.pos) * .5f);
    }
    const std::vector<float> bends = tight;
    std::vector<float> spare[2] = {std::vector<float>(count), std::vector<float>(count)};
    for (int i = 0; i < count; i++) {
        float l = 0, r = 0;
        for (int j = -7; j <= 7; j++) { l = fmaxf(l, -tight[wrap(i + j)]); r = fmaxf(r, tight[wrap(i + j)]); }
        spare[0][i] = fmaxf(0, .74f / fmaxf(l, 1e-6f) - sample[i].half);
        spare[1][i] = fmaxf(0, .74f / fmaxf(r, 1e-6f) - sample[i].half);
    }
    for (int i = 0; i < count; i++) {
        float l = 0, r = 0;
        for (int j = -5; j <= 5; j++) { l += fminf(spare[0][wrap(i + j)], sample[wrap(i + j)].outL) / 11; r += fminf(spare[1][wrap(i + j)], sample[wrap(i + j)].outR) / 11; }
        tight[i] = l;
        sample[i].line = r;  // for a moment: the smoothing reads its neighbours
    }
    for (int i = 0; i < count; i++) { sample[i].outL = tight[i] < 60 ? 0 : tight[i]; sample[i].outR = sample[i].line < 60 ? 0 : sample[i].line; }
    lo = hi = sample[0].pos;
    for (const Sample& k : sample) {
        lo = {fminf(lo.x, k.pos.x), fminf(lo.y, k.pos.y), fminf(lo.z, k.pos.z)};
        hi = {fmaxf(hi.x, k.pos.x), fmaxf(hi.y, k.pos.y), fmaxf(hi.z, k.pos.z)};
    }

    auto place = [&](float at) {
        at -= N * floorf(at / N);
        const int j = int(std::lower_bound(knotAt.begin(), knotAt.end(), at) - knotAt.begin());
        return wrapS(run[std::min(j, R)]);
    };
    features.clear(); hazards.clear(); cubes.clear(); cuts.clear();
    for (const Way& c : pl.c)  // no slow ground in front of a way in or out
        for (float s : {place(c.from), place(c.to)})
            for (Sample& k : sample) {
                float d = k.s - s;
                d -= length * floorf(d / length + .5f);
                float& wide = c.side * int(side) < 0 ? k.outL : k.outR;
                wide *= smooth(clampf((fabsf(d) - 1300 - c.half * 200) / 900, 0, 1));
                k.bowl *= smooth(clampf((fabsf(d) - 1500) / 2600, 0, 1));  // nor a rim to climb over
                if (fmaxf(d * (s == place(c.from) ? 1.f : -1.f), 0) < 5200 && d * (s == place(c.from) ? 1.f : -1.f) > 0) wide = 0;  // they need the room themselves until they are well away
            }
    // The outside of a bend curls up into a bank, unless something else needs the ground there
    {
        std::vector<float> flat(count, 1.f);
        auto level = [&](float from, float to, int side) {  // side: only a bank on that one is in the way. 0: any
            for (Sample& k : sample) {
                const float d = wrapS(k.s - from + length / 2) - length / 2, e = d < 0 ? -d : fmaxf(0, d - (to - from));
                if (float& f = flat[&k - sample.data()]; !side || bends[&k - sample.data()] * side < 0) f = fminf(f, smooth(clampf((e - 200) / 1300, 0, 1)));
            }
        };
        for (int way : {1, -1})  // the grip begins and ends where the road is nearly level, never halfway up a wall
            for (int j = 0, i = 0; j < 2 * count; j++, i = wrap(i + way)) if (sample[i].flags & TF_MAG && sample[wrap(i + way)].u.z < .95f && !(sample[wrap(i + way)].flags & TF_GAP)) sample[wrap(i + way)].flags |= TF_MAG;
        for (const Sample& k : sample) {
            if (k.flags & (TF_MAG | TF_GAP | TF_TUNNEL) || k.u.z < .8f) level(k.s - 300, k.s + 300, 0);
            if (k.flags & TF_OPEN_L || k.outL > 1) level(k.s, k.s, -1);
            if (k.flags & TF_OPEN_R || k.outR > 1) level(k.s, k.s, 1);
        }
        for (const Way& c : pl.c) {
            const int s = c.side * int(side);
            const float from = place(c.from), to = place(c.to);
            level(from - 800, from + (c.route ? 5600 : 3600), s); level(to - (c.route ? 5600 : 3600), to + 800, s);
        }
        for (const Put& f : pl.f)
            if (f.way < 0 && (f.kind == FT_RAMP || f.kind == FT_CHAMBER || f.kind == FT_CHARGE || f.kind == FT_SLUDGE || f.kind == FT_BELT || f.kind == FT_KICK)) level(place(f.at), place(f.at) + f.len * M, 0);
        for (const Risk& z : pl.z)
            if (z.way < 0 && z.kind != HZ_CORRUPT && z.kind != HZ_RING && z.kind != HZ_TROJAN) { const float r = z.kind == HZ_ROTOR ? z.w * M : platform(z.kind) ? z.len * M : 300; level(place(z.at) - r, place(z.at) + r, 0); }
        const float step = length / count;
        for (int i = 0; i < count; i++) {
            float turned = 0;  // how far the road turns within the 28 samples around this one
            for (int j = -14; j <= 14; j++) turned += bends[wrap(i + j)] * step;
            sample[i].line = turned;
        }
        for (int i = 0; i < count; i++) {
            const float h = 540 * smooth(clampf((fabsf(sample[i].line) - .3f) / .45f, 0, 1)) * flat[i] * (1 - smooth(sample[i].bowl / 200));
            sample[i].rim = h < 12 ? 0 : sample[i].line > 0 ? -h : h;
        }
        // Steps between neighbours are what a car would feel, so they are smoothed away
        for (int pass = 0; pass < 4; pass++) {
            for (int i = 0; i < count; i++) { float sum = 0; for (int j = -3; j <= 3; j++) sum += sample[wrap(i + j)].rim / 7; sample[i].line = sum; }
            for (Sample& k : sample) k.rim = fabsf(k.line) < 2 ? 0 : k.line;
        }
    }
    for (const Way& c : pl.c) {
        Cut o;
        o.from = place(c.from); o.to = place(c.to); o.side = int8_t(c.side * int(side)); o.laps = uint8_t(c.laps);
        o.route = c.route;
        o.half = c.half * M;
        const Sample a = at(o.from), b = at(o.to);
        const float out = o.side;
        std::vector<V3> p;
        std::vector<int> near;
        std::vector<float> roll;
        {
            const float slant = o.route ? .36f : .42f, merge = o.route ? .32f : .36f;  // radians between the two ways: it eases out of the road and back into it
            const float inside = o.half + (o.route ? 190 : Cut::WIDE + 60);
            const V3 p0 = surface(a, out * (a.half - inside)), p1 = surface(b, out * (b.half - inside));
            const float far = len(p1 - p0) * c.far;
            const V3 m0 = (a.f * cosf(slant) + a.r * (out * sinf(slant))) * far, m1 = (b.f * cosf(merge) - b.r * (out * sinf(merge))) * far;
            for (int i = 0; i <= 400; i++) {
                const float t = i / 400.f, t2 = t * t, t3 = t2 * t;
                p.push_back(p0 * (2 * t3 - 3 * t2 + 1) + m0 * (t3 - 2 * t2 + t) + p1 * (3 * t2 - 2 * t3) + m1 * (t3 - t2));
                p.back().z += c.up * M * smooth(clampf(fminf(t, 1 - t) * 3.2f, 0, 1));
            }
            for (int i = 0; i <= 400; i++) {  // it leans into its own bends, but never at its ends
                const V3 u = flat(p[std::min(i + 12, 400)] - p[i]), v = flat(p[i] - p[std::max(i - 12, 0)]);
                const float bend = i < 12 || i > 388 ? 0 : cross(norm(v), norm(u)).z / (len(u + v) * .5f);
                roll.push_back(clampf(bend * 900, -.2f, .2f) * smooth(clampf((fminf(i, 400 - i) - 60) / 120.f, 0, 1)));
            }
            near.resize(p.size());
            for (int e = 0; e < 2; e++)  // the road beside it, followed from both ends
                for (int i = 0, last = wrap(int((e ? o.to : o.from) / length * n())); i <= 200; i++) near[e ? 400 - i : i] = last = locate(p[e ? 400 - i : i], last).i;
        }
        open(o, p, near, roll);
        o.quick = clampf((o.out - o.in) * o.step() / wrapS(o.to - o.from) / (o.route ? .6f : .55f), o.route ? 1.f : 1.2f, 1.4f);
        cuts.push_back(std::move(o));
    }
    auto spot = [&](int way, float at) {  // on a route: from where it has left the road to where it meets it again
        return way < 0 ? place(at) : lerpf(float(cuts[way].in), float(cuts[way].out), at) * cuts[way].step();
    };
    int rows = 0;
    for (const Put& f : pl.f) {
        Feature o{f.kind, spot(f.way, f.at), f.lat * side * M, f.w * M, f.len * M, f.kind == FT_BELT ? f.h : f.h * M};
        o.way = int8_t(f.way); o.laps = uint8_t(f.laps); o.swing = f.swing * M; o.period = f.period; o.other = f.other * side * M;
        const Sample k = on(o.way, o.s);
        if (f.outer) {
            int j = f.bend >= 0 ? f.bend % N : int(ceilf(f.at)) % N;
            while (f.bend < 0 && fabsf(e[j].turn) < .3f) j = (j + 1) % N;
            o.lat = (e[j].turn > 0 ? -1.f : 1.f) * f.lat * M;
        }
        if (f.kind == FT_KICK) o.lat = f.lat * side * (k.half - 260);
        if (f.kind != FT_CUBES) features.push_back(o);
        if (f.box) {
            const Sample q = on(o.way, o.s + 760);
            const float lat = o.lat * (1 - 110 / fabsf(o.lat));
            cubes.push_back({q.s, lat, surface(q, lat) + q.u * 215, q.u});
        }
        if (f.kind != FT_CUBES) continue;
        const int row = f.way >= 0 ? 2 : rows++ % 3 ? 2 : 3;
        for (int i = 0; i < row; i++) {
            const float wide = f.way >= 0 ? 260 : o.w, lat = o.lat + wide * (2.f * i / (row - 1) - 1) * (row == 2 && f.way < 0 ? .6f : 1.f);
            Cube c{k.s, lat, surface(k, lat) + normal(k, lat) * 85, normal(k, lat)};
            c.way = o.way;
            cubes.push_back(c);
        }
    }
    // Up on the banks: pads round the bend, and one at the end that throws a car off, for a trick
    for (int i = 0, n = 0; i < count; i++) {
        if (fabsf(sample[i].rim) < 260 || fabsf(sample[wrap(i - 1)].rim) >= 260) continue;
        int m = 1;
        while (m < count && fabsf(sample[wrap(i + m)].rim) >= 260 && sample[wrap(i + m)].rim * sample[i].rim > 0) m++;
        if (m < 12) continue;
        const float out = sample[i].rim < 0 ? -1.f : 1.f;
        auto high = [&](FeatureKind kind, int at, float w, float len, float in) {
            const Sample& k = sample[wrap(at)];
            const float lat = out * (k.half - in);
            for (const Feature& f : features) if (f.way < 0 && fabsf(wrapS(f.s - k.s + length / 2) - length / 2) < 700 && fabsf(f.lat - lat) < f.w + w + 60) return;
            Feature o{kind, k.s, lat, w, len, 0};
            features.push_back(o);
        };
        if (m >= 24) high(FT_DASH, i + m / 2, 200, 360, 400);  // the bank itself is the point, so only a long one has a pad
        if (n++ % 3 != 2) high(FT_KICK, i + m - 3, 170, 500, 260);
    }
    // Nothing stands in front of a way in or out
    features.erase(std::remove_if(features.begin(), features.end(), [&](const Feature& f) {
        if (f.way >= 0 || (f.kind != FT_KICK && f.kind != FT_RAMP && f.kind != FT_CHARGE && f.kind != FT_CHAMBER)) return false;
        for (const Cut& c : cuts) for (const auto& m : c.mouth) {
            const float from = wrapS(f.s - wrap(m.first) * length / count + 1500), all = m.cols() * length / count + 2100;
            if (from < all || from > length - f.len) if (f.lat * c.side + f.w > at(f.s).half - 520) return true;
        }
        return false;
    }), features.end());
    // Boost pads are a treat: one in a bend at most, and well apart elsewhere. Those over the whole road carry cars over a jump
    {
        std::stable_sort(features.begin(), features.end(), [](const Feature& a, const Feature& b) { return a.way != b.way ? a.way < b.way : a.s < b.s; });
        std::vector<Feature> kept;
        float last = -1e9f, first = 1e9f;
        int way = -2;
        for (const Feature& f : features) {
            if (f.kind == FT_DASH && f.w < 6 * M) {
                if (f.way != way) { way = f.way; last = -1e9f; first = 1e9f; }
                bool bend = false;
                for (float x = -600; x <= 600; x += 300) { const Sample k = on(f.way, f.s + x); bend |= fabsf(k.bend) > 1 / 9000.f || fabsf(k.rim) > 100; }
                const float apart = bend ? 6500 : 3800;
                if (f.s - last < apart || (f.way < 0 && first + length - f.s < apart)) continue;
                last = f.s; first = fminf(first, f.s);
            }
            kept.push_back(f);
        }
        features = std::move(kept);
    }
    // And nowhere is there nothing to do for long: the widest stretches with nothing on them get something, in turn
    {
        std::vector<float> has;
        for (const Feature& f : features) if (f.way < 0 && f.kind != FT_SLUDGE) has.push_back(f.s + f.len * .5f);
        for (const Cube& c : cubes) if (c.way < 0) has.push_back(c.s);
        for (const Risk& z : pl.z) if (z.way < 0 && z.kind != HZ_RING) has.push_back(place(z.at));
        for (const Sample& k : sample) if (k.flags & (TF_GAP | TF_MAG)) has.push_back(k.s);
        std::sort(has.begin(), has.end());
        for (size_t i = 0, turn = id; i < has.size(); i++) {
            const float next = i + 1 < has.size() ? has[i + 1] : has[0] + length, room = next - has[i];
            const int many = int(room / 5200);  // so many fit in between
            for (int j = 1; j <= many; j++) {
                const Sample k = at(wrapS(has[i] + room * j / (many + 1)));
                bool clear = k.u.z > .8f;
                for (int e = -9; e <= 14; e++) clear &= !(sample[wrap(int(k.s / length * count) + e)].flags & (TF_DOOR_L | TF_DOOR_R | TF_GAP | TF_MAG));
                if (!clear) continue;
                bool winds = false;
                for (int e = -8; e <= 22; e++) winds |= fabsf(bends[wrap(int(k.s / length * count) + e)]) > 1 / 9000.f;
                const bool curls = k.bowl > 100 || fabsf(k.rim) > 60 || k.outL > 1 || k.outR > 1;
                const auto put = [&](FeatureKind kind, float lat, float w, float len, float h) { features.push_back({kind, k.s, lat * side, w, len, h}); };
                if (curls || turn % 3 == 0) for (float x : {-1.f, 1.f}) { if (curls || turn % 2 == (x > 0) || k.flags == 0) put(FT_KICK, x * (k.half - 260), 170, 500, 0); }
                else if (winds) put(FT_DASH, 0, 300, 360, 0);
                else if (turn % 3 == 1) put(FT_RAMP, turn & 1 ? 300.f : -300.f, 380, 900, 200);
                else put(FT_CHARGE, turn & 1 ? -500.f : 500.f, 260, 1000, 0);
                turn++;
            }
        }
    }
    for (const Risk& z : pl.z) {
        Hazard o{z.kind, spot(z.way, z.at), z.lat * side * M, z.w * M, z.len * M, z.h * M, z.period, z.phase};
        o.way = int8_t(z.way); o.laps = uint8_t(z.laps);
        hazards.push_back(o);
    }

    // The line: a band pulled tight between the edges, so that it cuts every corner
    std::vector<float> lat(count, 0.f), room(count);
    for (int i = 0; i < count; i++) room[i] = sample[i].half * (sample[i].flags & (TF_OPEN_L | TF_OPEN_R) ? .55f : .68f);
    for (int pass = 0; pass < 260; pass++)
        for (int i = 0; i < count; i++) {
            const Sample &a = sample[wrap(i - 3)], &b = sample[wrap(i + 3)], &k = sample[i];
            const V3 mid = (a.pos + a.r * lat[wrap(i - 3)] + b.pos + b.r * lat[wrap(i + 3)]) * .5f;
            float to = dot(mid - k.pos, k.r);
            if (k.flags & TF_GAP) to *= .9f;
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
    traffic();
}

void Track::open(Cut& c, const std::vector<V3>& p, const std::vector<int>& near, const std::vector<float>& roll) {
    const Sample a = at(c.from), b = at(c.to);
    const float out = c.side;
    const int P = int(p.size()) - 1;
    for (int i = 0; i < P; i++) c.length += len(p[i + 1] - p[i]);
    const int N = int(c.length / 120) + 1;
    c.sample.resize(N);
    std::vector<int> mark(N);  // the road's sample beside each of its own
    float run = 0;
    for (int i = 0, j = 0; i < N; i++) {
        const float s = c.length * i / (N - 1);
        while (j < P - 1 && run + len(p[j + 1] - p[j]) < s) { run += len(p[j + 1] - p[j]); j++; }
        Sample& k = c.sample[i];
        k = Sample{};
        k.pos = lerp(p[j], p[j + 1], clampf((s - run) / len(p[j + 1] - p[j]), 0, 1));
        k.half = c.half;
        mark[i] = near[j];
        const V3 f = norm(p[j + 1] - p[j]), r0 = norm(cross(V3(0, 0, 1), f));
        k.u = cross(f, r0) * cosf(roll[j]) + r0 * sinf(roll[j]);
        // Where it still runs over the road it lies just beneath it
        const Place q = locate(k.pos, mark[i]);
        const Sample main = at(q.s);
        const float beyond = q.lat * out - main.half, end = fminf(s, c.length - s);
        const float on = (1 - smooth(clampf(beyond / (c.route ? 1700 : 700), 0, 1))) * (1 - smooth(clampf((end - 4200) / 1400, 0, 1)));
        k.pos += main.u * ((q.up + 4) * -on);
        k.u = norm(lerp(k.u, main.u, on));
    }
    for (int pass = 0; pass < 5; pass++) {  // it turns onto its own slope little by little
        std::vector<V3> was(N);
        for (int i = 0; i < N; i++) was[i] = c.sample[i].u;
        for (int i = 0; i < N; i++) { V3 sum; for (int j = -3; j <= 3; j++) sum += was[std::clamp(i + j, 0, N - 1)]; c.sample[i].u = norm(sum); }
    }
    auto edge = [&](int i, float e, bool start, float& s) {  // how far beyond the road's edge one rim of it is
        const Sample& k = c.sample[i];
        const Place q = locate(k.pos + k.r * (e * k.half), mark[i]);
        const Sample main = at(q.s);
        s = q.s;
        return q.lat * out - main.half - (out < 0 ? main.outL : main.outR);
    };
    for (int i = 0; i < N; i++) {
        Sample& k = c.sample[i];
        k.f = norm(c.sample[std::min(i + 1, N - 1)].pos - c.sample[std::max(i - 1, 0)].pos);
        k.u = norm(k.u - k.f * dot(k.u, k.f));
        k.r = cross(k.u, k.f);
    }
    for (int i = 3; i + 3 < N; i++) {
        const V3 d0 = norm(c.sample[i].pos - c.sample[i - 3].pos), d1 = norm(c.sample[i + 3].pos - c.sample[i].pos);
        c.sample[i].bend = dot(cross(d0, d1), c.sample[i].u) / (c.length / (N - 1) * 3);
    }
    // Both ends flare out like a funnel, over the first stretch that is clear of the road
    {
        int ends[2] = {0, N - 1};
        for (bool start : {true, false}) {
            float s;
            for (int i = 0; i < N / 2; i++) if (edge(start ? i : N - 1 - i, 0, start, s) > 0) { ends[!start] = start ? i : N - 1 - i; break; }
        }
        const float step = c.length / (N - 1);
        for (int i = 0; i < N; i++) c.sample[i].half += (c.route ? Cut::FLARE : Cut::WIDE) * (1 - smooth(clampf(std::min(i - ends[0], ends[1] - i) * step / (c.route ? Cut::FUNNEL : fminf(Cut::LONG, c.length * .3f)), 0, 1)));
    }
    // The doors reach as far as either rim crosses the edge
    for (bool start : {true, false}) {
        float lo = 1e9f, hi = -1e9f, mid = 0;
        for (float e : {-1.f, 0.f, 1.f})
            for (int i = 0; i + 1 < N / 2; i++) {
                const int x = start ? i : N - 1 - i, y = start ? i + 1 : N - 2 - i;
                float s0, s1;
                if (edge(x, e, start, s0) > 0 || edge(y, e, start, s1) <= 0) continue;
                const float base = start ? c.from : c.to;
                for (float q : {s0, s1}) { float d = q - base; d -= length * floorf(d / length + .5f); lo = fminf(lo, d); hi = fmaxf(hi, d); }
                if (e == 0) { (start ? c.in : c.out) = y; mid = s1; }
                break;
            }
        const float base = start ? c.from : c.to;
        // Between the two ways the wall ends a little before their edges part, so that the rail from there on only ever leads forward
        for (int i = int(floorf((base + lo) / length * n())) + !start; i <= int(floorf((base + hi) / length * n())) - start; i++) sample[wrap(i)].flags |= out < 0 ? TF_DOOR_L : TF_DOOR_R;
        (start ? c.from : c.to) = mid;
    }
    float way = c.to - c.from;
    if (way < 0) way += length;
    for (int i = 0; i < N; i++) c.sample[i].s = wrapS(c.from + way * clampf(float(i - c.in) / (c.out - c.in), 0, 1));
    mouth(c, true);
    mouth(c, false);
    for (int e = 0; e < 2; e++) {
        // Going in, the rail on the side it leaves to begins first. Coming out, it is the last to end
        const int near = (c.side > 0) == (e == 1) ? 0 : 1;
        for (int r = 0; r < Cut::Mouth::ROWS; r++) c.rail[e].push_back(c.mouth[0].at(r, near ? c.mouth[0].cols() : 0));
        for (int i = c.mouth[0].join; i <= c.mouth[1].join; i++) c.rail[e].push_back(c.sample[i].pos + c.sample[i].r * (e ? c.sample[i].half : -c.sample[i].half));
        for (int r = Cut::Mouth::ROWS - 1; r >= 0; r--) c.rail[e].push_back(c.mouth[1].at(r, near ? 0 : c.mouth[1].cols()));
    }
}

void Track::mouth(Cut& c, bool in) {
    Cut::Mouth& m = c.mouth[in ? 0 : 1];
    const int N = int(c.sample.size()), door = c.side < 0 ? TF_DOOR_L : TF_DOOR_R, base = int((in ? c.from : c.to) / length * n());
    m.first = m.last = base;
    while (sample[wrap(m.first - 1)].flags & door) m.first--;
    while (sample[wrap(m.last)].flags & door) m.last++;
    auto foot = [&](int i) { const Sample& k = sample[wrap(i)]; return surface(k, c.side * (k.half + (c.side < 0 ? k.outL : k.outR))); };
    // Along the backdoor, counted from this end of it. Its rim on the near side leaves the road first
    auto cut = [&](int i) -> const Sample& { return c.sample[in ? i : N - 1 - i]; };
    const V3 end[2] = {foot(m.first), foot(m.last)};
    auto rim = [&](int e, int i) { const Sample& k = cut(i); return k.pos + k.r * (k.half * c.side * ((e == 0) == in ? 1.f : -1.f)); };
    int start[2] = {0, 0};
    for (int e = 0; e < 2; e++)
        for (int& i = start[e]; i < N / 2; i++) {  // the first place on the rim that is well away from the road and from the wall's end
            const V3 p = rim(e, i);
            const Place q = locate(p, wrap(base + int(dot(p - sample[wrap(base)].pos, sample[wrap(base)].f) / (length / n()))));
            const Sample k = at(q.s);
            if (q.lat * c.side - k.half - (c.side < 0 ? k.outL : k.outR) > 70 && dot(p - end[e], cut(i).f) * (in ? 1 : -1) > 70) break;
        }
    const int J = std::max(start[0], start[1]) + 2;
    m.join = in ? J : N - 1 - J;
    std::vector<V3> side[2];
    for (int e = 0; e < 2; e++) {  // its two rails, in even steps
        std::vector<V3> way{end[e]};
        for (int i = start[e]; i <= J; i++) way.push_back(rim(e, i));
        float all = 0, run = 0;
        for (size_t i = 1; i < way.size(); i++) all += len(way[i] - way[i - 1]);
        size_t i = 1;
        for (int r = 0; r <= Cut::Mouth::ROWS; r++) {
            const float want = all * r / Cut::Mouth::ROWS;
            while (i + 1 < way.size() && run + len(way[i] - way[i - 1]) < want) { run += len(way[i] - way[i - 1]); i++; }
            side[e].push_back(lerp(way[i - 1], way[i], clampf((want - run) / len(way[i] - way[i - 1]), 0, 1)));
        }
    }
    const int C = m.cols();
    m.p.clear();
    for (int r = 0; r <= Cut::Mouth::ROWS; r++)
        for (int j = 0; j <= C; j++) {
            const float t = float(j) / C;
            V3 p = lerp(side[0][r], side[1][r], t) + (foot(m.first + j) - lerp(end[0], end[1], t)) * (1 - float(r) / Cut::Mouth::ROWS);
            // It leaves the road level with it, and comes up or down to the backdoor little by little
            const Place q = locate(p, wrap(base + int(dot(p - sample[wrap(base)].pos, sample[wrap(base)].f) / (length / n()))));
            const Sample k = at(q.s);
            const float edge = height(k, c.side * (k.half + (c.side < 0 ? k.outL : k.outR)));
            p += k.u * ((edge - dot(p - k.pos, k.u)) * (1 - smooth(float(r) / Cut::Mouth::ROWS)));
            m.p.push_back(p);
        }
}

Sample Track::road(const Place& p, float ahead, int door) const {
    int c = p.cut;
    float x = 0;
    if (c >= 0) x = p.d + ahead;
    else if (door >= 0) {
        float d = cuts[door].from - p.s;
        d -= length * floorf(d / length + .5f);
        x = ahead - d + cuts[door].in * cuts[door].step();
        if (x > 0) c = door;
    }
    if (c < 0) return at(p.s + ahead);
    const Cut& k = cuts[c];
    const float end = k.out * k.step();
    return x > end ? at(k.to + x - end) : on(c, x);
}

Sample Track::on(int way, float s) const {
    if (way < 0) return at(s);
    const Cut& k = cuts[way];
    const float q = clampf(s / k.step(), 0, float(k.sample.size() - 1));
    const int i = std::min(int(q), int(k.sample.size()) - 2);
    const Sample &a = k.sample[i], &b = k.sample[i + 1];
    const float t = q - i;
    Sample o = a;
    o.pos = lerp(a.pos, b.pos, t);
    o.f = unit(lerp(a.f, b.f, t));
    o.u = unit(lerp(a.u, b.u, t));
    o.r = cross(o.u, o.f);
    o.bend = lerpf(a.bend, b.bend, t);
    o.half = lerpf(a.half, b.half, t);
    return o;
}

float Track::ahead(const Place& p, int way, float s) const {
    if (p.cut != way) return 1e9f;
    if (way >= 0) return s - p.d;
    const float d = s - p.s;
    return d - length * floorf(d / length + .5f);
}

Track::Place Track::locate(V3 p, const Place& was) const {
    auto inside = [&](int c) {
        const Cut& k = cuts[c];
        int best = 0;
        float d = 1e18f;
        const int from = was.cut == c ? std::max(0, was.j - 8) : 0, to = was.cut == c ? std::min(int(k.sample.size()), was.j + 9) : int(k.sample.size());
        for (int i = from; i < to; i++) { const V3 q = p - k.sample[i].pos; if (dot(q, q) < d) { d = dot(q, q); best = i; } }
        const Sample& e = k.sample[best];
        const V3 q = p - e.pos;
        Place o;
        o.s = e.s; o.i = int(o.s / length * n()) % n();
        o.lat = dot(q, e.r); o.up = dot(q, e.u);
        o.cut = int8_t(c); o.j = int16_t(best);
        o.d = clampf(best * k.step() + clampf(dot(q, e.f), -k.step(), k.step()), 0, k.length);
        return o;
    };
    if (was.cut >= 0) {
        const Place o = inside(was.cut);
        const Cut& k = cuts[was.cut];
        if (o.j <= k.in + 2 || o.j >= k.out - 2) {
            const Place m = locate(p, o.i);
            if (m.lat * k.side < at(m.s).half - 20 && fabsf(m.up) < 400) return m;
        }
        return o;
    }
    const Place o = locate(p, was.i);
    for (size_t c = 0; c < cuts.size(); c++) {
        const Cut& k = cuts[c];
        const float beyond = o.lat * k.side - sample[o.i].half - (k.side < 0 ? sample[o.i].outL : sample[o.i].outR);
        if (beyond < 40 || beyond > 900) continue;
        const Place q = inside(int(c));
        if (fabsf(q.lat) < k.half + 90 && q.up > -150 && q.up < 500) return q;
    }
    return o;
}

// The city's machines drive all the way round, in the direction of the race on the right and against it on the left.
// They float on two rails, which lead past whatever stands on the road, over it, and round every loop.
void Track::traffic() {
    const float step = length / n();
    for (int against = 0; against < 2; against++) {
        std::vector<Rail>& to = rail[against];
        const float side = against ? -1.f : 1.f;
        to.resize(n());
        for (int i = 0; i < n(); i++) to[i] = {side * sample[i].half * .5f, 0};
        std::vector<Rail> want = to;
        auto past = [&](float from, float len, float lat, float w, float up) {  // round something, if there is room, or else over it
            const int a = int((from - 1500) / step), b = int((from + len + 1500) / step);
            const Sample k = at(from);
            const float edge = side * (k.half - 290);
            const bool clear = fabsf(want[wrap((a + b) / 2)].lat - lat) > w + 290, room = fabsf(edge - lat) > w + 290;
            if (clear) return;
            for (int i = a; i <= b; i++) { Rail& r = want[wrap(i)]; if (room) r.lat = side * fmaxf(r.lat * side, edge * side); else r.up = fmaxf(r.up, up); }
        };
        for (const Feature& f : features) {
            if (f.way >= 0) continue;
            if (f.kind == FT_RAMP) past(f.s, f.len, f.lat, f.w, 330);
            if (f.kind == FT_CHAMBER) past(f.s, f.len, f.lat, f.w + 130, 520);
        }
        for (const Hazard& z : hazards) {
            if (z.way >= 0) continue;
            switch (z.kind) {
            case HZ_ROTOR: past(z.s - z.w, 2 * z.w, z.lat, 1e4f, 320); break;
            case HZ_SWEEPER: past(z.s, 0, 0, 1e4f, 340); break;
            case HZ_WORM: past(z.s - z.len, 2 * z.len, 0, 1e4f, 320); break;
            case HZ_POPUP: past(z.s, 0, 0, 1e4f, 350); break;
            case HZ_SLIDER: case HZ_FLAP: past(z.s - z.len, 2 * z.len, 0, 1e4f, 330); break;
            case HZ_LIFT: case HZ_TILT: past(z.s - z.len, 2 * z.len, z.lat, z.w, 330); break;
            case HZ_HAMMER: past(z.s, 0, 0, 1e4f, 1420); break;
            case HZ_WIPER: past(z.s, 0, 0, 1e4f, z.w + 120); break;
            case HZ_DIE: past(z.s, 0, 0, 1e4f, 420); break;
            case HZ_BALL: past(z.s, 0, 0, 1e4f, 760); break;
            case HZ_TROJAN: past(z.s, 0, z.lat, 80, 290); break;
            case HZ_PRESS: past(z.s, 0, z.lat, z.w, 1330); break;
            default: break;
            }
        }
        // High over a gap, out of the way of whoever jumps it
        for (int i = 0; i < n(); i++) if (sample[i].flags & TF_GAP) for (int j = -6; j <= 6; j++) { float& up = want[wrap(i + j)].up; up = fmaxf(up, 900); }
        for (int pass = 0; pass < 2; pass++) {
            to = want;
            for (int i = 0; i < n(); i++) { Rail sum{0, 0}; for (int j = -4; j <= 4; j++) { const Rail& q = to[wrap(i + j)]; sum.lat += q.lat / 9; sum.up += q.up / 9; } want[i] = sum; }
        }
        to = want;
    }
    static constexpr Look WITH[9] = {LK_RAMP, LK_COURIER, LK_STRIDER, LK_TRAIN, LK_RAMP, LK_ROLLER, LK_SERVER, LK_SWARM, LK_RIG};
    static constexpr Look AGAINST[8] = {LK_TRAIN, LK_COURIER, LK_ROLLER, LK_RIG, LK_STRIDER, LK_COURIER, LK_SWARM, LK_SERVER};
    int room = CARRIERS, load = id;
    for (const Hazard& z : hazards) room -= platform(z.kind);
    const float clear = 14000;  // nothing is near the grid when the race starts, nor drives through it in the ten seconds before that
    for (int against = 0; against < 2; against++) {
        static constexpr int COUNT[NUM_TRACKS] = {6, 5, 4, 11, 6, 3, 4, 4, 6, 4, 5, 6, 3, 6, 4, 4}, MEET[NUM_TRACKS] = {5, 4, 3, 9, 5, 3, 3, 3, 5, 3, 4, 5, 3, 5, 3, 3};  // Skyline Exchange is all about it
        const int count = (against ? MEET : COUNT)[id];
        for (int j = 0; j < count; j++) {
            Look look = against ? AGAINST[(j + id * 3) % 8] : WITH[(j + id * 2) % 9];
            if (look == LK_RAMP && room-- <= 0) look = LK_RIG;
            const Build& b = BUILDS[look];
            const float s = clear + (length - 2 * clear) * (j + (against ? .5f : 0)) / count;
            hazards.push_back({HZ_TANKER, s, 0, b.w, b.len, b.h, against ? -620.f : 760.f, 0, look});
            const int8_t on = int8_t(hazards.size() - 1);
            auto carry = [&](std::vector<Cube>& to, V3 off) { Cube c{s, 0, {}, {0, 0, 1}}; c.on = on; c.off = off; to.push_back(c); };
            if (look == LK_RAMP) {
                if (load++ % 3) for (float x : {-30.f, 280.f}) carry(data, {x, 0, Hazard::DECK + 55});
                else carry(cubes, {160, 0, Hazard::DECK + 85});
            }
            if (look == LK_COURIER) carry(cubes, {-430 * BIG, 0, 95});  // behind it, whichever way it goes
        }
    }
}

Track::Rail Track::lane(bool against, float s) const {
    const float x = wrapS(s) / length * n();
    const int i = int(x) % n();
    const Rail &a = rail[against][i], &b = rail[against][wrap(i + 1)];
    return {lerpf(a.lat, b.lat, x - int(x)), lerpf(a.up, b.up, x - int(x))};
}

// Modules stand side by side in short strips across the road, far apart. A strip hangs over every other ramp and
// every gap, some ride on the sliders, and more wait along every other way.
void Track::scatter() {
    constexpr float APART = 200;
    data.clear();
    auto put = [&](int way, float s, float lat, float up) {
        if (data.size() >= MAX_DATA) return;
        const Sample k = on(way, s);
        const float room = k.half - (k.flags & (TF_OPEN_L | TF_OPEN_R) ? 330 : 100);
        lat = clampf(lat, -room, room);
        const V3 u = normal(k, lat);
        Cube c{k.s, lat, surface(k, lat) + u * up, u};
        c.way = int8_t(way);
        data.push_back(c);
    };
    auto strip = [&](int way, float s, float mid, float up, int count) { for (int j = 0; j < count; j++) put(way, s, mid + (j - (count - 1) * .5f) * APART, up); };
    for (size_t c = 0; c < cuts.size(); c++) {  // the pay for finding it
        const Cut& q = cuts[c];
        const int rows = q.route ? int(clampf((q.out - q.in) * q.step() / 9000, 1, 3)) : 1;
        for (int j = 0; j < rows; j++) {
            float s = lerpf(float(q.in), float(q.out), (j + .5f) / rows) * q.step();
            for (const Feature& f : features) if (f.way == int(c) && fabsf(f.s + f.len / 2 - s) < f.len / 2 + 500) s = f.s + f.len + 700;
            strip(int(c), s, 0, 55, q.route ? 4 : 3);
        }
    }
    int ramps = 0;
    for (const Feature& f : features)
        if (f.kind == FT_RAMP && f.way < 0 && ramps++ % 2 == 0) {  // where a car that leaves it at an ordinary speed is after a moment
            const float go = 1700, rise = go * f.h / f.len, t = .32f;
            strip(-1, f.s + f.len + go * t, f.lat, f.h + rise * t - 325 * t * t + 30, 3);
        }
    for (int i = 0; i < n(); i++)
        if (sample[i].flags & TF_GAP && !(sample[wrap(i - 1)].flags & TF_GAP)) {
            int e = i;
            while (sample[wrap(e)].flags & TF_GAP) e++;
            strip(-1, sample[i].s + (e - i) * length / n() * .5f, 0, 110, 3);
        }
    for (size_t j = 0; j < hazards.size(); j++)
        if (platform(hazards[j].kind) && hazards[j].kind != HZ_LIFT && hazards[j].kind != HZ_FLAP)
            for (float y : {-130.f, 130.f}) if (data.size() < MAX_DATA) { Cube c{hazards[j].s, 0, {}, {0, 0, 1}}; c.on = int8_t(j); c.off = {190, y, DECKS[hazards[j].deck()].top(190) + 55}; data.push_back(c); }
    auto clear = [&](float from, float to) {
        for (float s = from; s < to; s += STEP) if (at(s).flags & TF_GAP) return false;
        auto hits = [&](float s, float l) { float d = s - from; d -= length * floorf(d / length + .5f); return d < to - from && d + l > 0; };
        for (const Feature& f : features) if (f.way < 0 && hits(f.s - 200, f.len + (f.kind == FT_RAMP ? 1100 : 400))) return false;
        for (const Hazard& z : hazards) if (z.way < 0 && hits(z.s - 500 - (z.kind == HZ_ROTOR ? z.w : platform(z.kind) ? z.len : 0), 1000 + (z.kind == HZ_CORRUPT ? z.len : z.kind == HZ_ROTOR ? 2 * z.w : platform(z.kind) ? 2 * z.len : 0))) return false;
        for (const Cube& c : cubes) if (c.way < 0 && hits(c.s - 350, 700)) return false;
        return true;
    };
    for (float s = 2400; s < length - 2600;) {
        if (!clear(s - 60, s + 60)) { s += 200; continue; }
        strip(-1, s, at(s).line * .5f, 55, 4);
        s += 15000;  // far apart: they are something to steer for, not a carpet
    }
}

Sample Track::at(float s) const {
    const float x = wrapS(s) / length * n();
    const int i = int(x) % n(), j = (i + 1) % n();
    const float t = x - int(x);
    const Sample &a = sample[i], &b = sample[j];
    Sample o = a;
    o.pos = lerp(a.pos, b.pos, t);
    o.f = unit(lerp(a.f, b.f, t));
    o.u = unit(lerp(a.u, b.u, t));
    o.r = cross(o.u, o.f);
    o.half = lerpf(a.half, b.half, t); o.outL = lerpf(a.outL, b.outL, t); o.outR = lerpf(a.outR, b.outR, t);
    o.bowl = lerpf(a.bowl, b.bowl, t); o.rim = lerpf(a.rim, b.rim, t);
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
    for (float x : {-.76f, -.56f, -.36f, 0.f, .36f, .56f, .76f}) put(k.half * x);
    put(k.half - KERB);
    put(k.half);
    put(k.half + k.outR);
    return c;
}

Track::Wedge Track::ramp(const Feature& f) const {
    const Sample k0 = on(f.way, f.s), k1 = on(f.way, f.s + f.len);
    Wedge r;
    for (int e = 0; e < 2; e++) {
        const float lat = f.lat + (e ? f.w : -f.w);
        r.foot[e] = surface(k0, lat);
        r.end[e] = surface(k1, lat);
        r.rise += (r.end[e] + k1.u * f.h - r.foot[e]) * .5f;
    }
    for (int e = 0; e < 2; e++) r.top[e] = r.foot[e] + r.rise;
    return r;
}
void Track::collision(TrackMesh& m) const {
    m.verts.clear();
    m.tris.clear();
    m.walls.clear();
    m.beside.clear();
    std::vector<Tri> solid;  // what is not ground
    auto vert = [&](V3 p) { m.verts.push_back(p); return uint16_t(m.verts.size() - 1); };
    auto quad = [&](uint16_t a, uint16_t b, uint16_t c, uint16_t d) { m.tris.push_back({a, b, c}); m.tris.push_back({a, c, d}); };
    constexpr int V = COLS + 2;  // the road and two wall tops
    const int N = n();
    for (const Sample& k : sample) {
        float lat[COLS], h[COLS];
        columns(k, lat, h);
        for (int c = 0; c < COLS; c++) vert(k.pos + k.r * lat[c] + k.u * h[c]);
        vert(k.pos + k.r * lat[0] + k.u * (h[0] + CATCH));
        vert(k.pos + k.r * lat[COLS - 1] + k.u * (h[COLS - 1] + CATCH));
    }
    for (int i = 0; i < N; i++) {
        const Sample &k = sample[i], &q = sample[wrap(i + 1)];
        if (k.flags & TF_GAP) continue;
        const int a = i * V, b = wrap(i + 1) * V;
        auto strip = [&](int x, int y) { quad(uint16_t(a + x), uint16_t(a + y), uint16_t(b + y), uint16_t(b + x)); };
        for (int c = 0; c + 1 < COLS; c++) {
            if (c == 0 && k.outL + q.outL < 1) continue;
            if (c == COLS - 2 && k.outR + q.outR < 1) continue;
            strip(c, c + 1);
        }
        auto wall = [&](int x, int y) {
            m.walls.push_back({uint16_t(a + x), uint16_t(a + y), uint16_t(b + y)});
            m.walls.push_back({uint16_t(a + x), uint16_t(b + y), uint16_t(b + x)});
            m.beside.insert(m.beside.end(), 2, int16_t(i));
        };
        if (!(k.flags & (TF_OPEN_L | TF_DOOR_L))) wall(COLS, 0);
        if (!(k.flags & (TF_OPEN_R | TF_DOOR_R))) wall(COLS - 1, COLS + 1);
    }
    for (const Cut& c : cuts) {
        const int base = int(m.verts.size()), from = c.mouth[0].join, to = c.mouth[1].join;
        // Only the ground. Its rails are not solid: a car would catch on every joint of something this narrow
        for (int i = from; i <= to; i++) { const Sample& k = c.sample[i]; vert(k.pos - k.r * k.half); vert(k.pos + k.r * k.half); }
        for (int a = base; a < base + (to - from) * 2; a += 2) quad(uint16_t(a), uint16_t(a + 1), uint16_t(a + 3), uint16_t(a + 2));
        for (const Cut::Mouth& o : c.mouth) {
            const int g = int(m.verts.size()), C = o.cols(), W = C + 1;
            for (V3 p : o.p) vert(p);
            const bool over = c.side > 0;  // the same way up on both sides of the road
            for (int r = 0; r < Cut::Mouth::ROWS; r++)
                for (int j = 0; j < C; j++) {
                    const uint16_t p = uint16_t(g + r * W + j), q = uint16_t(p + 1), s = uint16_t(p + W), t = uint16_t(p + W + 1);
                    if (over) quad(p, s, t, q); else quad(p, q, t, s);
                }
        }
    }
    m.floor = int(m.tris.size());
    m.tris.insert(m.tris.end(), solid.begin(), solid.end());
    // Ramps stand on the road
    for (const Feature& f : features)
        if (f.kind == FT_RAMP) {
            const Wedge r = ramp(f);
            uint16_t v[6];
            for (int e = 0; e < 2; e++) { v[e * 3] = vert(r.foot[e]); v[e * 3 + 1] = vert(r.end[e]); v[e * 3 + 2] = vert(r.top[e]); }
            quad(v[0], v[2], v[5], v[3]);
            m.tris.push_back({v[0], v[1], v[2]});
            m.tris.push_back({v[3], v[5], v[4]});
            quad(v[1], v[4], v[5], v[2]);
        }
}
