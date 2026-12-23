#pragma once
#include "common.h"

// Everything the renderer, camera, HUD and bots need about one tick.
struct CarView {
    V3 pos, vel;
    Basis rot;
    float boost = 0, steer = 0;
    float wheel[4] = {};  // suspension travel at each wheel, up is positive
    uint8_t body = 0, team = 0;
    bool onGround = true, boosting = false, supersonic = false, demoed = false, canFlip = false;
    float flipLeft = 0;  // share of the flip timer still to run, 1 when it has not started
};
struct Snapshot {
    V3 ballPos{0, 0, 93}, ballVel;
    Basis ballRot;
    CarView cars[MAX_CARS];
    int numCars = 0;
    uint64_t pads = 0;  // bit set = boost pad ready
};
struct CarInput {
    float throttle = 0, steer = 0, pitch = 0, yaw = 0, roll = 0;
    bool jump = false, boost = false, slide = false;
};
struct TickEvents {
    int goalFor = -1;         // team that just scored
    float ballHit = 0;        // speed change of the ball from a car
    float ballBounce = 0;     // speed change of the ball from the arena
    uint8_t demoed = 0, jumped = 0, padBig = 0, padSmall = 0;  // bit per car
    uint8_t reset = 0;        // cars that got their flip back by landing on the ball or another car
    int8_t demoBy[MAX_CARS] = {-1, -1, -1, -1, -1, -1};
    int lastTouch = -1;
};
struct CarShape {  // hitbox, for building the car model
    V3 size, offset, frontWheel, backWheel;
    float frontRad, backRad;
};

namespace physics {
void init();
void newMatch(int carsPerTeamBlue, int carsPerTeamOrange, const uint8_t* bodies, float playerDodgeDeadzone);
void kickoff();
void setUnlimitedBoost(bool on);
void placeBall(V3 pos, V3 vel);
void blast(V3 centre);                   // goal explosion pushes the cars
void tick(const CarInput* in, Snapshot& out, TickEvents& ev);
void read(Snapshot& out);
CarShape shape(int body);
V3 padPos(int i);
bool padBig(int i);
}
