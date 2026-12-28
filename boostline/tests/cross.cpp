// One copy of the game in a program of its own, to try different kinds of devices against each other in real time:
//   cross host 127.0.0.9        cross guest 127.0.0.9
// Both programs run on one computer, built for whatever it can run: Linux, Windows with Wine, ARM with QEMU.
#include "../src/game.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

static Game g;
static int64_t clockNs() { return 1000000000000 + std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static float held[4];
static bool down[3];
static void drive() {
    static Bot bot[MAX_CARS];
    static BallPath path;
    const int car = g.players[0].car;
    predictBall(g.cur, path);
    timeCars(g.cur, path, 2);
    bot[car].think(g.cur, path, car, 2, bot);
    bot[car].act(g.cur, car);
    const CarInput& c = bot[car].out;
    const float want[4] = {fabsf(c.yaw) > fabsf(c.steer) ? c.yaw : c.steer, -c.pitch, fmaxf(0, c.throttle), fmaxf(0, -c.throttle)};
    static const Axis axis[4] = {AX_LX, AX_LY, AX_RT, AX_LT};
    static const uint16_t code[3] = {key::BTN_A, key::BTN_R1, key::BTN_L1};
    const bool press[3] = {c.jump, c.boost, c.slide};
    for (int i = 0; i < 4; i++) if (fabsf(want[i] - held[i]) > .02f) input.push({clockNs(), uint16_t(AXIS_FLAG | axis[i]), true, held[i] = want[i], 100});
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
    cfg.v[S_TEAM_SIZE] = 2; cfg.v[S_MATCH_MIN] = 1;
    g.resync(clockNs());
    const int64_t end = clockNs() + 170000000000;
    double off = 0;
    int n = 0, over = 0, wait = 0, far = 0;
    bool was = false;
    g.open(SC_LAN);
    g.netOpen();
    input.last = 100;
    if (host && g.net.s.host()) g.netEnter();
    while (clockNs() < end && over < 60) {
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
        g.update(clockNs());
        if (host && !g.net.on && !was && g.net.s.room.seats == 2 && ++wait == 30) g.netStart();
        if (!host && g.net.s.role == lan::LOOKING && g.net.s.numFound) { g.net.s.join(g.net.s.found[0].at); g.netEnter(); }
        if (g.net.on) {
            was = true;
            if (g.overtime && host && g.clock > 5 && g.phase == P_LIVE && int(g.clock * 60) % 120 == 0) physics::placeBall({0, 6500, 400}, {0, 2500, 0});
            if (g.phase == P_OVER) over++; else if (g.net.synced || host) drive();
            if (!host && g.phase == P_LIVE && g.net.off < 1500) { off += g.net.off; far += g.net.off > 20; n++; }
        } else if (was) break;
    }
    printf("%s: %s, %d-%d, %u ticks", argv[1], over ? "finished" : "NOT FINISHED", g.score[0], g.score[1], g.net.frame);
    if (host) printf(", input missing on %d\n", g.net.late);
    else printf(", own car put right by %.2f uu on average, over 20 in %d of %d frames, %d jumps\n", off / (n ? n : 1), far, n, g.net.jumps);
    fflush(stdout);
    g.net.s.leave();
    _Exit(over ? 0 : 1);
}
