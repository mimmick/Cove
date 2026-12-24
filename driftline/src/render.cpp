#include "cars.h"
#include "world.h"
#include "../../boostline/src/font_data.h"
#include <GLES2/gl2.h>
#include <algorithm>
#include <cstdio>
#include <thread>
#ifdef __ANDROID__
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_WARN, "Driftline", __VA_ARGS__)
#else
#define LOG(...) fprintf(stderr, __VA_ARGS__)
#endif

namespace {
struct DV { float x, y, z; uint32_t c; };                              // per-frame world geometry, 16 bytes
struct UV { float x, y; uint16_t u, v; float s; uint32_t c; };         // interface, 20 bytes
constexpr int MAX_DV = 15000, MAX_UQ = 1600;
DV dv[MAX_DV];
UV uv[MAX_UQ * 4];
int ndv = 0, nuv = 0;

GLuint p3, p2, vbDyn, vbUi, ibQuad, font;
GLint uMvp, uL, uK, uTint, uOver, uScale;
struct Buffers { GLuint v = 0, i = 0; } models, place;  // cars and items, and the track that is loaded
Garage garage;
Mesh mCube, mDisc, mSeeker, mGlitch, mPurge;
World world, made;          // `made` belongs to the loading thread until useTrack() takes it
bool ready = false;
Pack modelPack;
std::thread builder;
float sx = 1, sy = 1;
int viewW = 1, viewH = 1;
float uiW = 1280, uiH = 720;

const char* VS3 = R"(attribute vec3 p;attribute vec4 n;attribute vec4 c;attribute vec3 o;
uniform mat4 mvp;uniform vec3 L;uniform vec4 k;uniform vec4 tint;uniform vec4 over;varying lowp vec4 v;
void main(){gl_Position=mvp*vec4(p+o*k.z,1.);
float d=max(floor(max(dot(n.xyz,L),0.)*4.+.5)*.25,n.w);
vec3 b=mix(tint.rgb*c.rgb,c.rgb,max(c.a,k.w))*(k.x+k.y*d);
v=vec4(mix(b,over.rgb,over.a),mix(1.,c.a,k.w));})";
const char* FS3 = "varying lowp vec4 v;void main(){gl_FragColor=v;}";
const char* VS2 = R"(attribute vec2 p;attribute vec2 t;attribute float s;attribute vec4 c;uniform vec2 scale;
varying mediump vec3 u;varying lowp vec4 v;
void main(){gl_Position=vec4(p.x*scale.x-1.,1.-p.y*scale.y,0.,1.);u=vec3(t,s);v=c;})";
const char* FS2 = R"(precision mediump float;varying mediump vec3 u;varying lowp vec4 v;uniform sampler2D f;
void main(){float a=clamp((texture2D(f,u.xy).a-.5)*u.z+.5,0.,1.);gl_FragColor=vec4(v.rgb,v.a*a);})";

GLuint program(const char* vs, const char* fs, const char* const* attrs, int n) {
    GLuint p = glCreateProgram();
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        const char* src = i ? fs : vs;
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512]; glGetShaderInfoLog(s, sizeof log, nullptr, log); LOG("shader: %s", log); return 0; }
        glAttachShader(p, s);
        glDeleteShader(s);
    }
    for (int i = 0; i < n; i++) glBindAttribLocation(p, i, attrs[i]);
    glLinkProgram(p);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { LOG("program link failed"); return 0; }
    return p;
}

