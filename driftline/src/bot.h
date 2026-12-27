#pragma once
#include "physics.h"

class Race;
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
    float hopAt = 0;
    int8_t foe = -1;              // who hit it last, and how many seconds it goes on minding
    float grudge = 0;
    float pressed = 0;            // seconds that a player has been right behind it
    float past = 0;               // where it chose to go past the cars ahead, for as long as it does
    bool passing = false;
    float stuck = 0, backing = 0; // seconds against something that will not give way, and left of backing out
    int tries = 0;                // how often it has tried that
    bool fire = false;            // what it holds goes off now, and which way
    int8_t fireAim = 0;
    uint32_t rng = 1;
    void act(const Race& r, int me, KartInput& out);
    void think(const Race& r, int me);   // every eighth tick
private:
    void weave(const Race& r, int me, float half);
    void arm(const Race& r, int me, bool straight);
    float around(float x, float by) { return x + (frand() * 2 - 1) * by; }
    float frand() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng & 0xffff) / 65535.f; }
};
