#include "track.h"
#include <algorithm>

const char* const CUPS[NUM_CUPS] = {"CIRCUIT CUP", "ECLIPSE CUP"};
const TrackInfo TRACKS[NUM_TRACKS] = {
    {"Bitstream Speedway", "Wide, fast and friendly. Learn to drift here.", 1},
    {"Prism Harbor", "Rolling piers, with a high road and a low road.", 1},
    {"Relay Canyon", "Three leaps over the drop. Boost before each one.", 2},
    {"Skyline Exchange", "An overpass, a wall ride and freight in every lane.", 2},
    {"Voltage Foundry", "Process killers slam and logic bombs roll.", 3},
    {"Ghost Sector", "Broken half-pipes in the dark. Ride high for boost.", 3},
    {"Helix Tower", "Up the outside, over the roof upside down, and off the top.", 4},
    {"Eclipse Core", "One loop, a long way upside down, and hardly any walls.", 5}};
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
struct Back { float from, to; int side; };
struct Plan {
    float size = 1;                                         // of the whole plan, seen from above
    std::vector<Knot> k;
    std::vector<Put> f;
    std::vector<Risk> z;
    std::vector<Back> c;
    void backdoor(float from, float to, int side) { c.push_back({from, to, side}); }  // side: 1 is right
    void dash(float at, float lat = 0, float w = 2) { f.push_back({FT_DASH, at, lat, w, 3.6f, 0}); }
    void cubes(float at, float lat = 0, float w = 5) { f.push_back({FT_CUBES, at, lat, w, 0, 0}); }
    void ramp(float at, float lat = 0, float w = 3, float len = 9, float h = 2) { f.push_back({FT_RAMP, at, lat, w, len, h}); }
    void charge(float at, float lat = 0, float w = 2.2f) { f.push_back({FT_CHARGE, at, lat, w, 10, 0}); }
    void sludge(float at, float lat, float w = 3.4f, float len = 13) { f.push_back({FT_SLUDGE, at, lat, w, len, 0}); }
    void chamber(float at, float lat = 0, float w = 3, float len = 20) { f.push_back({FT_CHAMBER, at, lat, w, len, 0}); }
    void press(float at, float lat, float w, float period, float phase) { z.push_back({HZ_PRESS, at, lat, w, 4, 7, period, phase}); }
    void sweeper(float at, float w, float period, float phase) { z.push_back({HZ_SWEEPER, at, 0, w, 1.3f, 1.3f, period, phase}); }
    void firewall(float at, float swing, float period, float phase) { z.push_back({HZ_FIREWALL, at, 0, swing, .4f, 2.6f, period, phase}); }
    void worm(float at, float swing, float period, float phase) { z.push_back({HZ_WORM, at, 0, swing, 3.4f, .6f, period, phase}); }
    void corrupt(float at, float lat, float w, float len, float period, float phase) { z.push_back({HZ_CORRUPT, at, lat, w, len, 0, period, phase}); }
    void popup(float at, float period, float phase) { z.push_back({HZ_POPUP, at, 0, 2.3f, .5f, 2.6f, period, phase}); }
    void trojan(float at, float lat) { z.push_back({HZ_TROJAN, at, lat, .5f, .5f, .8f, 4, 0}); }
    void tanker(float at, float lat, float speed) { z.push_back({HZ_TANKER, at, lat, 1.15f, 4.2f, 2.4f, speed, 0}); }
};

