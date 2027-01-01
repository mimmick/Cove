// Stages a moment of a race and draws it large, for the icon and the banner. The pictures are the game itself:
// its models, its lights and its sky, posed. make_art.py then adds bloom and cuts them to size.
//   tools/art.sh
#include "../src/render.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int W = 3840, H = 2160;
static void save(const char* f) {
    std::vector<uint8_t> p(size_t(W) * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
    FILE* o = fopen(f, "wb");
    fprintf(o, "P6 %d %d 255\n", W, H);
    for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) fwrite(&p[(size_t(y) * W + x) * 4], 1, 3, o);
    fclose(o);
}
static Race race;
static Trail trails[MAX_CARS];
static Sway sway[MAX_CARS];
static Particle parts[MAX_PARTICLES];
static Shock shocks[MAX_SHOCKS];
static int part = 0;
static Snapshot snap;
static uint32_t seed = 77;
static float rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed & 0xffff) / 32768.f - 1; }

struct Pose { int body, colour; float s, lat, yaw, up, lean; bool wall, boost, hover; int drift; float swing; };
static void pose(int i, const Pose& p) {  // swing: how far to the side it was a second ago
    const Track& t = race.track;
    Kart& k = snap.kart[i];
    const Sample a = t.at(p.s);
    k = Kart();
    k.body = uint8_t(p.body);
    const V3 u = t.normal(a, p.lat);
    k.pos = t.surface(a, p.lat) + u * (17 + p.up);
    const V3 f = turn(a.f, u, p.yaw);
    k.rot = facing(f, u);
    k.vel = a.f * 2200;
    k.boosting = p.boost; k.supersonic = p.wall; k.hover = p.hover; k.drift = int8_t(p.drift); k.tier = 3;
    k.onGround = !p.hover;
    k.steer = -.3f * p.drift;
    k.roll = i * 1.3f;
    sway[i] = Sway();
    sway[i].lean = p.lean;
    sway[i].hover = p.hover ? 1 : 0;
    auto was = [&](float back) {
        const Sample q = t.at(p.s - back);
        const float x = back / 1800, lat = p.lat + p.swing * x * x;
        return t.surface(q, lat) + q.u * (p.up * (1 - fminf(1, x)));
    };
    if (p.wall) {
        LightWall& w = race.walls[i];
        for (int n = 0; n < 40; n++) {
            LightWall::Post& o = w.post[LightWall::N - 1 - n];
            o.p = n ? was(70 + (n - 1) * 95.f) : k.pos - k.rot.f * 70 - k.rot.u * 17;
            o.up = t.at(p.s - 70 - n * 95.f).u;
            o.kind = 1;
            o.until = race.clock + 9;
        }
        w.head = 0;
    }
    for (int n = 0; n < Trail::N; n++) {
        Trail& r = trails[i];
        const int at = Trail::N - 1 - n;
        r.p[at] = (n ? was(34 + n * 55.f) + a.u * 5 : k.pos - k.rot.f * 34 - k.rot.u * 12);
        r.side[at] = t.at(p.s - n * 55.f).r * 33; r.up[at] = a.u;
        r.on[at] = uint8_t((p.wall ? 1 : 0) | (p.boost ? 2 : 0) | (p.drift ? 4 : 0));
        r.tier[at] = 3;
        r.head = 0;
    }
    if (p.drift)
        for (int n = 0; n < 60; n++) {
            const float s = n & 1 ? 1 : -1, d = fabsf(rnd());
            parts[part++ % MAX_PARTICLES] = {k.pos - k.rot.f * (38 + 150 * d) + k.rot.r * (s * 20 - p.drift * 110 * d * fabsf(rnd())) + k.rot.u * (-14 + 90 * d * fabsf(rnd())), {}, 1.2f + 2.2f * fabsf(rnd()), .3f, .32f, rgba(rnd() > 0 ? C_WHITE : TIER[1 + n % 3])};
        }
}
static void draw(const char* out, const Camera& cam, const uint8_t* colours, float time) {
    Scene sc{};
    sc.race = &race; sc.s = snap; sc.cam = cam; sc.car = -1; sc.colour = colours; sc.trails = trails; sc.parts = parts; sc.numParts = MAX_PARTICLES;
    sc.shocks = shocks; sc.sway = sway; sc.time = time;
    gfx::begin(W, H, 0);
    gfx::scene(sc);
    gfx::end();
    save(out);
}
static Camera look(V3 from, V3 to, V3 up, float fov, float roll, float aspect) {
    Camera c;
    c.pos = from; c.fov = fov; c.aspect = aspect;
    c.rot.f = norm(to - from);
    c.rot.r = norm(cross(up, c.rot.f));
    c.rot.r = turn(c.rot.r, c.rot.f, roll);
    c.rot.u = cross(c.rot.f, c.rot.r);
    return c;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "/tmp/art";
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, 0, 0);
    const EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig c; EGLint n = 0;
    eglChooseConfig(d, ca, &c, 1, &n);
    const EGLint sa[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(d, c, sa);
    if (!eglMakeCurrent(d, s, s, eglCreateContext(d, c, 0, xa)) || !gfx::init()) return 1;

    const int id = argc > 2 ? atoi(argv[2]) : 0;
    const float s0 = argc > 3 ? float(atof(argv[3])) : 53000;
    race.load(id, false);
    gfx::buildTrack(race.track);
    gfx::useTrack();
    const uint8_t bodies[MAX_CARS] = {6, 7, 9, 8, 2, 0, 3, 5}, slots[MAX_CARS] = {0, 1, 2, 3, 4, 5, 6, 7}, colours[MAX_CARS] = {0, 1, 2, 3, 4, 5, 6, 7};
    const bool human[MAX_CARS] = {};
    race.start(5, bodies, slots, human, 1, 1, false, 3);
    race.clock = 20;
    race.copy(snap);
    const Track& t = race.track;
    // The banner: a cyan cycle slides across the picture, orange right behind, and one hovers in over both
    pose(0, {6, 0, s0, 0, -.30f, 0, .34f, true, true, false, -1, 420});
    pose(1, {7, 1, s0 - 190, 210, -.22f, 0, .26f, true, true, false, -1, 380});
    pose(2, {9, 2, s0 - 300, 300, -.15f, 190, .15f, true, true, true, 0, -500});
    pose(3, {0, 4, s0 - 640, 60, -.1f, 0, 0, true, true, false, 0, 300});
    pose(4, {2, 3, s0 - 900, 420, -.1f, 0, 0, true, true, false, 0, 200});
    const Sample at = t.at(s0);
    const V3 car = snap.kart[0].pos;
    const Camera wide = look(car + at.f * 215 - at.r * 165 + at.u * 6, car - at.f * 200 + at.r * 170 + at.u * 72, at.u, 65, -.10f, 16 / 9.f);
    draw((dir + "/wide.ppm").c_str(), wide, colours, 21);
    const Camera close = look(car + at.f * 165 - at.r * 135 + at.u * 4, car + at.u * 40 - at.f * 22 + at.r * 2, at.u, 80, -.12f, 16 / 9.f);
    draw((dir + "/close.ppm").c_str(), close, colours, 21);
    // The name, white on black, for a mask
    gfx::begin(W, H, 0);
    gfx::text(40, 40, 280, rgba(C_WHITE), "DRIFT");
    gfx::text(40, 380, 280, rgba(C_WHITE), "LINE");
    gfx::end();
    save((dir + "/name.ppm").c_str());
}
