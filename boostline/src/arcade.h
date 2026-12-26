#pragma once
#include "common.h"

// The pinball side of the arena: where its parts are and what a bumper does to the ball. No physics engine is needed
// for this, so the renderer and the bots use it as well.
namespace arcade {
constexpr int WALL_BUMPERS = 4, BUMPERS = 6, BOOMERS = 2, TARGETS = 3;

// Low domes of light that only the ball runs into. Four are low on the flat part of the side walls and fire it at a backboard.
// Two are on the halfway line, one on either side of the centre spot, and send it up to just below the ceiling.
constexpr float BUMPER_R = 230, BUMPER_RISE = 80, BUMPER_Z = 500, BUMPER_Y = 1500, LIFT_X = 1900;
constexpr float BUMPER_BALL = (BUMPER_R * BUMPER_R + BUMPER_RISE * BUMPER_RISE) / (2 * BUMPER_RISE);  // the sphere a dome is cut from
constexpr float BUMPER_BOOST = 1.8f, BALL_TOP = 6000, BALL_R = 91.25f;
constexpr float LIFT_TOP = field::H - 3 * BALL_R;  // where the middle of the ball turns: one ball short of touching
constexpr float LIFT_KEEP = .3f, LIFT_DRIFT = 90;  // the share of its way along the floor that it keeps, and the least it moves by
inline V3 bumperPos(int i) {
    if (i >= WALL_BUMPERS) return {i & 1 ? LIFT_X : -LIFT_X, 0, 0};
    return {i & 1 ? field::X : -field::X, i & 2 ? BUMPER_Y : -BUMPER_Y, BUMPER_Z};
}
inline V3 bumperNormal(int i) { return i >= WALL_BUMPERS ? V3(0, 0, 1) : V3(i & 1 ? -1 : 1, 0, 0); }

// BOOMER: one hangs from the ceiling above each goal
constexpr float BOOMER_TIME = 10, BOOMER_WARN = 3, BOOMER_BACK = 15, BOOMER_POWER = 2, BOOMER_REACH = 230;
inline V3 boomerPos(int i) { return {0, (i ? 1 : -1) * (field::Y - 640), field::H - 120}; }

// Three targets on each back wall: one above the crossbar, where the bumpers aim, and one on either side of the goal. A team
// that sends the ball into all three on the wall it attacks overloads the other one. A near miss counts.
constexpr float TARGET_R = BALL_R * 1.4375f, TARGET_NEAR = 40, REBOOT = 3, REBOOT_THROTTLE = .5f;
inline V3 targetPos(int team, int i) {
    const float x = (i - 1) * 1500.f, y = field::Y - 45 - (i == 1 ? 0 : field::END_TAN * (1500 - field::BEND));
    return {x, team ? -y : y, i == 1 ? (field::GOAL_Z + field::H) / 2 : 700};
}

// A red shot with a Boomer makes the ball dangerous: it demolishes the other team's cars and rolls on. A flip that began less
// than PARRY ago survives it and ends it.
constexpr float DANGER_TIME = 6, DANGER_LEAST = 700, PARRY = .35f;  // seconds, the speed below which it cools off, seconds
// Each goal has a box in front of it, as in Rematch, that goes up its back wall. The car of the defending team that is
// farthest back in there is its goalkeeper: its boost never runs down, and a ball that it touches sticks to it, over the goal
// line too, until it flips, which flings the ball the way it flips, it leaves the box or HOLD_TIME is up.
constexpr float KEEP_X = 1500, KEEP_DEPTH = 1560, KEEP_Z = 1500, HOLD_TIME = 4, FLING = 2700;
inline bool inBox(int team, V3 p, float over = 0) { return p.x < KEEP_X + over && p.x > -KEEP_X - over && p.z < KEEP_Z + over && (team ? p.y : -p.y) > field::Y - KEEP_DEPTH - over; }
constexpr float GROW = 1.35f;  // how much bigger a car is while it has a Boomer
constexpr float AURA_POWER = 1.3f;

// The bumper that a ball at p moving by v runs into within `seconds`, or -1
int bumperAt(V3 p, V3 v, float seconds);
// The same, and v becomes its way out. Off a wall: 80% faster, in an arc that meets the backboard halfway between the crossbar
// and the top of the wall, at the end the ball was heading for. Off the floor: up to LIFT_TOP, with a little of its old way.
int bumperShot(V3 p, V3& v, float seconds);
}
