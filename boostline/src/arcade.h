#pragma once
#include "common.h"

// The pinball side of the arena: where its parts are and what a bumper does to the ball. No physics engine is needed
// for this, so the renderer and the bots use it as well.
namespace arcade {
constexpr int WALL_BUMPERS = 14, BUMPERS = 20, BOOMERS = 2, TARGETS = 3;

// Flat discs of light that only the ball runs into. Each side wall has seven, which fire it at a backboard: one near the ceiling
// in the middle, and on either side of that a low one, a higher one and a low one again by the corner. Six on the floor, two on
// the halfway line and one in front of each corner boost, are a quarter bigger and send it up to just below the ceiling.
constexpr float BUMPER_R = 230, BUMPER_RIM = 1.13f, BUMPER_RISE = 22, LIFT_SIZE = 1.25f, LIFT_RISE = 6;  // the rim is a share of the radius
constexpr float BUMPER_BOOST = 1.8f, BALL_TOP = 6000, BALL_R = 91.25f;
constexpr float LIFT_TOP = field::H - 3 * BALL_R;  // where the middle of the ball turns: one ball short of touching
constexpr float LIFT_KEEP = .5f, LIFT_DRIFT = 450;  // the share of its way along the floor that it keeps, and the least it moves by
inline V3 bumperPos(int i) {
    if (i >= WALL_BUMPERS) {
        constexpr float L[3][2] = {{1900, 0}, {2100, -4800}, {2100, 4800}};
        const float* at = L[(i - WALL_BUMPERS) / 2];
        return {i & 1 ? at[0] : -at[0], at[1], 0};
    }
    constexpr float W[7][2] = {{-5100, 500}, {-3300, 950}, {-1500, 500}, {0, 1950}, {1500, 500}, {3300, 950}, {5100, 500}};
    const float *at = W[i / 2], x = field::halfWidth(at[0]);
    return {i & 1 ? x : -x, at[0], at[1]};
}
inline V3 bumperNormal(int i) {
    if (i >= WALL_BUMPERS) return {0, 0, 1};
    const float y = bumperPos(i).y, s = i & 1 ? -1.f : 1.f;  // beyond the middle third the walls lean in
    return fabsf(y) < field::FLAT ? V3(s, 0, 0) : V3(s * field::SIDE_C, y > 0 ? -field::SIDE_S : field::SIDE_S, 0);
}
inline float bumperSize(int i) { return i < WALL_BUMPERS ? 1 : LIFT_SIZE; }
inline float bumperRise(int i) { return i < WALL_BUMPERS ? BUMPER_RISE : LIFT_RISE; }
// Bumpers and targets work without a touch: once the middle of the ball is over them, or over the eighth more that REACH adds all
// round, with less than its own height between the two
constexpr float REACH = 1.125f, CLOSE = 3 * BALL_R;

// BOOMER: one hangs from the ceiling above each goal
constexpr float BOOMER_TIME = 10, BOOMER_REST = 3 /* before that time starts to run */, BOOMER_WARN = 3, BOOMER_BACK = 15, BOOMER_POWER = 2, BOOMER_REACH = 230;
inline V3 boomerPos(int i) { return {0, (i ? 1 : -1) * (field::Y - 640), field::H - 120}; }

// Three targets on each back wall: one above the crossbar, just below where the bumpers aim, and one on either side of the goal, by the corner. A team
// that sends the ball into all three on the wall it attacks overloads the other one. The one in the middle is a third
// bigger and lies flat on the wall. The others span the rounded edge where the wall meets the corner, and face halfway between the two.
constexpr float TARGET_R = BALL_R * 2.875f * 1.5f, TARGET_MID = 4 / 3.f, TARGET_X = 2004, TARGET_Y = 6786, TARGET_S = .4462f, TARGET_C = .8949f, REBOOT = 3, REBOOT_THROTTLE = .5f;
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
// Each goal has a box in front of it, as in Rematch, that goes up its back wall. The car of the defending team that is
// farthest back in there is its goalkeeper: its boost never runs down, and a ball that it touches in any way sticks to it,
// over the goal line too, until its next flip, which flings the ball the way it flips, or HOLD_TIME is up. With the ball it can fly
// out of the box and is still the goalkeeper, until a wheel touches anything out there. It has two jumps or flips in the air, one to get to the ball and one to throw it.
constexpr float KEEP_X = 1500, KEEP_DEPTH = 2400, KEEP_Z = 1500, KEEP_TOUCH = 55, HOLD_TIME = 6, FLING = 2700;
// Whether a car at p is in it. Any part over the painted line counts, which is KEEP_TOUCH from the car's middle
inline bool inBox(int team, V3 p, float over = KEEP_TOUCH) { return p.x < KEEP_X + over && p.x > -KEEP_X - over && p.z < KEEP_Z + over && (team ? p.y : -p.y) > field::Y - KEEP_DEPTH - over; }
constexpr float NUDGE = 40, NUDGE_MOST = 160;  // uu/s each second that a bot may push itself sideways while it boosts in the air: NUDGE on Rookie and as much again
                                               // with every level, up to 15% of what boost gives, and less the nearer it is to the way the car faces
constexpr float HOME_REFILL = 8;  // boost a second in a car's own half, while it is not using any
constexpr float GROW = 1.35f;  // how much bigger a car is while it has a Boomer
constexpr float AURA_POWER = 1.3f;

// The bumper that a ball at p moving by v sets off within `seconds`, or -1. One that has just been sent off is too fast to do it again
int bumperAt(V3 p, V3 v, float seconds);
// The same, and v becomes its way out. Off a wall: 80% faster, in an arc that meets the backboard halfway between the crossbar
// and the top of the wall, at the end the ball was heading for. Off the floor: up to LIFT_TOP, with half of its old way, so that it comes down somewhere else.
int bumperShot(V3 p, V3& v, float seconds);
}
