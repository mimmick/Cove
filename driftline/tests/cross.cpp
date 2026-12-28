// One copy of the game in a program of its own, to try different kinds of devices against each other in real time:
//   cross host 127.0.0.9        cross guest 127.0.0.9
// Both programs run on one computer, built for whatever it can run: Linux, Windows with Wine, ARM with QEMU.
#include "../src/game.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

static Game g;
static int64_t clockNs() { return 1000000000000 + std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static float held[3];
static bool down[3];
static void drive() {
    static Bot b;
    static uint32_t last = 0;
    const int car = g.players[0].car;
    if (g.race.clock < -3.5f || g.race.racer[car].done) return;
    b.grade = G_ACE; b.skill = 2;
    if (g.net.frame - last >= 3) { b.think(g.race, car); last = g.net.frame; }
    KartInput c;
    b.act(g.race, car, c);
    if (g.race.clock < 0) { c = KartInput(); c.throttle = g.race.clock > -1.9f; }
    const float want[3] = {c.steer, c.pitch, fmaxf(0, c.throttle)};
    static const Axis axis[3] = {AX_LX, AX_LY, AX_RT};
    static const uint16_t code[3] = {key::BTN_L1, key::BTN_A, key::BTN_Y};
    const bool press[3] = {c.hop || c.throttle < 0, c.boost, c.item};
    for (int i = 0; i < 3; i++) if (fabsf(want[i] - held[i]) > .02f) input.push({clockNs(), uint16_t(AXIS_FLAG | axis[i]), true, held[i] = want[i], 100});
    for (int i = 0; i < 3; i++) if (press[i] != down[i]) input.push({clockNs(), code[i], true, float(down[i] = press[i]), 100});
}
int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const bool host = !strcmp(argv[1], "host");
    unsigned a, b, c, d;
    if (sscanf(argv[2], "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return 2;
    lan::loopback = a << 24 | b << 16 | c << 8 | d;
    snprintf(lan::deviceName, lan::NAME, "%s", argv[1]);
    g.init(".", clockNs());
    cfg.defaults();
    cfg.v[S_CLASS] = 2;
    g.resync(clockNs());
    const int64_t end = clockNs() + 150000000000;
    int over = 0, wait = 0;
    bool was = false, near = false;
    g.open(SC_LAN);
    g.netOpen();
    input.last = 100;
    if (host && g.net.s.host()) g.netEnter();
    while (clockNs() < end && over < 90) {
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
        g.update(clockNs());
        if (host && !g.net.on && !was && g.net.s.room.seats == 2 && ++wait == 30) g.netStart(M_SINGLE, 2);
        if (!host && g.net.s.role == lan::LOOKING && g.net.s.numFound) { g.net.s.join(g.net.s.found[0].at); g.netEnter(); }
        if (g.net.on) {
            was = true;
            // The first lap in full and then the last one, so that it takes a minute or so
            if (host && !near && g.race.clock > 30) { near = true; for (int i = 0; i < MAX_CARS; i++) physics::kart(i).progress += g.race.track.length * (LAPS - 1); }
            if (g.phase == P_OVER) over++; else if (g.phase != P_LOADING && (g.net.synced || host)) drive();
        } else if (was) break;
    }
    printf("%s: %s, %u ticks, order", argv[1], over ? "finished" : "NOT FINISHED", g.net.frame);
    for (int i = 0; i < MAX_CARS; i++) printf(" %d", g.race.order[i]);
    if (host) printf(", input missing on %d\n", g.net.late); else printf(", %d jumps, %d extra ticks\n", g.net.jumps, g.net.again);
    fflush(stdout);
    g.net.s.leave();
    _Exit(over ? 0 : 1);
}
