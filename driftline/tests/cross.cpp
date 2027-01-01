// One copy of the game in a program of its own, to try different kinds of devices against each other in real time:
//   cross host 127.0.0.9        cross guest 127.0.0.9
//   cross host code URL FILE    cross guest code URL FILE    with a join code from the service at URL, handed over in FILE. LATE=ms JITTER=ms LOSS=% make it worse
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
    const bool codes = !strcmp(argv[2], "code") && argc > 4;
    if (codes) {
        snprintf(lan::service, sizeof lan::service, "%s", argv[3]);
        snprintf(lan::stunHost, sizeof lan::stunHost, "%s", getenv("STUN") ? getenv("STUN") : "198.18.1.1");
        lan::stunPort = 3479;
        if (host) remove(argv[4]);
    } else if (sscanf(argv[2], "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return 2;
    if (!codes) lan::loopback = a << 24 | b << 16 | c << 8 | d;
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
    if (host && g.net.s.host()) { g.netEnter(); if (codes) g.net.s.openFar(); }
    if (codes && !host) g.open(SC_CODE);
    const auto env = [](const char* n) { const char* v = getenv(n); return v ? atof(v) : 0; };
    bool told = false;
    while (clockNs() < end && over < 90) {
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
        g.update(clockNs());
        if (g.net.s.active()) { g.net.s.bad.delay = int64_t(env("LATE") * 1e6); g.net.s.bad.jitter = int64_t(env("JITTER") * 1e6); g.net.s.bad.loss = float(env("LOSS") / 100); }
        if (codes && host && !told && g.net.s.far.state == lan::Far::OPEN) { told = true; const std::string t = std::string(argv[4]) + ".t"; FILE* f = fopen(t.c_str(), "w"); fputs(g.net.s.far.code, f); fclose(f); rename(t.c_str(), argv[4]); }
        if (codes && !host && !told) if (FILE* f = fopen(argv[4], "r")) { told = true; fgets(g.typed, sizeof g.typed, f); fclose(f); g.net.s.joinFar(g.typed); }
        if (codes && !host && g.net.s.far.state == lan::Far::FAILED) { printf("guest: no way in, trouble %d\n", g.net.s.far.trouble); break; }
        if (host && !g.net.on && !was && g.net.s.room.seats == 2 && ++wait == 30) g.netStart(M_SINGLE, 2);
        if (!codes && !host && g.net.s.role == lan::LOOKING && g.net.s.numFound) { g.net.s.join(g.net.s.found[0].at); g.netEnter(); }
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
    printf("%s: %.0f KB sent, %.0f KB came\n", argv[1], double(g.net.s.sent) / 1024, double(g.net.s.received) / 1024);
    fflush(stdout);
    g.net.s.leave();
    _Exit(over ? 0 : 1);
}
