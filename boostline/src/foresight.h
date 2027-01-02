#pragma once
#include "bot.h"

// How good a situation is for a team: a tiny network that has watched thousands of matches of the bots against each other
// (tests/train_foresight.py) and says who is likely to score next, and how soon. The bots use it to look ahead: they imagine
// what the ball could do after their touch and choose the best of it.
namespace foresight {
constexpr int BALL = 8, TEAM = 14, INPUTS = BALL + 2 * TEAM;
// What the network sees, for `team` and with everything turned round so that it attacks towards y > 0 with the ball on the side x > 0
void look(const Snapshot& s, const BallPath& path, int team, float* in);
// -1 when the other team is about to score, 1 when this one is. `path` belongs to s, with its reach filled in
float value(const Snapshot& s, const BallPath& path, int team);
float valueV2(const Snapshot& s, const BallPath& path, int team);
float valueNew(const Snapshot& s, const BallPath& path, int team);
float valueMixed(const Snapshot& s, const BallPath& path, int team);
}
