#pragma once
#include "physics.h"

class Race;
// Drives one car: follows the racing line, drifts through the bends, boosts on the straights,
// goes for the boxes and steers round whatever is in the way.
struct Bot {
    float lane = 0, laneFor = 0;  // how far off the line it likes to be, and for how long
    float itemWait = 1;           // seconds before it uses what it holds
    float to = 0;                 // the lateral it is heading for
    bool drifting = false, boosting = false, hopHeld = false;
    float hopAt = 0;
    uint32_t rng = 1;
    void act(const Race& r, int me, KartInput& out);
    void think(const Race& r, int me);   // every eighth tick
private:
    float frand() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng & 0xffff) / 65535.f; }
};
