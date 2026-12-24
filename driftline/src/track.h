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
};
struct Feature {
    FeatureKind kind;
    float s, lat, w, len, h;  // w is half the width
};
enum HazardKind : uint8_t {
    HZ_TANKER,   // a freight carrier that drives round the track with everyone else
    HZ_PRESS,    // a block that slams down on the road
    HZ_SWEEPER,  // a spinning core that crosses from side to side
};
struct Hazard {
    HazardKind kind;
    float s, lat, w, len, h;
    float period, phase;      // seconds. For a tanker, period is its speed
};
struct Cube { float s, lat; V3 pos, up; };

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
struct TrackMesh { std::vector<V3> verts; std::vector<Tri> tris; };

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
    static constexpr int MAX_DATA = 128;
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
    struct Place { int i = 0; float s = 0, lat = 0, up = 0; };
    Place locate(V3 p, int near) const;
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
    void scatter();                      // lays out the modules, once everything else has its place
};
