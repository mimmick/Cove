#pragma once
#include "common.h"

// The pinball side of the arena: where its parts are and what a bumper does to the ball. No physics engine is needed
// for this, so the renderer and the bots use it as well.
namespace arcade {
constexpr int BUMPERS = 4, BOOMERS = 2, TARGETS = 3;

// Low domes on the flat part of the side walls, up near the curve to the ceiling
constexpr float BUMPER_R = 230, BUMPER_RISE = 80, BUMPER_Z = 1930, BUMPER_Y = 1500;
constexpr float BUMPER_BALL = (BUMPER_R * BUMPER_R + BUMPER_RISE * BUMPER_RISE) / (2 * BUMPER_RISE);  // the sphere a dome is cut from
constexpr float BUMPER_BOOST = 1.8f, BALL_TOP = 6000, BALL_R = 91.25f;
inline V3 bumperPos(int i) { return {i & 1 ? field::X : -field::X, i & 2 ? BUMPER_Y : -BUMPER_Y, BUMPER_Z}; }

// BOOMER: one hangs from the ceiling above each goal
constexpr float BOOMER_TIME = 10, BOOMER_WARN = 3, BOOMER_BACK = 15, BOOMER_POWER = 2, BOOMER_REACH = 230;
inline V3 boomerPos(int i) { return {0, (i ? 1 : -1) * (field::Y - 640), field::H - 120}; }

// Three targets across the halfway line. A team that sends the ball through all of them overloads the other one. A near miss counts.
constexpr float TARGET_R = BALL_R * 1.15f, TARGET_NEAR = 40, REBOOT = 3, REBOOT_THROTTLE = .5f;
inline V3 targetPos(int i) { return {(i - 1) * 2100.f, 0, i == 1 ? 800.f : 400.f}; }

constexpr float AURA_POWER = 1.3f;

// Whether a ball at p moving by v runs into a bumper within `ahead` units. If so, v becomes its way out: 80% faster, and in
// an arc that meets the backboard halfway between the crossbar and the top of the wall, at the end the ball was heading for.
int bumperShot(V3 p, V3& v, float ahead);
}