// ---- Items ----------------------------------------------------------------
void ngon(MeshBuilder& b, V3 c, V3 x, V3 y, float r0, float r1, int n, V3 out, uint32_t col) {
    for (int i = 0; i < n; i++) {
        const float a = 2 * float(M_PI) * i / n, e = 2 * float(M_PI) * (i + 1) / n;
        auto P = [&](float t, float r) { return c + x * (cosf(t) * r) + y * (sinf(t) * r); };
        if (r0 > 0) b.quad(P(a, r1), P(e, r1), P(e, r0), P(a, r0), out, col);
        else b.tri(c, P(a, r1), P(e, r1), out, col);
    }
}
void buildItems(MeshBuilder& b) {
    const uint32_t core = rgba(0x120f33), pink = rgba(0xff4fa8, GLOW), cyan = rgba(0x55e6ff, GLOW), white = rgba(0xf2fcff, GLOW), gold = rgba(0xffd21f, GLOW);
    {  // Mystery Box: a glowing cube in a frame of light, with a question on every side
        b.begin(1 / CAR_SCALE);
        const float R = 46, E = 6;
        const V3 X[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (int a = 0; a < 3; a++)
            for (float s : {-1.f, 1.f}) {
                const V3 n = X[a] * s, x = a == 2 ? X[0] : cross(n, X[2]), y = a == 2 ? X[1] : X[2];
                auto Q = [&](float px, float py, float l = 0) { return n * (R + l) + x * px + y * py; };
                b.quad(Q(-R, -R), Q(R, -R), Q(R, R), Q(-R, R), n, rgba(a == 2 ? 0x7a2a9a : 0x2a49c8, GLOW));
                for (int k = 0; k < 4; k++) {
                    const float c = k & 1 ? 1.f : -1.f, lo = R - E;
                    if (k < 2) b.quad(Q(-R, c * R, .5f), Q(R, c * R, .5f), Q(R, c * lo, .5f), Q(-R, c * lo, .5f), n, a == 2 ? pink : cyan);
                    else b.quad(Q(c * R, -R, .5f), Q(c * R, R, .5f), Q(c * lo, R, .5f), Q(c * lo, -R, .5f), n, a == 2 ? pink : cyan);
                }
                auto bar = [&](float x0, float x1, float y0, float y1) { b.quad(Q(x0, y0, 1), Q(x1, y0, 1), Q(x1, y1, 1), Q(x0, y1, 1), n, white); };
                bar(-14, 14, 20, 27); bar(-14, -7, 12, 20); bar(7, 14, 4, 20); bar(-3.5f, 14, -3, 4); bar(-3.5f, 3.5f, -11, -3); bar(-3.5f, 3.5f, -25, -18);
            }
        mCube = b.endOutlined();
    }
    const V3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    {  // Disc
        b.begin(1 / CAR_SCALE);
        for (float s : {-1.f, 1.f}) {
            ngon(b, Z * (5 * s), X, Y, 0, 26, 14, Z * s, core);
            ngon(b, Z * (5.4f * s), X, Y, 26, 40, 14, Z * s, cyan);
            ngon(b, Z * (5.8f * s), X, Y, 31, 35, 14, Z * s, white);
            ngon(b, Z * (5.8f * s), X, Y, 0, 9, 8, Z * s, white);
        }
        for (int i = 0; i < 14; i++) {
            const float a = 2 * float(M_PI) * i / 14, e = 2 * float(M_PI) * (i + 1) / 14;
            const V3 p = X * cosf(a) + Y * sinf(a), q = X * cosf(e) + Y * sinf(e);
            b.quad(p * 40 - Z * 5, q * 40 - Z * 5, q * 40 + Z * 5, p * 40 + Z * 5, p + q, white);
        }
        mDisc = b.end();
    }
    {  // Seeker: a dart with three fins
        b.begin(1 / CAR_SCALE);
        const uint32_t red = rgba(0xff4f5e, GLOW);
        const int N = 6;
        for (int i = 0; i < N; i++) {
            const float a = 2 * float(M_PI) * i / N, e = 2 * float(M_PI) * (i + 1) / N;
            auto P = [&](float t, float r, float x) { return V3(x, cosf(t) * r, sinf(t) * r); };
            const V3 o = P((a + e) / 2, 1, 0);
            b.tri(P(a, 17, 8), P(e, 17, 8), {62, 0, 0}, o + X * .3f, i & 1 ? red : white);
            b.quad(P(a, 17, 8), P(e, 17, 8), P(e, 11, -34), P(a, 11, -34), o, i & 1 ? core : rgba(0x2f2868));
            b.tri({-34, 0, 0}, P(a, 11, -34), P(e, 11, -34), -X, white);
        }
        for (int i = 0; i < 3; i++) {
            const float a = 2 * float(M_PI) * i / 3;
            const V3 d(0, cosf(a), sinf(a)), t = cross(X, d) * 2;
            for (float s : {-1.f, 1.f}) b.quad(V3(4, 0, 0) + d * 13 + t * s, V3(-30, 0, 0) + d * 10 + t * s, V3(-46, 0, 0) + d * 36 + t * s, V3(-26, 0, 0) + d * 36 + t * s, t * s, red);
        }
        mSeeker = b.endOutlined();
    }
    {  // Glitch: a heap of cubes that do not line up
        b.begin(1 / CAR_SCALE);
        static const float C[][4] = {{0, 0, 0, 24}, {20, 14, 12, 15}, {-22, 10, 6, 14}, {8, -24, 4, 16}, {-14, -16, 20, 12}, {14, 6, 32, 10}, {-6, 14, 34, 7}, {30, -10, -8, 10}, {-30, -10, -10, 11}};
        for (int i = 0; i < 9; i++) { const V3 c(C[i][0], C[i][1], C[i][2]), h(C[i][3], C[i][3], C[i][3]); b.box(c - h, c + h, i % 3 == 0 ? core : i % 3 == 1 ? pink : i == 5 ? white : rgba(0x5a1a6a)); }
        mGlitch = b.endOutlined();
    }
    {  // Purge: a spiked star inside a ring
        b.begin(1 / CAR_SCALE);
        const uint32_t blue = rgba(0x5aa8ff, GLOW);
        const V3 a[6] = {X * 62, Y * 62, X * -62, Y * -62, Z * 78, Z * -78};
        for (int i = 0; i < 4; i++)
            for (int k = 4; k < 6; k++) {
                const V3 m = (a[i] + a[(i + 1) & 3] + a[k]) * .16f;
                b.tri(a[i], a[(i + 1) & 3], m, m, i & 1 ? blue : white);
                b.tri(a[(i + 1) & 3], a[k], m, m, core);
                b.tri(a[k], a[i], m, m, blue);
            }
        for (float s : {-1.f, 1.f}) ngon(b, Z * (3 * s), X, Y, 80, 92, 18, Z * s, gold);
        for (int i = 0; i < 18; i++) {
            const float t = 2 * float(M_PI) * i / 18, e = 2 * float(M_PI) * (i + 1) / 18;
            const V3 p = X * cosf(t) + Y * sinf(t), q = X * cosf(e) + Y * sinf(e);
            b.quad(p * 92 - Z * 3, q * 92 - Z * 3, q * 92 + Z * 3, p * 92 + Z * 3, p + q, white);
        }
        mPurge = b.endOutlined();
    }
}

// ---- Drawing --------------------------------------------------------------
M4 viewProj;
int boundBase = -1;
GLuint boundTo = 0;

void bind(const Buffers& s) {
    glBindBuffer(GL_ARRAY_BUFFER, s.v);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.i);
    for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
    boundBase = -1;
    boundTo = s.v;
}
void from(int base) {
    if (base == boundBase) return;
    boundBase = base;
    const size_t o = size_t(base) * sizeof(SV);
    glVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, sizeof(SV), (void*)o);
    glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(SV), (void*)(o + 8));
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SV), (void*)(o + 12));
    glVertexAttribPointer(3, 3, GL_BYTE, GL_TRUE, sizeof(SV), (void*)(o + 16));
}
// Whether any of a ball round p can be in the picture
struct View { V3 pos, f, r, u; float tx, ty, ex, ey; } view;
void look(const Camera& cam) {
    view = {cam.pos, cam.rot.f, cam.rot.r, cam.rot.u, tanf(cam.fov * float(M_PI) / 360), 0, 0, 0};
    view.ty = view.tx / cam.aspect;
    view.ex = sqrtf(1 + view.tx * view.tx);
    view.ey = sqrtf(1 + view.ty * view.ty);
}
bool seen(V3 p, float radius) {
    const V3 d = p - view.pos;
    const float z = dot(d, view.f);
    return z > -radius && fabsf(dot(d, view.r)) < z * view.tx + radius * view.ex && fabsf(dot(d, view.u)) < z * view.ty + radius * view.ey;
}
void rgb3(GLint u, uint32_t c, float a) { glUniform4f(u, (c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, a); }
const V3 SUN = norm(V3(.35f, -.45f, .82f));

void draw(const Mesh& m, V3 pos, const Basis& r, float scale, uint32_t tint, float outline = 0, float ambient = .62f, float sun = .5f) {
    from(m.base);
    const M4 mvp = mul(viewProj, model(pos, r, scale));
    glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp.m);
    if (outline > 0) {
        glUniform4f(uK, 1, 0, outline / scale, 0);
        rgb3(uOver, C_INK, 1);
        glCullFace(GL_FRONT);
        glDrawElements(GL_TRIANGLES, m.ink, GL_UNSIGNED_SHORT, (void*)(size_t(m.first) * 2));
        glCullFace(GL_BACK);
        rgb3(uOver, 0, 0);
    }
    glUniform3f(uL, dot(SUN, r.f), dot(SUN, r.r), dot(SUN, r.u));
    glUniform4f(uK, ambient, sun, 0, 0);
    rgb3(uTint, tint, 1);
    glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_SHORT, (void*)(size_t(m.first) * 2));
}

uint32_t rainbow(float t) {
    auto w = [&](float o) { return uint32_t(clampf(.55f + .45f * sinf(t + o), 0, 1) * 255); };
    return w(0) << 16 | w(2.1f) << 8 | w(4.2f);
}

