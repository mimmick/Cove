// The tricks: a library of clips that is worked out once as the game starts, and what picks, warps and joins them while a
// car is in the air. Only for the eye. The physics says when a trick begins, what the stick asked for and when the car
// will be down again.
#pragma once
#include "physics.h"

struct Quat {
    float w = 1; V3 v;
    Quat operator*(const Quat& o) const { return {w * o.w - dot(v, o.v), o.v * w + v * o.w + cross(v, o.v)}; }
    Quat operator~() const { return {w, -v}; }
    V3 operator()(V3 p) const { const V3 t = cross(v, p) * 2.f; return p + t * w + cross(v, t); }
};
Quat quat(V3 r);        // from an axis as long as the angle, in radians
V3 angle(const Quat& q);  // and back, by the shorter way

enum Ask : uint8_t { ASK_NONE = 1, ASK_SIDE = 2, ASK_FRONT = 4, ASK_BACK = 8, ASK_FRONT_SIDE = 16, ASK_BACK_SIDE = 32 };
inline Ask asked(int side, int pitch) { return pitch > 0 ? side ? ASK_BACK_SIDE : ASK_BACK : pitch < 0 ? side ? ASK_FRONT_SIDE : ASK_FRONT : side ? ASK_SIDE : ASK_NONE; }

// How one car moves in the air
struct Motion {
    Quat pose;               // from the way its physics points: forward, right and up
    int8_t clip = -1, way = 1;
    uint8_t seen = 0;        // the last trick it took notice of
    uint8_t last[4] = {255, 255, 255, 255};  // clips it did lately, which it would rather not do again
    float at = 0, rate = 0;  // how far into the clip, 0 to 1, and how fast that goes
    // What is left of the way it moved before the clip took over. It dies away by itself, so that one trick runs on into another
    V3 rest, restV;
    V3 spin;                 // how the pose turns, in radians a second
    float whip = 0, whipV = 0, dip = 0, dipV = 0;  // the stick swings the tail out and tips the nose, in any trick and without one
    void step(const Kart& k, float side, float pitch, uint32_t& rng);
};

namespace tricks {
constexpr int MAX = 64, FRAMES = 32;
void prepare();              // works out every clip
int count();
const char* name(int clip);
int asks(int clip);          // for which directions of the stick
bool fits(int clip, int stunt);
int match(const Motion& m, const Kart& k, uint32_t& rng, float& at);  // the clip, and where in it, that runs on best from how the car moves now
}
