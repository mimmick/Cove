#pragma once
#include "track.h"
#include "../../lan/lan.h"

// One car and what it is doing. Everything the race, the bots and the renderer need.
struct Kart {
    V3 pos, vel;
    Basis rot;
    V3 down{0, 0, -1};            // which way it falls
    float steer = 0, wheel[4] = {}, roll = 0;  // front wheels, suspension travel (up is positive), and how far the wheels have turned
    uint8_t body = 0;
    float boost = 0;              // the meter, 0 to 100
    uint8_t data = 0;             // Data Acceleration Modules on board, 0 to 16: each adds to its pull and a little to its speed
    uint8_t spill = 0;            // modules just knocked out of it, for the race to lay on the road
    bool dry = false;             // the meter ran out: no boost until there is a little in it again
    bool charging = false;        // on a pad that fills the meter
    float coil = 0;               // above 0 in a magnetic chamber
    bool onGround = true, boosting = false, supersonic = false, hover = false, rough = false, mag = false;
    int8_t drift = 0;             // which way it is locked: -1 left, 1 right
    uint8_t tier = 0;             // how far the drift has built up, 0 to 3
    float arc = 0;                // how sharply the drift bends right now, 1 / radius
    float driftTime = 0, free = 0;  // free: seconds of boost that cost nothing
    float air = 0, trick = 0;     // seconds off the ground, and since a trick began (0: none)
    uint8_t stunt = 0;            // how wild that trick is, 0 to 3: more speed and more modules make it wilder. tricks.cpp has them all
    int8_t askSide = 0, askPitch = 0;  // what the stick asked for: -1 left, 1 right, and -1 forward, 1 back
    int8_t way = 1;               // to which side: -1 left, 1 right
    uint8_t moves = 0, casts = 0; // how many tricks it has begun, and how many of them since it left the ground
    float stuntTime = 1;          // how long the last one takes, to be round just before the car comes down
    float land = 0;               // until it will be down, as seen from here. Kept up to date while it does a trick
    float spin = 0, spun = 0;     // time left of a spin-out, and how far round it has gone
    bool tumble = false;          // thrown into the air rather than spun round
    float safe = 0;               // real seconds in which nothing can hurt it
    float gone = 0;               // real seconds until it comes back. Above 0 it is not on the track
    float charge = 0;             // overclocked: faster, and nothing can hurt it
    float slow = 0;               // its connection is gone: everyone else's DDoS
    float start = 0;              // what is left of a start turbo
    bool perfect = false;         // and whether it was the best kind
    float virus = 0;              // infected by a corrupt sector: slower, and its boost leaks away
    float ride = 0;               // carried along by an uplink
    float pace = 1;               // the bots' difficulty and catching up
    Track::Place at;
    float progress = 0;           // distance since the start line, over all laps. Negative on the grid
};
struct KartInput {
    float throttle = 0, steer = 0, pitch = 0;  // pitch: 1 pulls the nose up while hovering
    bool hop = false, boost = false, item = false;
    int8_t aim = 0;               // where an item is thrown: -1 behind, 1 ahead, 0 wherever it usually goes
};
struct KartEvents {  // a bit for each car
    uint16_t hopped = 0, landed = 0, tricked = 0, tricks = 0, kicked = 0, dashed = 0, scraped = 0, spun = 0, fell = 0, back = 0, bumped = 0, drifted = 0, tierUp = 0, sonic = 0, charged = 0, coiled = 0, flung = 0;
    float hard[MAX_CARS] = {};    // how hard it hit something
};
struct CarShape { V3 size, offset, frontWheel, backWheel; float frontRad, backRad; };
struct Stats { float top, accel, grip, drift; };  // each about 1
extern const Stats STATS[NUM_BODIES];