void drawKart(const Kart& k, const Sway& sway, int colour, float dist, float time) {
    if (!seen(k.pos, 190)) return;
    const bool far = dist > 1700, cycle = k.body >= FIRST_CYCLE;
    uint32_t tint = COLOURS[colour].paint;
    if (k.charge > 0) tint = rainbow(time * 14);
    else if (k.slow > 0) tint = int(time * 18) % 3 ? 0x4a3a78 : 0xb79bff;
    if (k.safe > 0 && k.spin <= 0 && k.charge <= 0 && int(time * 12) & 1) tint = mix(tint, 0xffffff, .6f);  // just hit: nothing can touch it yet
    // The whole car turns in a spin-out, a trick or a lean. Its physics keeps facing the way it did
    Basis car = k.rot;
    if (k.spun != 0) {
        if (k.tumble) { car.f = turn(car.f, k.rot.r, k.spun * .8f); car.u = cross(car.f, car.r); car.r = turn(car.r, k.rot.f, k.spun * .5f); car.u = turn(car.u, k.rot.f, k.spun * .5f); car = facing(car.f, car.u); }
        else { car.f = turn(k.rot.f, k.rot.u, k.spun); car.r = turn(k.rot.r, k.rot.u, k.spun); }
    }
    const float roll = sway.turn + (cycle ? sway.lean : sway.lean * .12f);
    if (roll != 0) { car.r = turn(car.r, car.f, roll); car.u = cross(car.f, car.r); }
    if (sway.flip != 0) { car.f = turn(car.f, car.r, sway.flip); car.u = cross(car.f, car.r); }
    Basis body = car;  // tilted by its springs, while the wheels stay on the ground
    body.f = norm(car.f + car.u * sway.pitch);
    body.r = norm(car.r + car.u * sway.roll);
    body.u = cross(body.f, body.r);
    // A cycle leans about the line where its wheels touch the road
    const V3 seat = k.pos + k.rot.u * (sway.lift + (cycle ? 17 * (cosf(sway.lean) - 1) : 0)) - (cycle ? k.rot.r * (17 * sinf(sway.lean)) : V3());
    draw(garage.body[k.body], seat, body, CAR_SCALE, tint, dist > 3200 ? 0 : clampf(dist * .0022f, .9f, 9), .74f, .44f);
    const float h = smooth(sway.hover);
    auto wheel = [&](V3 lp, float rad, float wide, bool hoop, bool front, float side) {
        Basis b = car;
        if (front) { b.f = car.f * cosf(k.steer) + car.r * sinf(k.steer); b.r = car.r * cosf(k.steer) - car.f * sinf(k.steer); }
        const float a = k.roll * 15 / rad, cs = cosf(a), sn = sinf(a);
        const V3 f = b.f * cs - b.u * sn, u = b.u * cs + b.f * sn;
        b.f = f; b.u = u;
        V3 at = seat - k.rot.u * sway.lift + car.f * lp.x + car.r * lp.y + car.u * lp.z;
        if (h > 0) {  // hovering: the wheels fold out flat and push light at the road
            const float q = h * float(M_PI) / 2 * side;
            b.r = turn(b.r, car.f, q); b.u = turn(b.u, car.f, q); b.f = turn(b.f, car.f, q);
            at += car.r * (side * 9 * h * (hoop || lp.y == 0 ? 0 : 1)) - car.u * (4 * h);
        }
        const float s = rad / 15;
        b.r = b.r * wide * (1 / s) * 1.f;
        draw(hoop ? far ? garage.hoopFar : garage.hoop : far ? garage.wheelFar : garage.wheel, at, b, CAR_SCALE * s, tint, 0, .74f, .44f);
    };
    if (cycle) {
        const CycleWheels& c = CYCLES[k.body - FIRST_CYCLE];
        wheel({c.frontX, 0, c.frontRad - 17 + (k.wheel[0] + k.wheel[1]) * .5f}, c.frontRad, c.frontWide, c.hoop, true, 1);
        wheel({c.backX, 0, c.backRad - 17 + (k.wheel[2] + k.wheel[3]) * .5f}, c.backRad, c.backWide, c.hoop && c.backWide < 2, false, -1);
    } else {
        const CarShape sh = physics::shape(k.body);
        for (int w = 0; w < 4; w++) {
            const bool front = w < 2;
            const float q = w & 1 ? 1.f : -1.f, rad = front ? sh.frontRad : sh.backRad;
            wheel({front ? sh.frontWheel.x : sh.backWheel.x, q * (sh.size.y / 2 - 5.5f), rad - 17 + k.wheel[w]}, rad, rad / 15, false, front, q);
        }
    }
    if (k.boosting) {
        const V3 n = NOZZLE[k.body];
        Basis b = body;
        const float big = k.free > 0 ? 1.45f : 1;  // free boost burns longer
        b.f = b.f * (big * (1 + .22f * sinf(time * 71) + .12f * sinf(time * 113)));  // flicker
        b.r = b.r * (k.free > 0 ? 1.15f : 1); b.u = b.u * (k.free > 0 ? 1.15f : 1);
        draw(garage.flame, seat + body.f * n.x + body.r * n.y + body.u * n.z, b, CAR_SCALE, tint, 0, 1, 0);
        if (k.body == 9 || k.body == 7)  // the exhausts beside it
            for (float s : {-1.f, 1.f}) draw(garage.flame, seat + body.f * (k.body == 9 ? -54.f : -50.f) + body.r * (s * (k.body == 9 ? 13.f : 22.5f)) + body.u * (k.body == 9 ? 31.f : -1.f), b, CAR_SCALE * .6f, tint, 0, 1, 0);
    }
}
M4 perspective(const Camera& cam) {
    const float N = 20, F = 62000, tx = 1 / tanf(cam.fov * float(M_PI) / 360), ty = tx * cam.aspect;
    const V3 r = cam.rot.r * tx, u = cam.rot.u * ty, f = cam.rot.f;
    const float a = (F + N) / (F - N), z = -2 * F * N / (F - N);
    return {{r.x, u.x, f.x * a, f.x, r.y, u.y, f.y * a, f.y, r.z, u.z, f.z * a, f.z,
             -dot(r, cam.pos), -dot(u, cam.pos), -dot(f, cam.pos) * a + z, -dot(f, cam.pos)}};
}

