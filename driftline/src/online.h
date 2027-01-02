// A race between devices in one network. lan/ finds them and brings the packets. This is what Driftline puts into them.
//
// The host runs the race as if it were alone, bots and all, with what the guests press for its input, and tells everyone how things stand
// twenty times a second. A guest runs the same physics a few ticks ahead of what it has heard, so that its own cars answer at once. Each
// time it hears more it goes back to that tick, takes over the host's word and runs the ticks since then again. What moved by that
// glides into place. Items, hits, places and laps happen only on the host, and arrive as news.
#pragma once
#include "race.h"
#include <vector>

// What a player does on one tick
struct Drive { KartInput c; bool touched = false; };
struct News {  // of one tick
    static constexpr int DROPS = 24;
    RaceEvents e;
    struct { uint8_t no; V3 from, to, n; } drop[DROPS];  // modules that were knocked out of a car
    int drops = 0;
};
struct LineUp {  // the race, for everyone
    uint8_t mode = 0, cup = 0, leg = 0, track = 0, cls = 0, skill = 0;
    bool mirror = false;
    uint8_t body[MAX_CARS] = {}, colour[MAX_CARS] = {}, bot[MAX_CARS] = {};
    uint8_t who[MAX_CARS] = {};       // the number of the player, or 0 for a bot
    uint16_t points[MAX_CARS] = {};   // before this race
};
struct Standing {  // how things are on the host after one of its ticks
    uint32_t frame = 0;
    float clock = 0;
    Turnover phase;
    bool waiting = false;             // for somebody who is still loading the track
    uint16_t bots = 0;                // cars that a bot drives, those of players who are away or done as well
    float slack = 0;                  // how many ticks early the input of this guest comes
    KartInput in[MAX_CARS];
};

struct Online {
    static constexpr uint16_t VERSION = 2;  // changes with the physics, the cars, the tracks and everything that is sent: only equal ones play together
    static constexpr int KEPT = 64;         // ticks that can be gone back to, and pieces of news that wait for whoever missed them
    static constexpr int AGAIN = 12;        // a guest sends each tick of input this many times
    static constexpr int FAR = 24;          // the furthest a guest runs ahead of what it has heard
    static constexpr int EVERY = 3;         // ticks from one word of the host to the next
    static constexpr int PARTS = 3;         // packets for all the cars
    static constexpr float IDLE = 20;       // seconds without a press until a bot drives for a guest
    static constexpr float WAIT = 15;       // and until the race starts without whoever is still loading
    lan::Session s;
    bool on = false, guest = false;         // a race between devices is running here
    uint16_t match = 0;
    uint32_t frame = 0;                     // ticks since it began. A guest is a few ahead of its host
    char word[64] = "";                     // why the last one ended
    LineUp line;
    bool waiting = false, podium = false;
    // On the host
    struct Remote {
        struct { uint32_t f = ~0u; Drive d[lan::LOCALS]; } got[KEPT];
        Drive last[lan::LOCALS];
        uint32_t newest = 0, ack = 0;
        float slack = 0;
        bool here = false;                  // it has the track
    } remote[lan::MACHINES];
    float idle[MAX_CARS] = {}, waited = 0;
    News log[KEPT];
    uint32_t logged = 0, sentAt = 0, told = 0;
    // On a guest
    bool synced = false, fresh = false;
    Standing heard;                         // the newest that is complete
    struct Part { uint32_t frame = 0; int size = 0; uint8_t b[lan::PACKET]; } part[PARTS];  // the cars that came with it
    uint32_t got = 0, restAt = 0;           // the last piece of news, and the tick that the rest of the race is from
    std::vector<News> queue;
    Drive own[KEPT][lan::LOCALS];
    std::vector<char> saved;                // KEPT moments
    uint32_t savedAt[KEPT] = {};
    Snapshot raw;                           // as the physics have it, before it glides
    struct Glide { V3 p; Basis r; } glide[MAX_CARS];
    float pace = 1;                         // how long a tick lasts here, to stay in step with the host
    uint32_t steady = 0;                    // no big jump before this tick
    uint32_t seen = 0;                      // the room that has been looked at
    // For tests
    int again = 0, jumps = 0, late = 0;
    float off = 0;                          // how far its own car was from where the host had it
};
