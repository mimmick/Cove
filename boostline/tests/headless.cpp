// Runs the whole game without a window: scripted input in, PNG-ready frames out.
#include "../src/game.h"
#include "../src/arena_mesh.h"
#include "../src/audio.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cstdio>
#include <unistd.h>
#include <cstdlib>
#include <string>
static int64_t now = 1000000000;
static Game g;
static int W = 1280, H = 720;
static void run(float sec, bool draw = false);
static void shot(const std::string& name) {
    run(.3f, true);  // let the menu settle
    g.render(W, H);
    static unsigned char px[1920 * 1080 * 4];
    if (GLenum e = glGetError()) printf("FAIL gl error %x\n", e);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
    FILE* f = fopen(("/tmp/shots/" + name + ".ppm").c_str(), "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) fwrite(px + (y * W + x) * 4, 1, 3, f);
    fclose(f);
}
static void run(float sec, bool draw) {
    for (int64_t end = now + int64_t(sec * 1e9); now < end;) { now += 16666667; g.update(now); if (draw) g.render(W, H); }
}
static void press(int k, bool pad = true) {
    input.push({now, uint16_t(k), pad, 1}); run(.05f);
    input.push({now, uint16_t(k), pad, 0}); run(.05f);
}
int main() {
    system("mkdir -p /tmp/shots; rm -f /tmp/shots/* /tmp/settings.bin");
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, 0, 0);
    const EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig c; EGLint n = 0;
    eglChooseConfig(d, ca, &c, 1, &n);
    const EGLint sa[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(d, c, sa);
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLContext x = eglCreateContext(d, c, 0, xa);
    if (!n || !eglMakeCurrent(d, s, s, x)) { printf("no EGL %x\n", eglGetError()); return 1; }
    if (!gfx::init()) { printf("gfx init failed\n"); return 1; }
    g.init("/tmp", now);
    gfx::warm();
    run(6, true); shot("01-main");
    {   // the pages for join codes, with nobody at the other end
        strcpy(lan::service, "http://127.0.0.1:9");
        g.open(SC_MAIN); press(key::DPAD_DOWN); shot("50-together-main"); press(key::BTN_A); run(.5f, true); shot("51-together");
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
        printf("%s join codes: list %d, page %d, typed %d (%s), asks %d, fails %d, back %d, lobby %d\n", list && page && typed && asks && fails && back && lobby && g.net.s.role == lan::OFF ? "ok  " : "FAIL", list, page, typed, g.typed, asks, fails, back, lobby);
        lan::service[0] = 0;
        g.screen = SC_NONE; g.open(SC_MAIN); run(.5f, true);
    }
    press(key::BTN_A); shot("02-play");
    press(key::BTN_B); for (int i = 0; i < 2; i++) press(key::DPAD_DOWN); press(key::BTN_A); shot("03-settings");
    press(key::BTN_A); shot("04-controls"); press(key::BTN_A); shot("05-binds");
    press(key::BTN_A); run(.4f); shot("06-bind-wait"); press(key::BTN_L1); 
    if (cfg.bind[A_THROTTLE][0] != key::BTN_L1) printf("FAIL rebind\n"); else printf("ok   rebinding a button works\n");
    cfg.defaultBinds();
    press(key::BTN_B); press(key::BTN_B); press(key::DPAD_RIGHT); press(key::BTN_A); shot("07-camera");
    press(key::BTN_B); press(key::DPAD_LEFT); press(key::DPAD_DOWN); press(key::BTN_A); shot("08-video");
    press(key::BTN_B); press(key::BTN_B); press(key::DPAD_RIGHT); press(key::BTN_A); shot("09-help"); press(key::BTN_B);
    press(key::DPAD_LEFT); for (int i = 0; i < 2; i++) press(key::DPAD_UP); press(key::BTN_A); press(key::BTN_A);
    run(1.3f, true); shot("10-countdown");
    input.push({now, uint16_t(AXIS_FLAG | AX_RT), true, 1}); input.push({now, key::BTN_R1, true, 1});
    run(2.6f, true); shot("11-kickoff"); run(.8f, true); shot("12-drive");
    input.push({now, uint16_t(AXIS_FLAG | AX_LX), true, .7f}); run(1, true); shot("13-turn");
    press(key::BTN_Y); run(.8f, true); shot("14-carcam");
    press(key::BTN_START); shot("15-pause"); press(key::BTN_START);
    input.releaseAll();
    // Let the bots play out whole matches
    int goals = 0, played = 0;
    for (int m = 0; m < 5; m++) {
        cfg.v[S_TEAM_SIZE] = float(m); cfg.v[S_BOT_SKILL] = 2; cfg.v[S_MATCH_MIN] = 3;
        g.screen = SC_NONE; g.autopilot = true; g.start(M_MATCH);
        bool goalShot = false;
        for (int i = 0; i < 60 * 480 && g.phase != P_OVER; i++) {
            now += 16666667; g.update(now);
            if (g.phase == P_GOAL && !goalShot) { run(.35f, true); shot("20-goal-" + std::to_string(m)); goalShot = true; }
            if (i % 1500 == 1000) { run(.5f, true); shot("21-play-" + std::to_string(m) + "-" + std::to_string(i / 1500)); }
        }
        printf("%s bots %dv%d finished %d-%d\n", g.phase == P_OVER ? "ok  " : "FAIL", m + 1, m + 1, g.score[0], g.score[1]);
        goals += g.score[0] + g.score[1]; played += g.phase == P_OVER;
        shot("22-result-" + std::to_string(m));
    }
    printf("%s %d goals in %d matches\n", goals ? "ok  " : "FAIL", goals, played);
    // After a goal: no gravity until the next kickoff, then all of it back, for the ball as well
    {
        cfg.v[S_TEAM_SIZE] = 0; cfg.v[S_REPLAYS] = 0; g.autopilot = false; input.releaseAll(); g.screen = SC_NONE; g.start(M_MATCH);
        run(3.1f);
        physics::placeBall({0, 5900, 400}, {0, 2500, 0});
        for (int i = 0; i < 60 && g.phase != P_GOAL; i++) run(.02f);
        const int64_t from = now;
        extern void testSetCar(int, V3, V3, float, float, float);
        testSetCar(0, {0, 0, 900}, {60, 0, 40}, 0, 0, 0); run(2);
        const float vz = g.now().cars[0].vel.z;
        while (g.phase == P_GOAL && now - from < 15e9) run(.02f);
        const float held = (now - from) / 1e9f;
        run(3.2f);
        physics::placeBall({2000, 0, 1500}, {10, 0, 0}); testSetCar(0, {-2000, 0, 1500}, {}, 0, 0, 0); run(.5f);
        const float ball = g.now().ballVel.z, car = g.now().cars[0].vel.z;
        printf("%s celebration lasts %.1f s, cars float (%.0f uu/s after 2 s), gravity is back afterwards (ball %.0f, car %.0f)\n",
               fabsf(held - 5.7f) < .2f && fabsf(vz - 40) < 5 && ball < -280 && car < -280 ? "ok  " : "FAIL", held, vz, ball, car);
    }
    // Replays: what is played back is what happened, each one ends by itself, a button skips it, and it leaves the match as it was
    {
        cfg.v[S_REPLAYS] = 1;
        extern void testSetCar(int, V3, V3, float, float, float);
        auto toGoal = [&] {
            g.screen = SC_NONE; g.start(M_MATCH); run(3.1f);
            testSetCar(0, {0, 5000, 17}, {0, 1500, 0}, 1.5708f, 0, 0); physics::placeBall({0, 5300, 93}, {0, 900, 0});
        };
        toGoal();
        V3 car[900], ball[900], up[900]; int n = 0;
        while (g.phase == P_LIVE && n < 900) { now += 8333334; g.update(now); if (g.phase == P_LIVE) { car[n] = g.cur.cars[0].pos; ball[n] = g.cur.ballPos; up[n++] = g.cur.cars[0].rot.u; } }
        float off = 0, tilt = 0; const float end = g.replay.length();
        for (int i = 60; i < n; i++) {
            Snapshot s = g.cur; const float t = end - (n - i) * TICK_DT; if (t < 0) continue;
            g.replay.at(t, s);
            off = fmaxf(off, fmaxf(len(s.cars[0].pos - car[i]), len(s.ballPos - ball[i]))); tilt = fmaxf(tilt, len(s.cars[0].rot.u - up[i]));
        }
        printf("%s a replay shows what happened, within %.0f uu and %.1f degrees\n", n > 60 && off < 60 && tilt < .1f ? "ok  " : "FAIL", off, tilt * 57.3f);
        while (g.phase == P_GOAL) run(.02f);
        const bool began = g.phase == P_REPLAY; const int by = g.eyes.car, clips = g.numClips, was = g.score[0];
        run(.5f, true); const int64_t from = now;
        while (g.phase == P_REPLAY && now - from < 20e9) run(.02f, true);
        const float took = (now - from) / 1e9f + .5f;
        printf("%s it shows %d views, the first from the scorer's camera, for %.1f s, then comes the kickoff\n", began && by == 0 && clips >= 1 && took < 14 && g.phase == P_COUNTDOWN && g.score[0] == was && len(g.cur.ballPos - V3(0, 0, 93)) < 20 ? "ok  " : "FAIL", clips, took);
        toGoal(); while (g.phase == P_LIVE || g.phase == P_GOAL) run(.02f);
        run(.1f); press(key::BTN_A); const bool early = g.phase == P_REPLAY;
        run(.4f); press(key::BTN_X); press(key::BTN_B); press(key::DPAD_LEFT); const bool others = g.phase == P_REPLAY;
        press(key::BTN_START); const bool paused = g.screen == SC_PAUSE && g.phase == P_REPLAY; press(key::BTN_START);
        press(key::BTN_A);
        printf("%s only jump skips it, but not in its first moment, and it can be paused\n", early && others && paused && g.phase == P_COUNTDOWN ? "ok  " : "FAIL");
        // Points
        g.screen = SC_NONE; g.start(M_MATCH); run(3.1f);
        auto save = [&](bool keeper, float from) {
            const int had = g.tally[0].points; g.tally[0].saves = 0; g.saveTime[0] = g.hitTime[0] = -999999;
            for (Snapshot* s : {&g.prev, &g.cur}) { s->cars[0].keeper = keeper; s->ballPos = V3(0, -field::Y + from, 300); }
            g.prev.ballVel = V3(0, -3000, 0); g.cur.ballVel = V3(300, 900, 200); g.clearTime[0] = g.tickCount;
            g.touched(0);
            return g.tally[0].points - had - points::HIT;
        };
        const int far = save(false, 3000), close = save(false, 500), keeper = save(true, 3000);
        printf("%s saves: %d points, %d at the last moment, %d as goalkeeper\n", far == 50 && close == 75 && keeper == 20 ? "ok  " : "FAIL", far, close, keeper);
        g.start(M_MATCH); run(3.1f);
        TickEvents e; g.touch[0] = 0; g.passTime[0] = g.tickCount; e.goalFor = 0; g.events(e);
        printf("%s a goal is worth %d points\n", g.tally[0].points >= 100 && g.tally[0].goals == 1 ? "ok  " : "FAIL", g.tally[0].points);
        cfg.v[S_REPLAYS] = 0;
    }
    // The crowd judges goals and saves by the speed of the ball, and likes a flip reset or a ceiling shot
    {
        auto live = [&] { g.screen = SC_NONE; g.start(M_MATCH); run(3.1f); };
        auto goal = [&](float speed, uint8_t stunt) {
            live();
            g.touch[0] = 0; g.passTime[0] = g.tickCount; g.stunt = stunt;
            g.prev.ballVel = g.cur.ballVel = V3(0, speed, 0);
            TickEvents e; e.goalFor = 0; g.events(e);
            return g.crowdGain;
        };
        const float slow = goal(500, 0), fast = goal(3500, 0), fancy = goal(3500, 1);
        printf("%s goals: slow %.2f, fast %.2f, fast off a reset or the ceiling %.2f\n", slow < fast * .7f && fancy > fast * 1.3f ? "ok  " : "FAIL", slow, fast, fancy);
        auto save = [&](float speed) {
            live(); g.crowdGain = 0;
            g.prev.ballPos = V3(0, -field::Y + 1200, 300); g.prev.ballVel = V3(0, -speed, 0);
            g.cur.ballPos = g.prev.ballPos; g.cur.ballVel = V3(300, 900, 200);
            g.touched(0);
            return g.crowdGain;
        };
        const float a = save(900), b = save(3300);
        printf("%s saves: slow %.2f, fast %.2f\n", a > 0 && b > a * 1.5f ? "ok  " : "FAIL", a, b);
        auto hit = [&](V3 v, float hard) {
            live(); run(1.5f); g.crowdGain = 0;
            g.cur.ballPos = V3(0, 0, 300); g.cur.ballVel = v;
            TickEvents e; e.ballHit = hard; g.events(e);
            return g.crowdGain;
        };
        const float at = hit(V3(200, 3000, 300), 2500), soft = hit(V3(0, 900, 0), 700), side = hit(V3(3000, 200, 0), 2500);
        printf("%s hits: hard at a goal %.2f, soft %.2f, hard but sideways %.2f\n", at > 0 && !soft && !side ? "ok  " : "FAIL", at, soft, side);
        // A ceiling shot is noticed: off the roof, onto the ball
        extern void testSetCar(int, V3, V3, float, float, float);
        live(); physics::placeBall({0, 0, 1000}, {});
        testSetCar(0, {0, 0, field::H - 17}, {600, 0, 150}, 0, 0, float(M_PI));
        bool roof = false; for (int i = 0; i < 100 && !g.stunt; i++) { run(.01f); roof |= g.offRoof & 1; if (roof && i % 8 == 0) physics::placeBall(g.cur.cars[0].pos - V3(0, 0, 190), g.cur.cars[0].vel + V3(0, 0, 900)); }
        const float roofGoal = [&] { g.touch[0] = 0; g.passTime[0] = g.tickCount; g.prev.ballVel = g.cur.ballVel = V3(0, 3500, 0); g.phase = P_LIVE; TickEvents e; e.goalFor = 0; g.events(e); return g.crowdGain; }();
        printf("%s and a goal from it is cheered as much as one from a reset (%.2f)\n", fabsf(roofGoal - fancy) < .01f ? "ok  " : "FAIL", roofGoal);
        printf("%s a touch after letting go of the ceiling counts as a ceiling shot\n", roof && g.stunt & 1 ? "ok  " : "FAIL");
    }
    {   // Everything that is placed on the field stands inside its slanting walls
        int out = 0;
        for (int i = 0; i < WALL_PADS; i++) { const V3 p = physics::padPos(i); out += len(flat(keepInside(p, field::RAMP * .4f) - p)) > 1; }
        printf("%s %d boost pads stand on the ramps or outside\n", out ? "FAIL" : "ok  ", out);
    }
    // Frame rate must not change the simulation: the same timed input at 24, 60 and 500 fps. Input that is known
    // beforehand gives the very same drive. Input that arrives while playing may land one tick apart, no more.
    for (int live = 0; live < 2; live++) {
        V3 end[3]; const int fps[3] = {24, 60, 500};
        for (int r = 0; r < 3; r++) {
            g.autopilot = false; input.releaseAll(); srand(3); now = 1000000000000; g.resync(now);
            g.screen = SC_NONE; g.numPlayers = 1; g.start(M_FREE); physics::placeBall({3000, 3000, 93}, {0, 0, 0});
            extern void testPlaceCar(); testPlaceCar();
            int64_t t0 = now; int k = 0;
            struct { int ms; uint16_t c; float v; } ev[] = {{33, uint16_t(AXIS_FLAG | AX_RT), 1}, {471, uint16_t(AXIS_FLAG | AX_LX), .8f}, {903, key::BTN_A, 1}, {977, key::BTN_A, 0}, {1101, uint16_t(AXIS_FLAG | AX_LX), 0}, {1507, key::BTN_X, 1}, {1511, uint16_t(AXIS_FLAG | AX_LX), -1}};
            while (now < t0 + 2500000000ll) {
                now += 1000000000ll / fps[r];
                if (now > t0 + 2500000000ll) now = t0 + 2500000000ll;
                for (; k < 7 && (!live || t0 + ev[k].ms * 1000000ll <= now); k++) input.push({t0 + ev[k].ms * 1000000ll, ev[k].c, true, ev[k].v});
                g.update(now);
            }
            end[r] = g.now().cars[0].pos;
            printf("     %3d fps: car ends at %.3f %.3f %.3f\n", fps[r], end[r].x, end[r].y, end[r].z);
        }
        const float apart = len(end[0] - end[1]) + len(end[1] - end[2]);
        printf(live ? "%s input as it arrives: at most a tick apart (%.0f uu)\n" : "%s handling is identical at every frame rate (%.0f uu)\n", apart <= (live ? 60 : 0) ? "ok  " : "FAIL", apart);
    }
    // How soon a press shows: the very frame that reads it already moves the car
    {
        input.releaseAll(); g.screen = SC_NONE; g.start(M_FREE); run(.5f); run(.2f, true);
        const Snapshot was = g.cur;
        input.push({now + 1000000, key::BTN_A, true, 1}); now += 16666667; g.update(now);
        printf("%s a jump pressed during a frame is in the next picture (%.0f uu/s up)\n", g.cur.cars[0].vel.z > 200 && was.cars[0].vel.z < 50 ? "ok  " : "FAIL", g.cur.cars[0].vel.z);
        input.releaseAll();
    }
    // The camera keeps its heading through a back flip, a straight climb and a ball that passes overhead
    {
        extern void testSetCar(int, V3, V3, float, float, float);
        const float P = float(M_PI);
        float most = 0, fastest = 0, yaw0 = 0, was = 0, wasLook = 0;
        auto look = [] { return asinf(g.players[0].cam.rot.f.z); };
        auto yawNow = [] { const V3 f = g.players[0].cam.rot.f; return atan2f(f.y, f.x); };
        auto begin = [&] { most = fastest = 0; yaw0 = was = yawNow(); wasLook = look(); };
        auto watch = [&](float sec) {
            for (int i = 0; i < int(sec * 60); i++) {
                run(.016f, true);
                float y = yawNow(), d = y - was, e = y - yaw0;
                d -= 2 * P * floorf(d / (2 * P) + .5f); e -= 2 * P * floorf(e / (2 * P) + .5f);
                fastest = fmaxf(fastest, fmaxf(fabsf(d), fabsf(look() - wasLook)) * 60 * 180 / P); most = fmaxf(most, fabsf(e) * 180 / P);
                was = y; wasLook = look();
            }
        };
        for (float speed : {0.f, 1200.f}) {
            input.releaseAll(); g.start(M_FREE); g.players[0].ballCam = false; physics::placeBall({3000, 3000, 93}, {});
            testSetCar(0, {0, 0, 17}, {speed, 0, 0}, 0, 0, 0); run(.3f, true); g.players[0].yaw = 0; run(.1f, true); begin();
            input.push({now, uint16_t(AXIS_FLAG | AX_LY), true, 1}); input.push({now, key::BTN_A, true, 1}); watch(.08f); input.push({now, key::BTN_A, true, 0}); watch(.08f);
            input.push({now, key::BTN_A, true, 1}); watch(.1f); input.releaseAll(); watch(.8f);
            printf("%s back flip at %.0f uu/s: the view turns %.0f degrees, at %.0f a second at most\n", most < 12 && fastest < 150 ? "ok  " : "FAIL", speed, most, fastest);
        }
        g.start(M_FREE); g.players[0].ballCam = true; testSetCar(0, {0, 0, 17}, {}, 0, 0, 0); physics::placeBall({900, 60, 900}, {-900, 0, 500}); run(.3f, true); begin(); watch(1.6f);
        printf("%s ball overhead: the view turns at %.0f degrees a second at most\n", fastest < 420 ? "ok  " : "FAIL", fastest);
        for (int ball = 0; ball < 2; ball++) {
            g.start(M_FREE); g.players[0].ballCam = ball; testSetCar(0, {0, 0, 300}, {0, 0, 1500}, 0, P / 2, 0); physics::placeBall({20, 10, 2300}, {}); run(.1f, true); begin(); watch(.8f);
            printf("%s straight up, %s camera: the view turns %.0f degrees, at %.0f a second at most\n", most < 30 && fastest < 420 ? "ok  " : "FAIL", ball ? "ball" : "car", most, fastest);
        }
    }
    {  // The body moves on its springs, but never far
        extern void testSetCar(int, V3, V3, float, float, float);
        input.releaseAll(); g.start(M_FREE); testSetCar(0, {0, 0, 17}, {}, 0, 0, 0); run(.2f);
        float squat = 0, lean = 0, dip = 0;
        input.push({now, uint16_t(AXIS_FLAG | AX_RT), true, 1}); for (int i = 0; i < 40; i++) { run(.016f); squat = fmaxf(squat, g.sway[0].pitch); }
        input.push({now, uint16_t(AXIS_FLAG | AX_LX), true, 1}); for (int i = 0; i < 40; i++) { run(.016f); lean = fmaxf(lean, fabsf(g.sway[0].roll)); }
        input.releaseAll(); testSetCar(0, {0, 0, 400}, {0, 0, -600}, 0, 0, 0); for (int i = 0; i < 60; i++) { run(.016f); dip = fminf(dip, g.sway[0].lift); }
        printf("%s suspension: squats %.1f degrees, leans %.1f, dips %.1f uu on landing\n", squat > .008f && squat < .06f && lean > .008f && lean < .07f && dip < -.8f && dip > -5 ? "ok  " : "FAIL", squat * 57.3f, lean * 57.3f, dip);
    }
    {  // A light cycle leans into a bend, stands up again, and every body can be chosen
        extern void testSetCar(int, V3, V3, float, float, float);
        float right = 0, left = 0;
        for (float dir : {1.f, -1.f}) {
            cfg.v[S_BODY] = 6; input.releaseAll(); g.start(M_FREE); testSetCar(0, {0, 0, 17}, {0, 1200, 0}, float(M_PI) / 2, 0, 0);
            input.push({now, uint16_t(AXIS_FLAG | AX_RT), true, 1}); input.push({now, uint16_t(AXIS_FLAG | AX_LX), true, dir}); run(.6f, true);
            (dir > 0 ? right : left) = g.sway[0].lean;
            shot(dir > 0 ? "34-lean-right" : "35-lean-left");
            input.releaseAll();
        }
        run(1.5f);
        printf("%s a cycle leans %.0f degrees right and %.0f left, then %.1f\n", right > .15f && left < -.15f && fabsf(g.sway[0].lean) < .03f ? "ok  " : "FAIL", right * 57.3f, left * 57.3f, g.sway[0].lean * 57.3f);
        bool seen = true;
        for (int i = 0; i < NUM_BODIES; i++) { cfg.v[S_BODY] = float(i); const int f = Game::firstPlate(); seen &= f >= 0 && i >= f && i < f + Game::PLATES && f + Game::PLATES <= NUM_BODIES; }
        g.start(M_MENU); g.screen = SC_NONE; g.open(SC_PLAY); run(.5f, true); shot("36-cycles");
        printf("%s the chosen car is always in the row\n", seen ? "ok  " : "FAIL");
        cfg.defaults();
    }
    // Split screen: controllers join, each drives only its own car, and the views leave no gap
    {
        const int32_t D[4] = {11, 12, 13, 14};
        auto tap = [&](int p, int k) { input.push({now, uint16_t(k), true, 1, D[p]}); run(.05f); input.push({now, uint16_t(k), true, 0, D[p]}); run(.05f); };
        input.releaseAll(); g.start(M_MENU); g.screen = SC_NONE; g.open(SC_MAIN); tap(0, key::DPAD_RIGHT); tap(0, key::BTN_A);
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
        g.depth = 0;
        for (int n = 2; n <= 4; n++)
            for (int side = 0; side < (n < 4 ? 2 : 1); side++) {
                input.releaseAll(); cfg.v[S_SPLIT] = float(side); cfg.v[S_TEAM_SIZE] = 1; g.start(M_MENU); g.screen = SC_NONE; g.open(SC_MAIN);
                tap(0, key::DPAD_RIGHT); tap(0, key::BTN_A);
                for (int p = 0; p < n; p++) { tap(p, key::BTN_A); for (int k = 0; k < p; k++) tap(p, key::DPAD_RIGHT); }
                for (int p = 1; p < n; p++) tap(p, key::BTN_A);
                if (!side) shot("30-join-" + std::to_string(n));
                bool ok = g.screen == SC_JOIN && g.joined() == n && !g.allReady();
                tap(0, key::BTN_A); if (n == 4) shot("30-join-ready");
                tap(1, key::BTN_A);
                ok &= g.screen == SC_SPLIT; if (n == 2 && !side) shot("31-setup");
                tap(0, key::BTN_A);
                ok &= g.screen == SC_NONE && g.numPlayers == n;
                run(3.1f);
                float area = 0; bool apart = true; V3 from[4];
                for (int p = 0; p < n; p++) { const Player& a = g.players[p]; area += a.w * a.h; from[p] = g.cur.cars[a.car].pos; for (int q = 0; q < p; q++) { const Player& b = g.players[q]; apart &= a.x >= b.x + b.w || b.x >= a.x + a.w || a.y >= b.y + b.h || b.y >= a.y + a.h; } }
                input.push({now, uint16_t(AXIS_FLAG | AX_RT), true, 1, D[n - 1]}); run(.8f, true);
                bool own = true;
                for (int p = 0; p < n; p++) own &= (len(g.cur.cars[g.players[p].car].pos - from[p]) > 150) == (p == n - 1);
                shot("32-split-" + std::to_string(n) + (side ? "s" : ""));
                printf("%s %d players%s: join, set up, one car each, and the views fill the screen\n", ok && own && apart && area == 1280 * 720 ? "ok  " : "FAIL", n, side ? ", side by side" : "");
                if (!ok || !own) printf("     screen %d players %d own %d\n", g.screen, g.numPlayers, own);
                input.releaseAll();
            }
        // A controller that comes back as another device takes over from the one that fell silent
        run(11); for (int p = 0; p < 3; p++) tap(p, key::BTN_X);
        input.push({now, key::BTN_A, true, 1, 99}); run(.05f);
        printf("%s a controller that reconnects gets its car back\n", input.owner(99) == 3 ? "ok  " : "FAIL");
        input.releaseAll(); tap(2, key::BTN_START); shot("33-pause");
    }
    {  // Several devices at once. A made-up system says what is connected
        static struct Fake { int32_t id; int pads; uint32_t hash; const char* name; bool here; } fake[] = {
            {21, 1, 101, "Xbox Wireless Controller", true}, {22, 1, 102, "DualSense Wireless Controller", true}, {23, 0, 103, "Google TV Remote", true},
            {24, 0, 104, "USB Keyboard", true}, {25, 1, 101, "Xbox Wireless Controller", false}, {26, 0, 105, "HDMI", true}};
        deviceInfo = [](int32_t id, DeviceInfo& d) { for (Fake& f : fake) if (f.id == id && f.here) { d = {f.pads, f.hash, ""}; snprintf(d.name, sizeof d.name, "%s", f.name); return true; } return false; };
        deviceList = [](int32_t* ids, int most) { int n = 0; for (Fake& f : fake) if (f.here && n < most) ids[n++] = f.id; return n; };
        enum { XB = 21, PS, TV, KB, XB2 };
        auto key = [&](int d, int k, bool on) { input.push({now, uint16_t(k), d == XB || d == PS || d == XB2, on ? 1.f : 0.f, d}); run(.03f); };
        auto tap = [&](int d, int k) { key(d, k, true); key(d, k, false); };
        auto axis = [&](int d, Axis a, float v) { input.push({now, uint16_t(AXIS_FLAG | a), true, v, d}); run(.03f); };
        auto check = [&](bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); };
        auto fresh = [&](Mode m) { input.releaseAll(); cfg.defaults(); g.numPlayers = 1; g.start(m); g.screen = SC_NONE; run(.6f); };
        input = Input();

        fresh(M_FREE);
        tap(XB, key::BTN_X); axis(XB, AX_RT, 1); axis(XB, AX_LX, .8f);
        axis(PS, AX_LX, .02f); axis(PS, AX_RT, 1); key(PS, key::BTN_R1, true);
        check(input.action(A_STEER_R) > .7f && !input.held(A_BOOST), "one car: a second gamepad neither disturbs nor drives");
        axis(XB, AX_LX, 0); axis(XB, AX_RT, 0); key(PS, key::BTN_R1, false); axis(PS, AX_RT, 0); run(.7f); tap(PS, key::BTN_X); axis(PS, AX_LX, -.9f);
        check(input.action(A_STEER_L) > .8f, "it takes over once the first is at rest");
        axis(PS, AX_LX, 0); key(KB, key::W, true); key(KB, key::DPAD_LEFT, true);
        check(input.held(A_THROTTLE) && input.held(A_STEER_L) && input.kind == KEYBOARD, "the keyboard takes over, and its arrows are not a remote's");
        key(KB, key::W, false); key(KB, key::DPAD_LEFT, false); key(TV, key::DPAD_LEFT, true); run(.1f);
        check(input.kind == REMOTE && g.in[0].throttle == 1 && g.in[0].steer < -.9f, "the remote takes over, and the car drives itself");
        key(TV, key::DPAD_LEFT, false); key(TV, key::ENTER, true); check(input.held(A_JUMP), "a remote whose OK sends Enter can jump"); key(TV, key::ENTER, false);
        run(.7f); key(XB2, key::BTN_R2, true); check(input.action(A_THROTTLE) == 1, "a trigger that is only a button works too"); key(XB2, key::BTN_R2, false);

        fresh(M_FREE); tap(XB, key::BTN_X); axis(XB, AX_RT, 1); fake[0].here = false; run(.7f);
        check(g.screen == SC_PAUSE && input.action(A_THROTTLE) == 0, "a gamepad that switches off pauses and lets go"); shot("37-lost");
        tap(TV, key::DPAD_CENTER); check(g.screen == SC_NONE, "and the remote can carry on");
        fake[0].here = true;

        // Two of them in split screen, each with a car of its own
        input = Input(); input.releaseAll(); g.numPlayers = 1; g.start(M_MENU); g.screen = SC_NONE; g.open(SC_MAIN); run(.6f); shot("38-main-pads");
        g.activate(19 /* AC_JOIN */); check(g.screen == SC_JOIN, "join screen");
        for (int d : {XB, PS}) tap(d, key::BTN_A);
        tap(KB, key::SPACE); tap(TV, key::DPAD_CENTER); check(g.joined() == 4, "two gamepads, a keyboard and a remote join"); run(.6f, true); shot("39-join-mixed");
        tap(KB, key::D); check(g.players[2].body == 3 && g.players[0].body == 0 && g.players[1].body == 1, "each changes only its own car, WASD included");
        tap(KB, key::ESCAPE); tap(TV, key::BACK); check(g.joined() == 2, "and leaves alone"); run(.3f, true); shot("43-join-two");
        fake[1].here = false; run(.6f); check(g.joined() == 1, "a gamepad that switches off leaves the join screen"); fake[1].here = true;
        tap(PS, key::BTN_A); for (int d : {XB, PS, XB}) tap(d, key::BTN_A); tap(XB, key::BTN_A); run(.7f);
        axis(XB, AX_LX, 1); axis(PS, AX_LX, -1);
        check(g.numPlayers == 2 && input.player[0].action(A_STEER_R) == 1 && input.player[0].action(A_STEER_L) == 0 && input.player[1].action(A_STEER_L) == 1, "two gamepads steer two cars");
        axis(XB, AX_LX, 0); axis(PS, AX_LX, 0);
        fake[0].here = false; run(.7f); check(g.screen == SC_PAUSE && input.lost[0], "split screen pauses when one is lost"); run(.3f, true); shot("40-lost-split");
        fake[4].here = true; run(.7f); check(input.owner(XB2) == 0 && !input.anyLost(), "the same gamepad gets its place back by itself");
        fake[4].here = false; run(.7f); tap(TV, key::DPAD_CENTER); check(input.owner(TV) == 0 && g.screen == SC_PAUSE, "or any other device takes it");
        fake[0].here = true;
        tap(PS, key::DPAD_DOWN); tap(PS, key::BTN_A); check(input.lost[0] && input.lost[1], "swap controllers"); tap(PS, key::BTN_A); tap(XB, key::BTN_A);
        check(input.owner(PS) == 0 && input.owner(XB) == 1, "and they swap");

        // Every page, with each kind of device alone
        for (int d : {XB, KB, TV}) {
            const int up = d == KB ? key::W : key::DPAD_UP, dn = d == KB ? key::S : key::DPAD_DOWN, rt = d == KB ? key::D : key::DPAD_RIGHT;
            const int ok = d == XB ? key::BTN_A : d == KB ? key::ENTER : key::DPAD_CENTER, no = d == XB ? key::BTN_B : d == KB ? key::ESCAPE : key::BACK;
            input = Input(); cfg.defaults(); g.numPlayers = 1; g.start(M_MENU); g.screen = SC_NONE; g.open(SC_MAIN);
            int pages = 0;
            auto enter = [&](int row, Screen s) {
                if(g.screen==SC_MAIN||g.screen==SC_SETTINGS||g.screen==SC_PAUSE||g.screen==SC_DRILLS){
                    const int to=g.sel+row, lt=d==KB?key::A:key::DPAD_LEFT;
                    if(g.sel%2!=to%2 && g.sel%2)tap(d,lt);
                    for(int i=0,n=to/2-g.sel/2;i<n;i++)tap(d,dn);
                    if(g.sel%2!=to%2)tap(d,rt);
                }else for(int i=0;i<row;i++)tap(d,dn);
                tap(d,ok);pages+=g.screen==s;
            };
            enter(0, SC_PLAY); tap(d, dn); tap(d, rt); const bool changed = cfg.i(S_TEAM_SIZE) == 1; tap(d, no);
            enter(1, SC_JOIN); tap(d, no); enter(1, SC_LAN); tap(d, no); enter(1, SC_FREE); tap(d, no); enter(1, SC_SETTINGS);
            enter(0, SC_CONTROLS); enter(0, SC_BINDS); tap(d, rt); tap(d, ok); const bool asks = g.waitBind > 0; tap(d, d == XB ? key::BTN_START : no); const bool cleared = !g.waitBind && !cfg.bind[0][1]; tap(d, no);
            enter(1, SC_DEVICES); if (d == TV) { key(TV, key::DPAD_LEFT, true); run(.1f, true); shot("41-devices"); key(TV, key::DPAD_LEFT, false); } tap(d, no); tap(d, no);
            enter(1, SC_CAMERA); tap(d, no); enter(1, SC_VIDEO); tap(d, no); enter(1, SC_AUDIO); tap(d, no); tap(d, no); enter(1, SC_HELP); tap(d, no);
            tap(d, up); tap(d, ok); tap(d, ok); run(.5f); const bool playing = g.mode == M_FREE && g.screen == SC_NONE;
            tap(d, d == XB ? key::BTN_START : no); pages += g.screen == SC_PAUSE; if (d == TV) { run(.4f, true); shot("42-pause-free"); }
            enter(1, SC_DRILLS); tap(d, rt); tap(d, ok); run(.2f); const bool drilled = g.screen == SC_NONE && g.cur.ballPos.z > 300;
            tap(d, d == XB ? key::BTN_START : no); tap(d, dn); tap(d, ok); const bool cam = !g.players[0].ballCam; tap(d, no);
            printf("%s %s reaches every page (%d of 14), changes a setting, clears a button, drills and switches the camera %d%d%d%d%d%d\n", pages == 14 && changed && asks && cleared && playing && drilled && cam ? "ok  " : "FAIL",
                   d == XB ? "gamepad" : d == KB ? "keyboard" : "remote", pages, changed, asks, cleared, playing, drilled, cam);
        }
        check(unshift(97) == key::BTN_A && unshift(105) == key::BTN_START && unshift(103) == key::BTN_R2, "a PlayStation pad without its driver");
        deviceInfo = nullptr; deviceList = nullptr; input = Input(); cfg.defaults(); g.numPlayers = 1;
    }
    {  // The default buttons of 1.23, and what becomes of those in a file from 1.22
        auto older = [](void (*change)()) {
            cfg.defaults(); const uint16_t was[] = {key::BTN_A, key::BTN_B, key::BTN_X, key::BTN_X, key::BTN_L1, key::BTN_R1};
            for (int k = 0; k < 6; k++) cfg.bind[A_JUMP + k][0] = was[k];
            cfg.bind[A_SLIDE][2] = cfg.bind[A_AIRROLL][2] = 0; change(); cfg.save();
            FILE* f = fopen("/tmp/settings.bin", "r+b"); uint32_t m = 0; if (fread(&m, 4, 1, f) == 1) { m--; rewind(f); fwrite(&m, 4, 1, f); } fclose(f);
            Settings t; t.load("/tmp"); return t;
        };
        Settings fresh; fresh.defaults();
        const Settings plain = older([] {}), own = older([] { cfg.bind[A_BOOST][0] = key::BTN_Y; });
        const bool moved = !memcmp(plain.bind, fresh.bind, sizeof fresh.bind), kept = own.bind[A_BOOST][0] == key::BTN_Y && own.bind[A_SLIDE][0] == key::BTN_X && own.bind[A_ROLL_L][0] == key::BTN_L1;
        cfg.defaults(); cfg.bind[A_BOOST][0] = key::BTN_B; cfg.bind[A_SLIDE][0] = cfg.bind[A_AIRROLL][0] = key::BTN_X; cfg.bind[A_ROLL_L][0] = key::BTN_L1; cfg.bind[A_ROLL_R][0] = key::BTN_R1; cfg.save();
        Settings back; back.load("/tmp"); const bool chosen = back.bind[A_BOOST][0] == key::BTN_B;
        cfg.defaults(); cfg.save(); Pad p{};
        auto does = [&](uint16_t c, Action a) { p.keys[c >> 5] |= 1u << (c & 31); const bool on = p.action(a) > 0; p.keys[c >> 5] = 0; return on; };
        const bool keys = does(key::ENTER, A_JUMP) && does(key::DPAD_CENTER, A_JUMP) && does(key::SHIFT_R, A_BOOST) && does(key::MEDIA_PLAY_PAUSE, A_BOOST) && does(key::CTRL_R, A_SLIDE) && does(key::CTRL_R, A_AIRROLL) &&
            does(key::BTN_R1, A_BOOST) && does(key::BTN_L1, A_SLIDE) && does(key::BTN_L1, A_AIRROLL) && does(key::BTN_X, A_ROLL_L) && does(key::BTN_B, A_ROLL_R) && !does(key::BTN_B, A_BOOST);
        cfg.bind[A_REAR][2] = key::SHIFT_R; const bool given = !does(key::SHIFT_R, A_BOOST) && does(key::SHIFT_R, A_REAR); cfg.defaults();
        printf("%s the new default buttons, and buttons of one's own stay %d%d%d%d%d\n", moved && kept && chosen && keys && given ? "ok  " : "FAIL", moved, kept, chosen, keys, given);
    }
    {  // Bots that keep up with the player: opponents get a little better after goals of theirs, and worse after goals against them
        cfg.defaults(); input.releaseAll(); g.numPlayers = 1; g.autopilot = false; g.screen = SC_NONE; g.start(M_MATCH);
        const float base = cfg.v[S_BOT_SKILL];
        const bool even = g.botLevel(1) == base && g.botLevel(0) == base + Game::MATES;
        g.adapt(0, .1f); const bool up = g.botLevel(1) > base && g.botLevel(0) == g.botLevel(1) + Game::MATES;
        for (int i = 0; i < 40; i++) g.adapt(1, .1f);
        const float low = g.botLevel(1); const bool down = low < base - .3f && low > base - .7f && g.botLevel(0) == base + Game::MATES;
        g.who[g.cur.numCars - 1] = 2; const bool both = g.botLevel(0) == base && g.botLevel(1) == base; g.who[g.cur.numCars - 1] = 0;  // somebody on the other side
        cfg.save(); Settings kept; kept.load("/tmp"); cfg.v[S_FORM] = 0; cfg.save();
        printf("%s opponents adapt a little to the player, and it is remembered\n", even && up && down && both && kept.v[S_FORM] == -1 ? "ok  " : "FAIL");
        {   // After ten seconds without any input a bot drives, as good as those it plays against, and a touch of a stick ends that
            cfg.v[S_FORM] = 0; g.start(M_MATCH); input.releaseAll(); run(3.1f); press(key::BTN_L3);  // this pad drives
            auto idle = [&](float t) { for (int i = 0; i < int(t * 60); i++) { if (g.phase != P_LIVE) { g.phase = P_LIVE; } run(1 / 60.f); } };
            idle(8); const bool not_yet = g.driver(0) == 0;
            input.push({now, uint16_t(AXIS_FLAG | AX_RX), true, .5f}); run(.1f); input.push({now, uint16_t(AXIS_FLAG | AX_RX), true, 0}); idle(8); const bool camera = g.driver(0) == 0;
            idle(3); const float foes = g.botLevel(1);  // a goal meanwhile can have changed it
            const bool bot = g.driver(0) < 0 && !g.bots[0].human && g.levelOf(0) == foes && g.botLevel(0) == foes;
            if (foes != base) printf("     (the opponents adapted meanwhile: %.2f to %.2f, score %d %d)\n", base, foes, g.score[0], g.score[1]); run(.1f, true); shot("44-idle");
            input.push({now, uint16_t(AXIS_FLAG | AX_LX), true, .5f}); run(.05f); const bool back = g.driver(0) == 0 && g.bots[0].human && g.botLevel(0) > foes; input.releaseAll();
            printf("%s a bot drives for an idle player until they touch something %d%d%d%d\n", not_yet && camera && bot && back ? "ok  " : "FAIL", not_yet, camera, bot, back);
        }
        g.screen = SC_NONE; g.open(SC_MAIN); g.open(SC_PLAY); g.sel = 2; run(.4f, true); shot("43-bots");
        cfg.defaults();
    }
    float buf[4800], peak = 0;
    {  // Music: in the menu, not in a match, unless it is switched on
        auto loud = [&](Mode m, bool on) {
            cfg.v[S_MATCH_MUSIC] = on; cfg.v[S_VOL_CROWD] = cfg.v[S_VOL_ENGINE] = cfg.v[S_VOL_SFX] = 0; applyVolumes();
            input.releaseAll(); g.numPlayers = 1; g.screen = SC_NONE; g.start(m); if (m == M_MENU) g.open(SC_MAIN);
            run(.3f);
            float sum = 0;
            for (int i = 0; i < 120; i++) { audio::render(buf, 4800, 48000); if (i >= 60) for (float v : buf) sum += v * v; }
            return sqrtf(sum / (60 * 4800));
        };
        Settings fresh; fresh.defaults();
        const float menu = loud(M_MENU, false), quiet = loud(M_MATCH, false), chosen = loud(M_MATCH, true), drill = loud(M_FREE, false);
        printf("%s music: menu %.3f, match %.3f, match with it on %.3f, free play %.3f\n", !fresh.on(S_MATCH_MUSIC) && menu > .01f && quiet < .001f && chosen > .01f && drill > .01f ? "ok  " : "FAIL", menu, quiet, chosen, drill);
        cfg.defaults(); applyVolumes();
    }
    for (int i = 0; i < SFX_TOTAL; i++) { audio::play(Sfx(i)); audio::engine(.8f, 1, true, true); audio::render(buf, 4800, 48000); for (float v : buf) { peak = fmaxf(peak, fabsf(v)); if (!std::isfinite(v)) printf("FAIL audio\n"); } }
    {   // Sounds come from where they are: to the right, more in the right ear
        float two[9600]; auto ears = [&](float& l, float& rr) { l = rr = 0; for (int i = 0; i < 9600; i += 2) { l += two[i] * two[i]; rr += two[i + 1] * two[i + 1]; } };
        audio::quiet(); audio::scene(0, 0, 0); audio::playMusic(false); for (int i = 0; i < 80; i++) audio::render(buf, 4800, 48000);
        float a[2], b[2], c[2];
        audio::play(SFX_JUMP, 1, .8f, 0); audio::render(two, 4800, 48000, 2); ears(a[0], a[1]);
        for (int i = 0; i < 60; i++) audio::render(two, 4800, 48000, 2);
        audio::Far far[MAX_CARS]; far[9] = {.8f, 1, 1, .8f, -.8f, 0}; audio::others(far);
        for (int i = 0; i < 10; i++) audio::render(two, 4800, 48000, 2);
        ears(b[0], b[1]); audio::quiet(); for (int i = 0; i < 80; i++) audio::render(two, 4800, 48000, 2); ears(c[0], c[1]);
        printf("%s a jump on the right is %.1f times louder there, an engine on the left %.1f times, and then all is quiet (%.6f)\n", a[1] > 3 * a[0] && b[0] > 3 * b[1] && c[0] < b[0] * .001f ? "ok  " : "FAIL", sqrtf(a[1] / a[0]), sqrtf(b[0] / b[1]), c[0]);
    }
    printf("%s audio peak %.2f\n", peak < 1.6f && peak > .1f ? "ok  " : "FAIL", peak);
}
