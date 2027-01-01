// The sixteen tracks. Each is a short list of corners, from which everything else is made:
// the road, its walls, what you collide with, what you see and the line the bots drive.
#pragma once
#include "common.h"
#include <vector>

constexpr int NUM_TRACKS = 16, NUM_CUPS = 4, LAPS = 3;

enum TrackFlag : uint8_t {
    TF_MAG = 1,      // gravity points into the road, whichever way up it is
    TF_GAP = 2,      // no road here
    TF_OPEN_L = 4,   // no wall on this side: you can fall off
    TF_OPEN_R = 8,
    TF_TUNNEL = 32,  // hoops of light over the road
    TF_DOOR_L = 64,  // there is no wall on this side: another way begins or ends
    TF_DOOR_R = 128,
};
struct Sample {
    V3 pos, f, r, u;
    float half, outL, outR;  // half the road's width, and the rough ground beyond it on each side
    float bowl;              // how far the edges curl up
    float rim;               // and how far the one outside a bend does besides: below 0 the left one, above 0 the right one
    float s;                 // distance from the start line
    float line, bend;        // the bots' line across the road, and how sharply it turns (1 / radius, right is positive)
    uint8_t flags;
    bool curls() const { return bowl > 1 || rim > 1 || rim < -1; }
};
enum FeatureKind : uint8_t {
    FT_DASH, FT_CUBES, FT_RAMP,
    FT_CHARGE,   // a pad that fills the boost meter while a car is on it
    FT_CHAMBER,  // a row of magnetic coils that pulls cars through to top speed
    FT_SLUDGE,   // slow ground on the road itself. Boost carries a car over it, as over the rough ground beside the road
    FT_KICK,     // a pad near the edge that throws a car up into the air, for a trick
    FT_BELT,     // a moving floor. h: how fast it runs, below 0 against the race
};
// Some things change every time the leader starts another lap: `lap` counts from 0, `age` is how long ago that was in seconds
struct Turnover {
    int lap = 0;
    float age = 99;
    static constexpr float TURN = 1.1f;                        // how long the change takes
    float turned() const { return smooth(age / TURN); }
};
struct Feature {
    FeatureKind kind;
    float s, lat, w, len, h;           // w is half the width. On another way than the road, s counts from the beginning of that
    int8_t way = -1;                   // which of the cuts it lies in
    uint8_t laps = 7;                  // in which laps it is there: a bit for each
    float swing = 0, period = 1;       // it slides from side to side
    float other = 0;                   // in the second lap it lies this much further to the right
    float here(float clock, const Turnover& p) const {            // where across the road it is just now
        const bool now = p.lap & 1, was = p.lap > 0 && !now;
        return lat + other * lerpf(was, now, p.turned()) + (swing ? swing * sinf(clock * 2 * float(M_PI) / period) : 0);
    }
    float there(const Turnover& p) const { return present(laps, p); }  // 0 to 1
    static float present(int laps, const Turnover& p) { return lerpf(laps >> (p.lap ? p.lap - 1 : 0) & 1, laps >> p.lap & 1, p.turned()); }
    float run(const Turnover& p) const { return other == 0 ? h : h * (1 - 2 * lerpf(p.lap > 0 && !(p.lap & 1), p.lap & 1, p.turned())); }  // a belt that turns round
    bool moves() const { return swing != 0 || (other != 0 && kind != FT_BELT); }
};
enum HazardKind : uint8_t {
    HZ_TANKER,   // the city's own traffic: machines that drive along a stretch of road, on the right with the race and on the left against it
    HZ_PRESS,    // a block that slams down on the road
    HZ_SWEEPER,  // a spinning core that crosses from side to side
    HZ_FIREWALL, // a wall of light over the whole road, with a gap that slides across
    HZ_WORM,     // a chain of virus cells that winds over the road
    HZ_CORRUPT,  // a sector that breaks up and heals: while it is broken it infects whoever drives over it
    HZ_POPUP,    // three windows that spring up out of the road, one after another
    HZ_TROJAN,   // looks like a Mystery Box. It is not
    HZ_ROTOR,    // a hub with three long arms that sweep round just above the road
    HZ_SLIDER,   // a wide ramp that rides from one side of the road to the other
    HZ_RING,     // a broken ring that turns round the whole road. It only looks dangerous
    HZ_LIFT,     // a ramp on a piston: it shoots up out of the road, waits, and sinks back
    HZ_FLAP,     // a wide plate that swings up on a hinge, like half a drawbridge
    HZ_TILT,     // a long deck that rocks from side to side, with a lip at its end
    HZ_HAMMER,   // a weight on a long arm that swings across the road
    HZ_WIPER,    // three arms that turn in a slot across the road, and come down on one side after the other
    HZ_DIE,      // a cube as high as a truck that tumbles from one side to the other
    HZ_BALL,     // it bounces its way across, and there is room under it when it is up
    NUM_HAZARDS
};
constexpr bool platform(HazardKind k) { return k == HZ_SLIDER || (k >= HZ_LIFT && k <= HZ_TILT); }  // what cars can stand on

