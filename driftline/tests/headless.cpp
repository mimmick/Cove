// Runs the whole game without a window: scripted input in, pictures out.
//   game            every check
//   game shots      only the pictures
//   game near       only what stands on the road, from close by
//   game checks     only the checks
#include "../src/game.h"
#include "../src/cars.h"
#include "../src/governor.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <unistd.h>
static int64_t now = 1000000000;
static Game g;
static const std::string SAVE = "/tmp/save" + std::to_string(getpid());  // several can run side by side
static int W = 1920, H = 1080;
static void step(int64_t ns, bool draw) {
    now += ns;
    g.update(now);
    while (g.loading()) { usleep(1000); g.update(now); }
    if (draw) g.render(320, 180);  // small, since only the camera needs it
}
static void run(float sec, bool draw = false) { for (int64_t end = now + int64_t(sec * 1e9); now < end;) step(16666667, draw); }
static void shot(const std::string& name, float settle = .3f) {
    run(settle, true);  // of a menu, or of the camera
    g.render(W, H);
    static unsigned char px[1920 * 1080 * 4];
    if (GLenum e = glGetError()) printf("FAIL gl error %x\n", e);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
    FILE* f = fopen(("/tmp/shots/" + name + ".ppm").c_str(), "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) fwrite(px + (y * W + x) * 4, 1, 3, f);
    fclose(f);
}
// Device 0 is a gamepad, 90 a keyboard and 91 a remote, unless said otherwise
static void key1(int k, float v, int dev = 0, bool pad = true) {
    if (!dev && !pad) dev = (k >= key::DPAD_UP && k <= key::DPAD_CENTER) || k == key::BACK ? 91 : 90;
    input.push({now, uint16_t(k), pad, v, dev});
}
static void press(int k, bool pad = true, int dev = 0) { key1(k, 1, dev, pad); run(.05f); key1(k, 0, dev, pad); run(.05f); }
static void check(bool ok, const char* fmt, ...) { va_list a; va_start(a, fmt); printf(ok ? "ok   " : "FAIL "); vprintf(fmt, a); puts(""); va_end(a); }
static void race(int track, float until) { g.numPlayers = 1; g.screen = SC_NONE; input.releaseAll(); g.mode = M_MENU; g.start(M_SINGLE, track); run(.1f); while (g.race.clock < until) step(16666667, false); }

// The middle of the longest plain stretch: straight, level, with walls, and with nothing beside it
static float plain(const Track& t) {
    int best = 0, at = 0;
    for (int i = 0, run = 0; i < t.n(); i++) {
        const Sample& s = t.sample[i];
        run = !s.flags && !s.curls() && s.outL < 1 && s.outR < 1 && fabsf(s.bend) < 1 / 9000.f && s.u.z > .97f ? run + 1 : 0;
        if (run > best) { best = run; at = i - run / 2; }
    }
    return t.sample[at].s;
}

int main(int argc, char** argv) {
    const std::string what = argc > 1 ? argv[1] : "";
    system(("mkdir -p /tmp/shots " + SAVE).c_str());
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, 0, 0);
    const EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig c; EGLint n = 0;
    eglChooseConfig(d, ca, &c, 1, &n);
    const EGLint sa[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(d, c, sa);
    eglBindAPI(EGL_OPENGL_ES_API);
    if (!n || !eglMakeCurrent(d, s, s, eglCreateContext(d, c, 0, xa))) { printf("no EGL %x\n", eglGetError()); return 1; }
    if (!gfx::init()) { printf("gfx init failed\n"); return 1; }
    g.init(SAVE.c_str(), now);
    run(.2f);
    using namespace key;

    if (what.empty() || what == "input" || what == "checks") {
        const Axis LX = AX_LX, RT = AX_RT;
        auto axis = [&](int a, float v, int dev) { key1(AXIS_FLAG | a, v, dev); };
        auto forget = [&] { for (Device& d : input.devices) d = Device(); for (int p = 0; p < 4; p++) input.assign(p, Input::NOBODY); input.driver = input.last = Input::NOBODY; input.releaseAll(); g.players[0].blocked = false; };
        auto in = [&](int p = 0) { run(1);  // long enough for the steering to build up
            return g.in[p]; };
        auto split = [&](int n, int from) {
            forget();
            for (int p = 0; p < n; p++) { g.players[p] = Player(); g.players[p].in = true; g.players[p].body = uint8_t(p); g.players[p].colour = uint8_t(apart(p)); input.assign(p, from + p); }
            g.numPlayers = n; g.screen = SC_NONE; g.mode = M_MENU; g.start(M_SINGLE, 0); run(.1f);
            g.race.clock = -.5f; run(1);
        };
        // Nobody meets their double
        int twice = 0;
        for (int r = 0; r < 60; r++) {
            const int n = 1 + r % 4;
            g.rng = 77 + r * 7919;
            for (int p = 0; p < n; p++) { g.players[p] = Player(); g.players[p].in = true; g.players[p].body = uint8_t((r * 5 + p * 3) % NUM_BODIES); g.players[p].colour = uint8_t((r * 3 + p * 5) % NUM_COLOURS); }
            cfg.v[S_BODY] = r % NUM_BODIES; cfg.v[S_COLOUR] = r % NUM_COLOURS;
            g.numPlayers = n; g.leg = 0; g.screen = SC_NONE; g.mode = M_MENU; g.start(M_SINGLE, 0);
            for (int a = 0; a < MAX_CARS; a++) for (int b = a + 1; b < MAX_CARS; b++) twice += (g.bodies[a] == g.bodies[b]) + (g.colours[a] == g.colours[b]);
        }
        check(!twice, "no two cars of a race share a vehicle or a colour (%d do)", twice);
        // Alone, with two gamepads
        race(0, 1); forget();
        axis(RT, 1, 11); axis(LX, .8f, 11); in();
        for (int i = 0; i < 20; i++) axis(LX, i & 1 ? .02f : -.03f, 12);
        const float held = in().steer;
        check(held > .4f && g.in[0].throttle > .9f, "a gamepad lying around does not disturb the one that drives (%.2f)", held);
        axis(LX, -1, 12); key1(BTN_A, 1, 12);
        check(in().steer > .4f && !g.in[0].boost, "a second gamepad does not steer the same car");
        axis(LX, 0, 12); key1(BTN_A, 0, 12); axis(RT, 0, 11); axis(LX, 0, 11); run(1.1f);
        axis(RT, 1, 12); axis(LX, -1, 12);
        check(in().steer < -.6f && g.in[0].throttle > .9f && input.driver == 12, "it takes over once the first is put down");
        { Kart& k = physics::kart(0); const Sample q = g.race.track.at(k.at.s); physics::put(0, g.race.track.surface(q, 0) + q.u * 18, {q.f, q.r, q.u}, q.f * 900); }  // it has gone round in a circle by now
        key1(DPAD_RIGHT, 1, 13, false);
        axis(RT, 0, 12); axis(LX, 0, 12); run(.2f);
        check(in().steer > .1f && g.in[0].throttle > .9f && input.solo.onRemote, "then a TV remote, with its own help (%.2f)", g.in[0].steer);
        key1(DPAD_RIGHT, 0, 13, false); key1(key::W, 1, 14, false); key1(DPAD_LEFT, 1, 14, false); run(.2f);
        check(!input.solo.onRemote && !input.solo.onPad && g.in[0].steer < 0, "then a keyboard, whose arrows do not make it a remote");
        key1(DPAD_LEFT, 0, 14, false); key1(key::W, 0, 14, false); in();
        key1(BTN_L2, 1, 15); axis(RT, .02f, 11); in();
        check(input.action(A_BRAKE) > .9f, "triggers that are buttons work beside triggers that are not");
        key1(BTN_L2, 0, 15);
        key1(BTN_A, 1, 11); key1(BTN_A, 1, 12); in(); key1(BTN_A, 0, 12); run(.05f);
        check(input.keyDown(BTN_A), "one letting go of a button does not let go of the other's"); key1(BTN_A, 0, 11);
        press(ENTER, false, 16); key1(ENTER, 1, 16, false); in(); check(input.solo.held(A_ITEM) && input.solo.onRemote, "a remote whose OK is Enter uses items"); key1(ENTER, 0, 16, false);
        // It goes away with the stick held over
        run(1.1f); axis(LX, 1, 11); axis(RT, 1, 11); in();
        input.remove(11); run(.05f);
        check(g.screen == SC_PAUSE && input.solo.idle(), "a gamepad that is switched off lets go, and the race waits");
        press(DPAD_CENTER, false, 13); check(g.screen == SC_NONE, "the remote carries on");

        // Four together, of every kind
        split(4, 21);
        axis(RT, 1, 21); axis(LX, 1, 21); axis(RT, 1, 22); axis(LX, -1, 22); key1(key::W, 1, 23, false); key1(DPAD_LEFT, 1, 24, false); run(.8f);  // steering builds up to all it has
        check(g.in[0].steer > .65f && g.in[1].steer < -.65f && fabsf(g.in[2].steer) < .5f && g.in[2].throttle > .9f && g.in[3].steer < 0 && g.in[3].throttle > .9f, "two gamepads, a keyboard and a remote each drive their own car (%.2f %.2f %.2f %.2f, %.1f %.1f)", g.in[0].steer, g.in[1].steer, g.in[2].steer, g.in[3].steer, g.in[2].throttle, g.in[3].throttle);
        input.remove(22); run(.05f);
        check(g.screen == SC_PAUSE && input.gone[1] && g.numPlayers == 4, "one is switched off: the race waits for player 2"); shot("12-lost");
        press(BTN_A, true, 29);
        check(input.dev[1] == 29 && !input.gone[1] && g.screen == SC_PAUSE, "the next free controller becomes player 2, and presses nothing else");
        press(BTN_B, true, 29); axis(RT, 1, 29); axis(LX, 1, 29);
        check(g.screen == SC_NONE && in(1).steer > .65f, "and drives");
        press(BTN_START, true, 21); press(DPAD_DOWN, true, 21); press(BTN_A, true, 21);
        const bool there = g.screen == SC_PADS;
        input.device(21).copies = 2; snprintf(input.device(21).name, 28, "Xbox Wireless Controller"); snprintf(input.device(29).name, 28, "DualSense");
        axis(LX, 0, 21); axis(LX, 0, 29); key1(DPAD_LEFT, 0, 24, false); run(.1f); shot("13-pads"); input.device(21).copies = 1;
        press(DPAD_RIGHT, true, 21);
        check(there && input.dev[1] == 21 && input.dev[0] == 29, "on the controllers screen two players swap");
        axis(LX, 1, 24 + 6); run(.1f); axis(LX, 0, 30); run(.1f);
        check(input.dev[0] == 30 && input.owner(29) < 0, "and a new controller's stick picks a player");
        press(BTN_B, true, 21); check(g.screen == SC_PAUSE, "back to the pause menu");
        g.close(); g.numPlayers = 1; input.playing = 0; g.mode = M_MENU; g.phase = P_LOADING; g.race.cars = 0; g.open(SC_MAIN); forget();

        // Every screen can be reached and left again with every kind of device
        struct Kind { const char* name; int yes, no, down; bool pad; } kinds[] = {{"gamepad", BTN_A, BTN_B, DPAD_DOWN, true}, {"keyboard", ENTER, ESCAPE, key::S, false}, {"remote", DPAD_CENTER, BACK, DPAD_DOWN, false}};
        for (const Kind& k : kinds) {
            forget();
            int bad = 0, seen = 0;
            auto visit = [&](int downs, Screen want) { g.sel = 0; const bool grid=g.screen==SC_MAIN||g.screen==SC_SETTINGS||g.screen==SC_PAUSE;
                for (int i = 0; i < (grid?downs/2:downs); i++) press(k.down, k.pad, 40);
                if(grid&&downs%2)press(k.down==key::S?key::D:DPAD_RIGHT,k.pad,40); press(k.yes, k.pad, 40); bad += g.screen != want; seen++; };
            auto leave = [&](Screen want) { press(k.no, k.pad, 40); bad += g.screen != want; };
            visit(0, SC_SETUP); leave(SC_MAIN); visit(1, SC_SETUP); leave(SC_MAIN); visit(2, SC_SETUP); leave(SC_MAIN); visit(3, SC_JOIN); leave(SC_MAIN); visit(6, SC_HELP); leave(SC_MAIN); visit(4, SC_LAN); leave(SC_MAIN);
            visit(5, SC_SETTINGS); visit(0, SC_CONTROLS); visit(0, SC_BINDS); leave(SC_CONTROLS); visit(1, SC_PADS); leave(SC_CONTROLS); leave(SC_SETTINGS);
            visit(1, SC_CAMERA); leave(SC_SETTINGS); visit(2, SC_VIDEO); leave(SC_SETTINGS); visit(3, SC_AUDIO); leave(SC_SETTINGS); leave(SC_MAIN);
            check(!bad, "a %s reaches and leaves all %d menus", k.name, seen);
        }
        for (int r = 0; r < 3; r++) {  // binding, on each
            const Kind& k = kinds[r]; const int slot = r ? r + 2 : 1, code = r == 0 ? int(BTN_L2) : r == 1 ? 46 : 183;
            forget(); g.open(SC_BINDS); g.bindSlot = slot; press(k.yes, k.pad, 40); press(code, k.pad, 40);
            const uint16_t got = cfg.bind[0][slot]; key1(code, 1, 40, k.pad); run(.05f); const bool works = input.action(A_GAS) > .9f; key1(code, 0, 40, k.pad); run(.05f);
            press(k.no, k.pad, 40);
            check(got && works && g.screen == SC_MAIN, "a %s changes a button, and it works", k.name);
        }
        cfg.defaultBinds(); forget();
        forget(); g.screen = SC_MAIN; g.sel = 3; press(BTN_A, true, 50);
        {
            auto trigger = [&](int dev, float v) { input.push({now, uint16_t(AXIS_FLAG | AX_RT), true, v, dev}); };
            for (int id : {101, 102, 103, 104}) { trigger(id, .92f); trigger(id, .68f); trigger(id, 1); }
            run(.1f);
            bool separate = g.screen == SC_JOIN && g.joined() == 4;
            for (int i = 0; i < 4; i++) separate &= input.dev[i] == 101 + i && !g.players[i].ready;
            trigger(102, 0); trigger(102, .95f); run(.1f);
            separate &= g.players[1].ready && !g.players[0].ready && !g.players[2].ready && !g.players[3].ready;
            for (int id : {101, 102, 103, 104}) trigger(id, 0);
            run(.1f);
            printf("%s four independent RT joins and only P2 readies after releasing\n", separate ? "ok  " : "FAIL");
        }
        forget(); g.depth = 0; g.screen = SC_MAIN;
        press(BTN_L3, true, 50); press(BTN_L3, true, 51); g.sel = 3; shot("14-two-pads");
        forget(); g.screen = SC_MAIN; g.sel = 3; press(BTN_A, true, 50); press(BTN_A, true, 50); press(DPAD_CENTER, false, 52); press(ENTER, false, 53); press(key::D, false, 53); shot("15-join");
        check(g.joined() == 3 && input.dev[0] == 50 && input.dev[1] == 52 && input.dev[2] == 53, "a gamepad, a remote and a keyboard join");
        input.remove(50); run(.05f); check(g.joined() == 2, "one that is switched off leaves the join screen");
        g.players[1] = g.players[2] = Player(); g.screen = SC_NONE; g.open(SC_MAIN); forget();
        input.menu = false;
        for (int i = 0; i < 400; i++) for (int k = 0; k < 4; k++) input.push({now + i, uint16_t(AXIS_FLAG | AX_LX), true, sinf(i + k), 60 + k});
        input.push({now + 400, uint16_t(BTN_A), true, 1, 60}); InputEvent e; int got = 0; bool last = false;
        while (input.popBefore(now + 1000, e)) { got++; last = e.code == BTN_A; }
        check(last && got < 200, "four restless sticks leave room for a button press");
        forget();
    }
    if (what.empty() || what == "codes") {   // the pages for join codes, with nobody at the other end
        strcpy(lan::service, "http://127.0.0.1:9");
        g.open(SC_MAIN); for (int i = 0; i < 2; i++) press(key::DPAD_DOWN); shot("50-together-main"); press(key::BTN_A); run(.5f, true); shot("51-together");
        const bool list = g.screen == SC_LAN;
        press(key::DPAD_DOWN); press(key::DPAD_DOWN); press(key::BTN_A);
        const bool page = g.screen == SC_CODE;
        press(key::DPAD_DOWN); press(key::BTN_A); press(key::DPAD_UP); press(key::DPAD_RIGHT); press(key::A + 'K' - 'A', false); press(key::A + 'A' - 'A', false); shot("52-code");
        const bool typed = !strcmp(g.typed, "CZKBB") && g.sel == 3;
        press(key::BTN_START);
        const bool asks = g.net.s.far.state == lan::Far::JOINING;
        for (int i = 0; i < 100 && g.net.s.far.state == lan::Far::JOINING; i++) { usleep(20000); run(.1f); }
        run(.1f, true); shot("53-code-failed");
        const bool fails = g.net.s.far.state == lan::Far::FAILED && g.net.s.far.trouble == lan::Far::NO_SERVICE;
        press(key::BTN_B); const bool back = g.screen == SC_LAN && g.net.s.far.state == lan::Far::OFF;
        press(key::DPAD_UP); press(key::BTN_A);
        const bool lobby = g.screen == SC_LOBBY && g.net.s.role == lan::HOST && g.net.s.far.state == lan::Far::ASKING;
        g.net.s.far.state = lan::Far::OPEN; strcpy(g.net.s.far.code, "KWXRT"); run(.1f, true); shot("54-code-lobby");
        press(key::BTN_B); press(key::BTN_B);
        check(list && page && typed && asks && fails && back && lobby && g.net.s.role == lan::OFF, "join codes: list %d, page %d, typed %d (%s), asks %d, fails %d, back %d, lobby %d", list, page, typed, g.typed, asks, fails, back, lobby);
        lan::service[0] = 0;
        g.screen = SC_NONE; g.open(SC_MAIN); run(.5f, true);
    }
    if (what.empty() || what == "shots") {
        run(1, true); shot("01-main");
        press(BTN_A); shot("02-cup"); press(BTN_B);
        press(DPAD_RIGHT); press(BTN_A); shot("03-single"); press(BTN_B);
        press(DPAD_LEFT); press(DPAD_DOWN); press(BTN_A); shot("04-trial"); press(BTN_B);
        press(DPAD_RIGHT); press(BTN_A);
        press(BTN_A, true, 1); press(BTN_A, true, 2); press(BTN_A, true, 3); press(DPAD_RIGHT, true, 3); press(DPAD_DOWN, true, 3); press(BTN_A, true, 1); shot("05-join");
        press(BTN_A, true, 2); press(BTN_A, true, 3); press(BTN_A, true, 1); shot("06-split-setup");
        press(BTN_B); press(BTN_B, true, 4); press(DPAD_LEFT); press(DPAD_DOWN); press(BTN_A); shot("06-same-wifi"); press(BTN_B); press(DPAD_RIGHT); press(BTN_A); shot("07-settings");
        press(BTN_A); shot("08-controls"); press(BTN_A); shot("09-binds"); press(BTN_B); press(BTN_B);
        press(DPAD_DOWN);
        press(BTN_A); shot("10-video"); press(BTN_B); press(BTN_B); press(DPAD_LEFT); press(DPAD_DOWN); press(BTN_A); shot("11-help"); press(BTN_B);
        for (int i = 0; i < 3; i++) press(DPAD_UP);
        press(BTN_A); press(BTN_A);  // a cup
        run(1.6f, true); shot("20-intro"); press(BTN_A); run(1.9f, true); shot("21-countdown");
        g.autopilot = true;
        run(2.0f, true); shot("22-go"); run(5, true); shot("23-race"); run(9, true); shot("24-race"); run(12, true); shot("25-race");
        g.autopilot = false; key1(BTN_R1, 1); key1(BTN_Y, 1); run(.6f, true); shot("26-item"); key1(BTN_Y, 0);
        press(BTN_START); shot("27-pause"); press(BTN_START); g.autopilot = true;
        while (g.screen != SC_RESULT) step(16666667, false);
        run(1.2f, true); shot("28-result");
        for (int i = 0; i < 3; i++) { press(BTN_A); run(.2f); press(BTN_A); while (g.screen != SC_RESULT) step(16666667, false); run(1.2f, true); }
        shot("29-cup-result"); press(BTN_A); shot("30-podium"); press(BTN_B);
        for (int k = 2; k <= 4; k++) {
            for (int p = 0; p < k; p++) { g.players[p] = Player(); g.players[p].body = uint8_t(6 + p); g.players[p].colour = uint8_t(apart(p)); input.assign(p, p + 1); }
            g.numPlayers = k; g.screen = SC_NONE; g.mode = M_MENU; g.start(M_SINGLE, k == 4 ? 7 : k); run(.2f);
            while (g.race.clock < 14) step(16666667, g.race.clock > 13);
            shot("31-split" + std::to_string(k));
        }
        g.autopilot = false;
        if (what == "shots") return 0;
    }
    if (what.empty() || what == "start") {  // the start turbo, and no walls of light right after it
        input.releaseAll();  // what comes before leaves keys down
        const float gas = cfg.v[S_AUTO_GAS];
        cfg.v[S_AUTO_GAS] = 0;
        g.players[0] = Player(); g.players[0].body = 6; g.players[0].colour = CYAN; g.numPlayers = 1; g.screen = SC_NONE; g.autopilot = false;
        static const char* const HOW[4] = {"late", "good", "perfect", "early"};
        static constexpr float HELD[4] = {.05f, .8f, 1.6f, 2.6f};
        float after[4] = {}, first = 99;
        int kinds = 0;
        for (int n = 0; n < 4; n++) {
            g.mode = M_MENU; g.start(M_TRIAL, 0); run(.2f);
            while (g.phase == P_LOADING) step(16666667, false);
            g.race.clock = -3.6f;
            for (bool on = false; g.race.clock < 1.5f; step(16666667, false)) {
                if (!on && g.race.clock > -HELD[n]) { key1(key::W, 1, 40, false); on = true; }
                if ((n == 1 || n == 2) && fabsf(g.race.clock + .5f) < .009f) { run(.03f, true); shot(std::string("41-revs-") + HOW[n]); }
                if ((n == 1 || n == 2) && fabsf(g.race.clock - .3f) < .009f) { run(.03f, true); shot(std::string("41-start-") + HOW[n]); }
            }
            const Kart& k = g.cur.kart[0];
            after[n] = len(k.vel); kinds += (n == 1 || n == 2) && k.start >= 0 && k.perfect == (n == 2);
            key1(key::W, 0, 40, false);
        }
        // Held since before the flight round the track, or pressed to skip it, and never let go. A remote drives by itself
        const struct { int key; bool remote, skips; const char* name; } HOLD[] = {{key::W, false, false, "the accelerator held all along"}, {key::W, false, true, "the accelerator that skipped the flight"}, {key::DPAD_CENTER, true, false, "OK held on a remote"}, {key::DPAD_UP, true, true, "Up on a remote that skipped the flight"}};
        for (const auto& h : HOLD) {
            input.releaseAll(); cfg.v[S_AUTO_GAS] = h.remote ? 1 : 0;
            g.mode = M_MENU; g.start(M_TRIAL, 0);
            if (!h.skips) key1(h.key, 1, 0, false);
            run(.2f);
            while (g.phase == P_LOADING) step(16666667, false);
            run(.5f);
            if (h.skips) { key1(h.key, 1, 0, false); run(.1f); }
            const bool skipped = g.race.clock > -4;
            if (!skipped) g.race.clock = -3.6f;
            while (g.race.clock < 1.5f) step(16666667, false);
            const float v = len(g.cur.kart[0].vel);
            check(skipped == h.skips && v > 700, "with %s the car leaves at GO (%.0f after 1.5 s)", h.name, v);
            key1(h.key, 0, 0, false);
        }
        cfg.v[S_AUTO_GAS] = 0; input.releaseAll();
        g.autopilot = true; g.mode = M_MENU; g.start(M_SINGLE, 0); run(.2f);
        while (g.phase == P_LOADING) step(16666667, false);
        for (g.race.clock = -.5f; g.race.clock < 12; step(16666667, false)) {
            if (fabsf(g.race.clock - .5f) < .009f) { run(.03f, true); shot("41-start-all"); }
            for (const LightWall& w : g.race.walls) for (const LightWall::Post& q : w.post) if (q.kind) first = fminf(first, g.race.clock);
        }
        g.autopilot = false;
        check(kinds == 2 && after[2] > after[1] + 150 && after[1] > after[0] + 80 && after[3] < after[0], "after 1.5 s a perfect start does %.0f, a good one %.0f, none %.0f and one too early %.0f", after[2], after[1], after[0], after[3]);
        check(first >= Race::NO_WALLS && first < 12, "the first wall of light stands %.1f s after GO", first);
        cfg.v[S_AUTO_GAS] = gas;
        if (what == "start") return 0;
    }
    if (what.empty() || what == "near") {  // boxes, modules, pads and chambers, just ahead of the car
        g.autopilot = true;
        auto until = [&](int track, float s, const char* name) {
            const Kart& k = g.now().kart[0];
            race(track, 6);
            for (int i = 0; i < 60 * 80 && fabsf(Race::distance(g.race.track, k.at.s, s)) > 60; i++) step(16666667, false);
            shot(name);
        };
        auto first = [&](int track, FeatureKind k) { static Track t; t.build(track, false); for (const Feature& f : t.features) if (f.kind == k && f.way < 0) return f.s; return 0.f; };
        g.race.load(0, false); const float box = g.race.track.cubes[0].s;
        until(0, box - 700, "40-boxes"); until(0, box - 330, "45-boxes-close");
        const auto& data = g.race.track.data;
        for (size_t i = 0; i + 3 < data.size(); i++) if (data[i].s == data[i + 3].s && data[i].s > 20000) { until(0, data[i].s - 800, "46-modules"); break; }
        until(0, first(0, FT_CHARGE) - 700, "41-charge"); until(0, first(0, FT_CHAMBER) - 900, "42-chamber");
        until(6, first(6, FT_CHAMBER) - 700, "43-roof"); until(1, first(1, FT_CHAMBER) + 700, "44-inside");
        auto danger = [&](int track, HazardKind k) { static Track t; t.build(track, false); for (const Hazard& z : t.hazards) if (z.kind == k && z.way < 0) return z.s; return 0.f; };
        const struct { int track; HazardKind k; const char* name; } Z[] = {{2, HZ_FIREWALL, "50-firewall"}, {1, HZ_WORM, "51-worm"}, {0, HZ_CORRUPT, "52-corrupt"}, {2, HZ_POPUP, "53-popup"}, {0, HZ_TROJAN, "54-trojan"}, {4, HZ_PRESS, "55-press"}, {4, HZ_SWEEPER, "56-bomb"}, {1, HZ_ROTOR, "5a-rotor1"}, {3, HZ_ROTOR, "5b-rotor3"}, {7, HZ_ROTOR, "5c-rotor7"}, {6, HZ_PRESS, "5d-press6"}};
        for (const auto& z : Z) until(z.track, danger(z.track, z.k) - (z.k == HZ_ROTOR ? 1700 : 650), z.name);
        until(0, first(0, FT_SLUDGE) - 600, "57-sludge");
        for (int side = 0; side < 4; side++) {  // a bomb from all around
            g.autopilot = false;
            race(4, 1);
            for (int i = 1; i < g.race.cars; i++) physics::kart(i).gone = 1e6f;
            const Track& t = g.race.track;
            for (const Hazard& z : t.hazards) if (z.kind == HZ_SWEEPER && z.way < 0) {
                const Sample s = t.at(z.s + (side == 1 ? 420 : side == 3 ? 0 : -420));
                const float lat = g.race.danger(z, g.race.clock + .5f).lat + (side == 3 ? 420 : 0);
                const V3 f = side == 1 ? -s.f : side == 3 ? -s.r : s.f, p = t.surface(s, lat) + s.u * 18;
                Kart& mine = physics::kart(0); mine.gone = 0; mine.safe = 9;
                physics::put(0, p, Basis{f, norm(cross(s.u, f)), s.u}, {}); mine.at = t.locate(p, -1);
                shot("56-bomb" + std::to_string(side), .5f);
                break;
            }
            g.autopilot = true;
        }
        for (int t = 0; t < NUM_TRACKS; t++) {  // the beginning of the longest straight of every track
            static Track k; k.build(t, false);
            int best = 0, at = 0;
            for (int i = 0, run = 0; i < k.n() * 2; i++) { run = fabsf(k.sample[k.wrap(i)].bend) < 1 / 9000.f ? run + 1 : 0; if (run > best) best = run, at = i - run; }
            char name[32]; snprintf(name, sizeof name, "7%d-straight", t);
            until(t, k.sample[k.wrap(at + 3)].s, name);
            printf("     %s: the longest straight is %.0f m, %.0f%% of a lap\n", TRACKS[t].name, best * k.length / k.n() / 100, 100.f * best / k.n());
        }
        for (int t : {0, 5}) {  // alone, to see that nobody can miss the way into a backdoor
            race(t, 1);
            g.mode = M_MENU; g.start(M_TRIAL, t);
            const Kart& k = g.now().kart[0];
            while (g.race.clock < 1) step(16666667, false);
            for (int i = 0; i < 60 * 80 && Race::distance(g.race.track, k.at.s, g.race.track.cuts[0].from) > 2100; i++) step(16666667, false);
            shot(t ? "58-door2" : "58-door");
        }
        for (int t : {0, 3}) {  // and into a backdoor, driven by a bot that always dares
            const Kart& k = g.now().kart[0];
            for (int go = 0; go < 3 && k.at.cut < 0; go++) {  // others in its way can keep it out for a whole race
                race(t, 4);
                for (int i = 0; i < 60 * 200 && k.at.cut < 0; i++) { g.race.bots[0].dare = true; step(16666667, false); }
            }
            check(k.at.cut >= 0, "a bot finds the backdoor of %s", TRACKS[t].name);
            run(1.1f); shot(t ? "60-backdoor" : "59-backdoor");
        }
        g.autopilot = false;
        if (what == "near") return 0;
    }
    if (what == "tour") {  // tour <track> [pictures]: once round it behind a bot, then along each of its other ways
        const int t = argc > 2 ? atoi(argv[2]) : 0, n = argc > 3 ? atoi(argv[3]) : 15;
        g.autopilot = true;
        const Kart& k = g.now().kart[0];
        const float L = (race(t, .5f), g.race.track.length);
        char name[40];
        for (int i = 0; i < n; i++) {
            const float to = L * (i + .35f) / n;
            for (int f = 0; f < 60 * 60 && fabsf(Race::distance(g.race.track, k.at.s, to)) > 200; f++) step(16666667, false);
            snprintf(name, sizeof name, "t%d-%02d", t, i); shot(name, .1f);
        }
        for (int c = 0; c < int(g.race.track.cuts.size()); c++) {
            race(t, 1);
            for (int i = 0; i < 60 * 260 && k.at.cut != c; i++) { g.race.bots[0].door = c; g.race.bots[0].dare = true; step(16666667, false); }
            if (k.at.cut != c) { printf("     never on way %d of %s\n", c, TRACKS[t].name); continue; }
            for (int i = 0; i < 4; i++) { snprintf(name, sizeof name, "t%d-way%d-%d", t, c, i); shot(name, i ? .9f : .3f); }
        }
        return 0;
    }
    if (what == "fast") {  // at top speed: on the road, then off a ramp and through a trick
        g.autopilot = true;
        const Kart& k = g.now().kart[0];
        for (int t : {1, 3, 4}) {
            race(t, 6);
            int held = 0;
            const std::string name = "8" + std::to_string(t);
            for (int i = 0; i < 60 * 60 && held < 30; i++) { held = k.supersonic && k.onGround ? held + 1 : 0; step(16666667, false); }
            shot(name + "-road");
            for (int i = 0; i < 60 * 90 && !(k.supersonic && k.air > .12f); i++) step(16666667, false);
            shot(name + "-air0"); run(.12f, true); shot(name + "-air1"); run(.2f, true); shot(name + "-air2"); run(.35f, true); shot(name + "-air3");
            printf("     %s: held %d, supersonic %d, air %.2f\n", TRACKS[t].name, held, k.supersonic, k.air);
        }
        // Breaking through, half a second long
        race(0, 6);
        while (g.now().kart[0].supersonic) step(16666667, false);
        while (!g.now().kart[0].supersonic) step(16666667, false);
        run(.06f, true); shot("88-sonic1"); run(.12f, true); shot("88-sonic2");
        return 0;
    }
    if (what.empty() || what == "clash") {  // into a light wall across a straight, at every angle
        g.autopilot = false;
        const Kart& k = g.now().kart[0];
        const float help = cfg.v[S_HELP], gas = cfg.v[S_AUTO_GAS];
        cfg.v[S_HELP] = 0; cfg.v[S_AUTO_GAS] = 2;
        for (int body : {0, 6}) for (float deg : {8.f, 20.f, 32.f, 50.f, 80.f}) {
            cfg.v[S_BODY] = 6;
            race(0, 4); input.releaseAll();
            for (auto* all : {&g.race.track.cubes, &g.race.track.data}) for (Cube& c : *all) c.on = -1;
            g.race.track.hazards.clear();  // only the wall counts here
            for (Shot& q : g.race.shots) q = Shot();
            for (LightWall& w : g.race.walls) w = LightWall();
            static Track t; t.build(0, false);
            int at = 0, best = 0;
            auto bare = [&](float at) { for (const Feature& f : t.features) if (f.way < 0 && at > f.s - 500 && at < f.s + f.len + 500) return false; return true; };  // no pads or ramps
            for (int i = 0, n = 0; i < t.n() * 2; i++) { const Sample& q = t.sample[t.wrap(i)]; n = fabsf(q.bend) < 1 / 9000.f && bare(q.s) ? n + 1 : 0; if (n > best) best = n, at = i - n; }
            const Sample s = t.sample[t.wrap(at + 12)];
            for (int i = 1; i < g.race.cars; i++) physics::kart(i).gone = 9;  // nobody else in the way
            // The wall runs along the middle of the road, laid by car 1
            const int by = 1;
            physics::kart(by).body = uint8_t(body);
            LightWall& w = g.race.walls[by];
            auto lay = [&] { for (int i = 0; i < 40; i++) w.post[(w.head + 40 + i) % LightWall::N] = {t.surface(t.sample[t.wrap(at + 4 + i)], 0) + s.u * 17, s.u, s.r, g.race.clock + 9, 1}; w.lit = g.race.clock + 9; };
            const float a = deg * float(M_PI) / 180;
            const V3 go = s.f * cosf(a) - s.r * sinf(a);
            Kart& mine = physics::kart(0);
            const V3 from = t.surface(s, 260) + s.u * 18 ;
            physics::put(0, from, Basis{go, norm(cross(s.u, go)), s.u}, go * 1900);
            mine.at = g.race.track.locate(from, t.wrap(at + 12));
            mine.data = 8; mine.spin = mine.safe = 0; mine.boost = 30; g.race.racer[0].clash = 0;
            float slow = 1e9f, lat = 1e9f; bool spun = false; int sparks = 0; float turned = 0;
            for (int f = 0; f < 50; f++) {
                for (Shot& q : g.race.shots) q = Shot();
                for (int i = 1; i < g.race.cars; i++) g.race.racer[i].item = g.race.racer[i].spare = IT_NONE;  // nor their items
                lay(); step(16666667, true);
                spun |= k.spin > 0; lat = fminf(lat, k.at.lat);
                if (g.race.racer[0].clash > .17f) { if (!sparks++) for (int q = 0; q < 3; q++) { step(16666667, true); shot("96-clash" + std::to_string(body) + "-" + std::to_string(int(deg)) + "-" + std::to_string(q), 0); } }
                if (sparks) slow = fminf(slow, len(k.vel));
            }
            turned = atan2f(-dot(k.vel, s.r), dot(k.vel, s.f)) * 180 / float(M_PI);
            const bool head = deg > 38;
            check(sparks && spun == head && (mine.data == 8) != head && (head || (slow > 1300 && lat > 15)), "%s's light wall at %.0f degrees: %s, %d sparks, no slower than %.0f of 1900, goes on at %.0f degrees and %.0f from it, %d of 8 modules left", body ? "a cycle" : "a car", deg, spun ? "spins" : "bounces", sparks, slow, turned, lat, mine.data);
        }
        cfg.v[S_HELP] = help; cfg.v[S_AUTO_GAS] = gas;
        if (what == "clash") return 0;
    }
    if (what.empty() || what == "tricks") {  // every trick, off the same ramp
        g.autopilot = false;
        const float help = cfg.v[S_HELP], gas = cfg.v[S_AUTO_GAS];
        cfg.v[S_HELP] = 0; cfg.v[S_AUTO_GAS] = 2;
        const Kart& k = g.now().kart[0];
        const float fast[4] = {1050, 1700, 2200, 2350}; const int load[4] = {0, 0, 2, 14};
        constexpr int PITCH[6] = {0, 0, 0, 1, -1, 1}, SIDE[6] = {0, 1, -1, 0, 0, 1};  // the stick, back is 1
        int runs = 0, done = 0, right = 0, kinds = 0, chained = 0, chains = 0, turned = 0, most = 0; float fastest = 0, jolt = 0, crooked = 0, late = 0, shortest = 9; uint64_t seen = 0;
        for (int tier = 0; tier < 4; tier++) for (int ask = 0; ask < 6; ask++) for (int again = 0; again < 4; again++) {
            race(0, 2); input.releaseAll();
            g.race.track.hazards.clear(); for (auto* all : {&g.race.track.cubes, &g.race.track.data}) for (Cube& c : *all) c.on = -1;
            for (int j = 1; j < g.race.cars; j++) physics::kart(j).gone = 1e6f;
            const Feature* ramp = nullptr;
            for (const Feature& f : g.race.track.features) if (f.kind == FT_RAMP && !ramp) ramp = &f;
            const Sample s = g.race.track.at(ramp->s - 150);
            const V3 p = g.race.track.surface(s, ramp->lat) + s.u * 18;
            Kart& mine = physics::kart(0);
            mine.gone = mine.spin = mine.free = 0; mine.boost = 20; mine.data = load[tier]; mine.safe = 5; mine.moves = uint8_t(again); mine.trick = 0;
            physics::put(0, p, Basis{s.f, s.r, s.u}, s.f * fast[tier]);
            mine.at = g.race.track.locate(p, -1);
            if (tier > 1) key1(BTN_A, 1);
            auto stick = [&](int d) { key1(AXIS_FLAG | AX_LX, float(SIDE[d])); key1(AXIS_FLAG | AX_LY, float(PITCH[d])); };
            // The last of the four presses again and again, each time another way
            const bool chain = again == 3;
            bool began = false, whole = false, down = true; int first = -1, pressed = 0, casts = 0, stunt = 0, asks = ask; float left = 0, was_trick = 0; Motion was = g.sway[0].air;
            for (int f = 0; f < 60 * 3; f++) {
                if (k.air > .01f && f > 8 && !began) { stick(ask); key1(AXIS_FLAG | AX_LT, 1); down = true; }  // not while it settles on the road
                step(16666667, true);
                const Motion& w = g.sway[0].air;
                if (k.trick > 0) {
                    if (!began) { began = true; stunt = k.stunt; key1(AXIS_FLAG | AX_LT, 0); if (!chain) stick(0); }
                    left = k.land; if (first < 0) first = w.clip;
                    if (w.clip >= 0 && !(seen >> w.clip & 1) && w.at > .42f) {
                        seen |= 1ull << w.clip; kinds++;
                        std::string name = tricks::name(w.clip); for (char& c : name) if (c == ' ') c = '-';
                        shot("a" + std::to_string(w.clip) + "-" + name, 0);
                    }
                    if (chain && k.casts > casts) { if (casts++ && k.askSide == SIDE[asks] && k.askPitch == PITCH[asks]) turned++; key1(AXIS_FLAG | AX_LT, 0); down = false; }
                    if (chain && k.casts > pressed) { shortest = fminf(shortest, k.casts > 1 ? was_trick : 9); pressed = k.casts; } was_trick = k.trick;
                    if (chain && k.trick > .05f) { if (k.land > ROOM + .05f && !down) { asks = (asks + 1) % 6; stick(asks); key1(AXIS_FLAG | AX_LT, 1); down = true; } }
                } else if (began && !whole) {
                    whole = true; stick(0); key1(AXIS_FLAG | AX_LT, 0);
                    runs++; late = fmaxf(late, left);
                    const float off = len(angle(was.pose)) * 180 / float(M_PI);
                    done += off < 15; if (off >= 15) printf("     tier %d, %s: %.0f degrees off as it lands, %d casts, %.2f s left\n", stunt, was.clip >= 0 ? tricks::name(was.clip) : "-", off, casts, left);
                    crooked = fmaxf(crooked, off);
                }
                if (began && !whole) { fastest = fmaxf(fastest, len(angle(w.pose * ~was.pose))); jolt = fmaxf(jolt, len(w.spin - was.spin)); }
                was = w;
                if (whole && k.air <= 0) break;
            }
            constexpr int ASKS[6] = {ASK_NONE, ASK_SIDE, ASK_SIDE, ASK_BACK, ASK_FRONT, ASK_BACK_SIDE};
            const int before = right;
            right += first >= 0 && tricks::asks(first) & ASKS[ask] && tricks::fits(first, stunt) && (!SIDE[ask] || k.moves > 1 + again || k.way == SIDE[ask]);
            if (stunt != tier) printf("     tier %d instead of %d\n", stunt, tier);
            if (right == before) printf("     asked for %d at tier %d, got %s at tier %d to side %d, %d tricks\n", ask, tier, first < 0 ? "-" : tricks::name(first), stunt, k.way, k.moves - again);
            if (chain) { chains++; chained += casts > 1; } most = std::max(most, int(k.casts));
        }
        check(right == 96, "the stick and the speed pick the trick (%d of 96)", right);
        check(done >= 92 && runs >= 94 && crooked < 40, "%d of %d are round before the car is down, at most %.0f degrees off, %.2f s sooner than expected", done, runs, crooked, late);
        check(shortest > RECAST - .03f && shortest < RECAST + .15f, "the next one starts %.2f s after the last at the soonest", shortest / tempo);
        check(most >= 2 && most <= MAX_CASTS, "no jump holds more than %d tricks, however often it is pressed", most);
        check(chained >= chains / 6 && turned >= chained, "%d of %d jumps ran one trick on into another, %d followed the stick", chained, chains, turned);
        check(kinds >= 35 && jolt < 28 && fastest < .9f, "%d of %d tricks seen, at most %.0f degrees a frame and %.0f radians a second from one frame to the next", kinds, tricks::count(), fastest * 180 / float(M_PI), jolt);
        cfg.v[S_HELP] = help; cfg.v[S_AUTO_GAS] = gas;
        if (what == "tricks") return 0;
    }
    if (what.empty() || what == "map") {  // the dots of the cars lie on the line of the road, mirrored too
        const bool was = cfg.on(S_MIRROR);
        for (int id = 0; id < NUM_TRACKS; id++) for (int mir = 0; mir < 2; mir++) {
            cfg.v[S_MIRROR] = float(mir);
            race(id, -9);
            V3 grid[MAX_CARS];
            for (int i = 0; i < g.race.cars; i++) grid[i] = g.now().kart[i].pos;
            float moved = 0;
            while (g.race.clock < -.1f) { step(16666667, false); for (int i = 0; i < g.race.cars; i++) moved = fmaxf(moved, len(g.now().kart[i].pos - grid[i])); }
            check(moved < 40, "%s%s: nobody is pushed off their place on the grid before the start (%.0f)", TRACKS[id].name, mir ? " mirrored" : "", moved);
            const auto& o = g.outline[id];
            auto off = [&](V3 p) {  // how far a place is from the line of the road
                float best = 9;
                for (int i = 0; i < o.n; i++) {
                    const int j = (i + 1) % o.n;
                    const V3 a(o.x[i], o.y[i], 0), d = V3(o.x[j], o.y[j], 0) - a;
                    best = fminf(best, len(p - a - d * clampf(dot(p - a, d) / fmaxf(dot(d, d), 1e-9f), 0, 1)));
                }
                return best;
            };
            float worst = 0;
            for (const Sample& k : g.race.track.sample) {
                worst = fmaxf(worst, off(g.onMap(k.pos)));
            }
            check(worst * 200 < 2, "%s%s: the middle of the road is at most %.1f pixels off its line on a map of 200", TRACKS[id].name, mir ? " mirrored" : "", worst * 200);
            float loose = 0, gap = 0;  // both ends of every other way are on that line, and it has no long pieces
            for (const Cut& c : g.race.track.cuts) {
                V3 at[Game::WAY];
                g.wayOnMap(c, at);
                loose = fmaxf(loose, fmaxf(off(at[0]), off(at[Game::WAY - 1])));
                for (int i = 1; i < Game::WAY; i++) gap = fmaxf(gap, len(at[i] - at[i - 1]) / fmaxf(len(at[Game::WAY - 1] - at[0]), .1f));
            }
            check(loose * 200 < 2 && gap < .5f, "%s%s: its other ways meet the road on the map, %.1f pixels off at most", TRACKS[id].name, mir ? " mirrored" : "", loose * 200);
            float sharp = 0;  // a way that keeps too far to the inside of a bend would fold over itself
            for (const Cut& c : g.race.track.cuts) for (int i = c.in + 1; i < c.out; i++)
                sharp = fmaxf(sharp, acosf(clampf(dot(norm(c.sample[i].pos - c.sample[i - 1].pos), norm(c.sample[i + 1].pos - c.sample[i].pos)), -1, 1)) * 57.3f);
            check(sharp < 15, "%s%s: its other ways run smoothly, %.1f degrees from one piece to the next at most", TRACKS[id].name, mir ? " mirrored" : "", sharp);
            if (mir) { run(3); shot(("map" + std::to_string(id)).c_str()); }
        }
        cfg.v[S_MIRROR] = was;
        g.mirror = was;
        if (what == "map") return 0;
    }
    if (what.empty() || what == "feel") {  // the start, how steering builds up, and what is solid
        g.autopilot = false;
        const float help = cfg.v[S_HELP], gas = cfg.v[S_AUTO_GAS];
        cfg.v[S_HELP] = 0; cfg.v[S_AUTO_GAS] = 0;
        const Kart& k = g.now().kart[0];
        const char* const as[4] = {"at GO", "a little early", "at the right moment", "far too early"};
        const float early[4] = {0, .6f, 1.6f, 2.6f};
        float got[4];
        for (int i = 0; i < 4; i++) {
            race(0, -3); input.releaseAll();
            for (int j = 1; j < g.race.cars; j++) physics::kart(j).gone = 1e6f;
            while (g.race.clock < -early[i]) step(16666667, false);
            key1(AXIS_FLAG | AX_RT, 1);
            if (i >= 2) { while (g.race.clock < -.2f) step(16666667, g.race.clock > -.25f); shot("9b-revs" + std::to_string(i)); }
            while (g.race.clock < .25f) step(16666667, false);
            shot("9b-start" + std::to_string(i));
            while (g.race.clock < 1.6f) step(16666667, false);  // before the road begins to swing: nobody steers
            got[i] = k.progress;
            key1(AXIS_FLAG | AX_RT, 0);
        }
        for (int i = 0; i < 4; i++) printf("     accelerating %s: %.0f from the line after 1.6 s\n", as[i], got[i]);
        check(got[2] > got[1] + 40 && got[1] > got[0] + 60 && got[3] < got[0] - 100, "the start pays for good timing, and not for haste");
        for (bool pad : {true, false}) {
            race(0, 4); input.releaseAll();
            g.race.track.hazards.clear(); for (auto* all : {&g.race.track.cubes, &g.race.track.data}) for (Cube& c : *all) c.on = -1;
            for (int j = 1; j < g.race.cars; j++) physics::kart(j).gone = 1e6f;
            const Sample s = g.race.track.at(plain(g.race.track));
            physics::put(0, s.pos + s.u * 18, Basis{s.f, s.r, s.u}, s.f * 1500);
            Kart& mine = physics::kart(0); mine.at = g.race.track.locate(s.pos, -1); mine.gone = mine.spin = 0;
            if (pad) { key1(AXIS_FLAG | AX_RT, 1); key1(AXIS_FLAG | AX_LX, 0); } else key1(DPAD_UP, 1, 0, false);
            run(.1f);
            if (pad) key1(AXIS_FLAG | AX_LX, 1); else key1(DPAD_RIGHT, 1, 0, false);
            float rate[3]; const float at[3] = {.1f, .25f, .7f}; float t0 = 0;
            for (int i = 0; i < 3; i++) { while (t0 < at[i]) { step(16666667, false); t0 += .016666667f; } const V3 f = k.rot.f; for (int j = 0; j < 4; j++) step(16666667, false); t0 += 4 * .016666667f; rate[i] = asinf(len(cross(f, k.rot.f))) / (4 * .016666667f); if (!pad && k.drift) break; }
            if (pad) check(rate[0] > .15f && rate[1] > rate[0] * 1.2f && rate[2] > rate[1] * 1.15f, "steering builds up: %.2f, %.2f, then %.2f rad/s", rate[0], rate[1], rate[2]);
            else printf("     with a remote: %.2f, %.2f rad/s\n", rate[0], rate[1]);
            input.releaseAll();
        }
        for (int from = 0; from < 3; from++) {  // through the underside of the road, and through a wall from behind. And not through it from above
            race(0, 4); input.releaseAll();
            for (int j = 1; j < g.race.cars; j++) physics::kart(j).gone = 1e6f;
            const Sample s = g.race.track.at(plain(g.race.track));
            const V3 p = from == 0 ? s.pos - s.u * 190 : from == 1 ? s.pos + s.r * (s.half + 130) + s.u * 200 : s.pos + s.u * 300, v = from == 0 ? s.u * 900 : from == 1 ? s.r * -900 + s.u * 150 : s.u * -900;
            physics::put(0, p, Basis{s.f, s.r, s.u}, v);
            Kart& mine = physics::kart(0); mine.at = g.race.track.locate(p, -1); mine.gone = 0; mine.spin = 0; mine.safe = 9;
            float up = -1e9f, down = 1e9f, in = 1e9f;
            for (int i = 0; i < 40; i++) { step(16666667, false); up = fmaxf(up, dot(k.pos - s.pos, s.u)); down = fminf(down, dot(k.pos - s.pos, s.u)); in = fminf(in, dot(k.pos - s.pos, s.r)); }
            if (from == 0) check(up > 60, "a car comes up through the road from below (%.0f)", up);
            if (from == 1) check(in < s.half - 60, "and through a wall from behind it (%.0f, the wall is at %.0f)", in, s.half);
            if (from == 2) check(down > 0, "but never down through it (%.0f)", down);
        }
        {   // Whichever way a car points and goes when it is hit, it ends up on its wheels, rolling, and facing the way the race goes
            int good = 0, all = 0; float worst = 1, slow = 1e9f;
            for (int track : {0, 1, 5, 7}) for (int way = 0; way < 8; way++) for (int hard = 0; hard < 2; hard++) {
                race(track, 2); input.releaseAll();
                for (int j = 1; j < g.race.cars; j++) physics::kart(j).gone = 1e6f;
                const Sample s = g.race.track.at(g.race.track.length * (.07f + .11f * way));
                bool under = false;  // of a ramp
                for (const Feature& q : g.race.track.features) under |= q.kind == FT_RAMP && q.way < 0 && s.s > q.s - 100 && s.s < q.s + q.len + 100;
                if (s.flags & (TF_GAP | TF_MAG) || under) continue;
                const V3 f = turn(s.f, s.u, way * float(M_PI) / 4), p = s.pos + s.u * 18;
                physics::put(0, p, Basis{f, norm(cross(s.u, f)), s.u}, f * 1300);
                Kart& mine = physics::kart(0); mine.at = g.race.track.locate(p, -1); mine.gone = mine.spin = mine.safe = 0; mine.charge = mine.ride = 0;
                KartEvents e; physics::hurt(0, hard, e);
                step(16666667, false);
                for (int i = 0; i < 200 && k.spin > 0; i++) step(16666667, false);
                const float faces = dot(k.rot.f, g.race.track.road(k.at).f);
                all++; good += faces > .9f && k.spin <= 0 && dot(k.rot.u, g.race.track.normal(g.race.track.road(k.at), k.at.lat)) > .7f;
                if (dot(k.vel, g.race.track.road(k.at).f) < 300) printf("     track %d way %d hard %d: %.0f, lat %.0f of %.0f, up %.0f, ground %d, s %.4f\n", track, way, hard, len(k.vel), k.at.lat, g.race.track.road(k.at).half, k.at.up, k.onGround, k.at.s / g.race.track.length);
                worst = fminf(worst, faces); slow = fminf(slow, dot(k.vel, g.race.track.road(k.at).f));
            }
            check(good >= all - 1, "%d of %d cars that are hit land facing along the track (at worst %.0f degrees off), rolling at %.0f or more", good, all, acosf(clampf(worst, -1, 1)) * 180 / float(M_PI), slow);
        }
        cfg.v[S_HELP] = help; cfg.v[S_AUTO_GAS] = gas;
        if (what == "feel") return 0;
    }
    if (what.empty() || what == "traffic") {  // up the ramp of a car carrier, over it and off its front; past the others
        g.autopilot = false;
        const Kart& k = g.now().kart[0];
        const float help = cfg.v[S_HELP], gas = cfg.v[S_AUTO_GAS];
        cfg.v[S_HELP] = 0; cfg.v[S_AUTO_GAS] = 2;
        int shown[NUM_LOOKS][2] = {}, boxes = 0, mods = 0, tried = 0, crashed = 0;
        for (int t = 0; t < NUM_TRACKS; t++) for (int m = 0; m < 2; m++) {
            g.mirror = m;
            race(t, 1); input.releaseAll();
            for (int i = 1; i < g.race.cars; i++) physics::kart(i).gone = 1e6f;
            const Track& tr = g.race.track;
            for (size_t n = 0; n < tr.hazards.size(); n++) {
                const Hazard& z = tr.hazards[n];
                if (z.kind != HZ_TANKER) continue;
                const bool shoot = m == 0 && !shown[z.look][z.period < 0]++;
                // Where the road is plain for a while: no jump, no half-pipe, nothing in the way
                auto plain = [&] {
                    const Race::Danger d = g.race.danger(z, g.race.clock);
                    for (float x = -1500; x < 4200; x += 300) { const Sample q = tr.at(d.s + x); if (q.flags & (TF_GAP | TF_MAG | TF_TUNNEL) || q.curls() || fabsf(q.bend) > 1 / 5000.f || q.u.z < .97f) return false; }
                    for (const Feature& f : tr.features) if (f.way < 0 && (f.kind == FT_RAMP || f.kind == FT_KICK) && fabsf(Race::distance(tr, d.s + 1200, f.s)) < 2800) return false;
                    for (const Hazard& o : tr.hazards) if (&o != &z && o.way < 0 && fabsf(Race::distance(tr, d.s + 1200, o.kind == HZ_TANKER ? g.race.danger(o, g.race.clock).s : o.s)) < 2800) return false;
                    for (float x = -1500; x < 3000; x += 300) { const Track::Rail r = tr.lane(z.period < 0, d.s + x); if (r.up > 5 || fabsf(r.lat - d.lat) > 60) return false; }
                    return true;
                };
                int waited = 0;
                for (; waited < 60 * 90 && !plain(); waited++) { for (int i = 0; i < g.race.cars; i++) physics::kart(i).gone = 1e6f; step(16666667, false); }
                if (waited == 60 * 90) continue;
                Kart& mine = physics::kart(0);
                const Race::Danger d = g.race.danger(z, g.race.clock);
                auto from = [&](float back, float lat) {
                    const Sample s = tr.at(d.s - back);
                    const V3 p = tr.surface(s, lat) + s.u * 18;
                    for (float& w : g.race.dataWait) w = 0;
                    for (float& w : g.race.cubeWait) w = 0;
                    mine.gone = 0; mine.spin = mine.safe = mine.free = 0; mine.boost = 30; mine.data = 4; mine.trick = 0;
                    physics::put(0, p, Basis{s.f, s.r, s.u}, s.f * 1600);
                    mine.at = tr.locate(p, -1);
                    g.race.racer[0].item = g.race.racer[0].spare = IT_NONE; g.race.racer[0].roll = 0;
                };
                auto follow = [&](float lat, bool on) {  // the stick towards a lane
                    const V3 to = tr.surface(tr.at(k.at.s + 420), lat) - k.pos;
                    key1(AXIS_FLAG | AX_LX, on ? clampf(atan2f(dot(to, k.rot.r), dot(to, k.rot.f)) * 3, -1, 1) : 0);
                };
                if (shoot) {
                    from(z.len + 700 + (z.period < 0 ? 700 : 0), d.lat + (z.period < 0 ? 330 : -330)); mine.vel = {}; shot("9a-look" + std::to_string(int(z.look)) + (z.period < 0 ? "-oncoming" : ""), .05f);
                }
                if (z.look == LK_RAMP) {
                    from(z.len + 700, d.lat);
                    float high = 0, slow = 1e9f; bool spun = false; int got = 0, on = 0; float air = 0;
                    for (int f = 0; f < 150; f++) {
                        follow(g.race.danger(z, g.race.clock).lat, air < .1f);
                        step(16666667, false);
                        const Race::Danger e = g.race.danger(z, g.race.clock);
                        const V3 q = k.pos - e.pos;
                        if (fabsf(dot(q, e.rot.f)) < z.len) { on++; high = fmaxf(high, dot(q, e.rot.u)); slow = fminf(slow, len(k.vel)); }  // what it costs to drive over it, not what comes after
                        air = fmaxf(air, k.air); spun |= k.spin > 0;
                        if (shoot && (f == 24 || f == 48 || f == 70)) { step(16666667, true); shot("97-carrier-" + std::to_string(f), 0); }
                    }
                    got = k.data > 4 ? 2 : g.race.racer[0].roll > 0 || g.race.racer[0].item ? 1 : 0;
                    boxes += got == 1; mods += got == 2;
                    if (!(high > 180 && got)) printf("     at %.3f, d.h %.2f, lat %.0f of %.0f, up %.0f, spun %d, curls %d, done %d\n", d.s / tr.length, d.h, k.at.lat, d.lat, k.at.up, spun, tr.at(d.s + 800).curls(), g.race.racer[0].done);
                    check(high > 180 && high < 480 && !spun && slow > 1000 && got && air > .1f, "%s%s, carrier %d: %.0f high on it, no slower than %.0f, %.2f s in the air, brings %s", TRACKS[t].name, m ? " mirrored" : "", int(n), high, slow, air, got == 2 ? "modules" : got ? "a box" : "nothing");
                } else {
                    // Straight at it, then along its side
                    from(z.len + 500 + (z.period < 0 ? 900 : 0), d.lat);
                    bool spun = false;
                    for (int f = 0; f < 80; f++) { follow(d.lat, true); step(16666667, false); if (shoot && f == (z.period < 0 ? 5 : 8)) { step(16666667, true); shot("98-traffic-" + std::to_string(int(z.look)) + (z.period < 0 ? "-oncoming" : ""), 0); } spun |= k.spin > 0; }
                    if (z.look != LK_STRIDER) { tried++; crashed += spun; }  // those are made to be driven under
                }
            }
        }
        g.mirror = false;
        check(crashed > tried * 8 / 10, "%d of %d times running into other machines is a crash, else a scrape", crashed, tried);
        check(boxes && mods, "%d carriers brought a box, %d modules", boxes, mods);
        // It goes round and round and never comes or goes
        for (int t = 0; t < NUM_TRACKS; t++) {
            race(t, 1);
            float leap = 0, least = 1; int turns = 0, all = 0;
            for (const Hazard& z : g.race.track.hazards) {
                if (z.kind != HZ_TANKER) continue;
                all++;
                float gone = 0;
                Race::Danger was = g.race.danger(z, 5);
                for (int i = 1; i < 60 * 300; i++) {
                    const Race::Danger d = g.race.danger(z, 5 + i / 60.f);
                    leap = fmaxf(leap, len(d.pos - was.pos)); least = fminf(least, d.h);
                    gone += fabsf(Race::distance(g.race.track, was.s, d.s));
                    was = d;
                }
                turns += gone > g.race.track.length;
            }
            check(all && leap < 90 && least >= 1 && turns == all, "%s: %d machines, always there, never further than %.0f from one frame to the next, and %d of them go all the way round", TRACKS[t].name, all, leap, turns);
        }
        // Two items: the older one goes first
        race(0, 2);
        Racer& r = g.race.racer[0];
        r.item = r.spare = IT_NONE; r.roll = .01f; run(.05f);
        const ItemKind first = r.item;
        r.roll = .01f; run(.05f);
        const ItemKind second = r.spare;
        shot("99-two-items");
        for (int a = 0; a < 3; a++) { r.roll = 0; r.item = a ? IT_DISC : IT_SHIELD; r.count = 1; r.spare = a == 1 ? IT_NONE : IT_SURGE; r.spares = 3; if (a == 1) r.roll = 1; if (a == 2) r.shield = 9; run(.05f); shot("99-slots" + std::to_string(a)); } r.roll = 0; r.shield = 0;
        r.item = first; r.count = 1; r.spare = second; r.spares = 1;
        check(first && second && r.item == first, "holds %s, then %s", ITEMS[first].name, ITEMS[second].name);
        r.item = IT_SHIELD; r.count = 1; r.spare = IT_SURGE; r.spares = 3;
        input.push({now, uint16_t(cfg.bind[A_ITEM][0]), true, 1, 0, 0}); run(.05f); input.push({now, uint16_t(cfg.bind[A_ITEM][0]), true, 0, 0, 0}); run(.05f);
        check(r.shield > 0 && r.item == IT_SURGE && r.count == 3 && !r.spare, "the older one is used, and the newer takes its place (%s x%d)", ITEMS[r.item].name, r.count);
        cfg.v[S_HELP] = help; cfg.v[S_AUTO_GAS] = gas;
        if (what == "traffic") return 0;
    }
    if (what.empty() || what == "walls") {  // light walls behind a cycle and a car, from behind and from another car
        g.autopilot = true;
        for (int body : {6, 0, 3}) {
            cfg.v[S_BODY] = float(body);
            race(0, 4);
            for (int i = 0; i < 60 * 60 && !(fabsf(g.race.track.at(g.now().kart[0].at.s).bend) < 1 / 12000.f && g.now().kart[0].onGround && g.now().kart[0].spin <= 0); i++) step(16666667, false);
            physics::kart(0).charge = 4; run(1.2f, true); shot("95-walls" + std::to_string(body));
            const LightWall& w = g.race.walls[0];
            const LightWall::Post& p = w.post[(w.head + LightWall::N - 5) % LightWall::N];
            check(p.kind == 1 && LightWall::high(body) == (body == 6 ? 54 : 45), "body %d leaves %d of them, %.0f high", body, LightWall::row(body) > 0 ? 2 : 1, LightWall::high(body) - LightWall::LOW);
        }
        cfg.v[S_BODY] = 6; g.autopilot = false;
        if (what == "walls") return 0;
    }
    if (what.empty() || what == "tips") {  // the buttons on screen, for each kind of controller
        for (int i = 0; i < 4; i++) {  // Xbox, PlayStation, keyboard, remote
            auto touch = [&] { if (i < 2) { input.push({now, uint16_t(BTN_L3), true, 1, 0, uint8_t(i)}); input.push({now, uint16_t(BTN_L3), true, 0, 0, uint8_t(i)}); } else { const int k = i == 2 ? int(E) : int(DPAD_LEFT); key1(k, 1, 0, false); key1(k, 0, 0, false); } run(.03f); };
            g.autopilot = true;
            for (auto& n : g.players[0].tipSeen) n = 0;
            race(0, -2); touch(); shot("90-tips" + std::to_string(i) + "-start");
            while (g.race.clock < 5) step(16666667, false);
            g.race.racer[0].item = IT_DISC; g.race.racer[0].count = 1; g.race.racer[0].roll = 0; g.autopilot = false; touch(); shot("91-tips" + std::to_string(i) + "-item"); g.autopilot = true;
            int seen = 0;
            for (int f = 0; f < 60 * (seen ? 50 : 140) && !(seen & 1 << TIP_TRICK && seen & 1 << TIP_DRIFT) && !g.race.racer[0].done; f++) {
                step(16666667, false);
                if (!seen && f > 60 * 60) physics::kart(0).boost = 100;  // a bot that does everything right needs no other tip
                const Player& p = g.players[0];
                if (p.tipTime > .5f && !(seen & 1 << p.tip)) { seen |= 1 << p.tip; shot("92-tips" + std::to_string(i) + "-" + std::to_string(p.tip)); }
            }
            check(seen != 0, "tips come up while driving (%x, %.0f s, car %.0f fast, item %d)", seen, g.race.clock, len(g.now().kart[0].vel), int(g.race.racer[0].item));
            g.screen = SC_NONE; press(i < 2 ? int(BTN_START) : int(ESCAPE)); if (i < 2) touch(); g.open(SC_HELP); shot("93-help" + std::to_string(i)); g.back(); g.back();
        }
        for (int view : {0, 1}) {  // four players, each with something else in hand
            cfg.v[S_SPLIT] = float(view); cfg.v[S_HINTS] = 2;
            for (int p = 0; p < 4; p++) { g.players[p] = Player(); g.players[p].in = true; g.players[p].body = uint8_t(p + 6); g.players[p].colour = uint8_t(apart(p)); input.assign(p, p); }
            for (int n : {4, 2}) {
                g.numPlayers = n; input.playing = n; g.mode = M_MENU; g.start(M_SINGLE, 1); run(.2f);
                while (g.race.clock < 4) step(16666667, false);
                for (int p = 0; p < n; p++) { const int k = p < 2 ? int(BTN_L3) : p == 2 ? int(E) : int(DPAD_LEFT); input.push({now, uint16_t(k), p < 2, 1, p, uint8_t(p == 1)}); input.push({now, uint16_t(k), p < 2, 0, p, uint8_t(p == 1)}); g.race.racer[p].item = IT_DISC; g.race.racer[p].count = 1; g.race.racer[p].roll = 0; }
                g.autopilot = false; shot("94-split" + std::to_string(n) + std::to_string(view)); g.autopilot = true;
            }
        }
        cfg.v[S_HINTS] = 1; cfg.v[S_SPLIT] = 0; g.numPlayers = 1; input.playing = 0;
        g.autopilot = false;
        if (what == "tips") return 0;
    }
    if (what.empty() || what == "items") {  // every item, in hand and just used, with a crowd around the car
        g.autopilot = true;
        const char* const names[] = {"", "disc", "tracer", "malware", "wall", "shield", "surge", "ddos", "zeroday", "overclock", "uplink"};
        race(0, 6); run(6);
        for (int it = 1; it < IT_COUNT; it++) {
            Racer& r = g.race.racer[0];
            const Kart& k = g.now().kart[0];
            for (int i = 0; i < 60 * 20 && (k.spin > 0 || k.gone > 0 || k.ride > 0 || k.at.cut >= 0 || !k.onGround); i++) step(16666667, false);
            g.autopilot = false;
            r.item = ItemKind(it); r.count = it % 2 ? 1 : 3; r.roll = 0;
            run(.1f); char t[32]; snprintf(t, sizeof t, "%d-%s", 60 + it * 2, names[it]); shot(t);
            key1(BTN_Y, 1); run(.25f); key1(BTN_Y, 0); if (it == IT_GLITCH) { key1(BTN_R3, 1); run(.1f); }
            snprintf(t, sizeof t, "%d-%s-used", 61 + it * 2, names[it]); shot(t);
            if (it == IT_GLITCH) key1(BTN_R3, 0);
            // A crash, a flood or a backdoor at that moment locks the item: press again once it is over
            auto used = [&] { return it % 2 ? r.item != it : r.count < 3; };
            for (int i = 0; i < 8 && !used(); i++) {
                printf("     %s again: spin %.1f slow %.1f cut %d gone %.1f\n", ITEMS[it].name, k.spin, k.slow, k.at.cut, k.gone);
                g.autopilot = true; for (int j = 0; j < 60 * 20 && (j < 60 || k.at.cut >= 0); j++) step(16666667, false); g.autopilot = false;  // out of a backdoor
                if (used()) break;
                key1(BTN_Y, 1); run(.1f); key1(BTN_Y, 0);
            }
            check(used(), "%s can be used", ITEMS[it].name);
            r.item = IT_NONE; g.autopilot = true; run(4);
        }
        g.autopilot = false;
        if (what == "items") return 0;
    }
    if (what == "cars") {  // every vehicle from behind, from the side and from the front
        g.screen = SC_NONE; g.mode = M_MENU;
        for (int c = 0; c < NUM_BODIES; c++) {
            g.render(::W, ::H);
            glClearColor(.05f, .06f, .16f, 1); glClear(GL_COLOR_BUFFER_BIT);
            const float a[4] = {.45f, 1.45f, 2.55f, 3.5f};
            for (int j = 0; j < 4; j++) gfx::preview(c, c % 6, a[j], j & 1 ? 640 : 0, j / 2 * 360, 640, 360, false);
            static unsigned char px[1920 * 1080 * 4];
            glReadPixels(0, 0, ::W, ::H, GL_RGBA, GL_UNSIGNED_BYTE, px);
            FILE* f = fopen(("/tmp/shots/car" + std::to_string(c) + ".ppm").c_str(), "wb");
            fprintf(f, "P6 %d %d 255\n", ::W, ::H);
            for (int y = ::H - 1; y >= 0; y--) for (int x = 0; x < ::W; x++) fwrite(px + (y * ::W + x) * 4, 1, 3, f);
            fclose(f);
        }
        MeshBuilder b; Garage all; buildGarage(b, all);
        for (int c = 0; c < NUM_BODIES; c++) printf("%s: %d triangles\n", VEHICLES[c].name, all.body[0][c].count / 3);
        return 0;
    }
    if (what.empty() || what == "throws") {  // things thrown ahead and behind, on the road and on every other way
        const float help = cfg.v[S_HELP], gas = cfg.v[S_AUTO_GAS];
        cfg.v[S_HELP] = 0; cfg.v[S_AUTO_GAS] = 2;
        const Kart& k = g.now().kart[0];
        for (int t = 0; t < NUM_TRACKS; t++) {
            race(t, .5f); g.autopilot = false;
            const Track& tr = g.race.track;
            int tried = 0, good = 0;
            for (int way = -1; way < int(tr.cuts.size()); way++) for (int kind : {IT_GLITCH, IT_DISC, IT_SEEKER}) for (int aim = -1; aim <= 1; aim++) {
                if (way >= 0 && tr.cuts[way].length < 3000) continue;
                input.releaseAll(); run(.02f);
                for (Shot& q : g.race.shots) q.kind = IT_NONE;
                for (int j = 1; j < g.race.cars; j++) physics::kart(j).gone = 1e6f;
                Racer& r = g.race.racer[0];
                Kart& mine = physics::kart(0);
                mine.gone = mine.spin = mine.ride = 0; mine.safe = 5;
                const float d = way < 0 ? tr.length * .02f : tr.cuts[way].length * .5f;
                const Sample s = tr.on(way, d);
                const V3 p = tr.surface(s, 0) + s.u * 18;
                physics::put(0, p, Basis{s.f, s.r, s.u}, s.f * 1300);
                if (way < 0) mine.at = tr.locate(p, -1);
                else { Track::Place was = tr.locate(p, -1); was.cut = int8_t(way); was.d = d; was.j = int16_t(d / tr.cuts[way].step()); mine.at = tr.locate(p, was); }
                r.item = ItemKind(kind); r.spare = IT_NONE; r.count = 1; r.roll = 0;
                if (aim) key1(AXIS_FLAG | AX_LY, float(-aim));
                key1(BTN_Y, 1); run(.04f); key1(BTN_Y, 0); key1(AXIS_FLAG | AX_LY, 0);
                const Shot* q = nullptr; for (const Shot& o : g.race.shots) if (o.kind == kind && o.owner == 0) q = &o;
                run(.25f);
                const bool back = aim < 0 || (kind == IT_GLITCH && !aim);
                const float to = q && q->kind ? dot(q->pos - k.pos, k.rot.f) : 0, up = q && q->kind ? fabsf(tr.on(q->way, q->s).u.z) * 0 + len(q->pos - tr.surface(tr.on(q->way, q->s), q->lat)) : 0;
                // It may have gone already where a way ends in a wall or a bend. What is still there is on the way it was thrown
                const bool ok = q && r.item == IT_NONE && (!q->kind || ((back ? to < -100 : to > 100) && up < 400));
                tried++; good += ok;
                if (!ok) printf("     %s, way %d, %s with aim %d: %s, %.0f ahead, %.0f high, on %d of cut %d, item %d\n", TRACKS[t].name, way, ITEMS[kind].name, aim, q ? "thrown" : "nothing", to, up, q ? q->way : -9, k.at.cut, r.item);
            }
            check(good == tried, "%s: %d of %d throws go where they should", TRACKS[t].name, good, tried);
        }
        {   // A press in a spin waits a moment, for the car to be able to answer it
            race(0, 1); Racer& r = g.race.racer[0]; Kart& mine = physics::kart(0);
            mine.gone = 0; r.item = IT_GLITCH; r.count = 1; r.spare = IT_NONE; r.roll = 0; mine.spin = .12f;
            press(BTN_Y); const bool waited = r.item == IT_GLITCH; run(.3f);
            check(r.item == IT_NONE, "a press at the end of a spin still counts (%s)", waited ? "after it" : "at once");
        }
        cfg.v[S_HELP] = help; cfg.v[S_AUTO_GAS] = gas;
        if (what == "throws") return 0;
    }
    // Rows of buttons are walked with left and right, and up and down leave them alone
    for (Screen sc : {SC_RESULT, SC_PODIUM}) {
        g.mode = sc == SC_RESULT ? M_SINGLE : M_CUP; g.screen = SC_NONE; g.open(sc);
        const int n = sc == SC_RESULT ? 3 : 2;
        bool good = true;
        for (int i = 1; i <= n; i++) { press(DPAD_RIGHT); good &= g.sel == i % n; press(DPAD_DOWN); press(DPAD_UP); press(DPAD_DOWN); good &= g.sel == i % n; }
        press(DPAD_LEFT); good &= g.sel == n - 1;
        check(good, "left and right walk the buttons after a %s", sc == SC_RESULT ? "race" : "cup");
        g.screen = SC_NONE; g.mode = M_MENU;
    }
    // Handling must not depend on the frame rate: the same timed input at 24, 60 and 500 frames a second.
    // The first run only warms up: the engine is a hair different right after it has been made
    {
        V3 end[4]; const int fps[4] = {24, 60, 500, 24};
        g.inStep = false;  // or a key can land one tick later, but no more
        for (int r = 0; r < 4; r++) {
            now = 1000000000000; g.resync(now); g.rng = 9; g.numPlayers = 1; g.screen = SC_NONE; input.releaseAll(); g.mode = M_MENU; g.tickCount = 0;
            g.start(M_TRIAL, 0);  // alone: the engine takes the cars of a full grid in no fixed order
            input.solo.onRemote = false; g.race.clock = -.1f; g.phase = P_INTRO; g.players[0].blocked = false;
            const int64_t t0 = now; int k = 0;
            const struct { int ms; uint16_t c; float v; } ev[] = {{33, BTN_R1, 1}, {2471, uint16_t(AXIS_FLAG | AX_LX), .8f}, {2503, BTN_L1, 1}, {3277, BTN_L1, 0}, {3301, uint16_t(AXIS_FLAG | AX_LX), 0}, {3707, BTN_X, 1}, {4511, uint16_t(AXIS_FLAG | AX_LX), -1}};
            while (now < t0 + 6000000000ll) {
                int64_t dt = 1000000000ll / fps[r];
                if (now + dt > t0 + 6000000000ll) dt = t0 + 6000000000ll - now;
                for (; k < 7; k++) input.push({t0 + ev[k].ms * 1000000ll, ev[k].c, true, ev[k].v});
                step(dt, false);
            }
            end[r] = g.now().kart[0].pos;
        }
        g.inStep = true;
        const float apart = len(end[3] - end[1]) + len(end[1] - end[2]);
        check(apart == 0, "driving is identical at 24, 60 and 500 frames a second (%.3f uu apart)", apart);
    }
    {   // The gamepad: the right shoulder drives, the left one drifts or reverses, A, B and X boost, Y uses the item
        const Kart& k = g.now().kart[0];
        const uint16_t RT = AXIS_FLAG | AX_RT, LT = AXIS_FLAG | AX_LT, LX = AXIS_FLAG | AX_LX, LY = AXIS_FLAG | AX_LY;
        auto speed = [&] { return dot(k.vel, k.rot.f); };
        auto fill = [&](float v) { physics::kart(0).boost = v; };
        auto alone = [&] { race(0, 0); g.mode = M_MENU; g.start(M_TRIAL, 0); while (g.race.clock < .2f) step(16666667, false); };
        for (int side : {0, 1}) {
            const uint16_t gas = side ? uint16_t(BTN_R1) : RT, left = side ? uint16_t(BTN_L1) : LT;
            alone(); fill(0); key1(gas, 1); run(2); const float drove = speed();
            key1(left, 1); key1(LX, .9f); bool drifted = false; for (int i = 0; i < 60; i++) { run(.02f); drifted |= k.drift != 0; }
            key1(LX, 0); key1(gas, 0); float back = 0; for (int i = 0; i < 100; i++) { run(.05f); back = fminf(back, speed()); }
            check(drove > 900 && drifted && back < -100, "%s drives (%.0f), %s drifts, and reverses without it (%.0f)", side ? "RB" : "RT", drove, side ? "LB" : "LT", back);
        }
        for (uint16_t b : {BTN_A, BTN_B, BTN_X}) {
            race(0, .2f); key1(RT, 1); run(.5f); fill(50); key1(b, 1); run(.3f); const bool on = k.boosting; key1(b, 0); run(.1f);
            check(on && !k.boosting && k.boost < 45, "button %d boosts", b);
        }
        alone(); key1(RT, 1); run(2); fill(30); key1(BTN_A, 1);  // alone, so that nobody's slipstream or light wall fills it
        int late = 0; for (int i = 0; i < 180; i++) { step(16666667, false); late += i > 80 && k.boosting && k.free <= 0 && k.charge <= 0 && k.coil <= 0; }
        check(!late && k.boost < 20, "an empty meter gives no boost while the button is held (%d frames, %.1f in it)", late, k.boost);
        {   // The meter fills by itself, .8 a second. And a real second takes a car further than a second of the physics, by the tempo of its speed class
            alone(); key1(RT, 1); run(1); fill(20);
            const float t0 = g.race.clock; const V3 from = k.pos; float sum = 0; int n = 0;
            for (int i = 0; i < 60; i++) { step(16666667, false); sum += speed(); n++; }
            const float dt = g.race.clock - t0, went = len(k.pos - from) / dt / (sum / n), got = (k.boost - 20) / dt;
            check(fabsf(got - 1.6f * EARNED) < .05f && fabsf(went - tempo) < .1f, "boost comes back at %.2f a second, and time runs %.2f times as fast", got, went);
        }
        for (int look = 0; look < 8; look++) {  // how far a drift has got shows on the car, whichever kind it is
            constexpr float HELD[4] = {.8f, 1.9f, 2.7f, 3.6f};
            alone(); physics::kart(0).body = look & 1 ? FIRST_CYCLE : 0;
            key1(RT, 1); run(1.4f); key1(LX, -1); run(.03f); key1(LT, 1); run(.25f);
            physics::kart(0).driftTime = HELD[look / 2] * tempo; run(.2f, true);
            check(k.tier == look / 2 && int(g.sway[0].built) == look / 2, "%.1f s of drift: colour %d, %.1f of 3 on the car", HELD[look / 2] + .2f, k.tier, g.sway[0].built);
            shot("d" + std::to_string(look), 0);
            input.releaseAll();
        }
        {   // A drift: against it, let go and into it. Each bends a good deal more sharply than the one before
            float arc[3];
            for (int i = 0; i < 3; i++) {
                alone(); key1(RT, 1); run(1.4f); key1(LX, -1); run(.03f); key1(LT, 1); run(.08f);
                key1(LX, i == 0 ? 1 : i == 1 ? 0 : -1); run(.3f);
                const V3 a = norm(k.vel); const float t0 = g.race.clock, v = len(k.vel);
                run(.1f);
                arc[i] = k.drift < 0 ? asinf(clampf(-dot(cross(a, norm(k.vel)), k.rot.u), -1, 1)) / ((g.race.clock - t0) * tempo * v) : 0;
                input.releaseAll();
            }
            check(arc[0] > 0 && arc[1] > arc[0] * 2.5f && arc[2] > arc[1] * 1.7f, "a drift to the left bends with a radius of %.0f m against it, %.0f m let go, %.0f m into it", .01f / arc[0], .01f / arc[1], .01f / arc[2]);
        }
        {   // It lets go of the road at first and bites later, and pays with speed once it has lasted one and a half seconds
            float early = 0, late = 0, gain[4]; const float LAST[4] = {1.3f, 1.6f, 2.4f, 3.4f};
            for (int i = 0; i < 4; i++) {
                alone(); key1(RT, 1); run(1.4f); key1(LX, -1); run(.03f); key1(LT, 1); run(.25f);
                if (!i) early = physics::kart(0).arc;
                physics::kart(0).driftTime = LAST[i] * tempo - .05f; run(.03f + .05f / tempo);
                if (i == 3) { run(.2f); late = physics::kart(0).arc; }
                const float was = len(physics::kart(0).vel); key1(LT, 0); run(.05f); gain[i] = len(physics::kart(0).vel) - was;
                input.releaseAll();
            }
            check(early > 0 && early < late * .7f, "a drift starts at %.0f%% of the bend it ends with", 100 * early / late);
            check(gain[0] < 30 && gain[1] > 60 && gain[2] > gain[1] + 30 && gain[3] > gain[2] + 20, "after 1.3, 1.6, 2.4 and 3.4 s of drift the car leaves it %.0f, %.0f, %.0f and %.0f faster", gain[0], gain[1], gain[2], gain[3]);
        }
        for (int players : {1, 4}) {  // a full grid, on Normal: no beginners, two aces, and the rest in two halves, of which the slower one gets those who would have been beginners
            race(0, 0); g.numPlayers = players; g.mode = M_MENU; g.start(M_SINGLE, 0); run(.1f);
            int n[4] = {}, people = 0; for (int i = 0; i < g.race.cars; i++) if (g.race.racer[i].human) people++; else n[g.race.bots[i].grade]++;
            check(g.race.cars == 16 && people == players && n[G_BEGINNER] == 0 && n[G_ACE] == 2 && n[G_FAIR] + n[G_RIVAL] == 14 - players && abs(n[G_RIVAL] + 2 - n[G_FAIR]) < 2, "%d at the screen and 16 on the grid: %d beginners, %d fair, %d rivals, %d aces", people, n[0], n[1], n[2], n[3]);
        }
        g.numPlayers = 1; race(0, 0);
        for (int behind : {0, 1}) {
            race(0, 3); g.race.racer[0].item = IT_DISC; g.race.racer[0].count = 1; g.race.racer[0].roll = 0;
            if (behind) key1(LY, 1); key1(BTN_Y, 1); run(.1f);
            const Shot* s = nullptr; for (const Shot& q : g.race.shots) if (q.kind == IT_DISC && q.owner == 0) s = &q;
            check(s && (s->vs < 0) == !!behind, "Y throws a disc %s", behind ? "behind with the stick down" : "ahead");
        }
        input.releaseAll();
        // The tips follow what is held, and what it is set to
        uint16_t c[6];
        key1(BTN_A, 1); key1(BTN_A, 0); run(.05f); const bool pad = input.binds(A_BOOST, c) == 3 && c[0] == BTN_A;
        key1(key::W, 1, 0, false); key1(key::W, 0, 0, false); run(.05f); const bool board = input.binds(A_BOOST, c) == 1 && c[0] == SHIFT_L;
        key1(DPAD_LEFT, 1, 0, false); key1(DPAD_LEFT, 0, 0, false); run(.05f); const bool remote = input.binds(A_BOOST, c) == 1 && c[0] == DPAD_UP;
        cfg.bind[A_BOOST][4] = 183; const bool set = input.binds(A_BOOST, c) == 1 && c[0] == 183; cfg.defaultBinds();
        check(pad && board && remote && set, "tips show the buttons of a gamepad, a keyboard, a remote and new settings");
    }
    // A TV remote that sends one key at a time gets round: only Left and Right, held where the road bends
    for (int track : {0, 2, 6}) {
        cfg.v[S_BOT_SKILL] = 0;
        race(track, 0);
        int fell = 0, held = 0, drifts = 0; int best = 0; float was = 0;
        for (int i = 0; i < 60 * 360 && !g.race.racer[0].done; i++) {
            const Kart& k = g.now().kart[0];
            float bend = 0; for (float d : {300.f, 600.f, 900.f}) bend += g.race.track.at(k.at.s + d).bend / 3;
            int want = fabsf(bend) > 1 / 4200.f ? (bend > 0 ? DPAD_RIGHT : DPAD_LEFT) : k.boost > 40 && fabsf(bend) < 1 / 9000.f && k.onGround ? DPAD_UP : g.race.track.at(k.at.s + 500).flags & TF_GAP ? DPAD_UP : 0;
            if (want != held) { if (held) key1(held, 0, 0, false); if (want) key1(want, 1, 0, false); held = want; }
            if (k.gone > 0 && !was) fell++;
            was = k.gone;
            drifts += k.drift != 0; best = std::max(best, int(k.tier));
            if (i % 400 == 399) { if (held) { key1(held, 0, 0, false); held = 0; } press(DPAD_CENTER, false); }
            step(16666667, false);
        }
        check(g.race.racer[0].done && fell < 6, "one key at a time on %-20s place %d, %.0f s, fell %d times, %.0f s of drifts, up to tier %d", TRACKS[track].name, g.race.racer[0].place + 1, g.race.racer[0].time, fell, drifts / 60.f, best);
        if (held) key1(held, 0, 0, false);
    }
    // Nothing pressed at all: the steering help keeps it on the road, only not fast
    {
        race(0, 0); key1(DPAD_LEFT, 1, 0, false); run(.02f); key1(DPAD_LEFT, 0, 0, false);
        run(170);
        check(g.race.racer[0].lap >= 2, "with nothing pressed the car keeps going (%d laps in 170 s)", g.race.racer[0].lap);
    }
    // Records survive a restart
    {
        g.autopilot = true; g.screen = SC_NONE; g.mode = M_MENU; g.numPlayers = 1; g.start(M_TRIAL, 0);
        for (int i = 0; i < 60 * 300 && g.screen != SC_RESULT; i++) step(16666667, false);
        check(g.race.racer[0].done, "a time trial finishes (%.1f s)", g.race.racer[0].time);
        g.autopilot = false;
        cfg.v[S_BODY] = 3; cfg.save();
        records.race[2][1][0] = 77.5f; records.save();
        Settings a; a.load(SAVE.c_str()); Records b; b.load(SAVE.c_str());
        check(a.i(S_BODY) == 3 && b.race[2][1][0] == 77.5f, "settings and records are kept");
        {   // the rivals learn from how a race ended, on that difficulty only
            g.numPlayers = 1; g.start(M_SINGLE, 0); run(.2f);
            auto ends = [&](int place) {
                cfg.v[S_LEVEL] = cfg.v[S_LEVEL + 1] = cfg.v[S_LEVEL + 2] = 0;
                g.race.level = 0; g.race.skill = 1;
                g.race.order[place] = 0; g.race.racer[0].place = uint8_t(place);
                for (int i = 1, p = 0; i < MAX_CARS; i++, p++) { if (p == place) p++; g.race.order[p] = i; g.race.racer[i].place = uint8_t(p); }
                return g.race.learn();
            };
            const float won = ends(0), fourth = ends(3), last = ends(MAX_CARS - 1);
            check(won > .02f && fabsf(fourth) < .02f && last < -.1f, "rivals adapt: won %+.2f, fourth %+.2f, last %+.2f", won, fourth, last);
            cfg.v[S_LEVEL + 1] = .5f; cfg.save();
            Settings k; k.load(SAVE.c_str());
            check(k.v[S_LEVEL + 1] == .5f && k.v[S_LEVEL] == 0, "and remember it");
            cfg.v[S_LEVEL + 1] = 0; cfg.v[S_BODY] = 3; cfg.save();
        }
        {   // ticks that run ahead of the picture change nothing
            float at[2];
            for (int way = 0; way < 2; way++) {
                g.autopilot = false; g.race.fudge = true; g.mode = M_MENU; g.start(M_TRIAL, 0); run(.2f);
                g.race.clock = -.5f; input.push({now, BTN_R1, true, 1, 0});
                for (int i = 0; i < 300; i++) { if (way) { g.ahead(now + 9000000); } step(16666667, false); if (i == 150) input.push({now + 3000000, uint16_t(AXIS_FLAG | AX_LX), true, .6f, 0}); }
                at[way] = physics::kart(0).pos.y + physics::kart(0).pos.x;
                input.releaseAll();
            }
            check(fabsf(at[0] - at[1]) < 1, "ticks run while waiting give the same race (%.2f and %.2f)", at[0], at[1]);
        }
        {   // a file of 1.2: one setting fewer, and four buttons to an action. The buttons start afresh, the rest stays
            const uint32_t m = 0x444c0000 + 2 + ((S_TUBE) << 8);
            uint16_t old[A_COUNT][4] = {{BTN_A}};
            FILE* f = fopen((SAVE + "/settings.bin").c_str(), "wb"); fwrite(&m, 4, 1, f); fwrite(cfg.v, 4, S_TUBE, f); fwrite(old, sizeof old, 1, f); fclose(f);
            Settings n; n.load(SAVE.c_str());
            check(n.i(S_BODY) == 3 && n.bind[A_GAS][0] == BTN_R1 && n.i(S_HINTS) == 1, "settings of 1.2 are kept, with the new buttons");
        }
        {   // of 2.2: what is new since then has its defaults, and all buttons stay
            const uint32_t m = 0x444c0000 + 3 + (S_HDR << 8);
            const float body = cfg.v[S_BODY]; cfg.v[S_BODY] = 5;
            FILE* f = fopen((SAVE + "/settings.bin").c_str(), "wb"); fwrite(&m, 4, 1, f); fwrite(cfg.v, 4, S_HDR, f); fwrite(cfg.bind, sizeof cfg.bind, 1, f); fclose(f);
            cfg.v[S_BODY] = body;
            Settings n; n.load(SAVE.c_str());
            check(n.i(S_BODY) == 5 && n.i(S_HDR) == 0 && n.on(S_SMOOTH) && n.i(S_STEP) == 0 && !memcmp(n.bind, cfg.bind, sizeof cfg.bind), "settings of 2.2 are kept, smoothing starts on and HDR off");
        }
        for (int version : {3, 4, 5}) {  // 2.3.0 switched HDR on by itself. Now it is on for who asked for it
            const uint32_t m = 0x444c0000 + version + (S_COUNT << 8);
            Settings t = cfg; t.v[S_HDR] = 2; t.v[S_COLOUR] = 6;
            FILE* f = fopen((SAVE + "/settings.bin").c_str(), "wb"); fwrite(&m, 4, 1, f); fwrite(&t, sizeof t, 1, f); fclose(f);
            Settings n; n.load(SAVE.c_str());
            check(n.i(S_COLOUR) == (version < 5 ? 0 : 6) && n.i(S_HDR) == (version > 3 ? 2 : 0) && n.i(S_BODY) == cfg.i(S_BODY) && !memcmp(n.bind, cfg.bind, sizeof cfg.bind), "settings of file version %d: HDR %d, the rest stays", version, n.i(S_HDR));
        }
        {   // the resolution goes down when the graphics chip is what is slow, and up again only when there is much to spare
            Governor v; int step = 0;
            for (int i = 0; i < 40; i++) step = v.look(step, 60, 60, 4, .8f);
            check(step == 0, "a smooth race stays sharp");
            for (int i = 0; i < 20; i++) step = v.look(step, 40, 60, 14, 1.4f);
            check(step == 0, "a busy processor does not make the picture coarser");
            for (int i = 0; i < 9; i++) step = v.look(step, 45, 60, 4, 1.3f);
            check(step == 1, "a slow graphics chip does, by one step at a time (%d)", step);
            for (int i = 0; i < 200; i++) step = v.look(step, 45, 60, 4, 1.3f);
            check(step == Governor::STEPS - 1, "and never beyond the last (%d)", step);
            step = v.load(step); for (int i = 0; i < 40; i++) step = v.look(step, 60, 60, 4, .3f);
            const int before = step; step = v.load(step);
            check(step == before, "a step that was too slow is not tried again (%d)", step);
            Governor fresh; for (int i = 0; i < 40; i++) fresh.look(2, 60, 60, 4, .3f);
            check(fresh.load(2) == 1, "after an easy race in a later session it gets sharper again");
        }
        for (uint32_t version : {0x444c5201u, 0x444c5202u, 0x444c5203u, 0x444c5205u, 0x444c5206u}) {  // files with half as many tracks
            struct { float race[8][3][2] = {}, lap[8][3][2] = {}; uint8_t cup[2][3][2] = {}; } old;
            old.race[2][1][0] = 91; old.race[2][2][0] = 92; old.lap[7][2][1] = 33; old.cup[1][1][0] = 2;
            FILE* f = fopen((SAVE + "/records.bin").c_str(), "wb"); fwrite(&version, 4, 1, f); fwrite(&old, sizeof old, 1, f); fclose(f);
            Records c; c.load(SAVE.c_str());
            const bool kept = version == 0x444c5206u;  // since then only the two slower classes have changed
            check(c.race[2][1][0] == 0 && c.race[2][2][0] == (kept ? 92 : 0) && c.lap[7][2][1] == (kept ? 33 : 0) && c.cup[1][1][0] == 2 && c.race[9][2][0] == 0, "file version %d: only times that can still be beaten are kept, and all the cups", int(version & 15));
        }
        records.race[15][2][1] = 77; records.cup[3][0][1] = 1; records.save();
        Records c; c.load(SAVE.c_str());
        check(c.race[15][2][1] == 77 && c.cup[3][0][1] == 1, "records of the new cups are kept");
    }
    if (what.empty()) puts("done");
    g.pause();
}
