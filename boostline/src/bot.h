#pragma once
#include "physics.h"

struct BallPath { static constexpr int N = 36; static constexpr float DT = 0.1f; V3 p[N]; };
void predictBall(const Snapshot& s, BallPath& out);

struct Bot {
    int dodge = 0, stuck = 0, reverse = 0;
    float dodgePitch = 0, dodgeYaw = 0, aim = 0;
    uint32_t rng = 1;
    CarInput out;
    void think(const Snapshot& s, const BallPath& path, int me, int skill);  // a few times a second
    void act(const Snapshot& s, int me);                                     // every tick
};