// What the traffic looks like
enum Look : uint8_t {
    LK_TRAIN,    // an engine and two wagons
    LK_RIG,      // a tractor and its trailer
    LK_RAMP,     // a car carrier with a ramp at the back: there is something on top for whoever drives up
    LK_SERVER,   // a server on the move
    LK_COURIER,  // a small one with something in tow
    LK_ROLLER,   // one enormous wheel, and nothing else
    LK_STRIDER,  // it walks on two rows of stilts, with room to drive through underneath
    LK_SWARM,    // four little ones that weave about behind each other
    NUM_LOOKS
};
struct Build { int parts; float len, w, h, apart; };  // half the length and width of one part, its height, and from one part to the next
constexpr float PLATE = 1.48f;  // the ramps that slide and rise are this much larger than their models
constexpr float BIG = 1.776f;   // the machines are modelled at a car's scale and stand on the road this much larger
constexpr Build BUILDS[NUM_LOOKS] = {{3, 150 * BIG, 105 * BIG, 190 * BIG, 345 * BIG}, {2, 170 * BIG, 115 * BIG, 215 * BIG, 385 * BIG}, {1, 520 * BIG, 190 * BIG, 115 * BIG, 0}, {1, 215 * BIG, 135 * BIG, 300 * BIG, 0}, {1, 105 * BIG, 85 * BIG, 125 * BIG, 0},
    {1, 150 * BIG, 80 * BIG, 300 * BIG, 0}, {1, 200 * BIG, 240 * BIG, 330 * BIG, 0}, {4, 62 * BIG, 58 * BIG, 72 * BIG, 215 * BIG}};
constexpr float LEGROOM = 150 * BIG;  // half the room between a strider's legs
// What cars can drive over that moves: a ramp, a deck, and a lip that throws them off over its front. How high it is at four
// places along it, and half its width
struct Deck {
    float w, x[4], z[4];
    float top(float at) const {
        if (at < x[0] || at > x[3]) return 0;
        const int j = at < x[1] ? 0 : at < x[2] ? 1 : 2;
        return z[j] + (z[j + 1] - z[j]) * (at - x[j]) / (x[j + 1] - x[j]);
    }
};
constexpr Deck DECKS[4] = {{190 * PLATE, {-520 * PLATE, -70 * PLATE, 330 * PLATE, 520 * PLATE}, {0, 115 * PLATE, 115 * PLATE, 165 * PLATE}},  // a slider and a lift
                           {640, {-800, -300, 200, 640}, {0, 72, 150, 232}},                                                  // a flap
                           {430, {-980, -280, 420, 760}, {-110, 95, 95, 128}},                                                // what rocks. Its foot stays under the road however it leans
                           {190 * BIG, {-520 * BIG, -70 * BIG, 330 * BIG, 520 * BIG}, {0, 115 * BIG, 115 * BIG, 165 * BIG}}};  // a car carrier