Plan plan(int id) {
    Plan p;
    auto& k = p.k;
    using K = Knot;
    switch (id) {
    case 0:  // Bitstream Speedway
        k = {K(0, 0, 0, 10), K(58, 0, 0, 10), K(96, 10, 1, 10).roll(12), K(110, 46, 3, 10).roll(8), K(88, 78, 5, 10), K(98, 112, 7, 10).roll(8), K(66, 134, 9, 10).roll(14), K(36, 108, 12, 10).roll(8),
             K(48, 70, 14, 9), K(38, 32, 15, 12).lift(0), K(38, -10, 15, 12).lift(3), K(50, -48, 14, 9), K(28, -82, 12, 9).roll(-12), K(-8, -82, 10, 9).rough(5, 0), K(-36, -58, 7, 9), K(-72, -72, 4, 9), K(-108, -52, 2, 9).roll(-12).rough(14, 0), K(-102, -14, 0, 10).roll(-10).rough(8, 0), K(-58, 0, 0, 10)};
        p.dash(.8f, 5); p.ramp(1.25f, -3); p.cubes(1.85f); p.charge(2.55f, 3); p.dash(3.45f); p.ramp(4.35f, 0, 4); p.cubes(5.4f); p.dash(6.45f); p.charge(7.45f, -3); p.cubes(8.3f); p.ramp(9.4f, -6, 3, 9, 2.2f); p.dash(9.55f, 6, 2.5f); p.charge(10.4f, -6, 2.5f);
        p.ramp(11.4f, 0, 4); p.cubes(12.5f); p.charge(13.45f, 3); p.dash(14.35f); p.cubes(15.45f); p.ramp(16.4f, 3); p.chamber(17.25f, -3.5f);
        p.corrupt(4.85f, -3, 3.5f, 6, 5, 0); p.worm(14.8f, 5, 5, 0); p.backdoor(4.6f, 7.15f, 1); p.sludge(2.95f, 5); p.sludge(12.9f, -5); p.sludge(5.85f, 4); p.trojan(8.3f, 7);
        break;
    case 1:  // Prism Harbor
        p.size = 0.94f;
        k = {K(0, 0, 0, 9), K(48, 0, 0, 9), K(82, -14, 3, 9), K(112, 0, 2, 9).roll(8).rough(0, 13), K(122, 36, 0, 9), K(118, 74, 1, 9).roll(8), K(88, 98, 4, 9).roll(12), K(56, 84, 8, 9).roll(12), K(56, 48, 12, 9).roll(12), K(88, 34, 15, 9), K(126, 36, 16, 9), K(162, 28, 14, 9).roll(8), K(188, 54, 12, 9).roll(14), K(172, 90, 8, 9), K(188, 126, 5, 9).roll(14), K(156, 148, 2, 9).roll(12), K(120, 134, 0, 10), K(94, 131, 0, 12).lift(0), K(60, 128, 2, 12).lift(5),
             K(22, 128, 2, 12).lift(4), K(-10, 124, 0, 11), K(-38, 100, 5, 9).roll(12).rough(0, 7), K(-30, 64, 7, 9).rough(0, 7), K(-60, 42, 6, 9).roll(-10), K(-94, 54, 5, 9).roll(30).is(TF_MAG), K(-124, 30, 5, 9).roll(80).is(TF_MAG), K(-114, -8, 3, 9).roll(60).is(TF_MAG), K(-76, -14, 0, 9), K(-38, 0, 0, 9)};
        p.ramp(.5f, 4); p.dash(.95f, -5); p.cubes(1.6f); p.ramp(2.4f, 0, 4); p.dash(3.5f); p.charge(4.5f, 3); p.cubes(5.5f); p.dash(6.5f); p.charge(7.5f, 3); p.ramp(8.4f, 0, 4); p.cubes(9.4f); p.dash(10.5f); p.charge(11.45f); p.ramp(12.35f, 0, 4);
        p.cubes(13.5f); p.dash(14.4f); p.chamber(16.3f, -6); p.dash(16.5f, 6, 2.5f); p.cubes(17.6f, -6, 3); p.ramp(18.2f, 6, 3, 9, 2.2f); p.dash(19.4f); p.cubes(20.5f); p.charge(22.4f, -3); p.dash(24.3f); p.cubes(25.4f); p.ramp(26.25f, 3); p.dash(27.15f, -4);
        p.worm(9.9f, 6, 4.4f, 0); p.popup(12.95f, 4.2f, 0); p.corrupt(15.0f, 3, 3.5f, 6, 5, 1); p.firewall(21.4f, 4.5f, 4.6f, 0); p.trojan(1.6f, -7); p.backdoor(5.05f, 8.1f, 1); p.sludge(3.0f, -5); p.sludge(13.9f, 5); p.sludge(23.4f, -4); p.trojan(20.5f, 7);
        break;
    case 2:  // Relay Canyon
        p.size = 0.94f;
        k = {K(0, 0, 0, 9), K(42, 0, 0, 9), K(74, 12, 2, 9), K(100, 4, 6, 9), K(118, 0, 9, 9).is(TF_GAP), K(146, 0, 4, 11), K(178, 18, 3, 9).roll(14), K(172, 56, 2, 9), K(196, 90, 3, 9).roll(8), K(168, 122, 4, 9).roll(14), K(130, 112, 6, 9).roll(8),
             K(112, 80, 9, 9).rough(8, 0), K(78, 70, 12, 9).roll(-8), K(48, 88, 14, 9), K(22, 62, 15, 9).roll(10), K(38, 28, 16, 12).lift(0), K(38, -10, 17, 12).lift(3), K(46, -48, 18, 9).roll(-8).rough(12, 0), K(18, -76, 19, 9).roll(-8), K(-10, -80, 20, 9).is(TF_GAP), K(-40, -82, 13, 11), K(-70, -80, 9, 9), K(-102, -94, 7, 9).is(TF_MAG), K(-140, -86, 6, 9).roll(-45).is(TF_MAG), K(-152, -50, 7, 9).roll(-75).is(TF_MAG), K(-124, -24, 8, 9).roll(-42).is(TF_MAG),
             K(-126, 6, 10, 9), K(-102, 16, 11, 9), K(-84, 10, 12, 9).is(TF_GAP), K(-58, 2, 5, 11), K(-28, 0, 0, 9)};
        p.chamber(.3f, -4, 3, 18); p.cubes(1.35f); p.dash(3.3f, 0, 6.5f); p.cubes(5.6f); p.charge(6.45f, 3); p.dash(7.45f); p.ramp(8.35f, -2, 4); p.cubes(9.5f); p.ramp(10.35f, 0, 4); p.charge(11.45f, 3); p.cubes(12.45f); p.dash(13.45f); p.ramp(14.4f, -6, 3, 9, 2.2f); p.charge(14.4f, 6, 2.5f);
        p.dash(15.5f, 6, 2.5f); p.chamber(15.35f, -6); p.dash(16.7f); p.charge(17.35f, -3); p.dash(18.4f, 0, 6.5f); p.cubes(20.6f); p.dash(22.6f); p.charge(23.45f); p.dash(24.5f); p.cubes(25.45f); p.dash(27.5f, 0, 6); p.ramp(29.35f, -4);
        p.firewall(2.45f, 4.5f, 4.4f, 0); p.popup(7.95f, 4, 0); p.worm(13.0f, 6, 4.2f, 0); p.corrupt(21.35f, 0, 4, 6, 4.6f, 1); p.trojan(12.45f, 7); p.backdoor(6.9f, 9.3f, 1); p.sludge(4.9f, -5); p.sludge(18.95f, 5); p.sludge(23.95f, -4); p.trojan(20.6f, -7);
        break;
    case 3:  // Skyline Exchange: crosses over itself
        k = {K(0, 0, 0, 10), K(56, 0, 0, 10), K(102, -10, 0, 10), K(138, 8, 2, 10).roll(12).rough(0, 13), K(132, 46, 5, 10), K(166, 74, 8, 10).roll(-10), K(144, 112, 11, 10).roll(14), K(104, 106, 13, 10).roll(8), K(88, 76, 15, 10), K(54, 86, 16, 10), K(30, 62, 16, 10).roll(-8), K(46, 22, 16, 12).lift(0), K(40, -14, 16, 12).lift(3), K(26, -44, 16, 10),
             K(-2, -72, 14, 10).roll(-40).is(TF_MAG), K(-42, -82, 11, 9).roll(-85).is(TF_MAG), K(-88, -72, 9, 9).roll(-90).is(TF_MAG), K(-114, -38, 7, 9).roll(-85).is(TF_MAG), K(-126, 2, 4, 9).roll(-30).is(TF_MAG), K(-106, 36, 2, 10).roll(-14), K(-72, 38, 1, 10).roll(-8), K(-54, 10, 0, 10), K(-26, 0, 0, 10)};
        p.ramp(.35f, -5); p.dash(.8f, 5); p.cubes(1.5f); p.charge(2.45f, 3); p.ramp(4.35f, 0, 4); p.dash(5.5f); p.cubes(6.4f); p.dash(7.4f); p.ramp(8.35f, 0, 4); p.charge(9.5f, -3); p.cubes(10.45f); p.ramp(11.4f, 6, 3, 9, 2.2f); p.dash(11.4f, -6, 2.5f); p.dash(12.5f, 6, 2.5f); p.ramp(12.4f, -6, 3, 9, 2.2f);
        p.chamber(14.35f); p.dash(15.5f, 4); p.cubes(16.4f); p.dash(17.4f, -4); p.charge(18.5f); p.ramp(19.35f, 0, 4); p.cubes(20.55f); p.dash(21.6f);
        for (int i = 0; i < 6; i++) p.tanker(1.5f + i * 3.4f, i % 3 * 5.f - 5, 9.5f);
        p.firewall(3.55f, 5, 4.4f, 0); p.popup(10.95f, 4, 0); p.corrupt(13.5f, 0, 4, 6, 4.4f, 0); p.trojan(6.4f, 7); p.backdoor(4.5f, 7.3f, 1); p.sludge(2.0f, -5); p.sludge(8.9f, 5); p.sludge(16.9f, 0, 4); p.sludge(20.0f, 5); p.trojan(20.55f, -7);
        break;
    case 4:  // Voltage Foundry
        k = {K(0, 0, 0, 9), K(48, 0, 0, 9), K(82, 12, 0, 9).roll(10), K(84, 46, 0, 9).rough(0, 6), K(112, 68, 0, 9).roll(-8), K(104, 102, 0, 9).roll(12), K(72, 110, 0, 10), K(42, 104, 0, 12).lift(0), K(8, 104, 0, 12).lift(3), K(-22, 104, 0, 11).lift(0), K(-62, 104, 0, 9), K(-94, 84, 2, 9).roll(12).rough(0, 11), K(-88, 48, 6, 9).roll(14).rough(0, 11), K(-52, 38, 10, 9).roll(14).rough(0, 11), K(-30, 66, 14, 9).roll(10),
             K(-36, 104, 15, 9), K(-28, 140, 13, 9), K(-58, 164, 9, 9).roll(8), K(-100, 168, 6, 9).roll(40).is(TF_MAG), K(-140, 150, 6, 9).roll(80).is(TF_MAG), K(-138, 110, 4, 9).roll(30).is(TF_MAG), K(-156, 74, 1, 9).rough(5, 0), K(-138, 36, 0, 9), K(-104, 12, 0, 9), K(-68, -10, 0, 9).roll(-8), K(-32, 0, 0, 9)};
        p.ramp(.45f, 4); p.cubes(1.35f); p.dash(2.4f, 0, 3); p.ramp(3.3f, 0, 4); p.charge(4.4f, -3); p.cubes(5.5f); p.dash(6.35f, 0, 3); p.dash(7.6f, 6, 2.5f); p.chamber(8.3f, -6); p.ramp(8.3f, 6, 3, 9, 2.2f); p.cubes(10.4f); p.charge(11.45f, 3); p.dash(12.4f);
        p.ramp(13.4f, 0, 4); p.cubes(14.45f); p.dash(15.7f); p.ramp(16.4f, 0, 4); p.charge(17.45f, 3); p.dash(18.5f); p.cubes(20.5f); p.ramp(21.4f, 0, 4); p.dash(22.35f); p.charge(23.3f); p.cubes(24.3f); p.ramp(25.35f, 0, 4);
        p.press(6.75f, -5, 4, 3, 0); p.press(6.95f, 5, 4, 3, 1.5f); p.corrupt(9.5f, 0, 4, 6, 4.4f, 0); p.popup(1.8f, 4, 0); p.worm(16.95f, 6, 4, 0); p.firewall(22.85f, 4.5f, 4, 0); p.sweeper(24.75f, 7, 3.6f, 0); p.trojan(5.5f, -7); p.backdoor(3.2f, 5.95f, 1); p.sludge(10.9f, -4); p.sludge(14.95f, 4); p.sludge(19.4f, 4); p.trojan(20.5f, 7);
        break;
    case 5:  // Ghost Sector: half-pipes
        k = {K(0, 0, 0, 9), K(50, 0, 0, 9), K(88, 10, -4, 11).bowl(3), K(106, 46, -8, 11).bowl(5).is(TF_MAG), K(84, 80, -8, 11).bowl(5).is(TF_MAG), K(46, 98, -7, 10).bowl(3), K(10, 118, -5, 9), K(2, 154, -1, 9).roll(-12), K(34, 178, 3, 9).roll(-12).rough(0, 6), K(66, 156, 7, 9).roll(-12), K(54, 120, 9, 9), K(22, 88, 10, 9), K(-16, 80, 9, 9).rough(15, 0), K(-44, 102, 7, 9).roll(-8).rough(7, 0),
             K(-40, 140, 5, 9).is(TF_OPEN_L), K(-70, 166, 1, 9).roll(12), K(-108, 150, -3, 11).bowl(4), K(-120, 110, -6, 11).bowl(5).is(TF_MAG), K(-98, 76, -6, 11).bowl(5).is(TF_MAG), K(-120, 40, -4, 10).bowl(3), K(-96, 4, -2, 12).lift(0), K(-50, 0, 0, 12).lift(3)};
        p.ramp(.5f, -3); p.cubes(1.45f); p.dash(2.6f, 8, 2); p.ramp(3.35f, 0, 4); p.dash(4.5f, -8, 2); p.cubes(5.35f); p.charge(6.35f); p.dash(7.45f); p.charge(8.4f, -3); p.cubes(9.4f); p.ramp(10.3f, 0, 4); p.dash(11.45f); p.ramp(12.35f, 0, 4); p.cubes(13.5f);
        p.charge(14.4f, -3); p.dash(15.45f); p.cubes(16.4f); p.dash(17.5f, 8, 2); p.ramp(18.35f, 0, 4); p.charge(19.6f); p.dash(20.5f, 6, 2.5f); p.charge(20.5f, -6, 2.5f); p.chamber(21.3f, -6, 3, 18); p.ramp(21.35f, 6, 3, 9, 2.2f);
        p.corrupt(2.05f, 0, 4, 6, 4.4f, 0); p.worm(6.85f, 7, 4, 0); p.popup(12.95f, 3.8f, 0); p.sweeper(16.85f, 7, 3.6f, 1); p.firewall(20.05f, 5, 4, 0); p.trojan(5.35f, 7); p.backdoor(6.9f, 9.7f, -1); p.sludge(4.0f, 5); p.sludge(11.9f, -5); p.sludge(15.0f, 4); p.trojan(13.5f, -7);
        break;
    case 6:  // Helix Tower: up the helix, along the ceiling, and a long way down
        p.size = .88f;
        k = {K(0, 0, 0, 9), K(50, 0, 0, 9), K(90, 10, 1, 9).roll(12).rough(0, 12), K(110, 46, 5, 9).roll(16), K(90, 82, 9, 9).roll(16), K(50, 86, 13, 9).roll(16), K(28, 54, 17, 9).roll(16), K(52, 22, 21, 9).roll(16), K(92, 28, 25, 9).roll(10), K(112, 60, 28, 9), K(100, 96, 31, 9), K(126, 126, 33, 9).roll(-8), K(108, 160, 35, 9).roll(40).is(TF_MAG),
             K(66, 170, 36, 9).roll(110).is(TF_MAG), K(22, 160, 36, 9).roll(180).is(TF_MAG), K(-12, 126, 36, 9).roll(180).is(TF_MAG), K(-54, 146, 36, 9).roll(180).is(TF_MAG), K(-92, 158, 36, 9).roll(168).is(TF_MAG), K(-132, 146, 36, 9).roll(115).is(TF_MAG), K(-156, 110, 35, 10).roll(52).is(TF_MAG),
             K(-163, 76, 34, 10).roll(12).is(TF_MAG), K(-165, 44, 33, 11).is(TF_GAP), K(-166, 8, 28, 13), K(-168, -38, 22, 11), K(-146, -70, 16, 9).roll(12), K(-108, -62, 10, 9).roll(10), K(-90, -24, 5, 12).roll(4).lift(0), K(-60, 4, 1, 12).lift(3), K(-28, 0, 0, 9)};
        p.ramp(.45f, 4); p.cubes(1.3f); p.dash(2.5f, 4); p.charge(3.4f, 3); p.cubes(4.4f); p.dash(5.5f, 4); p.charge(7.4f, 2); p.ramp(8.3f, 0, 4); p.cubes(9.5f); p.ramp(10.35f, 0, 3.5f); p.dash(11.45f); p.dash(12.5f); p.charge(13.5f);
        p.chamber(14.4f, 0, 3.2f); p.cubes(15.6f); p.dash(16.45f); p.charge(18.4f); p.dash(20.45f, 0, 7); p.cubes(22.5f); p.dash(23.45f); p.charge(24.4f, -4); p.ramp(26.4f, 6, 3, 9, 2.2f); p.dash(26.4f, -6, 2.5f); p.charge(27.35f, 6, 2.5f); p.dash(27.4f, -6, 2.5f); p.cubes(28.3f);
        p.popup(6.4f, 4, 0); p.worm(9.95f, 6, 4, 0); p.corrupt(17.5f, 0, 4, 6, 4.4f, 0); p.firewall(25.85f, 4.5f, 4, 0); p.trojan(4.4f, -7); p.backdoor(23.15f, 25.5f, 1); p.sludge(1.9f, 5); p.sludge(8.9f, -4); p.sludge(11.0f, 4); p.trojan(15.6f, 6.5f);  // the first chamber of the roof hangs upside down
        break;
    default:  // Eclipse Core
        p.size = .88f;
        k = {K(0, 0, 0, 9), K(46, 0, 0, 9), K(86, 0, 0, 8).loop(26, 20), K(136, 22, 0, 9).is(TF_OPEN_L), K(172, 42, 3, 9).roll(14).is(TF_OPEN_L), K(172, 80, 7, 9), K(196, 112, 10, 9).roll(8).is(TF_OPEN_L), K(168, 144, 13, 9).roll(12), K(128, 130, 16, 9), K(106, 98, 18, 9).is(TF_OPEN_L | TF_OPEN_R), K(68, 94, 20, 9).is(TF_MAG),
             K(34, 82, 22, 9).roll(50).is(TF_MAG), K(8, 50, 24, 9).roll(120).is(TF_MAG), K(-20, 12, 25, 9).roll(180).is(TF_MAG), K(-44, -26, 26, 9).roll(180).is(TF_MAG), K(-82, -50, 27, 9).roll(180).is(TF_MAG), K(-124, -52, 28, 9).roll(200).is(TF_MAG), K(-154, -24, 29, 9).roll(270).is(TF_MAG), K(-150, 14, 30, 9).roll(340).is(TF_MAG),
             K(-142, 44, 30, 9).roll(360).is(TF_GAP), K(-135, 70, 22, 12).roll(360), K(-140, 114, 19, 10).roll(360), K(-118, 144, 14, 9).roll(348).rough(11, 0), K(-88, 132, 10, 9).roll(352).rough(9, 0), K(-76, 96, 7, 9).roll(360).rough(5, 0), K(-88, 60, 4, 12).roll(360).lift(0), K(-68, 26, 2, 12).roll(364).lift(3), K(-34, 4, 0, 9).roll(360)};
        p.dash(.7f, 0, 4); p.cubes(1.3f); p.dash(1.6f, 0, 4); p.cubes(3.4f); p.charge(4.4f); p.dash(5.5f); p.cubes(6.5f); p.ramp(7.4f, 0, 4); p.charge(8.45f); p.dash(9.45f); p.cubes(10.5f); p.dash(11.4f); p.chamber(13.35f, 0, 3.2f);
        p.cubes(14.45f, 0, 4); p.dash(15.45f); p.charge(16.4f); p.dash(17.4f); p.cubes(18.5f, 0, 4); p.dash(19.45f, 0, 6.5f); p.charge(21.45f); p.cubes(22.45f); p.dash(23.45f); p.ramp(24.45f, 6, 3, 9, 2.2f); p.dash(24.45f, -6, 2.5f); p.charge(25.4f, -6, 2.5f); p.dash(25.4f, 6, 2.5f); p.cubes(26.5f); p.ramp(27.3f, 0, 4);
        p.corrupt(6.0f, 0, 4, 6, 4.4f, 0); p.sweeper(19.98f, 6, 3.6f, 0); p.worm(12.4f, 5, 4, 0); p.firewall(15.0f, 4.5f, 4, 0); p.popup(23.95f, 3.8f, 0); p.trojan(10.5f, 7); p.backdoor(5.15f, 8.2f, 1); p.sludge(6.95f, -4); p.sludge(11.9f, 4); p.sludge(16.9f, -4); p.sludge(20.9f, 4); p.trojan(22.45f, -7);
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
    for (int i = 0; i < N; i++) e[i].in = e[i].out = V3(pl.k[i].x * pl.size, pl.k[i].y * side * pl.size, pl.k[i].z) * M;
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
    // The slow ground inside a bend must stop well short of the middle of the bend
    std::vector<float> tight(count);
    for (int i = 0; i < count; i++) {
        const Sample &a = sample[wrap(i - 5)], &k = sample[i], &b = sample[wrap(i + 5)];
        tight[i] = dot(cross(norm(k.pos - a.pos), norm(b.pos - k.pos)), k.u) / (len(b.pos - a.pos) * .5f);
    }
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
        const int j = int(std::lower_bound(knotAt.begin(), knotAt.end(), at) - knotAt.begin());
        return wrapS(run[std::min(j, R)]);
    };
    features.clear(); hazards.clear(); cubes.clear(); cuts.clear();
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

    for (const Back& c : pl.c) { Cut o{place(c.from), place(c.to), int8_t(c.side * int(side))}; open(o); cuts.push_back(std::move(o)); }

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

void Track::open(Cut& c) {
    const Sample a = at(c.from), b = at(c.to);
    c.half = 270;
    const float out = c.side, slant = .72f, merge = .52f;  // radians between the two ways
    const V3 p0 = surface(a, out * (a.half - c.half - 70)), p1 = surface(b, out * (b.half - c.half - 70));
    const float far = len(p1 - p0) * 1.05f;
    const V3 m0 = (a.f * cosf(slant) + a.r * (out * sinf(slant))) * far, m1 = (b.f * cosf(merge) - b.r * (out * sinf(merge))) * far;
    std::vector<V3> p;
    for (int i = 0; i <= 400; i++) {
        const float t = i / 400.f, t2 = t * t, t3 = t2 * t;
        p.push_back(p0 * (2 * t3 - 3 * t2 + 1) + m0 * (t3 - 2 * t2 + t) + p1 * (3 * t2 - 2 * t3) + m1 * (t3 - t2));
    }
    for (int i = 0; i < 400; i++) c.length += len(p[i + 1] - p[i]);
    const int N = int(c.length / 120) + 1;
    c.sample.resize(N);
    float run = 0;
    for (int i = 0, j = 0; i < N; i++) {
        const float s = c.length * i / (N - 1);
        while (j < 399 && run + len(p[j + 1] - p[j]) < s) { run += len(p[j + 1] - p[j]); j++; }
        Sample& k = c.sample[i];
        k = Sample{};
        k.pos = lerp(p[j], p[j + 1], clampf((s - run) / len(p[j + 1] - p[j]), 0, 1));
        k.half = c.half;
        const float t = i / float(N - 1);
        k.u = norm(lerp(a.u, b.u, smooth(t)));
        // Where it still runs over the road it lies just beneath it
        const Place q = locate(k.pos, wrap(int((t < .5f ? c.from : c.to) / length * n())));
        const Sample main = at(q.s);
        const float beyond = q.lat * out - main.half, on = 1 - smooth(clampf(beyond / 700, 0, 1));
        k.pos += main.u * ((q.up + 4) * -on);
        k.u = norm(lerp(k.u, main.u, on));
    }
    auto edge = [&](int i, float e, bool start, float& s) {  // how far beyond the road's edge one rim of it is
        const Sample& k = c.sample[i];
        const Place q = locate(k.pos + k.r * (e * k.half), wrap(int((start ? c.from : c.to) / length * n())));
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
        for (int i = int(floorf((base + lo) / length * n())); i <= int(floorf((base + hi) / length * n())); i++) sample[wrap(i)].flags |= out < 0 ? TF_DOOR_L : TF_DOOR_R;
        (start ? c.from : c.to) = mid;
    }
    float way = c.to - c.from;
    if (way < 0) way += length;
    for (int i = 0; i < N; i++) c.sample[i].s = wrapS(c.from + way * clampf(float(i - c.in) / (c.out - c.in), 0, 1));
}

bool Track::rail(const Cut& c, int i, int right) const {
    const Sample& k = c.sample[i];
    if (k.flags & (right ? TF_OPEN_R : TF_OPEN_L)) return false;
    for (int j : {i, i + 1}) {  // none where that rim is still over the road
        const Sample& e = c.sample[j];
        const Place q = locate(e.pos + e.r * (right ? e.half : -e.half), e.s == c.from || j < int(c.sample.size()) / 2 ? int(c.from / length * n()) : int(c.to / length * n()));
        const Sample main = at(q.s);
        if (q.lat * c.side < main.half + (c.side < 0 ? main.outL : main.outR) - 5) return false;
    }
    return true;
}

Sample Track::road(const Place& p, float ahead, int door) const {
    int c = p.cut;
    float x = 0;
    if (c >= 0) x = p.j * (cuts[c].length / (cuts[c].sample.size() - 1)) + ahead;
    else if (door >= 0) {
        float d = cuts[door].from - p.s;
        d -= length * floorf(d / length + .5f);
        x = ahead - d + cuts[door].in * (cuts[door].length / (cuts[door].sample.size() - 1));
        if (x > 0) c = door;
    }
    if (c < 0) return at(p.s + ahead);
    const Cut& k = cuts[c];
    const float step = k.length / (k.sample.size() - 1), end = k.out * step;
    if (x > end) return at(k.to + x - end);
    const float q = clampf(x / step, 0, float(k.sample.size() - 1));
    const int i = std::min(int(q), int(k.sample.size()) - 2);
    const Sample &a = k.sample[i], &b = k.sample[i + 1];
    const float t = q - i;
    Sample o = a;
    o.pos = lerp(a.pos, b.pos, t);
    o.f = norm(lerp(a.f, b.f, t));
    o.u = norm(lerp(a.u, b.u, t));
    o.r = cross(o.u, o.f);
    o.bend = lerpf(a.bend, b.bend, t);
    return o;
}

Track::Place Track::locate(V3 p, const Place& was) const {
    auto inside = [&](int c) {
        const Cut& k = cuts[c];
        int best = 0;
        float d = 1e18f;
        for (size_t i = 0; i < k.sample.size(); i++) { const V3 q = p - k.sample[i].pos; if (dot(q, q) < d) { d = dot(q, q); best = int(i); } }
        const Sample& e = k.sample[best];
        const V3 q = p - e.pos;
        Place o;
        o.s = e.s; o.i = int(o.s / length * n()) % n();
        o.lat = dot(q, e.r); o.up = dot(q, e.u);
        o.cut = int8_t(c); o.j = int16_t(best);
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
        for (const Hazard& z : hazards) if (z.kind != HZ_TANKER && hits(z.s - 500, 1000 + (z.kind == HZ_CORRUPT ? z.len : 0))) return false;
        for (const Cube& c : cubes) if (hits(c.s - 350, 700)) return false;
        return true;
    };
    for (const Cut& c : cuts)  // the pay for finding it
        for (int j = 0; j < 4 && data.size() < MAX_DATA; j++) {
            const Sample& k = c.sample[c.in + (c.out - c.in) * (j + 1) / 5];
            data.push_back({k.s, 1e5f, k.pos + k.u * 55, k.u});
        }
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
        if (!(k.flags & (TF_OPEN_L | TF_DOOR_L))) strip(COLS, 0);
        if (!(k.flags & (TF_OPEN_R | TF_DOOR_R))) strip(COLS - 1, COLS + 1);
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
    // Beside a door the ground goes on for a little, and where a wall starts again it has a slope to glance off
    for (int i = 0; i < N; i++) {
        const Sample &k = sample[i], &q = sample[wrap(i + 1)];
        for (int d = 0; d < 2; d++) {
            const int door = d ? TF_DOOR_R : TF_DOOR_L;
            if (!(k.flags & door)) continue;
            const float e = d ? 1.f : -1.f;
            const float a = e * (k.half + (d ? k.outR : k.outL)), b = e * (q.half + (d ? q.outR : q.outL));
            quad(vert(surface(k, a) - k.r * (e * 6)), vert(surface(k, a) + k.r * (e * APRON)), vert(surface(q, b) + q.r * (e * APRON)), vert(surface(q, b) - q.r * (e * 6)));
            bool leaves = false;  // cars that go on along the road only meet it where a backdoor begins
            for (const Cut& c : cuts) { const float d = q.s - c.from; leaves |= fabsf(d - length * floorf(d / length + .5f)) < 1800; }
            if (q.flags & door || !leaves) continue;
            const V3 foot = surface(q, b);
            const uint16_t tip = vert(foot - q.f * 420), top = vert(foot + q.u * WALL), in = vert(foot - q.r * (e * 45)), out = vert(foot + q.r * (e * 45));
            m.tris.push_back({tip, in, top});
            m.tris.push_back({tip, out, top});
        }
    }
    for (const Cut& c : cuts) {
        const int base = int(m.verts.size()), L = int(c.sample.size());
        for (const Sample& k : c.sample) { vert(k.pos - k.r * k.half); vert(k.pos + k.r * k.half); vert(k.pos - k.r * k.half + k.u * CATCH); vert(k.pos + k.r * k.half + k.u * CATCH); }
        for (int i = 0; i + 1 < L; i++) {
            const int a = base + i * 4, b = a + 4;
            if (i >= c.in - 5 && i < c.out + 5) quad(uint16_t(a), uint16_t(a + 1), uint16_t(b + 1), uint16_t(b));
            if (rail(c, i, 0)) quad(uint16_t(a + 2), uint16_t(a), uint16_t(b), uint16_t(b + 2));
            if (rail(c, i, 1)) quad(uint16_t(a + 1), uint16_t(a + 3), uint16_t(b + 3), uint16_t(b + 1));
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
