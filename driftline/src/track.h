// The eight tracks. Each is a short list of knots, from which everything else is made:
// the road, its walls, what you collide with, what you see and the line the bots drive.
#pragma once
#include "common.h"
#include <vector>

constexpr int NUM_TRACKS = 8, NUM_CUPS = 2, LAPS = 3;

enum TrackFlag : uint8_t {
    TF_MAG = 1,      // gravity points into the road, whichever way up it is
    TF_GAP = 2,      // no road here
    TF_OPEN_L = 4,   // no wall on this side: you can fall off
    TF_OPEN_R = 8,
    TF_SPLIT = 16,   // a barrier down the middle. The right half can also be raised
    TF_TUNNEL = 32,  // hoops of light over the road
    TF_DOOR_L = 64,  // there is no wall on this side: a backdoor begins or ends
    TF_DOOR_R = 128,
};
struct Sample {
    V3 pos, f, r, u;
    float half, outL, outR;  // half the road's width, and the rough ground beyond it on each side
    float bowl, lift;        // how far the edges curl up, and how high the right half stands
    float s;                 // distance from the start line
    float line, bend;        // the bots' line across the road, and how sharply it turns (1 / radius, right is positive)
    uint8_t flags;
};
enum FeatureKind : uint8_t {
    FT_DASH, FT_CUBES, FT_RAMP,
    FT_CHARGE,   // a pad that fills the boost meter while a car is on it
    FT_CHAMBER,  // a row of magnetic coils that pulls cars through to top speed
    FT_SLUDGE,   // slow ground on the road itself. Boost carries a car over it, as over the rough ground beside the road
};
struct Feature {
    FeatureKind kind;
    float s, lat, w, len, h;  // w is half the width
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
};
// What the traffic looks like. It appears out of a frame of light at one end of its stretch and goes into another at the other end
enum Look : uint8_t {
    LK_TRAIN,    // an engine and two wagons
    LK_RIG,      // a tractor and its trailer
    LK_RAMP,     // a car carrier with a ramp at the back: there is something on top for whoever drives up
    LK_SERVER,   // a server on the move
    LK_COURIER,  // a small one with something in tow
    NUM_LOOKS
};
struct Build { int parts; float len, w, h, apart; };  // half the length and width of one part, its height, and from one part to the next
constexpr Build BUILDS[NUM_LOOKS] = {{3, 150, 105, 190, 345}, {2, 170, 115, 215, 385}, {1, 520, 190, 115, 0}, {1, 215, 135, 300, 0}, {1, 105, 85, 125, 0}};
struct Hazard {
    HazardKind kind;
    float s, lat, w, len, h;
    float period, phase;      // seconds. For traffic, period is its speed, below 0 if it comes towards the race, and phase how far along it starts
    Look look = LK_TRAIN;     // and for traffic only: this, and the length of its stretch
    float run = 0;
    float fade() const { return fminf(2400, run * .28f); }  // how far it drives while it fades in, and again while it fades out
    static constexpr float THERE = .6f;           // it is solid from this much of it on
    static constexpr int CELLS = 8, WINDOWS = 3;  // of a worm, and of a set of pop-ups
    static constexpr float GATE = 300;            // half the width of the gap in a firewall
    int parts() const { return kind == HZ_WORM ? CELLS : kind == HZ_POPUP ? WINDOWS : kind == HZ_TANKER ? BUILDS[look].parts : 1; }
    // The top of a car carrier: a ramp, a deck, and a lip that throws cars off over its front. How high it is x in front of its middle
    static constexpr float DECK = 115, LIP = 165, UP = -520, FLAT = -70, KICK = 330, END = 520;
    static float deck(float x) { return x < UP || x > END ? 0 : x < FLAT ? DECK * (x - UP) / (FLAT - UP) : x < KICK ? DECK : lerpf(DECK, LIP, (x - KICK) / (END - KICK)); }
    float apart() const { return BUILDS[look].apart; }
    static constexpr float ARM = 34;              // half the width of a rotor's arm
    static float arm(float along, float across) { // how far a place is from the nearest arm of a rotor, measured from its hub
        const float r = sqrtf(along * along + across * across), a = atan2f(across, along) * 3 / (2 * float(M_PI));
        const float off = fabsf(a - floorf(a + .5f)) * 2 * float(M_PI) / 3;
        return off < 1.5f ? r * sinf(off) : r;
    }
};
struct Cube { float s, lat; V3 pos, up; int8_t on = -1; V3 off; };  // on: the traffic that carries it, off: where on it, along, across and up