struct Hazard {
    HazardKind kind;
    float s, lat, w, len, h;
    float period, phase;      // seconds. For traffic, period is its speed, below 0 if it comes towards the race, and s is where it is as the race starts
    Look look = LK_TRAIN;
    int8_t way = -1;          // as in Feature
    uint8_t laps = 7;
    static constexpr float THERE = .6f;           // it is solid from this much of it on
    static constexpr int CELLS = 8, WINDOWS = 3;  // of a worm, and of a set of pop-ups
    static constexpr float GATE = 300;            // half the width of the gap in a firewall
    int parts() const { return kind == HZ_WORM ? CELLS : kind == HZ_POPUP ? WINDOWS : kind == HZ_TANKER ? BUILDS[look].parts : 1; }
    static constexpr float DECK = 115 * BIG, UP = -520 * BIG, END = 520 * BIG;                           // of a car carrier
    static constexpr float PIVOT = 1320, SWING = 1150, SLIDE = 620, LEAN = .5f, SINK = 262;  // how high a hammer hangs, how long its arm is, how far it runs along its beam and how far it leans, and how far down a lift goes
    bool rides() const { return kind == HZ_TANKER || platform(kind); }                                   // it is somewhere else all the time
    bool carries() const { return platform(kind) || (kind == HZ_TANKER && look == LK_RAMP); }            // and cars can drive up it
    int deck() const { return kind == HZ_FLAP ? 1 : kind == HZ_TILT ? 2 : kind == HZ_TANKER ? 3 : 0; }  // which of the DECKS it is
    float apart() const { return BUILDS[look].apart; }
    static constexpr float ARM = 34;              // half the width of a rotor's arm
    static float arm(float along, float across) { // how far a place is from the nearest arm of a rotor, measured from its hub
        const float r = sqrtf(along * along + across * across), a = atan2f(across, along) * 3 / (2 * float(M_PI));
        const float off = fabsf(a - floorf(a + .5f)) * 2 * float(M_PI) / 3;
        return off < 1.5f ? r * sinf(off) : r;
    }
};
struct Cube { float s, lat; V3 pos, up; int8_t on = -1; V3 off; int8_t way = -1; };  // on: the traffic that carries it, off: where on it, along, across and up

// Another way between two places of the road, through an opening in its wall. A backdoor is narrow and hidden behind a
// green gate. A route is nearly a road of its own: beside the other one, above it, or on its side.
struct Cut {
    static constexpr float FLARE = 130, FUNNEL = 1300, WIDE = 170, LONG = 2600;  // how much wider each side of it is at its ends, and how far the funnel reaches: of a route, and of a backdoor
    float from, to;               // where it leaves the road and comes back
    int8_t side;
    bool route = false;
    uint8_t laps = 7;             // in which laps its gate is open. Whoever is inside always gets out
    float length = 0, half = 0;
    int in = 0, out = 0;          // the samples at which it has left the road, and meets it again
    std::vector<Sample> sample;   // their s is the place on the road that they count as
    // Where it opens into the road: one smooth sheet of ground from the road's edge to the sample `join`, and a rail
    // on each side of it that begins exactly where the road's wall ends. Nothing stands in between.
    struct Mouth {
        static constexpr int ROWS = 7;
        int first = 0, last = 0;  // the road's samples between which it has no wall
        int join = 0;
        std::vector<V3> p;        // ROWS + 1 rows from the road outwards, each with last - first + 1 points along the road
        int cols() const { return last - first; }
        V3 at(int row, int col) const { return p[row * (cols() + 1) + col]; }
    } mouth[2];                   // the way in, and the way out
    std::vector<V3> rail[2];      // its left and its right one, from wall's end to wall's end. The physics keeps cars off them
    float step() const { return length / (sample.size() - 1); }
    float quick = 1;              // how much faster its floor runs, which makes up for a longer way round
    bool open(const Turnover& p) const { return laps >> p.lap & 1; }
};

struct Theme {
    uint32_t cold, warm;      // the sky at the horizon, on its two sides
    uint32_t zenith;
    uint32_t road, road2, rough;
    uint32_t left, right;     // the light strips along the two edges
    uint32_t accent;
    uint8_t sky;              // 0 eclipse, 1 gate of light, 2 both, 3 a burning eclipse overhead
    uint8_t city;             // how much is built round the track, 0 to 3
};
struct TrackInfo { const char* name; const char* about; int stars; };
extern const TrackInfo TRACKS[NUM_TRACKS];
extern const char* const CUPS[NUM_CUPS];
extern const Theme THEMES[NUM_TRACKS];