void dtri(V3 a, V3 b, V3 c, uint32_t col) {
    if (ndv + 3 > MAX_DV) return;
    for (V3 p : {a, b, c}) dv[ndv++] = {p.x, p.y, p.z, col};
}
// A pool of light that fades out to its edge
void glow(V3 c, V3 ax, V3 ay, int n, uint32_t col, int alpha) {
    if (ndv + 3 * n > MAX_DV) return;
    const uint32_t in = rgba(col, alpha), out = rgba(col, 0);
    V3 prev = c + ax;
    for (int i = 1; i <= n; i++) {
        const float t = 2 * float(M_PI) * i / n;
        const V3 p = c + ax * cosf(t) + ay * sinf(t);
        dv[ndv++] = {c.x, c.y, c.z, in};
        dv[ndv++] = {prev.x, prev.y, prev.z, out};
        dv[ndv++] = {p.x, p.y, p.z, out};
        prev = p;
    }
}
void disc(V3 c, V3 ax, V3 ay, int n, uint32_t col) {
    V3 prev = c + ax;
    for (int i = 1; i <= n; i++) {
        float t = 2 * float(M_PI) * i / n;
        V3 p = c + ax * cosf(t) + ay * sinf(t);
        dtri(c, prev, p, col);
        prev = p;
    }
}
// A strip of light through past positions. It turns to face the camera and fades towards its tail
void ribbon(const V3* p, const uint8_t* on, int n, uint8_t bit, const Camera& cam, float width, uint32_t rgb, int alpha) {
    V3 l0, r0;
    uint32_t c0 = 0;
    bool open = false;
    for (int i = 0; i < n; i++) {
        V3 along = p[i ? i - 1 : 0] - p[i ? i : 1], face = cam.pos - p[i];
        if (!(on[i] & bit) || len(along) > 400) { open = false; continue; }
        const float left = 1 - float(i) / (n - 1), w = fmaxf(width * (.35f + .65f * left), len(face) * .0016f);
        V3 side = norm(cross(along, face)) * w, l = p[i] + side, r = p[i] - side;
        uint32_t c = rgba(rgb, int(alpha * left));
        if (open && ndv + 6 <= MAX_DV) {
            const DV q[6] = {{l0.x, l0.y, l0.z, c0}, {r0.x, r0.y, r0.z, c0}, {r.x, r.y, r.z, c}, {l0.x, l0.y, l0.z, c0}, {r.x, r.y, r.z, c}, {l.x, l.y, l.z, c}};
            memcpy(dv + ndv, q, sizeof q);
            ndv += 6;
        }
        l0 = l; r0 = r; c0 = c; open = true;
    }
}
// One stretch of a wall of light between two posts
void lightPane(V3 a, V3 ua, V3 b, V3 ub, float low, float high, uint32_t rgb, float ka, float kb, int bottom, int top) {
    if (ndv + 6 > MAX_DV) return;
    const V3 p[4] = {a + ua * low, b + ub * low, b + ub * high, a + ua * high};
    const uint32_t c[4] = {rgba(rgb, int(bottom * ka)), rgba(rgb, int(bottom * kb)), rgba(rgb, int(top * kb)), rgba(rgb, int(top * ka))};
    for (int i : {0, 1, 2, 0, 2, 3}) dv[ndv++] = {p[i].x, p[i].y, p[i].z, c[i]};
}
// A flat ring between two fractions of an ellipse
void band(V3 o, V3 ax, V3 ay, float in, float out, int n, uint32_t c) {
    V3 p = ax;
    for (int i = 1; i <= n; i++) {
        const float t = 2 * float(M_PI) * i / n;
        const V3 q = ax * cosf(t) + ay * sinf(t);
        dtri(o + p * in, o + p * out, o + q * out, c);
        dtri(o + p * in, o + q * out, o + q * in, c);
        p = q;
    }
}
constexpr float WALL_LOW = -4, WALL_HIGH = 92;
// What a supersonic car leaves behind it, and a Light Wall for longer. Cars do run into it. It fades just before it goes.
void lightWall(const LightWall& w, const Kart& c, const Camera& cam, uint32_t rgb, float clock, bool own, bool laying) {
    constexpr int N = LightWall::N;
    V3 a = c.pos - c.rot.f * 66 - c.rot.u * 17, ua = c.rot.u;
    float ka = laying ? 1 : 0;
    for (int k = 1; k < N; k++) {
        const LightWall::Post& q = w.post[(w.head - k + N) % N];
        const float kb = q.kind ? clampf((q.until - clock) / .45f, 0, 1) : 0;
        const float gap = len(q.p - a);
        if (ka > 0 && kb > 0 && gap < 700) {
            const V3 mid = (a + q.p) * .5f;
            if (seen(mid, gap)) {
                const int dim = own ? 105 : 160;
                lightPane(a, ua, q.p, q.up, WALL_LOW, WALL_HIGH, q.kind == 2 ? mix(rgb, 0xffa83d, .3f) : rgb, ka, kb, dim / 2, dim + 50);
                // A bright edge that faces the camera, white near by
                const V3 ra = a + ua * WALL_HIGH, rb = q.p + q.up * WALL_HIGH, eye = cam.pos - rb;
                const float far = len(eye);
                const V3 e = norm(cross(rb - ra, eye)) * fmaxf(2.6f, far * .0017f);
                const uint32_t ca = rgba(far < 3000 ? 0xe9fbff : rgb, int(255 * ka));
                if (ndv + 6 <= MAX_DV) { dtri(ra - e, ra + e, rb + e, ca); dtri(ra - e, rb + e, rb - e, ca); }
            }
        }
        a = q.p; ua = q.up; ka = kb;
    }
}
void trail(const Trail& t, const Kart& c, const Camera& cam, uint32_t neon) {
    constexpr int N = Trail::N + 1;
    V3 p[N];
    uint8_t on[N];
    const V3 now = c.pos - c.rot.f * 34 - c.rot.u * 12, side = c.rot.r * (c.body >= FIRST_CYCLE ? 9 : 33);
    on[0] = uint8_t((c.supersonic ? 1 : 0) | (c.boosting ? 2 : 0) | (c.drift && c.onGround ? 4 : 0));
    uint8_t any = on[0];
    for (int i = 1; i < N; i++) any |= on[i] = t.on[(t.head - i + Trail::N) % Trail::N];
    if (!any) return;
    const bool near = len(c.pos - cam.pos) < 3500;
    for (float s : {-1.f, 1.f}) {
        p[0] = now + side * s;
        for (int i = 1; i < N; i++) { const int k = (t.head - i + Trail::N) % Trail::N; p[i] = t.p[k] + t.side[k] * s; }
        if (any & 4) ribbon(p, on, N, 4, cam, 11, TIER[c.drift ? c.tier : t.tier[(t.head - 1 + Trail::N) % Trail::N]], 170);
        if (any & 2) ribbon(p, on, N, 2, cam, 8, neon, 130);
        if (any & 1) {
            ribbon(p, on, N, 1, cam, 12, neon, 150);
            if (near) ribbon(p, on, N, 1, cam, 3.4f, C_WHITE, 230);
        }
    }
}

