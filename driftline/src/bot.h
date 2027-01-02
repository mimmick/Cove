#pragma once
#include "physics.h"

class Race;
// How to drive. These are the numbers of somebody who has yet to learn. Those of somebody who has, in bot.cpp, were not set by
// hand: tens of thousands of races were run with version after version of them, each made from the best ones so far (CMA-ES)
struct Craft {
    float reach = 330, reachBy = .27f;    // how far ahead it looks as it steers, in uu, and how much further for each uu/s
    float turn = 3;                       // how hard it steers towards that place
    float aimed = 380, aimedBy = .33f;    // and how far ahead it picks that place
    float into = 5000, outOf = 8000;      // the gentlest bend that it drifts through, as a radius, and the one that ends a drift
    float spare = 130;                    // how much room it leaves beside a drift, in uu
    float sure = .1f;                     // how much longer than it takes to pay a drift has to fit, in seconds
    float quit = .3f;                     // it lets go this long before it would run out of road
    float chain = 4;                      // a drift this long is let go, and another one begun, for as long as the bend lasts
    float spend = 22;                     // boost it has in hand before it uses any
    float straight = 3500, tight = 2000;  // it starts to boost where the road bends less than this, and stops where it bends more
    float clear = 120;                    // how far it stays from the walls
};
// How good a driver is, whatever the difficulty
enum Grade : uint8_t { G_BEGINNER, G_FAIR, G_RIVAL, G_ACE };
// Drives one car: follows the racing line, drifts through the bends, boosts on the straights,
// goes for the boxes and steers round whatever is in the way.
struct Bot {
    // What kind of driver it is. Every race deals each bot a different temper, and then blurs it, so that no two
    // drive alike and none is simply worse: what one gives away in one place it wins back in another.
    struct Nature {
        float greed;    // how far it goes out of its way for modules, boxes and pads: 1 is normal
        float thrift;   // how much boost it likes to have in hand before it spends any
        float spite;    // how readily it attacks: with items, and by leaning on whoever is beside it
        float draft;    // how much it likes to sit in the slipstream of the car ahead
        float nerve;    // how late it swerves, and how often it dares a trick
        float slide;    // how gentle a bend has to be before it stops drifting through it
        float early;    // where it turns in: ahead of the line, or behind it, in uu
        float hug;      // how much of the corner it cuts
        float dare;     // how likely it is to try the backdoors in a lap. Most never do
    } nature{1, 1, 1, 0, 1, 1, 0, 1, 0};
    Grade grade = G_RIVAL;
    int skill = 1;                // 0 to 2: how well it looks ahead. From its grade and the difficulty
    float form = 0;               // a little better or worse than others of its grade today
    float pace() const { static const float P[4] = {.83f, .925f, .98f, 1.045f}; return P[grade] + form; }
    bool dare = false, cutting = false;
    uint8_t pack = 0;             // which one it drives in, see Race::Pack
    float held = 0, away = 0;     // how much its pack holds it back (below 0) or drives it on, and seconds until it may change to another
    int door = -1;                // the backdoor it is heading for
    int only = -2;                // for tests: the one it always takes, or -1 for none of them
    float side = 0, sway = 0, waves = 0, phase = 0;  // its own way round this lap: to which side of the line, and how it winds
    int lapSeen = -1;
    void deal(int temper, int difficulty);  // temper: one of TEMPERS
    static constexpr int TEMPERS = 8;
    float lane = 0, laneFor = 0;  // how far off the line it likes to be, and for how long
    float itemWait = 1;           // seconds before it uses what it holds
    float to = 0;                 // the lateral it is heading for
    bool drifting = false, boosting = false, hopHeld = false;
    float hopAt = 0, planned = 0;  // planned: where the line was when it picked `to`
    int slideTo = 0;
    bool pure = false;  // pure: for tests and for learning, alone on the road
    // A player it keeps company, or -1, and where: a place of its own that wanders from just ahead of them to just behind
    int8_t mate = -1;
    uint8_t seat = 0;
    float chase = 0;              // seconds left of getting back at a player who has just come past: inside, and with all it has
    float spell = 0;              // good and bad moments, -1 to 1: in a good one it attacks, in a bad one a player in its mirror unsettles it
    float lead = 0;               // how far ahead of that player it last was
    int8_t foe = -1;              // who hit it last, and how many seconds it goes on minding
    float grudge = 0;
    float pressed = 0;            // seconds that a player has been right behind it
    float past = 0;               // where it chose to go past the cars ahead, for as long as it does
    bool passing = false;
    float guarding = 0, guardAt = 0;  // seconds left of shutting the door on somebody, and where. Below 0: since the last time
    float stuck = 0, backing = 0; // seconds against something that will not give way, and left of backing out
    int tries = 0;                // how often it has tried that
    bool fire = false;            // what it holds goes off now, and which way
    int8_t fireAim = 0;
    uint32_t rng = 1;
    void act(const Race& r, int me, KartInput& out);
    void think(const Race& r, int me);   // every third tick
    float wit() const { static constexpr float W[4] = {0, .45f, .8f, 1}; return W[grade]; }  // how much it has learned
    Craft craft() const;
private:
    void weave(const Race& r, int me, float half);
    float slide(const Race& r, int me, int side, float most) const;
    void arm(const Race& r, int me, bool straight);
    float around(float x, float by) { return x + (frand() * 2 - 1) * by; }
    float frand() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng & 0xffff) / 65535.f; }
};
