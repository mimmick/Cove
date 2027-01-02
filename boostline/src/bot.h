#pragma once
#include "physics.h"

struct Bot;
struct BallPath {
    static constexpr int N = 36;
    static constexpr float DT = 0.1f;
    V3 p[N], v[N];
    int goal = -1;       // the end it is on course to enter: 0 for y < 0, 1 for y > 0
    float goalTime = 0;  // and when
    float reach[MAX_CARS];  // seconds until each car could meet the ball
    // Where everyone will be in a second. Bots of one team tell each other, and there is one guess at each person, which all bots
    // share. `going` is how sure they are that this person is after the ball, 0 to 1
    static constexpr float SOON = 1;
    V3 soon[MAX_CARS];
    float going[MAX_CARS] = {};
    int8_t anchor[2] = {-1,-1}; // designated keeper for teams of three or more
    bool anchorReady[2] = {}; // keeper can reasonably meet the imminent threat
    int8_t primary[2] = {-1,-1}; // shared challenger chosen from pre-decision state
    float trust[MAX_CARS] = {};  // agreement between observable motion and the announced route

    float tempo = 1400;  // how fast the ball has been over the last few seconds
    int rush = 0;        // 1 when that is slow, so somebody had better do something, -1 when it is hectic and time to calm it down
    // Where car i will be in t seconds, for a bot of `team`: the other side's bots do not tell it, so it only sees how they move
    V3 where(const Snapshot& s, const Bot* bots, int team, int i, float t) const;
};
void predictBall(const Snapshot& s, BallPath& out);
void timeCars(const Snapshot& s, BallPath& path, float level);  // fills in reach, once for all the bots to share
void sharePlans(const Snapshot& s, BallPath& path, const Bot* bots);  // and soon and going, after that

// One way to jump into a ball that is low enough to reach without flying. tests/train_bots.cpp tries thousands of them on the
// real physics, and src/bot_moves.h holds the best for each height of the ball and each speed.
struct Move {
    uint8_t lead;          // ticks before reaching the ball that it starts
    uint8_t hold, second;  // ticks that jump is held, and the tick of the second jump, or 0 for none
    int8_t tilt, flip;     // the stick while in the air, and during the second jump: -1 noses down, 1 up
    uint8_t kind, rate;    // the shot that it makes, and how many tries in a hundred do
    static constexpr int HEIGHTS = 4, SPEEDS = 4;
    static constexpr float HEIGHT[HEIGHTS] = {93, 150, 215, 290}, SPEED[SPEEDS] = {600, 1100, 1600, 2150};
    // `side` turns a flip towards a ball that is not straight ahead
    void play(int t, float side, CarInput& o) const {
        o.jump = t < hold || (second && t >= second && t < second + 4);
        o.pitch = second && t >= second ? (t < second + 4 ? flip : 0) : tilt;
        o.yaw = flip < 0 && second && t >= second && t < second + 4 ? side : 0;
    }
};
enum Role : uint8_t { FIRST, SECOND, THIRD };  // on the ball, supporting, last man back
// What a flight is for: a plain hit, a Boomer, a pinch against a wall, wheels first, to jump off the ball, or anything
// that gets a goalkeeper in the way of a shot
enum Flight : uint8_t { F_HIT, F_BOOMER, F_PINCH, F_WHEELS, F_SAVE };

// A Spanish kickoff: the one who goes just misses the ball on purpose, so that the other side hits it to the team-mate waiting
// behind, and drives on into their last man while the team-mate shoots
enum Ruse : uint8_t { R_NONE, R_MISS, R_BUMP };