// A backdoor: a narrow way of its own between two places of the road, through a green gate in the wall.
struct Cut {
    static constexpr float FLARE = 130, FUNNEL = 1300;  // how much wider each side of it is at its ends, and how far the funnel reaches
    float from, to;               // where it leaves the road and comes back
    int8_t side;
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
};

struct Theme {
    uint32_t cold, warm;      // the sky at the horizon, on its two sides
    uint32_t zenith;
    uint32_t road, road2, rough;
    uint32_t left, right;     // the light strips along the two edges
    uint32_t accent;
    uint8_t sky;              // 0 eclipse, 1 gate of light, 2 both, 3 a burning eclipse overhead
    uint8_t city;             // how much is built round the track, 0 to 3
    int8_t key;               // for the music: semitones from A, and which progressions
    uint8_t score;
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
    static constexpr float SPINE = 45;   // half the width of a middle barrier
    int id = 0;
    bool mirror = false;
    float length = 0;
    std::vector<Sample> sample;
    std::vector<Feature> features;
    std::vector<Hazard> hazards;
    std::vector<Cube> cubes;             // Mystery Boxes
    std::vector<Cube> data;              // Data Acceleration Modules
    static constexpr int MAX_DATA = 64, CARRIERS = 6;
    std::vector<Cut> cuts;
    V3 lo, hi;                           // the space it takes up

    void build(int id, bool mirror);
    int n() const { return int(sample.size()); }
    int wrap(int i) const { const int k = i % n(); return k < 0 ? k + n() : k; }
    float wrapS(float s) const { s = fmodf(s, length); return s < 0 ? s + length : s; }
    Sample at(float s) const;                                 // between two samples
    static float height(const Sample& k, float lat);          // of the road's surface above its own frame
    static float spine(const Sample& k);                      // how far the middle barrier has risen, 0 to 1
    V3 surface(const Sample& k, float lat) const { return k.pos + k.r * lat + k.u * height(k, lat); }
    V3 normal(const Sample& k, float lat) const;
    // Where a point is along the track. `near` is the sample it was at before, or -1 to search all of it.
    // In a backdoor, lat and up are measured from that, and s is what it counts as.
    struct Place { int i = 0; float s = 0, lat = 0, up = 0; int8_t cut = -1; int16_t j = 0; };
    Place locate(V3 p, int near) const;
    Place locate(V3 p, const Place& was) const;               // and goes in and out of backdoors
    // The road some way ahead of a place. `door` is the backdoor it means to take, or -1
    Sample road(const Place& p, float ahead = 0, int door = -1) const;
    void collision(TrackMesh& m) const;
    // Offsets across the road where its surface has a corner. Used by both the collision mesh and the model.
    static int columns(const Sample& k, float* lat, float* h);
    static constexpr int COLS = 14;
    static constexpr int COILS = 6;                           // in every chamber
    V3 coil(const Feature& f, const Sample& k, float t, float grow) const {  // a point on one, from its left end to its right
        const float a = lerpf(.42f, float(M_PI) - .42f, t);
        return surface(k, f.lat) - k.r * (cosf(a) * (f.w + 90 + grow)) + k.u * (sinf(a) * (330 + grow));
    }
private:
    void open(Cut& c);                   // lays a backdoor and opens the walls for it
    void mouth(Cut& c, bool in);
    void traffic();                      // sends the city's machines onto every open stretch of road
    void scatter();                      // lays out the modules, once everything else has its place
};