void drawDynamic(int first, int count) {
    if (count <= 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    boundTo = vbDyn; boundBase = -1;
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(3);
    glVertexAttrib4f(1, 0, 0, 0, 0);
    glVertexAttrib4f(3, 0, 0, 0, 0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(DV), (void*)0);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(DV), (void*)12);
    glUniformMatrix4fv(uMvp, 1, GL_FALSE, viewProj.m);
    glUniform4f(uK, 1, 0, 0, 1);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glDrawArrays(GL_TRIANGLES, first, count);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

// Everything that glows on or round one car
void aura(const Kart& k, const Sway& sway, const Racer& r, const Track& t, const Camera& cam, uint32_t neon, float time) {
    const float dist = len(k.pos - cam.pos);
    if (dist > 7000 || !seen(k.pos, 500)) return;
    const int n = dist < 2500 ? 14 : 8;
    // Light from under it, on the road
    const Sample road = t.at(k.at.s);
    const float near = 1 - k.at.up / 420;
    if (near > 0 && k.at.up > -40 && !(road.flags & TF_GAP) && fabsf(k.at.lat) < road.half + 200 && k.ride <= 0) {
        const V3 u = t.normal(road, k.at.lat), at = t.surface(road, k.at.lat) + u * 5;
        const V3 f = norm(k.rot.f - u * dot(k.rot.f, u)), s = cross(u, f);
        const uint32_t c = k.drift ? TIER[k.tier] : k.charge > 0 ? rainbow(time * 14) : neon;
        glow(at, f * 140, s * 118, n, c, int((k.drift ? 255 : 215) * near));
        disc(at + u, f * 72, s * (k.body >= FIRST_CYCLE ? 30 : 50), n, rgba(C_INK, int(130 * near)));
    }
    const float h = sway.hover;
    if (h > .02f) {  // hovering: rings run down from the car, inside a curtain of light, with a star under each wheel
        const V3 low = k.pos - k.rot.u * 24;
        for (int i = 0; i < 3; i++) {
            const float q = fmodf(time * 1.9f + i / 3.f, 1), wide = 1 + .55f * q;
            const uint32_t c = rgba(i & 1 ? C_WHITE : neon, int(230 * h * (1 - q)));
            band(low - k.rot.u * (95 * q), k.rot.f * (78 * wide), k.rot.r * (54 * wide), .86f, 1, n + 4, c);
        }
        const int N = 12;
        for (int i = 0; i < N; i++) {
            const float a0 = 2 * float(M_PI) * i / N, a1 = 2 * float(M_PI) * (i + 1) / N;
            const V3 p = low + k.rot.f * (cosf(a0) * 76) + k.rot.r * (sinf(a0) * 52), q = low + k.rot.f * (cosf(a1) * 76) + k.rot.r * (sinf(a1) * 52);
            lightPane(p, k.rot.u, q, k.rot.u, 0, -95 - 14 * sinf(time * 17 + i * 2), neon, h, h, 170, 0);
        }
        for (float x : {50.f, -36.f}) for (float s : {-1.f, 1.f}) {
            const V3 at = k.pos + k.rot.f * x + k.rot.r * (s * (k.body >= FIRST_CYCLE ? 0 : 46)) - k.rot.u * 16;
            glow(at, cam.rot.r * (46 * h), cam.rot.u * (46 * h), 8, neon, int(230 * h));
            glow(at, cam.rot.r * (16 * h), cam.rot.u * (16 * h), 6, C_WHITE, int(255 * h));
        }
    }
    if (r.shield > 0) {
        const float k0 = r.shield < 2 && int(time * 10) & 1 ? .35f : 1, R = 105;
        glow(k.pos, cam.rot.r * (R * 1.25f), cam.rot.u * (R * 1.25f), 16, 0x7dffb2, int(90 * k0));
        for (int i = 0; i < 3; i++) {
            const V3 a = turn(k.rot.f, k.rot.u, time * 2 + i * 1.05f), b = turn(k.rot.u, a, time * 1.4f + i * 1.05f);
            band(k.pos, a * R, b * R, .95f, 1, 20, rgba(i ? 0x7dffb2 : C_WHITE, int(210 * k0)));
        }
    }
    if (k.charge > 0) {
        const uint32_t c = rainbow(time * 14);
        glow(k.pos, cam.rot.r * 210, cam.rot.u * 210, 16, c, 140);
        for (int i = 0; i < 10; i++) {
            const float a = time * 5 + i * 1.9f, z = 7 + 5 * sinf(time * 13 + i);
            const V3 at = k.pos + k.rot.f * (cosf(a) * 96) + k.rot.r * (sinf(a) * 74) + k.rot.u * (22 * sinf(a * 1.7f)), x = cam.rot.r * z, y = cam.rot.u * z;
            dtri(at + x, at + y, at - x, rgba(C_WHITE, 240));
            dtri(at + x, at - x, at - y, rgba(c, 240));
        }
    }
    if (k.slow > 0)  // sparks crawl over a car hit by an EMP
        for (int i = 0; i < 5; i++) {
            uint32_t q = uint32_t(int(time * 16) * 7919 + i * 104729);
            auto rnd = [&] { q ^= q << 13; q ^= q >> 17; q ^= q << 5; return float(q & 0xffff) / 32768.f - 1; };
            V3 p = k.pos + k.rot.f * (rnd() * 70) + k.rot.r * (rnd() * 44) + k.rot.u * (15 + rnd() * 24);
            for (int j = 0; j < 3; j++) {
                const V3 e = p + V3(rnd(), rnd(), rnd()) * 34, w = norm(cross(e - p, cam.pos - p)) * 3;
                dtri(p - w, p + w, e, rgba(j & 1 ? C_WHITE : 0xb79bff, 235));
                p = e;
            }
        }
    if (k.ride > 0) {  // an uplink: a tube of light that runs along with it
        for (int i = 0; i < 6; i++) {
            const float q = fmodf(time * 3 + i / 6.f, 1);
            band(k.pos + k.rot.f * (460 - 1100 * q), k.rot.r * 135, k.rot.u * 115, .9f, 1, 18, rgba(i & 1 ? C_WHITE : 0x4fd0e0, int(220 * sinf(q * float(M_PI)))));
        }
        glow(k.pos, cam.rot.r * 260, cam.rot.u * 260, 16, 0x4fd0e0, 150);
    }
}

// The backdrop fills only what is still empty. All of it has the same depth, just short of the greatest, and is
// drawn front to back: the first triangle to reach a pixel keeps it, so no pixel is painted twice.
void backdrop(const Camera& cam) {
    glDepthFunc(GL_LESS);
    glDepthRangef(.99999f, .99999f);
    draw(world.sky, cam.pos, {}, .25f * 1.f, 0, 0, 1, 0);
    glDepthRangef(0, 1);
}
void upload(const Pack& p, Buffers& to) {
    if (!to.v) { GLuint b[2]; glGenBuffers(2, b); to = {b[0], b[1]}; }
    glBindBuffer(GL_ARRAY_BUFFER, to.v);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(p.points.size() * sizeof(SV)), p.points.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, to.i);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(p.index.size() * 2), p.index.data(), GL_STATIC_DRAW);
    boundTo = 0; boundBase = -1;
}
void state() {
    glUseProgram(p3);
    rgb3(uOver, 0, 0);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
}  // namespace

void gfx::prepare() {
    if (builder.joinable()) return;
    builder = std::thread([] {
        MeshBuilder b;
        b.out.reserve(40000);
        buildItems(b);
        buildGarage(b, garage);
        modelPack = Pack();
        for (Mesh* m : {&mCube, &mDisc, &mSeeker, &mGlitch, &mPurge, &garage.wheel, &garage.wheelFar, &garage.hoop, &garage.hoopFar, &garage.flame}) *m = modelPack.add(b, *m);
        for (Mesh& m : garage.body) m = modelPack.add(b, m);
    });
}

