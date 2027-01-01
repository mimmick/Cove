// The same as art.cpp for Boostline: a blue car in the air, about to meet the ball, with orange right behind it.
//   tools/art_boostline.sh
#include "../../boostline/src/render.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int W = 3840, H = 2160;
static void save(const std::string& f) {
    std::vector<uint8_t> p(size_t(W) * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
    FILE* o = fopen(f.c_str(), "wb");
    fprintf(o, "P6 %d %d 255\n", W, H);
    for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) fwrite(&p[(size_t(y) * W + x) * 4], 1, 3, o);
    fclose(o);
}
static uint32_t seed = 77;
static float rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed & 0xffff) / 32768.f - 1; }
static V3 turn(V3 v, V3 a, float t) { return v * cosf(t) + cross(a, v) * sinf(t) + a * (dot(a, v) * (1 - cosf(t))); }
static Snapshot snap;
static Trail trails[MAX_CARS];
static Particle parts[MAX_PARTICLES];
static Sway sway[MAX_CARS];

// A car that has flown along a curve: back(t) is where it was t seconds ago
template <class F> static void pose(int i, int body, int team, F back, float roll, bool wall) {
    CarView& c = snap.cars[i];
    c = CarView();
    c.body = uint8_t(body); c.team = uint8_t(team);
    c.pos = back(0);
    c.vel = (back(0) - back(.02f)) * 50;
    const V3 f = norm(c.vel);
    c.rot.f = f;
    c.rot.r = turn(norm(cross(V3(0, 0, 1), f)), f, roll);
    c.rot.u = cross(f, c.rot.r);
    c.onGround = c.pos.z < 30; c.boosting = true; c.supersonic = true; c.boost = 80;
    LightWall& w = const_cast<LightWall&>(physics::wall(i));
    w = LightWall();
    auto up = [&](float t) { const V3 d = norm(back(t) - back(t + .02f)); return norm(cross(d, turn(norm(cross(V3(0, 0, 1), d)), d, roll * fmaxf(0, 1 - t * 1.4f)))); };
    if (wall)
        for (int k = 0; k < LightWall::N; k++) { const int at = LightWall::N - 1 - k; const float t = .02f + k / 30.f; w.p[at] = back(t); w.up[at] = up(t); w.on[at] = t < 1.6f; }
    Trail& t = trails[i];
    for (int k = 0; k < Trail::N; k++) {
        const int at = Trail::N - 1 - k; const float s = .012f + k * .025f;
        const V3 d = norm(back(s) - back(s + .02f)), u = up(s);
        t.p[at] = back(s) - d * 20 - u * 6; t.side[at] = cross(u, d) * 36; t.up[at] = u; t.on[at] = 3;
    }
    t.head = 0;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "/tmp/artb";
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, 0, 0);
    const EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig c; EGLint n = 0;
    eglChooseConfig(d, ca, &c, 1, &n);
    const EGLint sa[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(d, c, sa);
    if (!eglMakeCurrent(d, s, s, eglCreateContext(d, c, 0, xa)) || !gfx::init()) return 1;
    physics::prepare();
    physics::init();
    const uint8_t bodies[MAX_CARS] = {0, 1, 2, 3, 4, 5};
    physics::newMatch(3, 3, bodies, .5f);
    physics::read(snap);

    // The blue car climbs in a bend towards the camera's side
    // Everything is turned half round, so that it flies out of the orange half with its light behind it
    auto round = [](V3 p) { return V3(-p.x, -p.y, p.z); };
    const V3 hero(-300, 700, 520);
    auto blue = [&](float t) { return hero + V3(-900 * t - 700 * t * t, -1750 * t, -760 * t + 330 * t * t) * 1.f; };
    auto orange = [&](float t) { const V3 p(420, 60, 300); return p + V3(500 * t + 500 * t * t, -1800 * t, -420 * t + 130 * t * t); };
    auto floor0 = [&](float t) { return V3(-1100 - 700 * t * t, -300 - 1900 * t, 17); };
    auto floor1 = [&](float t) { return V3(1300 + 300 * t, -900 - 1900 * t, 17); };
    auto low = [round](auto f) { return [f, round](float t) { V3 p = f(t); if (p.z < 17) p.z = 17; return round(p); }; };
    pose(0, 0, 0, low(blue), -.55f, true);
    pose(1, 2, 0, low(floor0), 0, true);
    pose(2, 4, 0, [round](float t) { return round({-2500, -2600 - 900 * t, 17}); }, 0, false);
    pose(3, 5, 1, low(orange), .4f, true);
    pose(4, 1, 1, low(floor1), 0, true);
    pose(5, 3, 1, [round](float t) { return round({2300, -2800 - 900 * t, 17}); }, 0, false);
    snap.ballPos = round(hero + V3(235, 40, 118));
    snap.ballVel = {-900, -900, 600};
    int k = 0;
    const V3 meet = round(hero + V3(150, 40, 76));
    for (; k < 90; k++) { const V3 v = norm(V3(rnd(), rnd(), rnd())); parts[k] = {meet + v * (20 + 130 * fabsf(rnd())), {}, 1 + 2.6f * fabsf(rnd()), .5f, .55f, rgba(k % 3 ? C_WHITE : k & 1 ? NEON[0] : C_YELLOW)}; }

    Pulse pulses[MAX_PULSES];
    Scene sc{};
    sc.s = snap; sc.car = -1; sc.trails = trails; sc.parts = parts; sc.numParts = MAX_PARTICLES; sc.time = 12.4f; sc.ballHidden = false; sc.pulses = pulses; sc.sway = sway;
    sc.ballHue = 0x55e6ff;
    auto shoot = [&](const char* name, V3 from, V3 to, float fov, float roll) {
        from = round(from); to = round(to);
        sc.cam.pos = from; sc.cam.fov = fov; sc.cam.aspect = 16 / 9.f;
        Basis& b = sc.cam.rot;
        b.f = norm(to - from); b.r = turn(norm(cross(V3(0, 0, 1), b.f)), b.f, roll); b.u = cross(b.f, b.r);
        gfx::begin(W, H, 0x1d1846); gfx::scene(sc); gfx::end();
        save(dir + "/" + name + ".ppm");
    };
    shoot("wide", hero + V3(20, 350, 40), hero + V3(35, 0, 58), 80, -.12f);
    shoot("close", hero + V3(20, 330, 30), hero + V3(100, 0, 40), 74, -.12f);
    gfx::begin(W, H, 0);
    gfx::text(40, 40, 280, rgba(C_WHITE), "BOOST");
    gfx::text(40, 380, 280, rgba(C_WHITE), "LINE");
    gfx::end();
    save(dir + "/name.ppm");
}