struct Tri { uint16_t a, b, c; };
// What is solid. The walls along the edges are apart: they stop a car, but its wheels do not feel them
// The road and the backdoors come first in `tris`, wound so that their normals point down, then what stands on them.
struct TrackMesh {
    std::vector<V3> verts;
    std::vector<Tri> tris, walls;
    int floor = 0;                   // how many of the first ones are ground
    std::vector<int16_t> beside;     // for every wall, the sample it stands at
};

struct Track {
    static constexpr float STEP = 160;   // about this far between samples
    static constexpr float WALL = 90, CATCH = 900;  // how high walls look, and how high they catch a car
    static constexpr float KERB = 46;    // width of the light strip along each edge
    int id = 0;
    bool mirror = false;
    float length = 0;
    std::vector<Sample> sample;
    std::vector<Feature> features;
    std::vector<Hazard> hazards;
    std::vector<Cube> cubes;             // Mystery Boxes
    std::vector<Cube> data;              // Data Acceleration Modules
    static constexpr int MAX_DATA = 96, CARRIERS = 14;
    std::vector<Cut> cuts;
    // The two rails that the traffic runs on, with the race and against it, all the way round. They lead past
    // whatever stands on the road, or over it
    struct Rail { float lat, up; };
    std::vector<Rail> rail[2];
    Rail lane(bool against, float s) const;
    V3 lo, hi;                           // the space it takes up

    void build(int id, bool mirror);
    int n() const { return int(sample.size()); }
    int wrap(int i) const { const int k = i % n(); return k < 0 ? k + n() : k; }
    float wrapS(float s) const { if (s >= 0 && s < length) return s; s = fmodf(s, length); return s < 0 ? s + length : s; }
    Sample at(float s) const;                                 // between two samples
    static float height(const Sample& k, float lat);          // of the road's surface above its own frame
    V3 surface(const Sample& k, float lat) const { return k.pos + k.r * lat + k.u * height(k, lat); }
    V3 normal(const Sample& k, float lat) const;
    // A ramp stands on two ends of the road, which may not lie in one plane, but its top always does: both its sides rise the same way
    struct Wedge { V3 foot[2], end[2], top[2], rise; };       // left and right: where it begins, and below and at its upper edge
    Wedge ramp(const Feature& f) const;
    // Where a point is along the track. `near` is the sample it was at before, or -1 to search all of it.
    // In a backdoor, lat and up are measured from that, and s is what it counts as.
    struct Place { int i = 0; float s = 0, lat = 0, up = 0; int8_t cut = -1; int16_t j = 0; float d = 0; };  // d: how far along the cut
    Place locate(V3 p, int near) const;
    Place locate(V3 p, const Place& was) const;               // and goes in and out of backdoors
    // The road some way ahead of a place. `door` is the backdoor it means to take, or -1
    Sample road(const Place& p, float ahead = 0, int door = -1) const;
    Sample on(int way, float s) const;                        // on the road (-1), or s along one of the cuts
    float ahead(const Place& p, int way, float s) const;      // how far in front of a place something is, or very far if it is on another way
    void collision(TrackMesh& m) const;
    // Offsets across the road where its surface has a corner. Used by both the collision mesh and the model.
    static int columns(const Sample& k, float* lat, float* h);
    static constexpr int COLS = 13;
    static constexpr int COILS = 6;                           // in every chamber
    V3 coil(const Feature& f, const Sample& k, float t, float grow) const {  // a point on one, from its left end to its right
        const float a = lerpf(.42f, float(M_PI) - .42f, t);
        return surface(k, f.lat) - k.r * (cosf(a) * (f.w + 90 + grow)) + k.u * (sinf(a) * (330 + grow));
    }
private:
    void open(Cut& c, const std::vector<V3>& p, const std::vector<int>& near, const std::vector<float>& roll);  // lays a cut along some points and opens the walls for it
    void mouth(Cut& c, bool in);
    void traffic();                      // lays the rails and sends the city's machines round the track
    void scatter();                      // lays out the modules, once everything else has its place
};