bool gfx::init() {
    prepare();  // already running, unless the screen was lost and everything is needed again
    const char* a3[] = {"p", "n", "c", "o"};
    const char* a2[] = {"p", "t", "s", "c"};
    p3 = program(VS3, FS3, a3, 4);
    p2 = program(VS2, FS2, a2, 4);
    if (!p3 || !p2) return false;
    uMvp = glGetUniformLocation(p3, "mvp");
    uL = glGetUniformLocation(p3, "L");
    uK = glGetUniformLocation(p3, "k");
    uTint = glGetUniformLocation(p3, "tint");
    uOver = glGetUniformLocation(p3, "over");
    uScale = glGetUniformLocation(p2, "scale");
    models = place = Buffers();
    ready = false;
    GLuint b[3];
    glGenBuffers(3, b);
    vbDyn = b[0]; vbUi = b[1]; ibQuad = b[2];
    builder.join();
    upload(modelPack, models);
    modelPack = Pack();  // frees the CPU copy
    std::vector<uint16_t> idx(MAX_UQ * 6);
    for (int i = 0; i < MAX_UQ; i++) {
        const uint16_t q[6] = {0, 1, 2, 2, 1, 3};
        for (int k = 0; k < 6; k++) idx[i * 6 + k] = uint16_t(i * 4 + q[k]);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibQuad);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * 2), idx.data(), GL_STATIC_DRAW);
    glGenTextures(1, &font);
    glBindTexture(GL_TEXTURE_2D, font);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, FONT_W, FONT_H, 0, GL_ALPHA, GL_UNSIGNED_BYTE, FONT_ATLAS);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFrontFace(GL_CW);  // the world is left-handed
    glDisable(GL_DITHER);
    return glGetError() == GL_NO_ERROR;
}

void gfx::buildTrack(const Track& t) { buildWorld(t, made); }
void gfx::useTrack() {
    if (made.pack.index.empty()) return;
    upload(made.pack, place);
#ifndef __ANDROID__
    LOG("track model: %zu points, %zu triangles, %zu KB\n", made.pack.points.size(), made.pack.index.size() / 3, (made.pack.points.size() * sizeof(SV) + made.pack.index.size() * 2) / 1024);
#endif
    made.pack = Pack();
    world = std::move(made);
    made = World();
    ready = true;
}
bool gfx::hasTrack() { return ready; }

