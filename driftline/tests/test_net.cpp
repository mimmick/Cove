// Races between devices, with a copy of the game for each. They talk over the network of this computer alone, and their clocks go
// forward together, so that every run is the same as fast as it can go. ./net 3 runs only the third part, and ./net shots takes pictures.
#include "../src/game.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static Game g;
static bool shots = false;
static int bad = 0, part = 0;
static void check(bool ok, const char* f, ...) {
    char t[300];
    va_list a;
    va_start(a, f);
    vsnprintf(t, sizeof t, f, a);
    va_end(a);
    printf("%s %s\n", ok ? "ok  " : "FAIL", t);
    fflush(stdout);
    bad += !ok;
}
static uint32_t rng = 5;

// ---- The physics alone --------------------------------------------------------
static float apart(const Snapshot& a, const Snapshot& b, float* turn = nullptr) {
    float d = 0;
    for (int i = 0; i < MAX_CARS; i++) {
        if (a.kart[i].gone > 0 || b.kart[i].gone > 0) continue;
        d = fmaxf(d, len(a.kart[i].pos - b.kart[i].pos));
        if (turn) *turn = fmaxf(*turn, len(a.kart[i].rot.f - b.kart[i].rot.f) + len(a.kart[i].rot.u - b.kart[i].rot.u));
    }
    return d;
}
static void physicsAlone() {
    static Race r;
    std::vector<float> again, sent;
    float back = 0, first = 0, turn = 0, rest = 0;
    int size = 0, most = 0;
    for (int id : {0, 6, 10, 13}) {
        r.load(id, false);
        uint8_t body[MAX_CARS], slot[MAX_CARS];
        bool human[MAX_CARS] = {};
        for (int i = 0; i < MAX_CARS; i++) body[i] = slot[i] = uint8_t(i);
        r.start(MAX_CARS, body, slot, human, id % 3, 1, false, 5 + id);
        r.clock = -4;
        KartInput in[MAX_CARS], with[12][MAX_CARS];
        std::vector<char> then(physics::momentSize());
        std::vector<std::vector<uint8_t>> wire;
        Snapshot was, a, b;
        for (int t = 0; t < 60 * 60; t++) {
            RaceEvents e;
            r.tick(in, e);
            if (t % 40 != 39 || t < 300) continue;
            // The same again from a saved moment, with nothing but the physics
            const float clock = r.clock;
            const Turnover phase = r.phase;
            r.guest = true;
            r.copy(was);
            physics::save(then.data());
            int all = 0;
            wire.clear();
            for (int i = 0; i < MAX_CARS; i++) {
                uint8_t one[256];
                lan::Wire w(one, sizeof one, false);
                physics::wire(w, i);
                if (!w.ok) check(false, "a car can be written");
                wire.emplace_back(one, w.p);
                all += w.size();
                most = std::max(most, w.size());
            }
            size = std::max(size, all);
            auto on = [&](Snapshot& s) { r.clock = clock; r.phase = phase; for (int k = 0; k < 12; k++) { KartInput now[MAX_CARS]; memcpy(now, in, sizeof in); r.follow(now, e, true, false); } r.copy(s); };
            on(a);
            physics::load(then.data());
            r.copy(b);
            back = fmaxf(back, apart(was, b));
            on(b);
            again.push_back(apart(a, b));
            // And from what goes over the wire, into physics that had come to something else
            for (int i = 0; i < MAX_CARS; i++) { lan::Wire w(wire[size_t(i)].data(), int(wire[size_t(i)].size()), true); physics::wire(w, i); if (!w.ok || w.p != w.end) check(false, "a car can be read"); }
            r.copy(b);
            first = fmaxf(first, apart(was, b, &turn));
            on(b);
            sent.push_back(apart(a, b));
            physics::load(then.data());
            r.clock = clock; r.phase = phase;
            r.guest = false;
        }
        // The rest of the race, into another one
        static Race q;
        uint8_t buf[lan::PACKET];
        lan::Wire out(buf, sizeof buf, false);
        r.wire(out, 0);
        q.track = r.track; q.cars = r.cars; q.clock = r.clock; q.phase = r.phase; q.toss.assign(q.track.hazards.size(), Race::Toss());
        lan::Wire inw(buf, out.size(), true);
        q.wire(inw, 0);
        int same = 0, loose = 0;
        for (int i = 0; i < MAX_CARS; i++) same += q.order[i] == r.order[i] && q.racer[i].item == r.racer[i].item && q.racer[i].count == r.racer[i].count && q.racer[i].spare == r.racer[i].spare && q.racer[i].lap == r.racer[i].lap;
        for (int i = 0; i < MAX_SHOTS; i++) { loose += r.shots[i].kind != IT_NONE; if (q.shots[i].kind != r.shots[i].kind) same = -99; }
        rest = fmaxf(rest, float(out.size()));
        check(out.ok && inw.ok && inw.p == inw.end && same == MAX_CARS, "track %d: places, items and %d loose things arrive, in %d bytes", id, loose, out.size());
        // All of them cross the line on one tick, the last of them first
        r.start(MAX_CARS, body, slot, human, id % 3, 1, false, 5 + id);
        r.clock = 60;
        for (int i = 0; i < MAX_CARS; i++) { r.racer[i].lap = LAPS; physics::kart(i).progress = r.track.length * LAPS + float(i); }
        KartInput none[MAX_CARS];
        RaceEvents e;
        r.tick(none, e);
        uint32_t seen = 0, there = 0;
        int done = 0;
        for (int i = 0; i < MAX_CARS; i++) { seen |= 1u << r.racer[i].place; there |= 1u << r.order[i]; done += r.racer[i].done; }
        check(seen == 0xffff && there == 0xffff && done > 1, "track %d: %d finish at once, and each has a place of their own", id, done);
    }
    std::sort(again.begin(), again.end());
    std::sort(sent.begin(), sent.end());
    const auto of = [](const std::vector<float>& v, float k) { return v[size_t(float(v.size() - 1) * k)]; };
    check(back < .01f && of(again, .5f) < 2 && of(again, .9f) < 6, "a moment can be gone back to (%.3f uu), and what follows is the same (half within %.2f uu, nine in ten within %.2f)", back, of(again, .5f), of(again, .9f));
    check(first < .5f && turn < .01f && size < 2 * 1300, "sixteen cars fit in %d bytes, one in %d, true to %.3f uu and %.4f", size, most, first, turn);
    check(of(sent, .5f) < 12 && of(sent, .9f) < 60, "a fifth of a second later the worst of them is %.1f uu off in half of the tries, and within %.1f in nine of ten", of(sent, .5f), of(sent, .9f));
}

