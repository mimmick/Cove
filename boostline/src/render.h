#pragma once
#include "physics.h"

struct Camera { V3 pos; Basis rot; float fov = 100, aspect = 16 / 9.f; };  // fov is across, in degrees
struct Particle { V3 p, v; float size, life, span; uint32_t color; };
constexpr int MAX_PARTICLES = 256;
// Where a car has just been, for the light trails behind it
struct Trail {
    static constexpr int N = 26, TICKS = 3;  // one sample every three ticks: 0.65 s, and a third of it while the car is overloaded
    static constexpr float wide(int body) { return slim(body) ? 9 : 33; }
    V3 p[N], side[N], up[N];
    uint8_t on[N] = {};           // 1 supersonic, 2 boosting
    int head = 0;                 // the next sample to write
};
// Where the ball has just been. The faster it went there, the brighter the tail that it draws behind it.
struct BallTail {
    static constexpr int N = 22, TICKS = 2;
    V3 p[N];
    float fast[N] = {};  // 0 to 1
    int head = 0;
    static float heat(V3 vel) { return clampf((len(vel) - 1700) / 2300, 0, 1); }
};
// A shock wave where wheels met the ball. It wraps round the ball and travels with it.
struct Pulse {
    V3 at, n;               // where, relative to the ball if on it, and the direction the surface faces
    float t = 9;            // seconds since it began
    bool onBall = false;
    uint32_t color = 0x7dffb2;
    static constexpr float LIFE = .85f;
};
constexpr int MAX_PULSES = 6;
constexpr uint32_t C_CHARGE = 0x3dff7a;  // boost that fills up by itself, green like a battery
constexpr uint32_t C_RESET = 0x7dffb2;  // the flip reset colour
constexpr uint32_t C_PINCH = 0x8dff2e, C_BOOMER = 0xff2f6d, C_BUMPER = 0xff4fd8, C_LIFT = 0x35f0ff, C_TIRED = 0xff8a00, C_PULSE = 0xb95cff, C_KEEP = 0xb05cff, C_TARGET = 0xe9ff4a, C_FAULT = 0xff3b30, C_MARK = 0xff1f2d;
constexpr uint32_t C_HIT[5] = {0xffffff, 0xff3346, 0xb14cff, 0xffd02e, 0x2bf5ff};  // by HitKind
// The colour that a shot leaves on a car or on the ball. It fades from 1 to 0.
struct Flash { float t = 0; uint32_t color = 0; };
// Where a pinched ball is about to land
struct Mark { V3 at, n; float left = 0, whole = 1; };  // seconds to go, and at the start. Nothing shows at 0
// How a car's body sits on its springs. Only for the eye: the physics and the hitbox know nothing of it.
struct Sway { float lift = 0, pitch = 0, roll = 0, vLift = 0, vPitch = 0, vRoll = 0, lean = 0; };
// The lights of the arena take a colour from the plane where p.y * slope + from is 0, and all of it where that is 1
struct Flare { uint32_t color = 0; float power = 0, much = 0, slope = 0, from = 0; };
struct Scene {
    Flare flare;
    Snapshot s;          // already blended between two ticks
    Camera cam;
    int car = 0;         // the one this view belongs to
    float seek = 0;      // how clearly the arrow next to it that points to the ball shows, 0 to 1
    const Trail* trails;
    const Particle* parts;
    int numParts;
    float time;
    bool ballHidden;
    const Pulse* pulses;
    const Flash* flash;   // one for each car
    const BallTail* tail;
    bool keepers = false;  // whether the goals have boxes
    const float* bumped;  // for each bumper, 1 when the ball has just hit it, then falling to 0
    Mark mark;
    float pinched = 0;    // the same for a pinch
    CarBits charged = 0;  // cars holding a flip from the ball
    uint32_t ballHue = 0xffffff;
    float mood = 0;       // 1 while there is no gravity
    float waveT = 9;      // seconds since it went, and where from
    V3 waveAt;
    float wheelSpin[MAX_CARS];
    const Sway* sway;
};
constexpr uint32_t rgba(uint32_t rgb, int a = 255) {
    return (rgb >> 16 & 255) | (rgb & 0xff00) | (rgb & 255) << 16 | uint32_t(a) << 24;
}
constexpr uint32_t C_BLUE = 0x2f7bff, C_ORANGE = 0xff7a1a, C_INK = 0x14122b, C_WHITE = 0xffffff, C_YELLOW = 0xffd21f;
constexpr uint32_t NEON[2] = {0x55e6ff, 0xffa83d};  // light strips and trails, by team

namespace gfx {
void prepare();                    // starts building the models on another thread
void arena(int k);                 // which one to show. It is built on another thread and appears when it is ready
bool init(int hdr = 0);                       // needs a current GL ES 2 context, waits for the models
void warm();                       // draws one picture of a match that nobody sees, see there
void begin(int w, int h, uint32_t background);
void scene(const Scene& s);
void sky(const Camera& cam);         // only the sky, behind a menu
// Everything after this goes to one part of the screen. x, y, w and h are in 1280x720. Interface
// drawing there covers a space of W by H, whatever the real resolution is.
void area(float x, float y, float w, float h, float W, float H);
void rect(float x, float y, float w, float h, uint32_t color, float skew = 0);
void vignette(uint32_t rgb, int alpha);  // darkens or colours the edges of the screen
float text(float x, float y, float size, uint32_t color, const char* s, int align = 0);  // align: 0 left, 1 centre, 2 right
float textWidth(float size, const char* s);
void quad(const V3* corners, uint32_t color);  // top left, top right, bottom left, bottom right
void arc(float cx, float cy, float r0, float r1, float from, float to, uint32_t color);
void end(bool backdrop = false);                        // draws the interface so far
// One car on its own, drawn over a finished interface
void preview(int body, int team, float angle, float x, float y, float w, float h, bool boosting = false);
}
