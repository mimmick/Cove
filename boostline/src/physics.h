#pragma once
#include "common.h"
#include "arcade.h"

// Everything the renderer, camera, HUD and bots need about one tick.
struct CarView {
    V3 pos, vel;
    Basis rot;
    float boost = 0, steer = 0;
    float wheel[4] = {};  // suspension travel at each wheel, up is positive
    uint8_t body = 0, team = 0;
    bool onGround = true, boosting = false, supersonic = false, demoed = false, canFlip = false;
    bool aura = false;      // charged by a flip reset: it hits harder until that flip is over or the car lands
    bool overload = false;  // the other team hit all three targets: it can only burn its boost, flat out
    float reboot = 0;       // then the seconds until it can use boost again
    float boomer = 0;       // seconds left of a Boomer, more than BOOMER_TIME while its countdown has not begun
    float size = 1;         // it grows while it has one
    bool keeper = false;    // its team's goalkeeper
    float flipLeft = 0;  // share of the flip timer still to run, 1 when it has not started
};
// Whether its own half is filling its tank right now
inline bool charging(const CarView& c) { return !c.demoed && !c.boosting && !c.keeper && !c.overload && c.boost < MAX_BOOST && (c.team ? c.pos.y > 0 : c.pos.y < 0); }
struct Snapshot {
    V3 ballPos{0, 0, 93}, ballVel;
    Basis ballRot;
    CarView cars[MAX_CARS];
    int numCars = 0;
    uint64_t pads = 0;  // bit set = boost pad ready
    int8_t holder = -1;        // the goalkeeper that the ball sticks to, or -1
    float hold = 0;            // seconds left of that
    int8_t dangerBy = -1;      // the car that made the ball dangerous to the other team, or -1
    float danger = 0;          // seconds left of that
    uint8_t boomers = 3;       // bit set = there to be picked up
    float boomerIn[arcade::BOOMERS] = {};  // seconds until each one is back
    uint8_t targets[2] = {};   // the ones each team has hit
    arcade::Bumpers bumpers;
};
struct CarInput {
    float throttle = 0, steer = 0, pitch = 0, yaw = 0, roll = 0;
    bool jump = false, boost = false, slide = false;
};
// Shots with a colour of their own, as in Rocket League Sideswipe: a flip into the ball with the front of the car, a jump or
// flip that meets it with the underside, and one that meets it with the tail. And one of our own, by two cars at once
enum HitKind : uint8_t { HIT_PLAIN, HIT_RED, HIT_PURPLE, HIT_GOLD, HIT_TEAM };
struct TickEvents {
    int goalFor = -1;         // team that just scored
    float ballHit = 0;        // speed change of the ball from a car
    float ballBounce = 0;     // speed change of the ball from the arena
    uint8_t demoed = 0, jumped = 0, padBig = 0, padSmall = 0;  // bit per car
    uint8_t reset = 0;        // cars that got their flip back by landing on the ball or another car
    uint8_t waved = 0;        // and those that landed a wave dash: wheels down just after a dodge
    int pinch = -1;           // the car that shot the ball out from between itself and a wall, the floor or the ceiling
    int partner = -1;         // the team-mate that pinched the ball together with lastTouch, when hit is HIT_TEAM
    uint8_t resetBall = 0;    // those of them that landed on the ball
    V3 resetAt[MAX_CARS], resetN[MAX_CARS];  // where the wheels met it and which way it faces there
    int8_t demoBy[MAX_CARS] = {-1, -1, -1, -1, -1, -1};
    int lastTouch = -1;
    uint8_t walled = 0;       // cars that a light wall demolished
    uint8_t bounced = 0;      // and those that ran into a team-mate's
    V3 sparkAt[MAX_CARS], sparkN[MAX_CARS];  // where, and the way out
    HitKind hit = HIT_PLAIN;  // what kind of shot lastTouch has just made
    uint8_t aura = 0, boomed = 0;    // cars that hit with the power of a flip reset, or spent their Boomer
    uint8_t boomer = 0;       // cars that picked one up
    int danger = -1;          // the car that has just made the ball dangerous
    uint8_t parried = 0;      // cars that have flipped through it
    int caught = -1, flung = -1, dropped = -1;  // the goalkeeper that has just caught the ball, flung it or let go of it
    int bumper = -1, target = -1;    // what the ball has just run into
    int overload = -1;        // the team whose boost has just been overloaded
    uint8_t down = 0, up = 0; // cars whose boost has run dry after that, and those whose is back
};
struct CarShape {  // hitbox, for building the car model
    V3 size, offset, frontWheel, backWheel;
    float frontRad, backRad;
};

// What a car leaves behind while it boosts at supersonic speed. It stands for four seconds, demolishes opponents and stops
// team-mates. Its owner drives through it. A light cycle leaves one wall, and a car two lower ones, behind its rows of wheels.
struct LightWall {
    static constexpr int N = 60, TICKS = 8;  // one post every eight ticks
    static constexpr float LOW = -20, TAIL = 46;
    static constexpr float high(int body) { return slim(body) ? 37 : 28; }
    static constexpr float row(int body) { return slim(body) ? 0 : 31; }  // from the middle of a car to each of its walls
    V3 p[N], up[N], r[N];
    uint64_t lit = 0;    // bit k: whether the wall runs through the post at(k)
    int head = 0;        // the next post to write
    // k = 1 is the newest. The wall between posts k and k + 1:
    int at(int k) const { return head >= k ? head - k : head - k + N; }
    bool solid(int k) const { return lit >> k & lit >> (k + 1) & 1; }
    // Every solid one below `end`, as bits, to go through with next(). Mostly there are none
    uint64_t standing(int end) const { return lit & lit >> 1 & ((1ull << end) - 2); }
    static int next(uint64_t& some) { const int k = __builtin_ctzll(some); some &= some - 1; return k; }
};

namespace physics {
const LightWall& wall(int car);
void layWalls(const Snapshot& s);         // on every tick of a replay: the cars in s leave theirs behind
void clearWalls();
void prepare();                          // starts building the arena on another thread
void init();                             // waits until it is ready
void newMatch(int carsPerTeamBlue, int carsPerTeamOrange, const uint8_t* bodies, float playerDodgeDeadzone, int players = 1);  // players: a bit for each car driven by one
void kickoff();                          // also turns gravity back on
void gravity(bool on);
void setUnlimitedBoost(bool on);
void placeBall(V3 pos, V3 vel);
void turnBall(V3 vel);                   // sends it another way from here on
void nudge(int car, V3 push);            // in the next tick, if it is boosting in the air: a little sideways help, for bots
// Where the ball will next meet the arena if nobody touches it, which way the surface faces there, and in how many seconds.
// It asks the collision mesh, curves included, and the bumpers. False if that is more than five seconds away.
bool nextBounce(V3& at, V3& normal, float& seconds);
void blast(V3 centre);                   // goal explosion pushes the cars
void tick(const CarInput* in, Snapshot& out, TickEvents& ev);
void read(Snapshot& out);
CarShape shape(int body);  // below NUM_BODIES
V3 padPos(int i);
bool padBig(int i);
}
