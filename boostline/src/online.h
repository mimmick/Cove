// A match between devices in one network. lan/ finds them and brings the packets. This is what Boostline puts into them.
//
// The host runs the match as if it were alone, with what the guests press for its input, and tells everyone how things stand many times a
// second. A guest runs the same physics a few ticks ahead of what it has heard, so that its own cars answer at once. Each time it hears
// more it goes back to that tick, takes over the host's word and runs the ticks since then again. What moved by that glides into place.
// Goals, points, demolitions and everything else that counts happen only on the host, and arrive as news.
#pragma once
#include "audio.h"
#include "bot.h"
#include "../../lan/lan.h"
#include <vector>

constexpr int LINES = 20;  // letters in a word that the host says

// What a player does on one tick
struct Drive { CarInput c; bool ballCam = true, touched = false, skip = false; };
// Something the host has decided that the physics know nothing about
struct Say {
    enum Kind : uint8_t { AWARD, FEED, GOAL, CROWD, KINDS } kind = AWARD;
    int8_t by = -1, on = -1;  // cars, or the sound for the crowd
    int16_t n = 0;            // points, the speed of the ball, or how loud in hundredths
    V3 at;
    char text[LINES] = "";
};
struct News {  // of one tick
    static constexpr int SAYS = 10;
    TickEvents e;
    Say say[SAYS];
    int says = 0;
    void add(const Say& s) { if (says < SAYS) say[says++] = s; }
};
struct LineUp {  // who plays, for everyone
    uint8_t n = 0, arena = 0;  // cars on each side
    uint8_t body[MAX_CARS] = {}, who[MAX_CARS] = {};  // who: the number of the player, or 0 for a bot
    char bot[MAX_CARS][12] = {};
};
struct Standing {  // how things are on the host after one of its ticks
    uint16_t match = 0;
    uint32_t frame = 0;
    uint8_t phase = 0, round = 0, score[2] = {};
    float phaseTime = 0, clock = 0;
    bool overtime = false, running = false;
    CarBits away = 0;
    float slack = 0;           // how many ticks early the input of this guest comes
    CarInput in[MAX_CARS];
};

struct Online {
    static constexpr uint16_t VERSION = 1;  // changes with the physics, the cars, the arena and everything that is sent: only equal ones play together
    static constexpr int KEPT = 64;         // ticks that can be gone back to, and pieces of news that wait for whoever missed them
    static constexpr int AGAIN = 12;        // a guest sends each tick of input this many times
    static constexpr int FAR = 40;          // the furthest a guest runs ahead of what it has heard
    lan::Session s;
    bool on = false, guest = false;         // a match between devices is running here
    uint16_t match = 0;
    uint32_t frame = 0;                     // ticks since it began. A guest is a few ahead of its host
    uint8_t round = 0;                      // goes up with every kickoff
    CarBits away = 0;                       // cars of players elsewhere that a bot drives for now, and on a guest of anybody
    char word[64] = "";                     // why the last one ended
    LineUp line;
    // On the host
    struct Remote {
        struct { uint32_t f = ~0u; Drive d[lan::LOCALS]; } got[KEPT];
        Drive last[lan::LOCALS];
        uint32_t newest = 0, ack = 0;
        float slack = 0;
    } remote[lan::MACHINES];
    float idle[MAX_CARS] = {};
    News log[KEPT], now;                    // now: of the tick that is running
    uint32_t logged = 0, sentAt = 0;
    // On a guest
    bool synced = false, fresh = false, goalIn = false;
    Standing heard;                         // the newest
    uint8_t phase = 0;                      // of the host, as last seen
    uint8_t world[lan::PACKET];             // the physics that came with it
    int worldSize = 0;
    uint32_t got = 0;                       // the last piece of news
    std::vector<News> queue;
    Drive own[KEPT][lan::LOCALS];
    std::vector<char> saved;                // KEPT moments
    uint32_t savedAt[KEPT] = {};
    Snapshot raw;                           // as the physics have it, before it glides
    struct Glide { V3 p; Basis r; } glide[MAX_CARS + 1];  // the last is for the ball
    float pace = 1;                         // how long a tick lasts here, to stay in step with the host
    uint32_t steady = 0;                    // no big jump before this tick
    bool telling = false;                   // what is happening now is the host's word
    uint32_t seen = 0;                      // the room that has been looked at
    // For tests and the frame counter
    int again = 0, jumps = 0, late = 0;
    float off = 0;                          // how far its own car was from where the host had it
};
