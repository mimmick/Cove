// One copy of the game in a program of its own, to try different kinds of devices against each other in real time:
//   cross host 127.0.0.9        cross guest 127.0.0.9
//   cross host code URL FILE    cross guest code URL FILE    with a join code from the service at URL, handed over in FILE. LATE=ms JITTER=ms LOSS=% make it worse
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
    cfg.v[S_TEAM_SIZE] = 2; cfg.v[S_MATCH_MIN] = 1;
    g.resync(clockNs());
    const int64_t end = clockNs() + 170000000000;
    double off = 0;
    int n = 0, over = 0, wait = 0, far = 0;
    bool was = false;
    g.open(SC_LAN);
    g.netOpen();
    input.last = 100;
    if (host && g.net.s.host()) { g.netEnter(); if (codes) g.net.s.openFar(); }
    if (codes && !host) g.open(SC_CODE);
    const auto env = [](const char* n) { const char* v = getenv(n); return v ? atof(v) : 0; };
    bool told = false;
    while (clockNs() < end && over < 60) {
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
        g.update(clockNs());
        if (g.net.s.active()) { g.net.s.bad.delay = int64_t(env("LATE") * 1e6); g.net.s.bad.jitter = int64_t(env("JITTER") * 1e6); g.net.s.bad.loss = float(env("LOSS") / 100); }
        if (codes && host && !told && g.net.s.far.state == lan::Far::OPEN) { told = true; const std::string t = std::string(argv[4]) + ".t"; FILE* f = fopen(t.c_str(), "w"); fputs(g.net.s.far.code, f); fclose(f); rename(t.c_str(), argv[4]); }
        if (codes && !host && !told) if (FILE* f = fopen(argv[4], "r")) { told = true; fgets(g.typed, sizeof g.typed, f); fclose(f); g.net.s.joinFar(g.typed); }
        if (codes && !host && g.net.s.far.state == lan::Far::FAILED) { printf("guest: no way in, trouble %d\n", g.net.s.far.trouble); break; }
        if (host && !g.net.on && !was && g.net.s.room.seats == 2 && ++wait == 30) g.netStart();
        if (!codes && !host && g.net.s.role == lan::LOOKING && g.net.s.numFound) { g.net.s.join(g.net.s.found[0].at); g.netEnter(); }
        if (g.net.on) {
            was = true;
            if (g.overtime && host && g.clock > 5 && g.phase == P_LIVE && int(g.clock * 60) % 120 == 0) physics::placeBall({0, 6500, 400}, {0, 2500, 0});
            if (g.phase == P_OVER) over++; else if (g.net.synced || host) drive();
            if (!host && g.phase == P_LIVE && g.net.off < 1500) { off += g.net.off; far += g.net.off > 20; n++; }
        } else if (was) break;
    }
    printf("%s: %s, %d-%d, %.0f KB sent, %.0f KB came, %u ticks", argv[1], over ? "finished" : "NOT FINISHED", g.score[0], g.score[1], double(g.net.s.sent) / 1024, double(g.net.s.received) / 1024, g.net.frame);
    if (host) printf(", input missing on %d\n", g.net.late);
    else printf(", own car put right by %.2f uu on average, over 20 in %d of %d frames, %d jumps\n", off / (n ? n : 1), far, n, g.net.jumps);
    fflush(stdout);
    g.net.s.leave();
    _Exit(over ? 0 : 1);
}
