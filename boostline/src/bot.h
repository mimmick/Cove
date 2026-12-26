#pragma once
#include "physics.h"

struct BallPath {
    static constexpr int N = 36;
    static constexpr float DT = 0.1f;
    V3 p[N], v[N];
    int goal = -1;       // the end it is on course to enter: 0 for y < 0, 1 for y > 0
    float goalTime = 0;  // and when
    float reach[MAX_CARS];  // seconds until each car could meet the ball
};
void predictBall(const Snapshot& s, BallPath& out);
void timeCars(const Snapshot& s, BallPath& path, int skill);  // fills in reach, once for all the bots to share

enum Role : uint8_t { FIRST, SECOND, THIRD };  // on the ball, supporting, last man back

// Each team rotates: one car challenges, the next supports, the last covers the
// goal. A car that has had its go drops back behind the others by the far side.
struct Bot {
    Role role = FIRST;
    bool human = false;           // only there so that the bots know
    int dodge = 0, stuck = 0, reverse = 0, air = 0, flip = 0;
    float dodgePitch = 0, dodgeYaw = 0, aim = 0, flipSide = 0;
    int hop = 0;                  // ticks into a jump over a light wall
    bool alert = true;            // whether it is watching for them
    bool forBoomer = false;       // whether an aerial goes for a Boomer instead of the ball
    float airLeft = 0;            // seconds until an aerial meets it
    V3 airTarget, lastF, lastR;
    uint32_t rng = 1;
    CarInput out;
    // A few times a second. bots is everyone's bot, so that they agree on who goes
    void think(const Snapshot& s, const BallPath& path, int me, int skill, const Bot* bots);
    void act(const Snapshot& s, int me);  // every tick
private:
    void fly(const CarView& c);
    bool wallAhead(const Snapshot& s, int me) const;
};
constexpr int BOT_SKILLS = 4;
