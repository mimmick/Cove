// Teaches the bots their ground shots: tries every move in a grid on the real physics, from a spread of starts, and prints
// the best for each height of the ball and closing speed as src/bot_moves.h. Worth most is the shot that players find
// best (purple, then gold, then red), as long as it leaves fast and the right way.
#include "../src/bot.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <unistd.h>
#include <sys/wait.h>
void testSetCar(int i, V3 pos, V3 vel, float yaw, float pitch, float roll);

struct Try { HitKind kind; bool good; };
static Try once(const Move& m, float height, float speed, uint32_t seed) {
    auto r = [&] { seed = seed * 1664525 + 1013904223; return float(seed >> 16) / 32768.f - 1; };
    Snapshot s; TickEvents ev; CarInput in[MAX_CARS];
    const float T = m.lead * TICK_DT, v = speed + r() * 200;
    physics::placeBall({0, 0, height + r() * 18}, {r() * 60, r() * 60, height > 100 ? 325 * T : 0});
    testSetCar(0, {r() * 28, -(v * (T + r() * .017f) + 128), 17}, {0, v, 0}, float(M_PI) / 2, 0, 0);
    in[0].throttle = 1;
    for (int t = 0; t < m.lead + 50; t++) {
        m.play(t, 0, in[0]);
        physics::tick(in, s, ev);
        if (ev.lastTouch < 0) continue;
        const HitKind kind = ev.hit;
        in[0].jump = false;
        for (int k = 0; k < 6; k++) physics::tick(in, s, ev);
        const V3 b = s.ballVel;
        return {kind, b.y > v * .95f && fabsf(b.x) < b.y * .35f && b.z < b.y * .75f};
    }
    return {HIT_PLAIN, false};
}
int main() {
    physics::init();
    const uint8_t body[1] = {0};
    constexpr float WORTH[4] = {.1f, .5f, 1, .7f};
    int pipes[4][2];
    for (int job = 0; job < 4; job++) {  // one process for each height
        if (pipe(pipes[job])) return 1;
        if (fork()) continue;
        physics::newMatch(1, 0, body, .5f);
        for (int n = 0; n < Move::SPEEDS * 2; n++) {  // the best of all, then the best of those that start late
            const int sp = n % Move::SPEEDS;
            Move best{}; float top = -1;
            for (int lead = 6; lead <= (n < Move::SPEEDS ? 81 : 36); lead += 5) for (int hold : {4, 12, 24}) for (int tilt : {-1, 0, 1})
                for (int form = 0; form < 9; form++) {
                    Move m{uint8_t(lead), uint8_t(hold), 0, int8_t(tilt), 0, 0, 0};
                    if (form) { m.second = uint8_t(hold + (int[]){4, 14, 26, 38}[(form - 1) / 2]); m.flip = form & 1 ? -1 : 1; }
                    if (m.second > m.lead + 12) continue;
                    int won[4] = {}, tries = 0;
                    float worth = 0;
                    for (int k = 0; k < 40; k++) {
                        if (k == 8 && worth < top * 8 * .7f) break;  // clearly worse
                        const Try t = once(m, Move::HEIGHT[job], Move::SPEED[sp], 7919u * k + 13);
                        tries++;
                        if (t.good) { won[t.kind]++; worth += WORTH[t.kind]; }
                    }
                    if (tries < 40 || worth / 40 <= top) continue;
                    top = worth / 40; best = m;
                    for (int k = 0; k < 4; k++) if (won[k] * WORTH[k] >= won[best.kind] * WORTH[best.kind]) best.kind = uint8_t(k);
                    best.rate = uint8_t(won[best.kind] * 100 / 40);
                }
            if (write(pipes[job][1], &best, sizeof best) != sizeof best) _exit(1);
        }
        _exit(0);
    }
    Move all[2][Move::HEIGHTS][Move::SPEEDS];
    for (int h = 0; h < Move::HEIGHTS; h++)
        for (int n = 0; n < Move::SPEEDS * 2; n++)
            if (read(pipes[h][0], &all[n / Move::SPEEDS][h][n % Move::SPEEDS], sizeof(Move)) != sizeof(Move)) return 1;
    printf("#pragma once\n// Made by tests/train_bots.cpp. Do not edit: run it again after a change to the physics of shots.\n#include \"bot.h\"\n"
           "// The best moves of all, then the best that start late. Rows: how high the ball is. Columns: how fast they close.\n"
           "constexpr Move MOVES[2][Move::HEIGHTS][Move::SPEEDS] = {\n");
    for (auto& late : all) {
        printf("    {\n");
        for (auto& row : late) {
            printf("        {");
            for (const Move& m : row) printf("%s{%d, %d, %d, %d, %d, %d, %d}", &m == row ? "" : ", ", m.lead, m.hold, m.second, m.tilt, m.flip, m.kind, m.rate);
            printf("},\n");
        }
        printf("    },\n");
    }
    printf("};\n");
    while (wait(nullptr) > 0) {}
}
