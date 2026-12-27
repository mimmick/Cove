#pragma once
#include "common.h"

// The pinball side of the arena: where its parts are and what a bumper does to the ball. No physics engine is needed
// for this, so the renderer and the bots use it as well.
namespace arcade {
constexpr int WALL_BUMPERS = 6, BUMPERS = 12, BOOMERS = 2, TARGETS = 3;

// Flat discs of light that only the ball runs into. Each side wall has three, which fire it at a target on a backboard: one near the ceiling
// in the middle, and a lower one on either side of that. Six on the floor, two on the halfway line and one by each corner, send it up to
// just below the ceiling. All of them send it towards the goal that the team which touched it last attacks.
constexpr float BUMPER_R = 230, BUMPER_RIM = 1.13f, BUMPER_RISE = 22, WALL_SIZE = .9f, LIFT_SIZE = .875f, LIFT_RISE = 6;  // the rim is a share of the radius
constexpr float BUMPER_BOOST = 1.2f, BALL_TOP = 6000, BALL_R = 91.25f;
constexpr float LIFT_TOP = field::H - 3 * BALL_R;  // where the middle of the ball turns: one ball short of touching
constexpr float LIFT_KEEP = .5f, LIFT_DRIFT = 450;  // the share of its way along the floor that it keeps, and the least it moves by
inline V3 bumperPos(int i) {
    if (i >= WALL_BUMPERS) {
        constexpr float L[3][2] = {{1900, 0}, {2100, -4800}, {2100, 4800}};
        const float* at = L[(i - WALL_BUMPERS) / 2];
        return {i & 1 ? at[0] : -at[0], at[1], 0};
    }
    constexpr float W[3][2] = {{-3300, 950}, {0, 1950}, {3300, 950}};
    const float *at = W[i / 2], x = field::halfWidth(at[0]);
    return {i & 1 ? x : -x, at[0], at[1]};
}
inline V3 bumperNormal(int i) {
    if (i >= WALL_BUMPERS) return {0, 0, 1};
    const float y = bumperPos(i).y, s = i & 1 ? -1.f : 1.f;  // beyond the middle third the walls lean in
    return fabsf(y) < field::FLAT ? V3(s, 0, 0) : V3(s * field::SIDE_C, y > 0 ? -field::SIDE_S : field::SIDE_S, 0);
}
// One that has just been hit is tired for a while: it still works, but it is smaller and has another colour, until it cools down
constexpr float TIRED_TIME = 15, TIRED_SIZE = .8f, TIRED_IN = .2f, TIRED_OUT = 3;  // seconds in all, its size, and how long it takes to get there and back
struct Bumpers {
    float rest[BUMPERS] = {};  // seconds until each one is itself again
    uint8_t aim[WALL_BUMPERS] = {1, 1, 1, 1, 1, 1};  // the target that each one shoots at next
    int8_t by = -1;  // the team that touched the ball last, or -1
};
inline float tired(float rest) { return rest <= 0 ? 0 : fminf(1, fminf((TIRED_TIME - rest) / TIRED_IN, rest / TIRED_OUT)); }  // 0 to 1
inline float bumperSize(int i, float rest = 0) { return (i < WALL_BUMPERS ? WALL_SIZE : LIFT_SIZE) * (1 - (1 - TIRED_SIZE) * tired(rest)); }
inline float bumperRise(int i) { return i < WALL_BUMPERS ? BUMPER_RISE : LIFT_RISE; }
// Bumpers and targets work without a touch: once the middle of the ball is over them, or over the eighth more that REACH adds all
// round, with less than its own height between the two, or a fifth of that over those on the floor
constexpr float REACH = 1.125f, CLOSE = 3 * BALL_R, LIFT_CLOSE = 1.4f * BALL_R;

// Boost pads. On the floor, two curves from goal to goal are cut into short pieces with a big pad in each, and a run by either side
// wall joins them at the halfway line, where two more big ones lie. The middle of the field has only small ones. One big pad is halfway
// up each side wall, and those on the ceiling fill the whole tank. Each place here stands for the four that mirror it
constexpr float WALL_PAD_Z = field::H / 2, PAD_IN = 73;  // how far a pad's own place is from its surface
inline V3 padSpot(int i) {
    constexpr float L[10][2] = {{3000, 450}, {2250, 2800},
                                {476, 380}, {930, 760}, {1892, 1780}, {2155, 2280}, {2155, 3320}, {1891, 3820}, {2940, 1000}, {2650, 1450}};
    const float x = i & 1 ? 1 : -1, y = i & 2 ? 1 : -1;
    if (i < WALL_PADS) return {x * L[i / 4][0], y * L[i / 4][1], i < 8 ? PAD_IN : 70};
    if (i < CEILING_PADS) return {x * (field::halfWidth(0) - PAD_IN), 0, WALL_PAD_Z};
    if (i < CEILING_PADS + 2) return {x * L[0][0], 0, field::H - PAD_IN};
    return {x * L[1][0], (i < CEILING_PADS + 4 ? -1 : 1) * L[1][1], field::H - PAD_IN};
}

// BOOMER: one hangs from the ceiling above each goal
constexpr float BOOMER_TIME = 10, BOOMER_REST = 3 /* before that time starts to run */, BOOMER_WARN = 3, BOOMER_BACK = 15, BOOMER_POWER = 2, BOOMER_REACH = 230;
inline V3 boomerPos(int i) { return {0, (i ? 1 : -1) * (field::Y - 640), field::H - 120}; }

// Three targets on each back wall: one above the crossbar, just below where the bumpers aim, and one on either side of the goal, by the corner. A team
// that sends the ball into all three on the wall it attacks overloads the other one. The one in the middle is a third
// bigger and lies flat on the wall. The others span the rounded edge where the wall meets the corner, and face halfway between the two.
constexpr float TARGET_R = BALL_R * 2.875f * 1.5f, TARGET_MID = 4 / 3.f, TARGET_X = 2004, TARGET_Y = 6786, TARGET_S = .4462f, TARGET_C = .8949f, REBOOT = 6, FUEL = 50 /* boost that an overload adds, so that nobody has an empty tank to burn */, REBOOT_THROTTLE = .5f;
inline V3 targetPos(int team, int i) {
    const float x = (i - 1) * TARGET_X, y = i == 1 ? field::Y : TARGET_Y;
    return {x, team ? -y : y, i == 1 ? field::GOAL_Z + 75 + TARGET_R * TARGET_MID : 700};
}
inline V3 targetNormal(int team, int i) { return {(1 - i) * TARGET_S, (team ? 1 : -1) * (i == 1 ? 1 : TARGET_C), 0}; }
inline float targetSize(int i) { return i == 1 ? TARGET_R * TARGET_MID : TARGET_R; }  // out to the rim
inline bool targetAt(int team, int i, V3 p) {
    const V3 d = p - targetPos(team, i), n = targetNormal(team, i);
    const float up = dot(d, n), r = targetSize(i) * REACH;
    return up < BUMPER_RISE + CLOSE && dot(d, d) - up * up < r * r;
}

// A red shot with a Boomer makes the ball dangerous: it demolishes the other team's cars and rolls on. A flip that began less
// than PARRY ago survives it and ends it.
constexpr float DANGER_TIME = 6, DANGER_LEAST = 700, PARRY = .35f;  // seconds, the speed below which it cools off, seconds
// Each goal has a box in front of it, as in Rematch, that is wider at the back wall and goes up nearly to the ceiling. The car of the defending team that is
// farthest back in there is its goalkeeper: its boost never runs down, and a ball that it touches in any way sticks to it,
// over the goal line too, until its next flip, which flings the ball the way it flips, or HOLD_TIME is up. With the ball it can fly
// out of the box and is still the goalkeeper, until a wheel touches anything out there. It has two jumps or flips in the air, one to get to the ball and one to throw it.
constexpr float KEEP_X = 1500 /* half its width at the front */, KEEP_BACK = 2000 /* and at the back */, KEEP_DEPTH = 2550, KEEP_Z = field::H - 3 * BALL_R /* a ball and a half below the ceiling */, KEEP_TOUCH = 55, HOLD_TIME = 6, FLING = 2700;
constexpr float keepX(float off) { return KEEP_BACK - (KEEP_BACK - KEEP_X) / KEEP_DEPTH * off; }  // half its width, `off` in front of the goal line
// Whether a car at p is in it. Any part over the painted line counts, which is KEEP_TOUCH from the car's middle
inline bool inBox(int team, V3 p, float over = KEEP_TOUCH) {
    const float off = field::Y - (team ? p.y : -p.y);
    return off < KEEP_DEPTH + over && p.z < KEEP_Z + over && fabsf(p.x) < keepX(fmaxf(off, 0)) + over;
}
// A team pinch: two cars of a team hit the ball at once from different sides. It leaves faster, and its way is bent by a share of
// what is missing towards the nearest inside corner of the other goal
constexpr float SQUEEZE_BOOST = 1.2f, SQUEEZE_AIM = .3f, SQUEEZE_SPREAD = .55f /* cosine of the least angle between them */, SQUEEZE_CLOSE = 500 /* the least speed at which they close */;
constexpr int SQUEEZE_LATE = 14;  // ticks between the two touches
constexpr float NUDGE = 40, NUDGE_MOST = 160;  // uu/s each second that a bot may push itself sideways while it boosts in the air: NUDGE on Rookie and as much again
                                               // with every level, up to 15% of what boost gives, and less the nearer it is to the way the car faces
constexpr float HOME_REFILL = 8;  // boost a second in a car's own half, while it is not using any
constexpr float GROW = 1.35f;  // how much bigger a car is while it has a Boomer
constexpr float AURA_POWER = 1.3f;

// The bumper that a ball at p moving by v sets off within `seconds`, or -1. One that has just been sent off is too fast to do it again
int bumperAt(V3 p, V3 v, float seconds, const Bumpers& b);
// The same, and v becomes its way out. Off a wall: 20% faster, or just fast enough if that is not, in an arc that meets the target it
// aims at, on the backboard that b.by attacks, or the one that the ball was heading for if nobody has touched it. Off the floor: up to
// LIFT_TOP, with half of its old speed along the floor, turned round if that was the wrong way.
int bumperShot(V3 p, V3& v, float seconds, const Bumpers& b);
}
