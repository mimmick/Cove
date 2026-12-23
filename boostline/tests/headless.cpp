// Runs the whole game without a window: scripted input in, PNG-ready frames out.
#include "../src/game.h"
#include "../src/audio.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cstdio>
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
    run(6, true); shot("01-main");
    press(key::BTN_A); shot("02-play");
    press(key::BTN_B); press(key::DPAD_DOWN); press(key::DPAD_DOWN); press(key::BTN_A); shot("03-settings");
    press(key::BTN_A); shot("04-controls"); press(key::BTN_A); shot("05-binds");
    press(key::BTN_A); run(.4f); shot("06-bind-wait"); press(key::BTN_L1); 
    if (cfg.bind[A_THROTTLE][0] != key::BTN_L1) printf("FAIL rebind\n"); else printf("ok   rebinding a button works\n");
    cfg.defaultBinds();
    press(key::BTN_B); press(key::BTN_B); press(key::DPAD_DOWN); press(key::BTN_A); shot("07-camera");
    press(key::BTN_B); press(key::DPAD_DOWN); press(key::BTN_A); shot("08-video");
    press(key::BTN_B); press(key::BTN_B); press(key::DPAD_DOWN); press(key::BTN_A); shot("09-help"); press(key::BTN_B);
    press(key::DPAD_UP); press(key::DPAD_UP); press(key::DPAD_UP); press(key::BTN_A); press(key::BTN_A);
    run(1.3f, true); shot("10-countdown");
    input.push({now, uint16_t(AXIS_FLAG | AX_RT), true, 1}); input.push({now, key::BTN_B, true, 1});
    run(2.6f, true); shot("11-kickoff"); run(.8f, true); shot("12-drive");
    input.push({now, uint16_t(AXIS_FLAG | AX_LX), true, .7f}); run(1, true); shot("13-turn");
    press(key::BTN_Y); run(.8f, true); shot("14-carcam");
    press(key::BTN_START); shot("15-pause"); press(key::BTN_START);
    input.releaseAll();
    // Let the bots play out whole matches
    int goals = 0, played = 0;
    for (int m = 0; m < 3; m++) {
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
        cfg.v[S_TEAM_SIZE] = 0; g.autopilot = false; input.releaseAll(); g.screen = SC_NONE; g.start(M_MATCH);
        run(3.1f);
        physics::placeBall({0, 5900, 400}, {0, 2500, 0});
        for (int i = 0; i < 60 && g.phase != P_GOAL; i++) run(.02f);
        const int64_t from = now;
        extern void testSetCar(int, V3, V3, float, float, float);
        testSetCar(0, {0, 0, 900}, {60, 0, 40}, 0, 0, 0); run(2);
        const float vz = g.now().cars[0].vel.z;
        while (g.phase == P_GOAL && now - from < 9e9) run(.02f);
        const float held = (now - from) / 1e9f;
        run(3.2f);
        physics::placeBall({2000, 0, 1500}, {10, 0, 0}); testSetCar(0, {-2000, 0, 1500}, {}, 0, 0, 0); run(.5f);
        const float ball = g.now().ballVel.z, car = g.now().cars[0].vel.z;
        printf("%s celebration lasts %.1f s, cars float (%.0f uu/s after 2 s), gravity is back afterwards (ball %.0f, car %.0f)\n",
               fabsf(held - 5.6f) < .2f && fabsf(vz - 40) < 5 && ball < -280 && car < -280 ? "ok  " : "FAIL", held, vz, ball, car);
    }
    // Frame rate must not change the simulation: same timed input at 24, 60 and 500 fps
    V3 end[3]; const int fps[3] = {24, 60, 500};
    for (int r = 0; r < 3; r++) {
        g.autopilot = false; input.releaseAll(); srand(3); now = 1000000000000; g.resync(now);
        g.screen = SC_NONE; g.start(M_FREE); physics::placeBall({3000, 3000, 93}, {0, 0, 0});
        extern void testPlaceCar(); testPlaceCar();
        int64_t t0 = now; int k = 0;
        struct { int ms; uint16_t c; float v; } ev[] = {{33, uint16_t(AXIS_FLAG | AX_RT), 1}, {471, uint16_t(AXIS_FLAG | AX_LX), .8f}, {903, key::BTN_A, 1}, {977, key::BTN_A, 0}, {1101, uint16_t(AXIS_FLAG | AX_LX), 0}, {1507, key::BTN_X, 1}, {1511, uint16_t(AXIS_FLAG | AX_LX), -1}};
        while (now < t0 + 2500000000ll) {
            now += 1000000000ll / fps[r];
            if (now > t0 + 2500000000ll) now = t0 + 2500000000ll;
            for (; k < 7 && t0 + ev[k].ms * 1000000ll <= now; k++) input.push({t0 + ev[k].ms * 1000000ll, ev[k].c, true, ev[k].v});
            g.update(now);
        }
        end[r] = g.now().cars[0].pos;
        printf("     %3d fps: car ends at %.3f %.3f %.3f\n", fps[r], end[r].x, end[r].y, end[r].z);
    }
    printf("%s handling is identical at every frame rate\n", len(end[0] - end[1]) + len(end[1] - end[2]) == 0 ? "ok  " : "FAIL");
    float buf[4800], peak = 0;
    for (int i = 0; i < SFX_TOTAL; i++) { audio::play(Sfx(i)); audio::engine(.8f, 1, true, true); audio::render(buf, 4800, 48000); for (float v : buf) { peak = fmaxf(peak, fabsf(v)); if (!std::isfinite(v)) printf("FAIL audio\n"); } }
    printf("%s audio peak %.2f\n", peak < 1.6f && peak > .1f ? "ok  " : "FAIL", peak);
}
