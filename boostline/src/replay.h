#pragma once
#include "physics.h"

// The last few seconds of play, kept small enough for a TV: 40 pictures a second at 184 bytes each, 55 KB in all. What lies between two of
// them is blended when it is shown again.
class Replay {
public:
    static constexpr int STEP = 3, FRAMES = 300;  // ticks between two pictures, and seven and a half seconds of them
    static constexpr float DT = STEP * TICK_DT;
    struct Car {
        int16_t p[3], turn[4];  // where, the way it faces, and how far it is rolled round that
        int8_t wheel[4];
        uint8_t boost, boomer, size;
        uint16_t is;  // the flags of a CarView
    };
    struct Frame {
        uint64_t pads;
        int16_t ball[3], turn[4];
        int8_t by, holder, dangerBy, bumper;  // by: the last car that touched the ball since the frame before, or -1
        uint8_t hit, force, hold, boomers, targets[2], demoed;
        uint8_t ballCams;  // whose camera was on the ball
        Car cars[MAX_CARS];
    };
    void clear() { n = head = wait = 0; pending = {}; pending.by = pending.bumper = -1; }
    void add(const Snapshot& s, const TickEvents& e, uint8_t ballCams);  // after every tick
    void close(const Snapshot& s) { if (wait) write(s); }  // makes sure that the very last moment is in it
    int frames() const { return n; }
    float length() const { return n > 1 ? (n - 1) * DT : 0; }
    const Frame& frame(int i) const { return ring[(head - n + i + 2 * FRAMES) % FRAMES]; }
    // The game as it was t seconds into the recording. Teams and bodies stay as they are in o
    void at(float t, Snapshot& o) const;
    void tired(float t, arcade::Bumpers& o) const;  // how long the bumpers still had to rest then
    float lastTouch(int car, float before) const;  // when that car last touched the ball, or -1
private:
    void write(const Snapshot& s);
    Frame ring[FRAMES], pending = {};
    arcade::Bumpers last;  // as they were at the end
    int n = 0, head = 0, wait = 0;
};
