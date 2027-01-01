// Matches between devices, with a copy of the game for each. They talk over the network of this computer alone, and their clocks go
// forward together, so that every run is the same as fast as it can go. ./net 3 runs only the third part, and ./net shots takes pictures.
#include "../src/game.h"
#include "../src/audio.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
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

// ---- The physics alone --------------------------------------------------------
static uint32_t rng = 5;
static float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng & 0xffff) / 32768.f - 1; }
static float apart(const Snapshot& a, const Snapshot& b, float* turn = nullptr) {
    float d = len(a.ballPos - b.ballPos);
    for (int i = 0; i < a.numCars; i++) {
        d = fmaxf(d, len(a.cars[i].pos - b.cars[i].pos));
        if (turn) *turn = fmaxf(*turn, len(a.cars[i].rot.f - b.cars[i].rot.f) + len(a.cars[i].rot.u - b.cars[i].rot.u));
    }
    return d;
}
static void physicsAlone() {
    uint8_t body[MAX_CARS];
    for (int i = 0; i < MAX_CARS; i++) body[i] = uint8_t(i * 3 % NUM_BODIES);
    physics::init();
    physics::newMatch(5, 5, body, .5f);
    physics::kickoff();
    std::vector<char> then(physics::momentSize());
    CarInput in[MAX_CARS];
    auto press = [&](int t) {  // they chase the ball, badly
        Snapshot s; physics::read(s);
        for (int i = 0; i < MAX_CARS; i++) if ((t + i * 7) % 24 == 0) {
            const CarView& c = s.cars[i];
            const V3 to = s.ballPos - c.pos;
            in[i] = {1, clampf(dot(to, c.rot.r) / 800, -1, 1), rnd(), rnd(), rnd(), rnd() > .4f, rnd() > -.3f, rnd() > .7f};
        }
    };
    Snapshot a, b, was;
    TickEvents e;
    std::vector<float> again;
    float back = 0, turn = 0, sent = 0, sentTurn = 0, boost = 0, later = 0;
    int size = 0, far = 0, tries = 0;
    for (int t = 0; t < 120 * 60; t++) {
        press(t);
        physics::tick(in, was, e);
        if (e.goalFor >= 0) physics::kickoff();
        bool gone = false;  // where a wrecked car comes back is a throw of the dice, which only the host makes
        for (const CarView& c : was.cars) gone |= c.demoed;
        if (t % 40 != 39 || gone) continue;
        // The same again from a saved moment
        physics::replica(true);
        physics::save(then.data());
        CarInput with[12][MAX_CARS];
        for (int k = 0; k < 12; k++) { press(t + k); memcpy(with[k], in, sizeof in); physics::tick(in, a, e); }
        physics::load(then.data());
        physics::read(b);
        back = fmaxf(back, apart(was, b));
        for (int k = 0; k < 12; k++) physics::tick(with[k], b, e);
        again.push_back(apart(a, b, &turn));
        // And from what goes over the wire, into physics that had come to something else
        physics::load(then.data());
        uint8_t wire[lan::PACKET];
        lan::Wire out(wire, sizeof wire, false);
        physics::wire(out);
        size = std::max(size, out.ok ? out.size() : 9999);
        for (int k = 0; k < 6; k++) physics::tick(with[11 - k], b, e);
        lan::Wire back(wire, out.size(), true);
        physics::wire(back);
        physics::read(b);
        if (!back.ok) check(false, "the wire can be read");
        sent = fmaxf(sent, apart(was, b, &sentTurn));
        for (int i = 0; i < MAX_CARS; i++) if (fabsf(was.cars[i].boost - b.cars[i].boost) > boost) boost = fabsf(was.cars[i].boost - b.cars[i].boost);
        for (int k = 0; k < 12; k++) physics::tick(with[k], b, e);
        const float d = apart(a, b);
        later += d; far += d > 60; tries++;
        physics::load(then.data());
        physics::replica(false);
    }
    std::sort(again.begin(), again.end());
    const float half = again[again.size() / 2], nearly = again[again.size() * 9 / 10];
    check(back < .01f && half < 1.5f && nearly < 6, "a moment can be gone back to (%.3f uu), and what follows is the same (half within %.2f uu, nine in ten within %.2f)", back, half, nearly);
    check(sent < .5f && sentTurn < .01f && boost < .1f && size < 900, "ten cars and the ball fit in %d bytes, true to %.3f uu, %.4f and %.2f of boost", size, sent, sentTurn, boost);
    check(later / tries < 25 && far < tries / 10, "a tenth of a second later it is %.1f uu off on average, and over 60 in %d of %d", later / tries, far, tries);
}