// ---- Several copies --------------------------------------------------------------
constexpr int HZ = 120, FRAMES = 1 << 15;
struct Shared {
    volatile int screen[8], flag[8], score[8][MAX_CARS], racing[8];
    struct Rec { uint32_t f; V3 car[MAX_CARS]; float clock; uint16_t gone; } host[FRAMES], guest[8][FRAMES];
}* shared;
static int self = 0, toParent = 0, fromParent = 0, every = 2;  // every: how many steps of 1/120 s to a frame
static int64_t now, step = 0;
static std::function<void()> each;  // after every frame
static void window() {
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(dpy, 0, 0);
    const EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig c; EGLint n = 0;
    eglChooseConfig(dpy, ca, &c, 1, &n);
    const EGLint sa[] = {EGL_WIDTH, 1280, EGL_HEIGHT, 720, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(dpy, c, sa);
    eglBindAPI(EGL_OPENGL_ES_API);
    if (!n || !eglMakeCurrent(dpy, s, s, eglCreateContext(dpy, c, 0, xa)) || !gfx::init()) { printf("FAIL no graphics\n"); _exit(7); }
}
static void frames(int n) {
    for (int i = 0; i < n * every; i++) {
        char c = 'r';
        if (write(toParent, &c, 1) != 1 || read(fromParent, &c, 1) != 1) _exit(9);
        now += 1000000000 / HZ;
        if (++step % every) continue;
        if (g.loading()) usleep(4000);  // which takes as long as it takes
        g.update(now);
        shared->screen[self] = g.screen;
        shared->racing[self] = g.net.on && g.phase == P_RACE;
        if (g.net.on && g.phase != P_LOADING && g.race.cars) {
            Shared::Rec& r = (self ? shared->guest[self] : shared->host)[g.net.frame % FRAMES];
            const Snapshot& s = self ? g.net.raw : g.cur;
            r.clock = g.race.clock; r.gone = 0;
            for (int k = 0; k < g.race.cars; k++) { r.car[k] = s.kart[k].pos; r.gone |= uint16_t((s.kart[k].gone > 0) << k); }
            r.f = g.net.frame;
        }
        if (each) each();
    }
}
static void run(float sec) { frames(int(sec * HZ / every + .5f)); }
static bool until(const std::function<bool()>& f, float sec) { for (int i = 0; i < sec * HZ / every; i++) { if (f()) return true; frames(1); } return f(); }
static void press(int k, int32_t dev = 100) { input.push({now, uint16_t(k), true, 1, dev}); run(.05f); input.push({now, uint16_t(k), true, 0, dev}); run(.05f); }
static void shot(const char* name) {
    if (!shots) return;
    for (int i = 0; i < 40; i++) { frames(1); g.render(1280, 720); }
    static unsigned char px[1280 * 720 * 4];
    glReadPixels(0, 0, 1280, 720, GL_RGBA, GL_UNSIGNED_BYTE, px);
    char f[99];
    snprintf(f, sizeof f, "/tmp/shots/dnet-%s.ppm", name);
    FILE* o = fopen(f, "wb");
    fprintf(o, "P6 1280 720 255\n");
    for (int y = 719; y >= 0; y--) for (int x = 0; x < 1280; x++) fwrite(px + (y * 1280 + x) * 4, 1, 3, o);
    fclose(o);
}
// Drives as a bot would, through the sticks and buttons of a controller
static void drive(int p, int32_t dev) {
    static Bot bot[4];
    static float was[4][AX_COUNT];
    static bool down[4][3];
    const int car = g.players[p].car;
    if (!g.net.on || (g.phase != P_RACE && g.phase != P_INTRO) || g.race.clock < -3.5f || g.race.racer[car].done) return;
    Bot& b = bot[p];
    b.grade = G_ACE; b.skill = 2;
    if (g.net.frame % 3 == 0) b.think(g.race, car);
    KartInput c;
    b.act(g.race, car, c);
    if (g.race.clock < 0) { c = KartInput(); c.throttle = g.race.clock > -1.9f; }
    auto axis = [&](Axis a, float v) { if (fabsf(v - was[p][a]) > .02f) input.push({now, uint16_t(AXIS_FLAG | a), true, was[p][a] = v, dev}); };
    axis(AX_LX, c.steer);
    axis(AX_LY, c.pitch);
    axis(AX_RT, fmaxf(0, c.throttle));
    const bool want[3] = {c.hop || c.throttle < 0, c.boost, c.item};
    static const uint16_t code[3] = {key::BTN_L1, key::BTN_A, key::BTN_Y};
    for (int k = 0; k < 3; k++) if (want[k] != down[p][k]) input.push({now, code[k], true, float(down[p][k] = want[k]), dev});
}
static void letGo() { each = nullptr; run(.1f); input.releaseAll(); }
constexpr int LAN_ROW = 4;
static bool menu(int row) {
    // Let the first frame settle before injecting controller input.
    g.open(SC_MAIN); run(.25f);
    for (int i = 0; i < row / 2; i++) press(key::DPAD_DOWN);
    if (row % 2) press(key::DPAD_RIGHT);
    if (g.screen != SC_MAIN || g.sel != row) {
        check(false, "main grid should select %d (screen %d, selected %d)", row, g.screen, g.sel);
        return false;
    }
    press(key::BTN_A);
    if (g.screen != SC_LAN) {
        check(false, "main grid should open LAN (screen %d, selected %d)", g.screen, g.sel);
        return false;
    }
    return true;
}
static bool hosting() {
    if (!menu(LAN_ROW)) return false;
    run(.2f); press(key::BTN_A);
    const bool ok = g.screen == SC_LOBBY && g.net.s.role == lan::HOST && g.net.s.room.seats == 1;
    if (!ok) check(false, "host menu: screen %d, selection %d, role %d, seats %d, message %s", g.screen, g.sel, g.net.s.role, g.net.s.room.seats, g.net.word);
    return ok;
}
static bool joining() {
    if (!menu(LAN_ROW)) return false;
    if (!until([] { return g.net.s.numFound > 0; }, 4)) return false;
    press(key::DPAD_DOWN); press(key::BTN_A);
    return until([] { return g.net.s.role == lan::GUEST && g.net.s.seatOf(g.net.s.mine, 0) >= 0; }, 3);
}
static bool starting() {  // from the lobby, as the host
    if (!g.players[0].ready) press(key::BTN_A);
    press(key::BTN_A);
    if (g.screen != SC_SETUP) return false;
    shot("setup");
    press(key::BTN_A);
    return g.net.on && until([] { return g.phase == P_INTRO; }, 20);
}
struct Odds { int64_t delay = 0, jitter = 0; float loss = 0; } odds;
static void network() { g.net.s.bad.delay = odds.delay; g.net.s.bad.jitter = odds.jitter; g.net.s.bad.loss = odds.loss; }

static int copies(int n, const std::function<void(int)>& play) {
    memset((void*)shared, 0, sizeof *shared);
    fflush(stdout);
    int up[8], down[8], left = 0, failed = 0;
    pid_t id[8];
    for (int i = 0; i < n; i++) {
        int a[2], b[2];
        if (pipe(a) || pipe(b)) return 1;
        if (!(id[i] = fork())) {
            for (int k = 0; k < i; k++) { close(up[k]); close(down[k]); }
            close(a[0]); close(b[1]);
            toParent = a[1]; fromParent = b[0]; self = i;
            rng = 77 + uint32_t(i) * 1234567;
            now = 5000000000 + i * 777777777777;
            lan::loopback = 0x7f000001 + uint32_t(part + 20);
            snprintf(lan::deviceName, lan::NAME, "%s", i == 0 ? "LIVING ROOM TV" : i == 1 ? "GAMING-PC" : "BEDROOM TV");
            char dir[64];
            snprintf(dir, sizeof dir, "/tmp/driftline-net-%d-%d", part, i);
            if (system((std::string("rm -rf ") + dir + "; mkdir -p " + dir).c_str())) _exit(8);
            window();
            g.init(dir, now);
            play(i);
            fflush(stdout);
            _exit(bad ? 1 : 0);
        }
        close(a[1]); close(b[0]);
        up[i] = a[0]; down[i] = b[1];
        left++;
    }
    bool there[8] = {true, true, true, true, true, true, true, true};
    while (left) {
        char c;
        for (int i = 0; i < n; i++) if (there[i] && read(up[i], &c, 1) != 1) { there[i] = false; left--; close(up[i]); close(down[i]); }
        for (int i = 0; i < n; i++) if (there[i] && write(down[i], &c, 1) != 1) {}
    }
    for (int i = 0; i < n; i++) { int s; waitpid(id[i], &s, 0); failed += !WIFEXITED(s) || WEXITSTATUS(s); if (WIFSIGNALED(s)) { printf("FAIL copy %d died of signal %d\n", i, WTERMSIG(s)); bad++; } }
    bad += failed != 0;
    return failed;
}

// How well a guest foresaw what the host then came to
struct Match { float car = 0, others = 0, worst = 0; int n = 0; };
static Match compare(int who, int car) {
    Match m;
    std::vector<float> all;
    for (int i = 0; i < FRAMES; i++) {
        const Shared::Rec &h = shared->host[i], &k = shared->guest[who][i];
        if (!h.f || h.f != k.f || h.clock < 1 || k.clock < 1 || ((h.gone | k.gone) >> car & 1)) continue;
        const float d = len(h.car[car] - k.car[car]);
        m.car += d; m.n++;
        float o = 0;
        for (int c = 0; c < MAX_CARS; c++) if (c != car && !((h.gone | k.gone) >> c & 1)) o += len(h.car[c] - k.car[c]) / (MAX_CARS - 1);
        m.others += o;
        all.push_back(d);
    }
    if (m.n) { m.car /= float(m.n); m.others /= float(m.n); std::sort(all.begin(), all.end()); m.worst = all[size_t(float(all.size()) * .99f)]; }
    return m;
}

static void duel(const char* what, Odds o, int guestEvery, int track) {
    odds = o;
    copies(2, [&](int i) {
        cfg.defaults();
        if (i) { every = guestEvery; run(.5f); }
        cfg.v[S_SPLIT_RACE] = 1; cfg.v[S_TRACK] = track; cfg.v[S_CLASS] = 2; cfg.v[S_MIRROR] = i == 0 && track == 9;
        if (i) { cfg.v[S_TRACK] = 3; cfg.v[S_CLASS] = 0; }  // the host's count
        if (i == 0) {
            const bool hosted = hosting(); check(hosted, "%s: the menu opens a lobby", what); if (!hosted) return;
            check(until([] { return g.net.s.room.seats == 2; }, 8), "%s: somebody joins", what);
            network();
            until([] { return shared->flag[1] == 1; }, 5);
            shot("lobby");
            check(g.net.s.room.seat[1].is.ready && g.net.s.room.seat[1].is.body == 3, "%s: the host sees their car and that they are ready", what);
            check(starting(), "%s: the race starts", what);
            check(until([] { return !g.net.waiting; }, 10) && g.net.waited < Online::WAIT, "%s: once both have the track", what);
            each = [] { drive(0, 100); };
            until([] { return g.phase == P_OVER; }, 460);
            check(g.phase == P_OVER, "%s: it goes on to the end, places %d and %d", what, g.race.racer[0].place + 1, g.race.racer[1].place + 1);
            letGo();
            run(1);
            const int late = g.net.late;
            check(late < int(g.net.frame) / (o.loss > .02f ? 20 : 50), "%s: input of the guest was missing on %d of %d ticks", what, late, g.net.frame);
            for (int c = 0; c < MAX_CARS; c++) shared->score[0][c] = g.race.order[c] * 1000000 + int(g.race.racer[g.race.order[c]].time * 100);
            shared->flag[0] = 2;
            until([] { return shared->flag[1] == 3; }, 5);
            run(1);
            g.sel = 0; press(key::BTN_A);  // race again
            check(g.net.on && until([] { return g.phase == P_INTRO; }, 9), "%s: race again", what);
            until([] { return !g.net.waiting; }, 9);
            run(2);
            press(key::BTN_START);
            check(g.screen == SC_PAUSE && g.net.on, "%s: a menu opens over it", what);
            shot("pause");
            const auto f = g.net.frame; run(.5f);
            check(g.net.frame - f > 25, "%s: and it goes on behind", what);
            for (int k = 0; k < 2; k++) press(key::DPAD_DOWN);
            press(key::BTN_A);
            check(g.screen == SC_LOBBY && !g.net.on, "%s: the host ends it, back in the lobby", what);
            run(1.5f);
            check(shared->screen[1] == SC_LOBBY, "%s: so is the guest", what);
            press(key::BTN_B);
            check(g.screen == SC_LAN && g.net.s.role == lan::LOOKING, "%s: the lobby is closed", what);
            run(1.5f);
        } else {
            const bool joined = joining(); check(joined, "%s: the guest finds it and gets in, called %s", what, g.net.s.room.name[0]); if (!joined) return;
            network();
            for (int i = 0; i < 64 && g.players[0].body != 3; i++) press(key::DPAD_RIGHT);
            if (g.players[0].body != 3) { check(false, "lobby car selection never reached body 3"); return; }
            press(key::BTN_A); run(.3f);
            shot("lobby-guest");
            shared->flag[1] = 1;
            check(until([] { return g.net.on && g.net.synced; }, 15), "%s: the guest's race starts too", what);
            check(g.trackId == track && g.mirror == (track == 9) && g.race.speedClass == 2, "%s: on the host's track, at the host's speed", what);
            check(g.players[0].car == 1 && g.cur.kart[1].body == 3 && !strcmp(g.names[0], "PLAYER 1") && !strcmp(g.names[1], "PLAYER 2") && strncmp(g.names[2], "PLAYER", 6), "%s: with the right car and names", what);
            static int laps = 0, got = 0, hit = 0, used = 0, start = 0; static float jump = 0;
            each = [] {
                drive(0, 100);
                for (int k = 0; k < g.ev.n && every <= 2; k++) { const Fx& f = g.ev.fx[k]; if (f.car != 1) continue; laps += f.kind == FX_LAP || f.kind == FX_LAST || f.kind == FX_FINISH; got += f.kind == FX_GOT; used += f.kind == FX_USE; hit += f.kind == FX_HIT; start += f.kind == FX_START; }
                g.ev.n = 0;
                if (every > 2) {  // two ticks to a frame, and only the events of the second are left to see here: go by what it leads to
                    static int lap = 0, item = IT_NONE;
                    const Racer& r = g.race.racer[1];
                    if (r.lap > lap || (r.done && lap < 99)) { laps += lap > 0; lap = r.done ? 99 : r.lap; }
                    if (r.item != item) { (r.item == IT_NONE ? used : got)++; item = r.item; }
                    start = 1;
                }
                if (g.phase == P_RACE && g.cur.kart[1].gone <= 0 && g.prev.kart[1].gone <= 0 && len(g.cur.kart[1].pos - g.prev.kart[1].pos) > 110) jump++;
            };
            if (shots) { until([] { return g.race.clock > 14; }, 40); shot("guest-play"); }
            until([] { return g.screen == SC_RESULT; }, 480);
            each = nullptr;
            input.push({now, uint16_t(AXIS_FLAG | AX_LX), true, 1, 100}); run(1.2f);
            press(key::BTN_A);
            check(g.net.on && g.sel == 0, "%s: a stick and a button still held after the end choose nothing", what);
            until([] { return shared->flag[0] >= 2; }, 9);
            letGo();
            int same = 0;
            for (int c = 0; c < MAX_CARS; c++) same += shared->score[0][c] == g.race.order[c] * 1000000 + int(g.race.racer[g.race.order[c]].time * 100);
            check(g.phase == P_OVER && g.screen == SC_RESULT && same == MAX_CARS, "%s: the guest has the same result, place %d (%d rows alike)", what, g.race.racer[1].place + 1, same);
            check(laps == 3 && got > 0 && used > 0 && start == 1, "%s: it saw %d laps, a start turbo %d, %d items got, %d used, %d hits", what, laps, start, got, used, hit);
            const Match m = compare(1, 1);
            printf("     %s: off by %.1f uu for its own car (%.1f at worst of 99%%) and %.1f for others, over %d ticks. %d extra ticks for %d, %d jumps, %.0f leaps\n", what, m.car, m.worst, m.others, m.n, g.net.again, g.net.frame, g.net.jumps, jump);
            check(m.n > 3000 && m.car < (o.loss > .02f ? 25 : 14) && m.others < (o.loss > .02f ? 60 : 30), "%s: the guest foresees what happens", what);
            check(g.net.jumps < 4 && jump < 40, "%s: and nothing leaps about", what);
            run(1);
            shot("result-guest");
            shared->flag[1] = 3;
            check(until([] { return g.net.on && g.phase == P_INTRO && g.net.synced; }, 15), "%s: race again for the guest", what);
            until([] { return !g.net.on; }, 20);
            check(until([] { return g.screen == SC_LAN; }, 8) && strstr(g.net.word, "closed"), "%s: it hears that the lobby is closed (%s)", what, g.net.word);
        }
    });
}

// More devices, and a cup: two at one screen, one who comes when it is on, one who goes, one that is switched off, and then the host
static void party() {
    odds = {2000000, 6000000, .01f};
    copies(4, [&](int i) {
        cfg.defaults();
        cfg.v[S_SPLIT_RACE] = 0; cfg.v[S_CUP] = 2;
        auto on = [&](int f, float sec) { return until([f] { return shared->flag[0] >= f; }, sec); };
        auto people = [] { int n = 0; for (int c = 0; c < MAX_CARS; c++) n += g.who[c] != 0; return n; };
        auto driven = [] { int n = 0; for (int c = 0; c < MAX_CARS; c++) n += g.race.racer[c].human; return n; };
        // The last stretch of a race only: everybody is put close to the end of it
        auto hurry = [] { until([] { for (int c = 0; c < MAX_CARS; c++) if (physics::kart(c).gone > 0) return false; return true; }, 20); for (int c = 0; c < MAX_CARS; c++) if (physics::kart(c).gone <= 0) physics::kart(c).progress += g.race.track.length * (LAPS - 1); };
        if (i == 0) {
            const bool hosted = hosting(); check(hosted, "party: a lobby"); if (!hosted) return;
            shared->flag[0] = 1;
            check(until([] { return g.net.s.room.seats == 4; }, 9), "party: four players on three devices");
            network();
            run(.5f);
            check(starting(), "party: a cup starts");
            each = [] { drive(0, 100); };
            until([] { return g.race.clock > 3; }, 30);
            check(people() == 4 && driven() == 4, "party: four players and twelve bots");
            shared->flag[0] = 2;
            check(until([&] { return people() == 5; }, 20), "party: a fifth comes in the middle of it");
            run(9);
            check(driven() == 5, "party: and all five drive");
            hurry();
            check(until([] { return g.phase == P_OVER; }, 200), "party: the first race ends");
            run(1.5f);
            check(shared->screen[1] == SC_RESULT && shared->screen[2] == SC_RESULT && shared->screen[3] == SC_RESULT, "party: for all of them");
            press(key::BTN_A);
            check(g.leg == 1 && until([] { return g.race.clock > 2 && g.phase == P_RACE; }, 40), "party: the second race of the cup");
            check(people() == 5 && driven() == 5, "party: with the same five");
            for (int c = 0; c < MAX_CARS; c++) shared->score[0][c] = g.points[c];
            shared->flag[0] = 3;
            run(1);
            shared->flag[0] = 4;  // the second device leaves
            check(until([&] { return people() == 3; }, 9), "party: two leave, and bots take over");
            shared->flag[0] = 5;  // the third is switched off
            check(until([&] { return driven() == 2; }, 3), "party: a bot drives for one that has gone quiet");
            check(until([] { return g.net.s.guests() == 1; }, 9), "party: and in the end it is out");
            run(1);
            g.leg = 3;
            hurry();
            check(until([] { return g.phase == P_OVER; }, 200), "party: the last race ends");
            run(1.5f);
            letGo();  // a button that is still down from the race can't be pressed
            press(key::BTN_A);
            check(g.screen == SC_PODIUM && until([] { return shared->screen[3] == SC_PODIUM; }, 2), "party: the podium, on every device");
            run(1);
            press(key::BTN_A);
            check(g.leg == 0 && until([] { return g.phase == P_RACE; }, 40), "party: and the cup again");
            shared->flag[0] = 6;
            // The other device touches nothing: a bot drives until it does
            check(until([] { return shared->flag[3] == 2; }, 70), "party: the guest is taken for idle");
            _exit(bad ? 1 : 0);  // and the host is switched off
        }
        if (!on(1, 9)) return;
        if (i == 3 && !on(2, 90)) return;
        run(.3f * float(i));
        const bool joined = joining(); check(joined, "party: device %d is in", i); if (!joined) return;
        if (i == 1) { press(key::BTN_A, 101); check(until([] { return g.net.s.locals == 2 && g.net.s.seatOf(g.net.s.mine, 1) >= 0; }, 2) && g.players[0].colour != g.players[1].colour, "party: with a second controller"); }
        network();
        check(until([] { return g.net.on && g.net.synced; }, 30), "party: device %d races", i);
        if (i == 1) {
            check(g.numPlayers == 2 && g.players[0].car != g.players[1].car && g.players[1].pad == &input.player[1], "party: two on one screen");
            each = [] { drive(0, 100); drive(1, 101); };
            if (shots) { until([] { return g.race.clock > 6; }, 30); shot("split"); }
            on(3, 400);
            int same = 0;
            for (int c = 0; c < MAX_CARS; c++) same += g.points[c] == shared->score[0][c];
            check(same == MAX_CARS && g.leg == 1, "party: the same points so far (%d alike)", same);
            on(4, 60);
            check(!g.players[0].away && !g.players[1].away, "party: both are awake");
            letGo();
            press(key::BTN_START); for (int k = 0; k < 2; k++) press(key::DPAD_DOWN); press(key::BTN_A);
            check(g.screen == SC_MAIN && !g.net.on && g.net.s.role == lan::OFF, "party: device 1 has left (%d)", g.screen);
        } else if (i == 2) {
            each = [] { drive(0, 100); };
            on(5, 500);
            _exit(bad ? 1 : 0);
        } else {
            each = [] { drive(0, 100); };
            check(g.numPlayers == 1 && g.who[g.players[0].car] == 5, "party: the fifth is player %d", g.who[g.players[0].car]);
            on(6, 600);
            letGo();
            run(3);
            check(until([] { return g.players[0].away; }, 60), "party: a bot drives for whoever touches nothing");
            shot("away");
            const V3 at = g.cur.kart[g.players[0].car].pos;
            run(2);
            check(len(g.cur.kart[g.players[0].car].pos - at) > 200, "party: and it moves");
            input.push({now, uint16_t(AXIS_FLAG | AX_LX), true, .6f, 100}); run(.5f);
            check(!g.players[0].away, "party: until they do");
            shared->flag[3] = 2;
            const auto f = g.net.frame;
            check(until([] { return !g.net.on; }, 9) && g.screen == SC_LAN && strstr(g.net.word, "lost"), "party: the host is gone (%s)", g.net.word);
            check(g.net.frame - f < 40, "party: nothing ran on without it");
        }
    });
}

int main(int argc, char** argv) {
    std::vector<int> parts;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "shots")) shots = true; else parts.push_back(atoi(argv[i]));
    if (parts.empty()) parts = {1, 2, 3, 4, 5};
    if (shots && system("mkdir -p /tmp/shots; rm -f /tmp/shots/dnet-*")) return 1;
    for (int p : parts) {
        fflush(stdout);
        if (fork()) continue;
        part = p;  // each on an address of its own, so they can all run at once
        shared = (Shared*)mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
        if (p == 1) physicsAlone();
        if (p == 2) duel("cable", {}, 2, 0);
        if (p == 3) duel("wi-fi", {2000000, 8000000, .01f}, 1, 9);
        if (p == 4) duel("bad wi-fi", {12000000, 40000000, .05f}, 4, 12);
        if (p == 5) party();
        _exit(bad != 0);
    }
    for (int s; wait(&s) > 0;) bad += s != 0;
    printf("%s\n", bad ? "FAILED" : "PASSED");
    return bad != 0;
}