void gfx::begin(int w, int h, uint32_t background) {
    viewW = w;
    viewH = h;
    glViewport(0, 0, w, h);
    nuv = ndv = 0;
    sx = 2.f / (uiW = 1280);
    sy = 2.f / (uiH = 720);
    glDepthMask(GL_TRUE);
    glClearColor((background >> 16) / 255.f, (background >> 8 & 255) / 255.f, (background & 255) / 255.f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
void gfx::area(float x, float y, float w, float h, float W, float H) {
    end();
    const int x0 = int(x / 1280 * viewW + .5f), x1 = int((x + w) / 1280 * viewW + .5f), y0 = int(y / 720 * viewH + .5f), y1 = int((y + h) / 720 * viewH + .5f);
    glViewport(x0, viewH - y1, x1 - x0, y1 - y0);
    sx = 2.f / (uiW = W);
    sy = 2.f / (uiH = H);
}

void gfx::sky(const Camera& cam) {
    if (!ready) return;
    viewProj = perspective(cam);
    state();
    bind(place);
    backdrop(cam);
    glDisable(GL_DEPTH_TEST);
}

bool gfx::project(const Camera& cam, V3 p, float& x, float& y) {
    const V3 d = p - cam.pos;
    const float z = dot(d, cam.rot.f), k = 1 / tanf(cam.fov * float(M_PI) / 360);
    if (z < 30) return false;
    x = uiW * (.5f + .5f * k * dot(d, cam.rot.r) / z);
    y = uiH * (.5f - .5f * k * cam.aspect * dot(d, cam.rot.u) / z);
    return true;
}

void gfx::scene(const Scene& sc) {
    const Camera& cam = sc.cam;
    const Snapshot& s = sc.s;
    const Race& race = *sc.race;
    const Track& t = race.track;
    viewProj = perspective(cam);
    look(cam);
    state();
    const Basis I;
    const float reach = sc.views == 1 ? 60000 : sc.views == 2 ? 26000 : 18000;

    // Solid things from near to far, so that most of what is hidden is never painted
    bind(models);
    if (sc.showCars)
        for (int i = 0; i < race.cars; i++)
            if (s.kart[i].gone <= 0) drawKart(s.kart[i], sc.sway[i], sc.colour[i], len(s.kart[i].pos - cam.pos), sc.time);
    const float spinA = sc.time * 1.6f;
    if (!race.trial)
        for (size_t c = 0; c < t.cubes.size() && c < 160; c++) {
            const Cube& q = t.cubes[c];
            const float back = 1 - clampf(race.cubeWait[c] / .35f, 0, 1), far = len(q.pos - cam.pos);
            if (back <= 0 || far > (sc.views > 1 ? 5500 : 9000) || !seen(q.pos, 90)) continue;
            const float a = spinA + c * .7f;
            const V3 f = norm(cross(q.up, fabsf(q.up.x) < .9f ? V3(1, 0, 0) : V3(0, 1, 0)));
            Basis b = facing(turn(f, q.up, a), q.up);
            b.u = norm(b.u + b.f * .25f); b.f = cross(b.r, b.u);
            draw(mCube, q.pos + q.up * (9 * sinf(sc.time * 2.6f + c)), b, CAR_SCALE * back, 0, far < 3500 ? 3 : 0, 1, 0);
        }
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot& q = race.shots[i];
        if (!q.kind || !seen(s.shot[i], 130)) continue;
        const Sample k = t.at(q.s);
        const float far = len(s.shot[i] - cam.pos), line = far < 4000 ? 2.5f : 0;
        V3 way = norm(k.f * (q.vs < 0 ? -1.f : 1.f) + k.r * (q.kind == IT_DISC && q.vs != 0 ? q.vlat / fabsf(q.vs) : 0));
        Basis b = facing(way, q.n);
        if (q.kind == IT_DISC) { b.f = turn(b.f, q.n, sc.time * 26); b.r = cross(q.n, b.f); draw(mDisc, s.shot[i], b, CAR_SCALE, 0, 0, 1, 0); }
        else if (q.kind == IT_SEEKER) { b.r = turn(b.r, b.f, sc.time * 9); b.u = cross(b.f, b.r); draw(mSeeker, s.shot[i], b, CAR_SCALE * 1.15f, 0, line, 1, 0); }
        else if (q.kind == IT_GLITCH) {
            const int j = int(sc.time * 11) + i;
            b.f = turn(b.f, q.n, (j % 7) * .9f); b.r = cross(q.n, b.f);
            draw(mGlitch, s.shot[i] + b.r * (float(j % 3 - 1) * 4), b, CAR_SCALE * (1.05f + .1f * (j % 2)), 0, line, 1, 0);
        } else { b.f = turn(b.f, q.n, sc.time * 7); b.r = cross(q.n, b.f); draw(mPurge, s.shot[i], b, CAR_SCALE * 1.2f, 0, line, 1, 0); }
    }

    bind(place);
    for (size_t i = 0; i < world.hazards.size() && i < t.hazards.size(); i++) {
        const Hazard& z = t.hazards[i];
        const Race::Danger d = race.danger(z, s.clock);
        if (!seen(d.pos + d.rot.u * 300, 900) || len(d.pos - cam.pos) > reach) continue;
        Basis b = d.rot;
        if (z.kind == HZ_SWEEPER) { b.f = turn(b.f, b.u, s.clock * 5); b.r = cross(b.u, b.f); }
        draw(world.hazards[i], d.pos + d.rot.u * (z.kind == HZ_PRESS ? d.h * 420 : 0), b, 1, 0, 0, .8f, .3f);
    }
    struct Order { float d; const Mesh* m; } list[160];
    int count = 0;
    for (const Chunk& c : world.road) if (count < 160 && seen(c.centre, c.radius)) { const float d = len(c.centre - cam.pos) - c.radius; if (d < reach) list[count++] = {d, &c.mesh}; }
    std::sort(list, list + count, [](const Order& a, const Order& b) { return a.d < b.d; });
    for (int i = 0; i < count; i++) draw(*list[i].m, world.origin, I, 1, 0, 0, .82f, .26f);
    count = 0;
    for (const Chunk& c : world.city) if (count < 160 && seen(c.centre, c.radius)) { const float d = len(c.centre - cam.pos) - c.radius; if (d < reach * (sc.views > 1 ? .8f : 1)) list[count++] = {d, &c.mesh}; }
    std::sort(list, list + count, [](const Order& a, const Order& b) { return a.d < b.d; });
    for (int i = 0; i < count; i++) draw(*list[i].m, world.origin, I, 1, 0, 0, .8f, .3f);
    draw(world.ground, world.origin, I, 1, 0, 0, 1, 0);
    backdrop(cam);

    // Then everything made of light, over it
    ndv = 0;
    for (const Feature& f : t.features) {  // dash panels run towards where they send you
        if (f.kind != FT_DASH) continue;
        const Sample k = t.at(f.s + f.len / 2);
        if (len(k.pos - cam.pos) > 6000 || !seen(k.pos, f.w + f.len)) continue;
        const float q = fmodf(sc.time * 2.6f, 1);
        for (int j = 0; j < 2; j++) {
            const float at = fmodf(q + j * .5f, 1), x = f.s + f.len * at;
            const Sample a = t.at(x), c = t.at(x + 60);
            const uint32_t col = rgba(C_WHITE, int(220 * sinf(at * float(M_PI))));
            for (float e : {-1.f, 1.f}) {
                const V3 p = t.surface(a, f.lat + e * f.w * .85f) + a.u * 11, m = t.surface(c, f.lat) + c.u * 11, b = c.f * 26;
                dtri(p, m, m + b, col); dtri(p, m + b, p + b, col);
            }
        }
    }
    for (const Hazard& z : t.hazards) {
        if (z.kind == HZ_TANKER) continue;
        const Race::Danger d = race.danger(z, s.clock);
        if (len(d.pos - cam.pos) > 7000 || !seen(d.pos, 500)) continue;
        if (z.kind == HZ_PRESS) glow(d.pos + d.rot.u * 6, d.rot.f * (z.len * 1.1f), d.rot.r * (z.w * 1.5f), 12, 0xff6a2a, int(200 * (1 - d.h * .8f)));
        else { glow(d.pos + d.rot.u * 6, d.rot.f * 330, d.rot.r * 330, 14, 0xff4fa8, 190); glow(d.pos + d.rot.u * 125, cam.rot.r * 250, cam.rot.u * 250, 14, 0xff4fa8, 120); }
    }
    if (!race.trial)
        for (size_t c = 0; c < t.cubes.size() && c < 160; c++) {
            const Cube& q = t.cubes[c];
            const float far = len(q.pos - cam.pos), k = 1 - clampf(race.cubeWait[c] / .35f, 0, 1);
            if (k > 0 && far < 4500 && seen(q.pos, 120)) glow(q.pos - q.up * 78, cross(q.up, V3(.3f, .9f, .1f)) * (95 * k), cross(q.up, cross(q.up, V3(.3f, .9f, .1f))) * (95 * k), 8, c % 2 ? 0xff4fa8 : 0x55e6ff, 150);
        }
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot& q = race.shots[i];
        if (!q.kind || !seen(s.shot[i], 400)) continue;
        const uint32_t c = ITEMS[q.kind].color;
        const float size = q.kind == IT_PURGE ? 210 : q.kind == IT_GLITCH ? 95 : 110;
        glow(s.shot[i], cam.rot.r * size, cam.rot.u * size, 12, c, 130);
        if (q.kind == IT_GLITCH) continue;
        const Sample k = t.at(q.s);
        const V3 back = (k.f * -q.vs - k.r * q.vlat) * (q.kind == IT_PURGE ? .16f : .1f), w = norm(cross(back, cam.pos - s.shot[i])) * (size * .2f);
        if (ndv + 6 <= MAX_DV) {
            const V3 p = s.shot[i];
            const DV e[6] = {{p.x + w.x, p.y + w.y, p.z + w.z, rgba(c, 210)}, {p.x - w.x, p.y - w.y, p.z - w.z, rgba(c, 210)}, {p.x + back.x, p.y + back.y, p.z + back.z, rgba(c, 0)},
                             {p.x + w.x * .4f, p.y + w.y * .4f, p.z + w.z * .4f, rgba(C_WHITE, 240)}, {p.x - w.x * .4f, p.y - w.y * .4f, p.z - w.z * .4f, rgba(C_WHITE, 240)}, {p.x + back.x * .7f, p.y + back.y * .7f, p.z + back.z * .7f, rgba(C_WHITE, 0)}};
            memcpy(dv + ndv, e, sizeof e);
            ndv += 6;
        }
    }
    if (sc.showCars)
        for (int i = 0; i < race.cars; i++) {
            const Kart& k = s.kart[i];
            const uint32_t neon = COLOURS[sc.colour[i]].neon;
            const bool laying = k.gone <= 0 && k.spin <= 0 && (k.supersonic || k.charge > 0 || race.racer[i].walling > 0);
            lightWall(race.walls[i], k, cam, neon, s.clock, i == sc.car, laying);
            if (k.gone > 0) continue;
            aura(k, sc.sway[i], race.racer[i], t, cam, neon, sc.time);
            trail(sc.trails[i], k, cam, neon);
        }
    for (int i = 0; i < MAX_SHOCKS; i++) {
        const Shock& q = sc.shocks[i];
        if (q.t >= Shock::LIFE) continue;
        const float k = q.t / Shock::LIFE, go = 1 - (1 - k) * (1 - k), r = q.size * go + 30, a = 1 - k;
        const V3 x = norm(cross(q.n, fabsf(q.n.x) < .8f ? V3(1, 0, 0) : V3(0, 1, 0))), y = cross(q.n, x);
        glow(q.at, cam.rot.r * (r * .9f), cam.rot.u * (r * .9f), 16, q.color, int(150 * a));
        band(q.at, x * r, y * r, 1 - .22f * a, 1, 26, rgba(q.color, int(240 * a)));
        band(q.at, x * (r * .7f), y * (r * .7f), 1 - .14f * a, 1, 22, rgba(C_WHITE, int(220 * a)));
        band(q.at, cam.rot.r * (r * .8f), cam.rot.u * (r * .8f), 1 - .1f * a, 1, 22, rgba(q.color, int(200 * a)));
    }
    for (int i = 0; i < sc.numParts; i++) {
        const Particle& p = sc.parts[i];
        if (p.life <= 0) continue;
        const float z = fminf(p.size * clampf(p.life / p.span, 0, 1), len(p.p - cam.pos) * .035f);
        const V3 a = (cam.rot.r + cam.rot.u) * z, b = (cam.rot.u - cam.rot.r) * z;
        dtri(p.p + a, p.p + b, p.p - a, p.color);
        dtri(p.p + a, p.p - a, p.p - b, p.color);
    }
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(ndv * sizeof(DV)), dv, GL_STREAM_DRAW);
    drawDynamic(0, ndv);
    glDepthMask(GL_TRUE);
}