// ---- Several copies --------------------------------------------------------------
constexpr int HZ = 120, FRAMES = 1 << 15;
struct Shared {
    volatile int32_t frame[8], at[8];       // of each copy
    volatile int score[8][2], phase[8], cars[8], screen[8], goals[8], flag[8];
    struct Rec { uint32_t f; V3 ball, car[MAX_CARS]; float clock; uint8_t phase, round; } host[FRAMES], guest[8][FRAMES];
}* shared;
static int self = 0, toParent = 0, fromParent = 0, every = 2;  // every: how many steps of 1/120 s to a frame
static int64_t now, step = 0;
static float least = 0, most = 0;
static std::function<void()> each;  // after every frame
static EGLDisplay dpy;
static bool drawing = false;
static void window() {
    dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(dpy, 0, 0);
    const EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig c; EGLint n = 0;
    eglChooseConfig(dpy, ca, &c, 1, &n);
    const EGLint sa[] = {EGL_WIDTH, 1280, EGL_HEIGHT, 720, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(dpy, c, sa);
    eglBindAPI(EGL_OPENGL_ES_API);
    drawing = n && eglMakeCurrent(dpy, s, s, eglCreateContext(dpy, c, 0, xa)) && gfx::init();
    if (drawing) gfx::warm();
}
static void frames(int n) {
    for (int i = 0; i < n * every; i++) {
        char c = 'r';
        if (write(toParent, &c, 1) != 1 || read(fromParent, &c, 1) != 1) _exit(9);
        now += 1000000000 / HZ;
        if (++step % every) continue;
        g.update(now);
        shared->frame[self] = int(g.net.frame); shared->phase[self] = g.net.on ? g.phase : -1; shared->screen[self] = g.screen;
        for (int t = 0; t < 2; t++) shared->score[self][t] = g.score[t];
        if (g.net.on) {
            Shared::Rec& r = (self ? shared->guest[self] : shared->host)[g.net.frame % FRAMES];
            const Snapshot& s = self ? g.net.raw : g.cur;
            r.ball = s.ballPos; r.clock = g.clock; r.phase = g.phase; r.round = g.net.round;
            for (int k = 0; k < s.numCars; k++) r.car[k] = s.cars[k].pos;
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
    if (!drawing) window();
    for (int i = 0; i < 40; i++) { frames(1); g.render(1280, 720); }
    static unsigned char px[1280 * 720 * 4];
    glReadPixels(0, 0, 1280, 720, GL_RGBA, GL_UNSIGNED_BYTE, px);
    char f[99];
    snprintf(f, sizeof f, "/tmp/shots/net-%s.ppm", name);
    FILE* o = fopen(f, "wb");
    fprintf(o, "P6 1280 720 255\n");
    for (int y = 719; y >= 0; y--) for (int x = 0; x < 1280; x++) fwrite(px + (y * 1280 + x) * 4, 1, 3, o);
    fclose(o);
}
// Drives as a bot would, through the sticks and buttons of a controller
static void drive(int p, int32_t dev) {
    static Bot bot[MAX_CARS];
    static BallPath path;
    static float was[4][AX_COUNT];
    static bool down[4][3];
    const int car = g.players[p].car;
    if (!g.net.on || g.phase == P_OVER) return;
    predictBall(g.cur, path);
    timeCars(g.cur, path, 2);
    bot[car].think(g.cur, path, car, 2, bot);
    bot[car].act(g.cur, car);
    const CarInput& c = bot[car].out;
    auto axis = [&](Axis a, float v) { if (fabsf(v - was[p][a]) > .02f) input.push({now, uint16_t(AXIS_FLAG | a), true, was[p][a] = v, dev}); };
    axis(AX_LX, fabsf(c.yaw) > fabsf(c.steer) ? c.yaw : c.steer);
    axis(AX_LY, -c.pitch);
    axis(AX_RT, fmaxf(0, c.throttle));
    axis(AX_LT, fmaxf(0, -c.throttle));
    const bool want[3] = {c.jump, c.boost, c.slide};
    static const uint16_t code[3] = {key::BTN_A, key::BTN_R1, key::BTN_L1};
    for (int k = 0; k < 3; k++) if (want[k] != down[p][k]) input.push({now, code[k], true, float(down[p][k] = want[k]), dev});
}
static void letGo() { each = nullptr; run(.1f); input.releaseAll(); }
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
constexpr int LAN_ROW = 2;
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
    return until([] { return g.net.s.role == lan::GUEST && g.players[0].team < 2; }, 3);
}
static bool starting() {  // from the lobby, as the host
    if (!g.players[0].ready) press(key::BTN_A);
    press(key::BTN_A);
    if (g.screen != SC_LAN_MATCH) return false;
    press(key::BTN_A);
    return g.net.on && g.phase == P_COUNTDOWN;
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
            lan::loopback = 0x7f000001 + uint32_t(part);
            snprintf(lan::deviceName, lan::NAME, "%s", i == 0 ? "LIVING ROOM TV" : i == 1 ? "GAMING-PC" : "BEDROOM TV");
            char dir[64];
            snprintf(dir, sizeof dir, "/tmp/boostline-net-%d-%d", part, i);
            if (system((std::string("rm -rf ") + dir + "; mkdir -p " + dir).c_str())) _exit(8);
            g.init(dir, now);
            physics::init();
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
struct Match { float car = 0, ball = 0, worst = 0; int n = 0, goals = 0; };
static Match compare(int who, int car) {
    Match m;
    std::vector<float> all;
    for (int i = 0; i < FRAMES; i++) {
        const Shared::Rec &h = shared->host[i], &k = shared->guest[who][i];
        if (!h.f || h.f != k.f || h.phase != P_LIVE || k.phase != P_LIVE || h.round != k.round) continue;
        const float d = len(h.car[car] - k.car[car]);
        if (d > 1500) continue;  // it was wrecked, and only the host knew where it would be back
        m.car += d; m.ball += len(h.ball - k.ball); m.n++;
        all.push_back(d);
    }
    if (m.n) { m.car /= float(m.n); m.ball /= float(m.n); std::sort(all.begin(), all.end()); m.worst = all[size_t(float(all.size()) * .99f)]; }
    return m;
}

static void duel(const char* what, Odds o, int guestEvery) {
    odds = o;
    copies(2, [&](int i) {
        if (i) { every = guestEvery; run(.5f); }
        cfg.v[S_TEAM_SIZE] = 1; cfg.v[S_MATCH_MIN] = 1; cfg.v[S_REPLAYS] = 1;
        if (i == 0) {
            const bool hosted = hosting(); check(hosted, "%s: the menu opens a lobby", what); if (!hosted) return;
            shot("lobby-alone");
            check(until([] { return g.net.s.room.seats == 2; }, 8), "%s: somebody joins", what);
            network();
            shot("lobby");
            until([] { return shared->flag[1] == 1; }, 5);
            check(g.net.s.room.seat[1].is.ready && g.net.s.room.seat[1].is.team == 1 && g.net.s.room.seat[1].is.body == 3, "%s: the host sees their team, car and that they are ready", what);
            check(starting(), "%s: the match starts", what);
            each = [] {
                drive(0, 100);
                if (g.overtime && g.clock > 15 && g.phase == P_LIVE && int(g.net.frame) % 240 < every) physics::placeBall({0, 6500, 400}, {0, 2500, 0});  // long enough
            };
            until([] { return g.phase == P_OVER; }, 400);
            check(g.phase == P_OVER, "%s: it goes on to the end, %d-%d", what, g.score[0], g.score[1]);
            shared->flag[0] = 1;
            letGo();
            run(2);
            int differ = 0, late = g.net.late;
            check(late < int(g.net.frame) / (o.loss > .02f ? 25 : 50), "%s: input of the guest was missing on %d of %d ticks", what, late, g.net.frame);
            for (int c = 0; c < 4; c++) shared->goals[c] = g.tally[c].points;
            shared->flag[0] = 2;
            (void)differ;
            until([] { return shared->flag[1] == 3; }, 5);
            g.sel = 0; press(key::BTN_A);  // rematch
            check(g.net.on && g.phase == P_COUNTDOWN, "%s: rematch (%d %d %d %d)", what, g.net.on, g.phase, g.screen, g.sel);
            run(4);
            press(key::BTN_START);
            check(g.screen == SC_PAUSE && g.net.on, "%s: a menu opens over it", what);
            const auto f = g.net.frame; run(.5f);
            check(g.net.frame - f > 50, "%s: and it goes on behind", what);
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
            cfg.v[S_BODY] = 1;
            press(key::DPAD_RIGHT); press(key::DPAD_LEFT); press(key::DPAD_RIGHT); press(key::DPAD_RIGHT); press(key::DPAD_RIGHT);
            for (int i = 0; i < 64 && g.players[0].body != 3; i++) press(key::DPAD_RIGHT);
            if (g.players[0].body != 3) { check(false, "lobby car selection never reached body 3"); return; }
            press(key::BTN_A); run(.3f);
            shot("lobby-guest");
            shared->flag[1] = 1;
            check(until([] { return g.net.on && g.net.synced; }, 5), "%s: the guest's match starts too", what);
            check(g.players[0].car == 2 && g.cur.cars[2].body == 3 && !strcmp(g.names[0], "PLAYER 1") && !strcmp(g.names[2], "PLAYER 2") && !strcmp(g.names[1], g.net.line.bot[1]), "%s: with the right car and names", what);
            static int goals = 0, wrong = 0, awards = 0, replays = 0, still = 0; static Phase last = P_LIVE; static float jump = 0; static bool snapped = false;
            each = [] {
                drive(0, 100);
                if (g.phase == P_GOAL && last == P_LIVE) goals++;
                if (g.phase == P_REPLAY && last != P_REPLAY) replays++;
                last = g.phase;
                for (auto& a : g.players[0].awards) awards += a.t > 0;
                if (g.phase == P_LIVE && !g.cur.cars[2].demoed && !g.prev.cars[2].demoed) { const float d = len(g.cur.cars[2].pos - g.prev.cars[2].pos) * HZ; if (d > 3200) jump += 1; }
            };
            if (shots) { run(6); shot("guest-play"); }
            until([] { return shared->flag[0] >= 1; }, 420);
            each = nullptr;
            input.push({now, uint16_t(AXIS_FLAG | AX_LX), true, 1, 100}); run(1.2f);
            press(key::BTN_A);
            check(g.net.on && g.sel == 0, "%s: a stick and a button still held after the end choose nothing", what);
            letGo();
            until([] { return shared->flag[0] >= 2; }, 5);
            check(g.phase == P_OVER && g.screen == SC_RESULT && g.score[0] == shared->score[0][0] && g.score[1] == shared->score[0][1], "%s: the guest has the same result, %d-%d", what, g.score[0], g.score[1]);
            int same = 0, all = 0;
            for (int c = 0; c < 4; c++) { same += g.tally[c].points == shared->goals[c]; all += g.tally[c].points; }
            check(same == 4 && all > 0, "%s: and the same table, %d rows alike, %d points in all and %d for the guest", what, same, all, g.tally[2].points);
            check(goals == g.score[0] + g.score[1] && (awards > 0 || g.tally[2].goals + g.tally[2].saves + g.tally[2].shots == 0), "%s: it saw %d goals, %d replays and %d frames with an award of its own", what, goals, replays, awards);
            const Match m = compare(1, 2);
            printf("     %s: off by %.1f uu for its own car (%.1f at worst of 99%%) and %.1f for the ball, over %d frames. %d extra ticks for %d, %d jumps, %.0f leaps\n", what, m.car, m.worst, m.ball, m.n, g.net.again, g.net.frame, g.net.jumps, jump);
            check(m.n > 3000 / guestEvery && m.car < 12 && m.worst < 160 && m.ball < (o.loss > .02f ? 90 : 40), "%s: the guest foresees what happens", what);
            check(g.net.jumps < 4 && jump < 40, "%s: and nothing leaps about", what);
            shot("result-guest");
            (void)wrong; (void)still; (void)snapped;
            shared->flag[1] = 3;
            check(until([] { return g.net.on && g.phase == P_COUNTDOWN && g.net.synced; }, 5), "%s: rematch for the guest", what);
            until([] { return !g.net.on; }, 12);
            check(until([] { return g.screen == SC_LAN; }, 8) && strstr(g.net.word, "closed"), "%s: it hears that the lobby is closed (%s)", what, g.net.word);
        }
    });
}

// More devices: two at one screen, one who comes when it is on, one who goes, one that is switched off, and then the host
static void party() {
    odds = {2000000, 6000000, .01f};
    copies(4, [&](int i) {
        cfg.v[S_TEAM_SIZE] = 2; cfg.v[S_MATCH_MIN] = 5;
        auto on = [&](int f, float sec) { return until([f] { return shared->flag[0] >= f; }, sec); };
        if (i == 0) {
            const bool hosted = hosting(); check(hosted, "party: a lobby"); if (!hosted) return;
            shared->flag[0] = 1;
            check(until([] { return g.net.s.room.seats == 4; }, 9), "party: four players on three devices");
            network();
            run(.5f);
            check(g.net.s.inTeam(0) == 2 && g.net.s.inTeam(1) == 2, "party: spread over both teams");
            check(starting(), "party: it starts");
            each = [] { drive(0, 100); };
            run(4);
            int people = 0; for (int c = 0; c < 6; c++) people += g.who[c] != 0;
            check(people == 4 && g.cur.numCars == 6, "party: four players and two bots");
            shared->flag[0] = 2;
            check(until([] { int n = 0; for (int c = 0; c < 6; c++) n += g.who[c] != 0; return n == 5; }, 12), "party: a fifth comes in the middle of it");
            run(9);
            int driven = 0; for (int c = 0; c < 6; c++) driven += g.human(c);
            check(driven == 5, "party: and all five drive");
            shared->flag[0] = 3;  // the second device leaves
            check(until([] { int n = 0; for (int c = 0; c < 6; c++) n += g.who[c] != 0; return n == 3; }, 5), "party: two leave, and bots take over");
            shared->flag[0] = 4;  // the third is switched off
            check(until([] { int n = 0; for (int c = 0; c < 6; c++) n += g.human(c); return n == 2; }, 3), "party: a bot drives for one that has gone quiet");
            check(until([] { return g.net.s.guests() == 1; }, 9), "party: and in the end it is out");
            run(1);
            shared->flag[0] = 5;
            // The sixth device touches nothing: a bot drives until it does
            check(until([] { return shared->flag[3] == 2; }, 70), "party: the guest is taken for idle");
            _exit(bad ? 1 : 0);  // and the host is switched off
        }
        if (!on(1, 9)) return;
        if (i == 3) { if (!on(2, 60)) return; }
        run(.3f * float(i));
        const bool joined = joining(); check(joined, "party: device %d is in", i); if (!joined) return;
        if (i == 1) { press(key::BTN_A, 101); check(until([] { return g.net.s.locals == 2 && g.net.s.seatOf(g.net.s.mine, 1) >= 0 && g.players[1].team < 2; }, 2), "party: with a second controller"); }
        network();
        check(until([] { return g.net.on && g.net.synced; }, 15), "party: device %d plays", i);
        if (i == 1) {
            check(g.numPlayers == 2 && g.players[0].car != g.players[1].car && g.players[1].pad == &input.player[1], "party: two on one screen");
            each = [] { drive(0, 100); drive(1, 101); };
            if (shots) shot("split");
            on(3, 60);
            check(!g.players[0].away && !g.players[1].away, "party: both are awake");
            letGo();
            press(key::BTN_START); for (int k = 0; k < 2; k++) press(key::DPAD_DOWN); press(key::BTN_A);
            check(g.screen == SC_MAIN && !g.net.on && g.net.s.role == lan::OFF, "party: device 1 has left (%d)", g.screen);
        } else if (i == 2) {
            each = [] { drive(0, 100); };
            on(4, 60);
            _exit(bad ? 1 : 0);
        } else {
            each = [] { drive(0, 100); };
            check(g.numPlayers == 1 && g.who[g.players[0].car] == 5, "party: the fifth is player %d", g.who[g.players[0].car]);
            on(5, 90);
            const Match m = compare(3, g.players[0].car);
            check(m.n > 200 && m.car < 25, "party: which foresees its car to %.1f uu (99%% within %.1f), the ball to %.1f, in %d frames", m.car, m.worst, m.ball, m.n);
            letGo();
            check(until([] { return g.players[0].away; }, 60), "party: a bot drives for whoever touches nothing");
            const V3 at = g.cur.cars[g.players[0].car].pos;
            run(2);
            check(len(g.cur.cars[g.players[0].car].pos - at) > 50 || g.phase != P_LIVE, "party: and it moves");
            input.push({now, uint16_t(AXIS_FLAG | AX_LX), true, .6f, 100}); run(.5f);
            check(!g.players[0].away, "party: until they do");
            shared->flag[3] = 2;
            const auto f = g.net.frame;
            check(until([] { return !g.net.on; }, 9) && g.screen == SC_LAN && strstr(g.net.word, "lost"), "party: the host is gone (%s)", g.net.word);
            check(g.net.frame - f < 60, "party: nothing ran on without it");
        }
    });
}

int main(int argc, char** argv) {
    std::vector<int> parts;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "shots")) shots = true; else parts.push_back(atoi(argv[i]));
    if (parts.empty()) parts = {1, 2, 3, 4, 5};
    if (shots && system("mkdir -p /tmp/shots; rm -f /tmp/shots/net-*")) return 1;
    for (int p : parts) {
        fflush(stdout);
        if (fork()) continue;
        part = p;  // each on an address of its own, so they can all run at once
        shared = (Shared*)mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
        if (p == 1) physicsAlone();
        if (p == 2) duel("cable", {}, 2);
        if (p == 3) duel("wi-fi", {2000000, 8000000, .01f}, 1);
        if (p == 4) duel("bad wi-fi", {12000000, 40000000, .05f}, 4);
        if (p == 5) party();
        _exit(bad != 0);
    }
    for (int s; wait(&s) > 0;) bad += s != 0;
    printf("%s\n", bad ? "FAILED" : "PASSED");
    return bad != 0;
}
