#pragma once
#include "physics.h"

struct Camera { V3 pos; Basis rot; float fov = 100; };
struct Particle { V3 p, v; float size, life, span; uint32_t color; };
constexpr int MAX_PARTICLES = 256;
struct Scene {
    Snapshot s;          // already blended between two ticks
    Camera cam;
    const Particle* parts;
    int numParts;
    float time;
    bool ballHidden;
    float wheelSpin[MAX_CARS];
};
constexpr uint32_t rgba(uint32_t rgb, int a = 255) {
    return (rgb >> 16 & 255) | (rgb & 0xff00) | (rgb & 255) << 16 | uint32_t(a) << 24;
}
constexpr uint32_t C_BLUE = 0x2f7bff, C_ORANGE = 0xff7a1a, C_INK = 0x14122b, C_WHITE = 0xffffff, C_YELLOW = 0xffd21f;

namespace gfx {
bool init();                       // needs a current GL ES 2 context
void begin(int w, int h, uint32_t background);
void scene(const Scene& s);
// Interface drawing, in a 1280x720 space whatever the real resolution is
void rect(float x, float y, float w, float h, uint32_t color, float skew = 0);
float text(float x, float y, float size, uint32_t color, const char* s, int align = 0);  // align: 0 left, 1 centre, 2 right
void arc(float cx, float cy, float r0, float r1, float from, float to, uint32_t color);
void end();
// One car on its own, drawn over a finished interface
void preview(int body, int team, float angle, float x, float y, float w, float h, bool boosting = false);
}