constexpr int FULL_DATA = 16;  // modules a car can carry. A hit knocks out half of them, a fall costs three
// The arcs a drift can hold, as 1 / radius: with the stick pulled against it, let go, and pushed into it
constexpr float DRIFT_WIDE = 1 / 12000.f, DRIFT_MID = 1 / 3650.f, DRIFT_TIGHT = 1 / 1660.f;
constexpr float STEER = .845f;  // how much of the front wheels' lock a full stick uses
inline float calm(float speed) { return lerpf(1, .7f, clampf(speed / 700, 0, 1)); }  // how much of that a driver gets while not drifting, player or bot
inline float driftArc(float stick) { return stick < 0 ? lerpf(DRIFT_MID, DRIFT_WIDE, -stick) : lerpf(DRIFT_MID, DRIFT_TIGHT, stick); }
// The tyres let go as a drift begins and bite again while it is held: it starts loose and wide, and tightens
// over about two seconds, though never all the way. t: how long it has been held
inline float driftBite(float t) { return .5f + .37f * smooth(clampf(t / 1.8f, 0, 1)) + .08f * clampf((t - 1.8f) / 1.4f, 0, 1); }
// A drift of at least this many seconds, on the clock of whoever plays, gives a burst of speed as it ends. It grows until
// a drift is DRIFT_FULL long, and the sparks change colour at these times
constexpr float DRIFT_PAYS = 1.5f, DRIFT_MORE = 2.3f, DRIFT_FULL = 3.2f;
constexpr float EARNED = .5f;  // how much drifts, tricks and waiting give, against what they once did. Pads and slipstreams are worth the more for it
inline float driftKick(float t) {  // speed at once. t as above
    const float s = t / tempo;
    return s < DRIFT_PAYS ? 0 : EARNED * lerpf(90, 260, clampf((s - DRIFT_PAYS) / (DRIFT_FULL - DRIFT_PAYS), 0, 1));
}
inline float driftStick(float arc) { return clampf(arc < DRIFT_MID ? (arc - DRIFT_MID) / (DRIFT_MID - DRIFT_WIDE) : (arc - DRIFT_MID) / (DRIFT_TIGHT - DRIFT_MID), -1, 1); }
constexpr int MAX_CASTS = 3;       // tricks in one jump
constexpr float RECAST = 1.2f, ROOM = .45f;  // a trick turns into another one after this long, three quarters of a second for the player, if there is this much time left
constexpr float CLASS_BASE[3] = {1330, 1530, 1720}, CLASS_TOP[3] = {1764, 1950, 2126};  // by class: without boost, and with it
constexpr float SURE = 1.092f;     // Overclock, Uplink and the magnetic chambers go this much faster than boost does

constexpr float GRID_ROW = 420, GRID_LANE = 520;  // the grid: four side by side, each a little behind the one before

namespace physics {
void prepare();                                  // sets up the engine
void load(const Track& t);                       // swaps in another track. Slow, so it runs on the loading thread
void grid(const Track& t, int cars, const uint8_t* bodies, const uint8_t* slots, int speedClass);
void hold(bool on);                              // cars stand still during the countdown
void tick(const KartInput* in, KartEvents& ev);
void now(float clock, const Turnover& p);            // what the moving parts of the track go by
Kart& kart(int i);
// Something that cars drive over while it moves, like a car carrier. Which of the DECKS it is, where it is before the next
// tick, and how fast it goes and turns
void carrier(int n, int deck, V3 pos, const Basis& b, V3 vel, V3 spin);
void hurt(int i, bool tumble, KartEvents& ev);   // spins a car out, unless something protects it
void push(int i, V3 v);                          // adds to its speed
void deflect(int i, V3 vel);                     // sends it another way at once, and its nose follows
void put(int i, V3 pos, const Basis& b, V3 vel);  // somewhere else at once: for tests
void lose(int i, KartEvents& ev);                // takes it off the track, to come back a moment later
CarShape shape(int body);
// For races between devices: all that the cars are doing right now, to go back to. `to` holds momentSize() bytes
size_t momentSize();
void save(void* to);
void load(const void* from);
void wire(lan::Wire& w, int car);                // and one car, for others or from the host
}
