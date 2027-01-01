#pragma once
#include "race.h"
#include "tricks.h"

struct Camera { V3 pos; Basis rot; float fov = 90, aspect = 16 / 9.f; };  // fov is across, in degrees
struct Particle { V3 p, v; float size, life, span; uint32_t color; V3 dash; };  // dash: a spark, drawn as a streak this long
constexpr int MAX_PARTICLES = 320;
// Where a car has just been, for the light trails behind it
struct Trail {
    static constexpr int N = 18, TICKS = 1;  // one sample a tick
    V3 p[N], side[N], up[N];
    uint8_t on[N] = {};           // 1 supersonic, 2 boosting, 4 drifting
    uint8_t tier[N] = {};
    int head = 0;                 // the next sample to write
};
// How a car's body moves on its springs and in its stunts. Only for the eye: the physics knows nothing of it.
struct Sway {
    float lift = 0, pitch = 0, roll = 0, vLift = 0, vPitch = 0, vRoll = 0;
    float hover = 0;              // 1 once the wheels have folded flat
    float lean = 0;               // light cycles lean into bends
    Motion air;                   // its tricks
    static constexpr int N = 16, TICKS = 1;  // where both of its sides just were, for ribbons of light in the faster tricks
    V3 tip[N][2];
    int head = 0, tips = 0;
    float flair = 0;              // 1 when a trick has just been landed, then down to 0
    float ignite = 0;             // 1 as a start turbo goes off, then down to 0
    float built = 0, charge = 0;  // the drift: how far it has built up, 0 to 3, and 1 just as it reaches the next colour
    float tow = 0, trail = 0;     // how far out the item behind the car is, and how it swings
    // The way it looks from outside, from the way its physics points
    Basis posed(Basis b, float leant) const {
        if (dot(air.pose.v, air.pose.v) > 0) {
            const V3 f = air.pose({1, 0, 0}), r = air.pose({0, 1, 0});
            const Basis a = b;
            b.f = a.f * f.x + a.r * f.y + a.u * f.z;
            b.r = a.f * r.x + a.r * r.y + a.u * r.z;
            b.u = cross(b.f, b.r);
        }
        if (leant != 0) { b.r = turn(b.r, b.f, leant); b.u = cross(b.f, b.r); }
        return b;
    }
};
struct Shock { V3 at, n; float t = 9, size = 500; uint32_t color = 0; bool clash = false, boom = false; V3 v; static constexpr float LIFE = .7f, FLASH = .3f; };  // clash: a flash of light instead of rings. boom: a cone of voxels that a car bursts through
constexpr int MAX_SHOCKS = 14;

struct Colour { const char* name; uint32_t paint, neon; };
// Once round the colour wheel, a step of about 24 degrees at a time, then two pale ones: enough for sixteen cars that all differ
constexpr Colour COLOURS[] = {{"Red", 0xe0283a, 0xff6a6a}, {"Orange", 0xff7a1a, 0xffa83d}, {"Gold", 0xe0a800, 0xffe45c}, {"Lemon", 0xd2d01e, 0xf8ff6e}, {"Lime", 0x86c81c, 0xc4ff5a}, {"Leaf", 0x2fb52f, 0x84ff78},
                              {"Green", 0x18b86a, 0x7dffb2}, {"Teal", 0x0f9a9a, 0x5cffe0}, {"Sky", 0x1ea2dc, 0x7ad4ff}, {"Cyan", 0x2f7bff, 0x55e6ff}, {"Indigo", 0x4450ee, 0x8f9dff}, {"Violet", 0x7a48f0, 0xb79bff},
                              {"Purple", 0xa436ec, 0xd68cff}, {"Magenta", 0xdc2cc8, 0xff84f2}, {"Pink", 0xf0338c, 0xff7ac4}, {"Rose", 0xc06a8a, 0xffb8c8}, {"White", 0xb8c4e0, 0xe9fbff}};
constexpr int NUM_COLOURS = sizeof COLOURS / sizeof *COLOURS, CYAN = 9;
constexpr int apart(int i) { return (CYAN + i * 7) % NUM_COLOURS; }  // the i-th of a set that is easy to tell apart, beginning with cyan

struct Scene {
    const Race* race;
    Snapshot s;          // already blended between two ticks
    Camera cam;
    int car = 0;         // the one this view belongs to
    const uint8_t* colour;
    const Trail* trails;
    const Particle* parts;
    int numParts;
    const Shock* shocks;
    const Sway* sway;
    float time;
    float aloft = 0;     // from 0 to 1 while that one flies: the light around it steps back
    int views = 1;       // how many share the screen: less is drawn far away when it is split
    bool showCars = true;
    bool crt = false;    // with the lines of an old screen
};
constexpr uint32_t rgba(uint32_t rgb, int a = 255) {
    return (rgb >> 16 & 255) | (rgb & 0xff00) | (rgb & 255) << 16 | uint32_t(a) << 24;
}
inline uint32_t mix(uint32_t a, uint32_t c, float t) {
    uint32_t o = 0;
    for (int s = 0; s < 24; s += 8) o |= uint32_t(lerpf(float(a >> s & 255), float(c >> s & 255), t)) << s;
    return o;
}
constexpr uint32_t C_INK = 0x14122b, C_WHITE = 0xffffff, C_YELLOW = 0xffd21f;
// The start turbo has colours of its own: the engine too low, a good start, a perfect one with the second colour in it, and too much
constexpr uint32_t REV[4] = {0xffe9b0, 0x9dff2e, 0xff3fd0, 0xff3a4a}, REV_GOLD = 0xffc21f;
constexpr uint32_t TIER[4] = {0x9fc8ff, 0x55e6ff, 0xffa83d, 0xff4fa8};  // drift sparks, by how far it has built up

namespace gfx {
void prepare();                    // starts building the cars and items on another thread
bool init(int hdr = 0);             // needs a current GL ES 2 context, waits for the models. hdr: 0 a normal picture, 1 HLG for an OLED, 2 for a mini-LED
void buildTrack(const Track& t);   // makes the model of a track. Slow, needs no context, runs on the loading thread
void useTrack();                   // sends it to the GPU and frees the copy. Rendering thread
bool hasTrack();
void begin(int w, int h, uint32_t background);
void scene(const Scene& s);
void sky(const Camera& cam);       // only the sky, behind a menu
bool project(const Camera& cam, V3 p, float& x, float& y);  // where a point is in the current area
// Everything after this goes to one part of the screen. x, y, w and h are in 1280x720. Interface
// drawing there covers a space of W by H, whatever the real resolution is.
void area(float x, float y, float w, float h, float W, float H);
void rect(float x, float y, float w, float h, uint32_t color, float skew = 0);
void corners(int alpha);            // of an old screen
void vignette(uint32_t rgb, int alpha, float deep = .35f);  // deep: how far it reaches in, as a share of the height  // darkens or colours the edges of the screen
float text(float x, float y, float size, uint32_t color, const char* s, int align = 0);  // align: 0 left, 1 centre, 2 right
float textWidth(float size, const char* s);
void quad(const V3* corners, uint32_t color);  // top left, top right, bottom left, bottom right
void line(float x0, float y0, float x1, float y1, float w, uint32_t color);
void arc(float cx, float cy, float r0, float r1, float from, float to, uint32_t color);
void end();                        // draws the interface so far
void done();                       // after the last thing in a frame
// One car on its own, drawn over a finished interface
void preview(int body, int colour, float angle, float x, float y, float w, float h, bool boosting = false, float hover = 0);
}