// ---- Interface ------------------------------------------------------------
static void uiQuad(const V3* p, const float* t, float s, uint32_t c) {
    if (nuv + 4 > MAX_UQ * 4) return;
    for (int i = 0; i < 4; i++)
        uv[nuv++] = {p[i].x, p[i].y, uint16_t(t[i & 1 ? 2 : 0] * 65535 / FONT_W), uint16_t(t[i & 2 ? 3 : 1] * 65535 / FONT_H), s, c};
}
static const float SOLID[4] = {1, 1, 2, 2};
void gfx::quad(const V3* p, uint32_t c) { uiQuad(p, SOLID, 8, c); }

void gfx::vignette(uint32_t rgb, int alpha) {
    const float X[2] = {0, uiW}, Y[2] = {0, uiH}, in = uiH * .35f;
    const V3 o[4] = {{X[0], Y[0], 0}, {X[1], Y[0], 0}, {X[1], Y[1], 0}, {X[0], Y[1], 0}}, i[4] = {{in * 1.3f, in, 0}, {uiW - in * 1.3f, in, 0}, {uiW - in * 1.3f, uiH - in, 0}, {in * 1.3f, uiH - in, 0}};
    for (int k = 0; k < 4; k++) {
        const V3 p[4] = {o[k], o[(k + 1) & 3], i[k], i[(k + 1) & 3]};
        const int at = nuv;
        uiQuad(p, SOLID, 8, rgba(rgb, alpha));
        if (nuv == at + 4) uv[at + 2].c = uv[at + 3].c = rgba(rgb, 0);
    }
}
void gfx::rect(float x, float y, float w, float h, uint32_t c, float skew) {
    const V3 p[4] = {{x + skew, y, 0}, {x + w + skew, y, 0}, {x, y + h, 0}, {x + w, y + h, 0}};
    uiQuad(p, SOLID, 8, c);
}
float gfx::textWidth(float size, const char* s) {
    float w = 0;
    for (; *s; s++) if (*s >= 32 && *s < 127) w += FONT_GLYPHS[*s - 32].adv;
    return w * size / FONT_SIZE;
}
float gfx::text(float x, float y, float size, uint32_t c, const char* str, int align) {
    const float k = size / FONT_SIZE, w = textWidth(size, str);
    x -= align == 1 ? w / 2 : align == 2 ? w : 0;
    for (; *str; str++) {
        if (*str < 32 || *str >= 127) continue;
        const Glyph& g = FONT_GLYPHS[*str - 32];
        if (g.w) {
            float a = x + g.ox * k, b = y + size * .82f + g.oy * k, e = a + g.w * k, f = b + g.h * k;
            const V3 p[4] = {{a, b, 0}, {e, b, 0}, {a, f, 0}, {e, f, 0}};
            const float t[4] = {float(g.x), float(g.y), float(g.x + g.w), float(g.y + g.h)};
            uiQuad(p, t, fmaxf(2 * FONT_SPREAD * k, 1.5f), c);
        }
        x += g.adv * k;
    }
    return w;
}
void gfx::arc(float cx, float cy, float r0, float r1, float from, float to, uint32_t c) {
    int n = int(ceilf(fabsf(to - from) / .12f));
    for (int i = 0; i < n; i++) {
        float a = lerpf(from, to, float(i) / n), b = lerpf(from, to, float(i + 1) / n);
        const V3 p[4] = {{cx + cosf(a) * r0, cy + sinf(a) * r0, 0}, {cx + cosf(b) * r0, cy + sinf(b) * r0, 0},
                         {cx + cosf(a) * r1, cy + sinf(a) * r1, 0}, {cx + cosf(b) * r1, cy + sinf(b) * r1, 0}};
        uiQuad(p, SOLID, 8, c);
    }
}
void gfx::end() {
    if (!nuv) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(p2);
    glUniform2f(uScale, sx, sy);
    glBindTexture(GL_TEXTURE_2D, font);
    glBindBuffer(GL_ARRAY_BUFFER, vbUi);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(nuv * sizeof(UV)), uv, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibQuad);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UV), (void*)0);
    glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, GL_TRUE, sizeof(UV), (void*)8);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(UV), (void*)12);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(UV), (void*)16);
    glDrawElements(GL_TRIANGLES, nuv / 4 * 6, GL_UNSIGNED_SHORT, 0);
    glDisableVertexAttribArray(3);
    glDisable(GL_BLEND);
    nuv = 0;
}

void gfx::line(float x0, float y0, float x1, float y1, float w, uint32_t c) {
    const float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < .01f) return;
    const float nx = -dy / l * w / 2, ny = dx / l * w / 2;
    const V3 p[4] = {{x0 + nx, y0 + ny, 0}, {x1 + nx, y1 + ny, 0}, {x0 - nx, y0 - ny, 0}, {x1 - nx, y1 - ny, 0}};
    uiQuad(p, SOLID, 8, c);
}

void gfx::preview(int body, int colour, float angle, float x, float y, float w, float h, bool boosting, float hover) {
    const int px = int(x / 1280 * viewW), pw = int(w / 1280 * viewW), ph = int(h / 720 * viewH), py = viewH - int(y / 720 * viewH) - ph;
    glViewport(px, py, pw, ph);
    glScissor(px, py, pw, ph);
    glEnable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    Camera cam;
    cam.pos = {-330, 0, 92};
    cam.rot.f = norm(V3(5, 0, 8) - cam.pos);
    cam.rot.r = norm(cross(V3(0, 0, 1), cam.rot.f));
    cam.rot.u = cross(cam.rot.f, cam.rot.r);
    cam.aspect = w / h;
    cam.fov = 2 * atanf(.185f * cam.aspect) * 180 / float(M_PI);
    viewProj = perspective(cam);
    look(cam);
    state();
    bind(models);
    Kart k;
    k.body = uint8_t(body);
    k.boosting = boosting;
    k.steer = -.35f;
    k.rot.f = {cosf(angle), sinf(angle), 0};
    k.rot.r = {-sinf(angle), cosf(angle), 0};
    k.pos = k.rot.f * -9 + V3(0, 0, 14 * hover);
    Sway sway;
    sway.hover = hover;
    drawKart(k, sway, colour, 330, angle);
    glViewport(0, 0, viewW, viewH);
}