// Each team rotates: one car challenges, the next supports, the last covers the
// goal. A car that has had its go drops back behind the others by the far side.
namespace strike { struct Flown; }
struct Bot {
    Role role = FIRST;
    bool human = false;           // only there so that the bots know
    int dodge = 0, stuck = 0, reverse = 0, air = 0, flip = 0;
    V3 stuckAt;                   // where it has been for `stuck` ticks
    float dodgePitch = 0, dodgeYaw = 0, aim = 0, flipSide = 0;
    int hop = 0;                  // ticks into a jump over a light wall
    bool alert = true;            // whether it is watching for them
    Flight flight = F_HIT;
    int8_t pass = -1;             // the team-mate it is sending the ball to, or -1
    bool toPlayer = false;        // whether that is a person
    uint8_t gave = 0;             // how many more looks it leaves the ball to the one it passed to
    V3 intent;                    // where it means to send the ball, at 0 height for along the ground
    float bend = 0;               // how many more degrees this contact may be bent that way
    bool lone = false;            // whether it plays without team-mates, which takes other habits
    int8_t choice = 1, look = 0;  // which place it shoots at, and the one that it thinks about next
    float chosen = -1;            // how good that looked
    int rest = 0;                 // ticks until a touch counts as a new contact
    V3 given;                     // where it sends the ball when it passes
    V3 spot;                      // where it waits for a pass, or its way to the ball at a Spanish kickoff
    int8_t opener = -1;           // who goes for the kickoff: the nearest, or the left one of two ("left goes")
    Ruse ruse = R_NONE;
    uint8_t ruseLeft = 0;         // looks until it gives up on that last man
    int8_t squeeze = -1;          // the team-mate it is about to pinch the ball with, or -1
    V3 squeezeDir, squeezePeerDir; // pair-specific approach directions; zero means the old fixed-angle route
    V3 squeezeAt;                 // where the ball should be then
    float squeezeSide = 1;        // from which side of the shot it comes
    int squeezeIn = 0;            // and in how many ticks they both have to be there
    uint8_t squeezeRest = 0;      // looks until it asks somebody again
    uint8_t tap = 0, tapRest = 0;  // looks left to go for a double tap, and until it thinks of one again
    uint8_t raid = 0, raidRest = 0;  // looks left to steal a boost or take one of them out, and until it may again
    bool home = false, last = false;  // on its way back after its go, and the one who stays back
    bool guard = false;           // whether it defends, which all of them do better
    int8_t move = -1;             // the ground shot that a dodge plays, an index into MOVES, or -1 for a plain one
    // Compact tactical plan, updated at a bounded rate rather than searching on every physics tick.
    uint8_t learned = 0;        // 0 original, 1 general self-play, 2 large mixed-team self-play
    uint8_t squadPlan = 0;    // optional large-team tactical refinements
    uint8_t touchPlan = 0;    // bounded contact-direction refinements
    uint8_t profile = 255;          // 255 = production; other profiles used only by the self-play league
    uint8_t planTicks = 0;
    int8_t receiver = -1;         // committed ball already in flight to a teammate
    uint16_t receiveLeft = 0;     // physics ticks until the pass expires
    int8_t bumperPlan = -1;
    V3 planFrom, planTarget;
    float planValue = -99;
    bool viaBumper = false;       // shooting at a bumper, for a breakaway
    bool twice = false;           // whether a flight starts with a second jump
    int parry = 0;                // ticks into a flip against a dangerous ball
    int kick = 0;                 // ticks left of a jump off the ball
    int again = 0;                // ticks into the flip that it uses a flip reset for
    V3 againWay;                  // and where that goes
    float airLeft = 0;            // seconds until an aerial meets it
    float feather = 0;            // the boost that small corrections in the air have asked for, let out in short bursts
    V3 push;                      // the way it still has to be moved in the air, which a boosting bot gets a little help with
    float strength = 0;           // and how much of it, by its level
    float grip = 0;               // how well it uses the drift button: its level, from 0 to 3
    float slip = 0;               // how far that button has let the tyres go, 0 to 1: up in .2 s, down in half a second
    int recover = 0;              // ticks left to slide out of an awkward landing
    int dash = 0;                 // ticks into a wave dash
    bool down = true;             // on its wheels a tick ago
    float airHigh = 250;          // how high on the goal line, or on the wall above it, a flight sends the ball
    V3 airTarget, airWay, lastF, lastR;  // where it meets the ball, and which way it hits it
    V3 aimAt;                     // what it steers for, which act() keeps up with on every tick
    float gain = 0;               // and how hard
    int jumpFor = 8;              // ticks that a dodge holds its first jump, longer for a higher ball
    V3 lastBall;                  // how the ball went when it last looked, to notice a touch
    static constexpr int OPENINGS = 20;
    int8_t opening = -1;          // how it goes into a kickoff on its own: which side of the ball, and how early it flips
    uint8_t nerve = 0, style = 0, style2 = 0; // drawn again at every touch: 0 to 99, below what a level manages it tries it
    uint32_t rng = 1;
    int8_t wing = 0;              // with four or five in a team: which one it is of those between the first and the last
    bool lastJump = false;        // whether it held the button a tick ago, for that flip
    CarInput out;
    // A few times a second. bots is everyone's bot, so that they agree on who goes
    void think(const Snapshot& s, const BallPath& path, int me, float level, const Bot* bots);
    void act(const Snapshot& s, int me);  // every tick
    void fresh(const Snapshot& s, int me);  // after a tick that gave it a flip reset: uses it at once
    // After a tick in which it has hit the ball: turns the ball's new way a little towards the intended one, or to a goal, an
    // opening or a team-mate that looks better now. By 2.5 degrees at most on Rookie and 35 on Mythic, and more for a pass to a person, a double tap or a shot at a bumper. Its speed stays what the hit made it
    void finish(Snapshot& s, const TickEvents& ev, float level);
private:
    void play(const Snapshot& s, int me);
    bool astray(const CarView& c) const;
    void fly(const CarView& c, V3 ball);
    void puff(float share);
    float ease(const CarView& c) const;
    strike::Flown foresee(const CarView& c, const BallPath& path, V3 ball, Flight f, V3 way, float T, bool jumps) const;
    bool takeOff(const CarView& c, Flight f, V3 at, V3 way, float T);
    // Whether a car can go through p in T seconds in the direction `in`, for a team pinch
    static bool inTime(const CarView& k, V3 p, V3 in, float T);
    bool wallAhead(const Snapshot& s, int me) const;
    bool save(const Snapshot& s, const BallPath& path, const CarView& c, V3& to, float& in);
};
constexpr int BOT_SKILLS = 5;
