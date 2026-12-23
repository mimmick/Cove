#include "render.h"
#include "arena_mesh.h"
#include "font_data.h"
#include <GLES2/gl2.h>
#include <cstdio>
#include <array>
#include <map>
#include <vector>
#ifdef __ANDROID__
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_WARN, "Boostline", __VA_ARGS__)
#else
#define LOG(...) fprintf(stderr, __VA_ARGS__)
#endif

namespace {
struct SV { int16_t x, y, z, w; int8_t nx, ny, nz, nw; uint32_t c; int8_t ox, oy, oz, ow; };  // static models, 20 bytes
struct DV { float x, y, z; uint32_t c; };                              // per-frame world geometry, 16 bytes
struct UV { float x, y; uint16_t u, v; float s; uint32_t c; };         // interface, 20 bytes
constexpr int MAX_DV = 7200, MAX_UQ = 1400;
DV dv[MAX_DV];
UV uv[MAX_UQ * 4];
int ndv = 0, nuv = 0;

GLuint p3, p2, vbStatic, vbDyn, vbUi, ibQuad, font;
GLint uMvp, uL, uK, uTint, uOver, uScale;
struct Mesh { int first, count; };
Mesh mGoals[2], mGround, mShell, mDecals, mBall, mOrb, mWheel, mFlame, mBody[3];
float sx = 1, sy = 1;
int viewW = 1, viewH = 1;

constexpr float CAR_SCALE = 1 / 64.f, BALL_SCALE = 1 / 128.f;
const uint32_t TEAM[2] = {C_BLUE, C_ORANGE};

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

// ---- Model building -------------------------------------------------------
constexpr uint32_t GLOW = 254;  // this alpha marks lamps and flames: always fully lit
constexpr uint32_t TUBE = 120;  // and this one marks light strips: fully lit, in a pale version of the team colour
struct MeshBuilder {
    std::vector<SV> out;
    float scale = 1;
    int start = 0;
    void begin(float s) { scale = s; start = int(out.size()); }
    Mesh end() { return {start, int(out.size()) - start}; }
    // Averages the face normals that meet at each point. Pushing points along
    // these gives an ink outline of even width with no gaps at the corners.
    Mesh endOutlined() {
        std::map<std::array<int16_t, 3>, V3> sum;
        for (size_t i = start; i < out.size(); i++) sum[{out[i].x, out[i].y, out[i].z}] += V3(out[i].nx, out[i].ny, out[i].nz);
        for (size_t i = start; i < out.size(); i++) {
            V3 n = norm(sum[{out[i].x, out[i].y, out[i].z}]) * 127;
            out[i].ox = int8_t(n.x); out[i].oy = int8_t(n.y); out[i].oz = int8_t(n.z);
        }
        return end();
    }
    void tri(V3 a, V3 b, V3 c, V3 outward, uint32_t col) {
        V3 n = cross(b - a, c - a);
        if (len(n) < 1e-3f) return;
        if (dot(n, outward) < 0) { std::swap(b, c); n = -n; }
        n = norm(n) * 127;
        for (V3 p : {a, b, c})
            out.push_back({int16_t(lrintf(p.x * scale)), int16_t(lrintf(p.y * scale)), int16_t(lrintf(p.z * scale)), 0,
                           int8_t(n.x), int8_t(n.y), int8_t(n.z), int8_t(col >> 24 == GLOW || col >> 24 == TUBE ? 127 : 0), col, 0, 0, 0, 0});
    }
    void quad(V3 a, V3 b, V3 c, V3 d, V3 o, uint32_t col) { tri(a, b, c, o, col); tri(a, c, d, o, col); }
    void box(V3 lo, V3 hi, uint32_t col) {
        V3 c = (lo + hi) * 0.5f;
        auto P = [&](int i) { return V3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z); };
        const int f[6][4] = {{0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6}};
        for (auto& q : f) quad(P(q[0]), P(q[1]), P(q[2]), P(q[3]), (P(q[0]) + P(q[2])) * 0.5f - c, col);
    }
};

// Vertex alpha 0 means "team paint": the colour is multiplied by the tint.
constexpr uint32_t paint(uint32_t grey) { return rgba(grey, 0); }

// ---- Cars -----------------------------------------------------------------
// Lengths are in uu from the car's centre of mass: X forward, Z up, and the
// ground at -17. Each body keeps to the length, width and height of its hitbox.
struct Ring { float x, z0, zs, z1, wb, ws, wt; };  // sill, shoulder and top heights, then their half widths
enum Part { SILL, SIDE, SHOULDER, TOP, BELLY };

// Skins a row of cross sections. colour(section, part) picks each panel's paint.
template <class F> void loft(MeshBuilder& b, const Ring* s, int n, F colour) {
    V3 a[8], c[8];
    const Part part[8] = {SILL, SIDE, SHOULDER, TOP, SHOULDER, SIDE, SILL, BELLY};
    for (int i = 0; i < n; i++) {
        const Ring& t = s[i];
        float zm = lerpf(t.z0, t.zs, .4f);
        const V3 half[4] = {{t.x, t.wb, t.z0}, {t.x, t.ws, zm}, {t.x, t.ws, t.zs}, {t.x, t.wt, t.z1}};
        for (int k = 0; k < 4; k++) {
            c[k] = half[k];
            c[7 - k] = {half[k].x, -half[k].y, half[k].z};
        }
        if (i) {
            V3 mid = (a[0] + a[3] + a[4] + a[7] + c[0] + c[3] + c[4] + c[7]) * .125f;
            for (int k = 0; k < 8; k++) {
                int l = (k + 1) & 7;
                b.quad(a[k], a[l], c[l], c[k], (a[k] + a[l] + c[l] + c[k]) * .25f - mid, colour(i - 1, part[k]));
            }
        }
        if (i == 0 || i == n - 1)
            for (int k = 1; k < 7; k++) b.tri(c[0], c[k], c[k + 1], {i ? 1.f : -1.f, 0, 0}, colour(i ? n - 2 : 0, SIDE));
        memcpy(a, c, sizeof a);
    }
}
constexpr uint32_t PAINT = paint(0xffffff), PAINT2 = paint(0xc4c4d0), PAINT3 = paint(0x8f8fa6);
constexpr uint32_t TRIM = rgba(0x25223f), CARBON = rgba(0x353253), STEEL = rgba(0xc9c8dc), GLASS = rgba(0x1b2a4d), SHINE = rgba(0x3f6fa8),
                   STRIP = rgba(0xffffff, TUBE), LAMP = rgba(0xfff3b8, GLOW), TAIL = rgba(0xff2447, GLOW), CHALK = rgba(0xf7f6ff);

// Paint for the main shell: light on top, darker towards the sill
uint32_t shell(int, Part p) { return p == TOP || p == SHOULDER ? PAINT : p == SIDE ? PAINT2 : p == SILL ? PAINT3 : TRIM; }
uint32_t dark(int, Part p) { return p == TOP || p == SHOULDER ? CARBON : TRIM; }

// A flared arch over a wheel, from bumper round to sill
void arch(MeshBuilder& b, float x, float z, float r, float in, float out, float flare) {
    const int N = 8;
    for (float q : {-1.f, 1.f})
        for (int i = 0; i < N; i++) {
            float t0 = lerpf(-.12f, float(M_PI) + .12f, float(i) / N), t1 = lerpf(-.12f, float(M_PI) + .12f, float(i + 1) / N);
            auto P = [&](float t, float rad, float y) { return V3(x + cosf(t) * rad, q * y, z + sinf(t) * rad); };
            V3 o(cosf((t0 + t1) / 2), 0, sinf((t0 + t1) / 2));
            float r0 = r + 2, r1 = r + 2 + flare;
            b.quad(P(t0, r1, in), P(t1, r1, in), P(t1, r1, out - 3), P(t0, r1, out - 3), o, PAINT);
            b.quad(P(t0, r1, out - 3), P(t1, r1, out - 3), P(t1, r1 - 2.5f, out), P(t0, r1 - 2.5f, out), o + V3(0, q, 0), PAINT);
            b.quad(P(t0, r1 - 2.5f, out), P(t1, r1 - 2.5f, out), P(t1, r0, out), P(t0, r0, out), {0, q, 0}, PAINT2);
            b.quad(P(t0, r0, in), P(t1, r0, in), P(t1, r0, out), P(t0, r0, out), -o, TRIM);
        }
}
// A tube along X, for exhausts and the booster
void tube(MeshBuilder& b, V3 c, float len, float r0, float r1, uint32_t outside, uint32_t inside) {
    const int N = 10;
    for (int i = 0; i < N; i++) {
        float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float r, float x) { return c + V3(x, cosf(t) * r, sinf(t) * r); };
        V3 o(0, cosf((t0 + t1) / 2), sinf((t0 + t1) / 2)), back(-1, 0, 0);
        b.quad(P(t0, r1, 0), P(t1, r1, 0), P(t1, r0, len), P(t0, r0, len), o, outside);
        b.quad(P(t0, r1, 0), P(t1, r1, 0), P(t1, r1 * .74f, 0), P(t0, r1 * .74f, 0), back, STEEL);
        b.tri(c + V3(1.2f, 0, 0), P(t0, r1 * .74f, 0), P(t1, r1 * .74f, 0), back, inside);
    }
}
// A flat plate with thickness, slanted front to back. Used for wings, stripes and splitters
void slab(MeshBuilder& b, float x0, float x1, float z0, float z1, float y0, float y1, float thick, uint32_t top, uint32_t edge) {
    const V3 p[8] = {{x0, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z0},
                     {x0, y0, z0 - thick}, {x1, y0, z1 - thick}, {x1, y1, z1 - thick}, {x0, y1, z0 - thick}};
    V3 c;
    for (V3 v : p) c += v * .125f;
    const int f[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
    for (int i = 0; i < 6; i++)
        b.quad(p[f[i][0]], p[f[i][1]], p[f[i][2]], p[f[i][3]], (p[f[i][0]] + p[f[i][2]]) * .5f - c, i ? edge : top);
}
void pair(MeshBuilder& b, V3 c, V3 half, uint32_t col) {  // the same box on both sides
    for (float q : {-1.f, 1.f}) b.box(V3(c.x, q * c.y, c.z) - half, V3(c.x, q * c.y, c.z) + half, col);
}

// Scout: a tall rally hatch with a roof rack, bull bar and mud flaps
void buildScout(MeshBuilder& b) {
    const Ring tub[] = {{-42, -8, 2, 8, 25, 28, 28}, {68, -8, 2, 8, 25, 28, 26}};
    loft(b, tub, 2, dark);
    const Ring sill[] = {{-16, -10, 4, 9, 36, 40, 38}, {34, -10, 4, 9, 36, 40, 38}};
    loft(b, sill, 2, shell);
    const Ring body[] = {{-46, 4, 16, 22, 34, 37, 32}, {-40, 6, 19, 25, 37, 40, 34}, {-12, 5, 19, 25, 38, 40, 35}, {26, 5, 18, 23, 38, 40, 35},
                         {50, 7, 15, 20, 36, 39, 33}, {66, 5, 11, 15, 33, 36, 29}, {72, 3, 8, 11, 29, 32, 26}};
    loft(b, body, 7, shell);
    const Ring cab[] = {{-43, 22, 24, 26, 33, 33, 31}, {-36, 22, 31, 39, 34, 33, 26}, {-31, 22, 31, 40, 34, 33, 26}, {-8, 22, 31, 40, 34, 33, 26},
                        {-4, 22, 31, 40, 34, 33, 26}, {12, 21, 30, 39, 34, 33, 25}, {33, 20, 22, 23, 32, 32, 29}};
    loft(b, cab, 7, [](int i, Part p) {
        if (i == 5) return p == TOP ? GLASS : p == SHOULDER ? PAINT2 : GLASS;                 // windscreen
        if (i == 0) return p == TOP ? GLASS : PAINT2;                                         // rear window
        if (p == TOP) return i == 2 || i == 4 ? PAINT2 : PAINT;
        return i == 1 || i == 3 ? PAINT2 : GLASS;                                             // pillars, side windows
    });
    for (float q : {-1.f, 1.f}) {  // light streak on the windscreen
        float y = q * 9 - 4;
        b.quad({14, y, 38.6f}, {14, y + 6, 38.6f}, {30, y + 9, 25.6f}, {30, y + 3, 25.6f}, {1, 0, 1}, SHINE);
    }
    arch(b, 51.25f, -4.5f, 12.5f, 26, 45, 5.5f);
    arch(b, -33.75f, -2, 15, 26, 45, 5.5f);
    pair(b, {9, 40, -.5f}, {22, .8f, 1.3f}, STRIP);
    // Bull bar and lamps
    pair(b, {75, 13, 4}, {1.6f, 1.6f, 9}, STEEL);
    b.box({73.6f, -26, 9}, {76.6f, 26, 12}, STEEL);
    b.box({70, -27, -7}, {75, 27, -1}, TRIM);
    b.box({71.6f, -17, 2.5f}, {73, 17, 8}, TRIM);
    pair(b, {70, 24, 8.5f}, {3.4f, 5.5f, 3}, LAMP);
    // Roof lights, rack and scoop
    b.box({4, -22, 39}, {9, 22, 41.5f}, TRIM);
    for (float y : {-16.f, -5.5f, 5.5f, 16.f}) b.box({7, y - 3.8f, 40.6f}, {11, y + 3.8f, 46}, LAMP);
    pair(b, {-18, 21, 42}, {15, 1.2f, 1.2f}, STEEL);
    b.box({-30, -21, 41}, {-28, 21, 43.4f}, STEEL);
    b.box({-9, -21, 41}, {-7, 21, 43.4f}, STEEL);
    // Bonnet vent, stripe, handles, mirrors
    slab(b, 38, 54, 24, 21.4f, -10, 10, 3, CARBON, TRIM);
    slab(b, 54, 66, 19.7f, 16, -5, 5, 1.6f, CHALK, CHALK);
    slab(b, 66, 71.8f, 16, 12, -5, 5, 1.6f, CHALK, CHALK);
    pair(b, {20, 38.5f, 25}, {3, 3.6f, 2.6f}, PAINT2);
    pair(b, {-4, 40.2f, 15}, {4, .8f, 1}, STEEL);
    // Tail: spoiler, lights, flaps, booster
    slab(b, -52, -38, 43, 40.5f, -29, 29, 2.4f, PAINT, PAINT3);
    pair(b, {-46.4f, 28, 16}, {1.4f, 5, 4}, TAIL);
    b.box({-48, -30, -4}, {-44, 30, 3}, TRIM);
    pair(b, {-51, 38, -8}, {.8f, 6, 5}, CARBON);
    tube(b, {-53, 0, 9.5f}, 9, 8, 9.5f, CARBON, TRIM);
}

// Brawler: a long-bonnet muscle car with an intake, twin stripes and side pipes
void buildBrawler(MeshBuilder& b) {
    const Ring tub[] = {{-52, -9, 0, 5, 25, 28, 28}, {69, -9, 0, 5, 25, 28, 26}};
    loft(b, tub, 2, dark);
    const Ring sill[] = {{-18, -11, 2, 7, 36, 40, 38}, {35, -11, 2, 7, 36, 40, 38}};
    loft(b, sill, 2, shell);
    const Ring body[] = {{-56, 1, 15, 20, 34, 37, 34}, {-48, 3, 17, 22, 37, 41, 36}, {-20, 2, 15, 20, 38, 40, 36}, {14, 2, 14, 19, 38, 40, 36},
                         {48, 4, 14, 18, 37, 40, 35}, {68, 2, 11, 15, 35, 38, 32}, {74, 0, 9, 12, 32, 36, 30}};
    loft(b, body, 7, shell);
    const Ring cab[] = {{-50, 19, 20, 21.5f, 33, 33, 31}, {-26, 18, 25, 31, 33, 32, 25}, {-20, 18, 25, 32.5f, 33, 32, 24}, {-6, 18, 25, 32.5f, 33, 32, 24},
                        {4, 17, 24, 31.5f, 33, 32, 24}, {24, 16, 18, 19, 32, 32, 30}};
    loft(b, cab, 6, [](int i, Part p) {
        if (i == 4) return p == SHOULDER ? PAINT2 : GLASS;
        if (i == 0) return p == TOP ? GLASS : PAINT2;   // fastback
        if (p == TOP) return PAINT;
        return i == 1 ? PAINT2 : GLASS;
    });
    b.quad({6, -14, 31.4f}, {6, -6, 31.4f}, {21, -4, 20.9f}, {21, -13, 20.9f}, {1, 0, 1}, SHINE);
    arch(b, 50.3f, -5, 12, 26, 45, 5);
    arch(b, -34.75f, -3.5f, 13.5f, 26, 46, 6.5f);
    for (float q : {-1.f, 1.f}) {  // twin stripes, nose to tail
        float y0 = q * 8 - 3.2f, y1 = q * 8 + 3.2f;
        slab(b, 46, 68, 19.2f, 16, y0, y1, 1.6f, CHALK, CHALK);
        slab(b, 68, 74, 16, 13, y0, y1, 1.6f, CHALK, CHALK);
        slab(b, -24, 4, 33.2f, 32.5f, y0, y1, 1.2f, CHALK, CHALK);
        slab(b, -56, -49, 21, 22.8f, y0, y1, 1.2f, CHALK, CHALK);
    }
    pair(b, {8, 40, -2}, {23, .8f, 1.3f}, STRIP);
    // Intake through the bonnet
    b.box({28, -10, 17}, {45, 10, 24}, CARBON);
    b.box({44, -8.5f, 19}, {46, 8.5f, 23}, TRIM);
    b.box({30, -11.5f, 23.5f}, {42, 11.5f, 26.5f}, STEEL);
    // Nose: wide grille, square lamps, chin spoiler
    b.box({72.5f, -30, 2}, {75, 30, 9.5f}, TRIM);
    pair(b, {74, 23.5f, 5.8f}, {1.8f, 5, 2.8f}, LAMP);
    b.box({74, -13, 5}, {75.6f, 13, 6.6f}, STEEL);
    slab(b, 66, 78, -7, -8, -35, 35, 2.4f, CARBON, TRIM);
    // Side pipes, mirrors
    for (float q : {-1.f, 1.f}) tube(b, {-17, q * 41, -9}, 46, 2.6f, 3.2f, STEEL, TRIM);
    pair(b, {15, 38, 21.5f}, {3, 3.6f, 2.2f}, PAINT2);
    // Tail: ducktail, full-width light bar, booster
    slab(b, -62, -50, 27, 22.6f, -36, 36, 2.6f, PAINT, PAINT3);
    b.box({-58, -34, 11}, {-55.6f, 34, 15.5f}, TRIM);
    pair(b, {-57.6f, 22, 13.2f}, {1.2f, 11, 1.7f}, TAIL);
    b.box({-58.5f, -32, -6}, {-52, 32, 1}, CARBON);
    pair(b, {-59, 21, -4}, {2.4f, 3.4f, 2}, STEEL);
    tube(b, {-63, 0, 5}, 10, 7.5f, 9, CARBON, TRIM);
}

// Wedge: a low cab-forward racer with a canopy, side pods, fin and big wing
void buildWedge(MeshBuilder& b) {
    const Ring tub[] = {{-50, -10, -2, 3, 23, 26, 25}, {66, -11, -6, -3, 22, 25, 23}};
    loft(b, tub, 2, dark);
    const Ring pods[] = {{-14, -12, 2, 9, 37, 41, 36}, {16, -12, 0, 6, 37, 41, 35}, {33, -12, -4, 0, 36, 39, 33}};
    loft(b, pods, 3, shell);
    const Ring body[] = {{-57, 0, 12, 17, 32, 36, 31}, {-46, 4, 16, 21, 35, 40, 32}, {-18, 0, 13, 20, 34, 37, 28}, {10, -4, 8, 15, 32, 34, 25},
                         {46, -7, 1, 7, 26, 28, 19}, {68, -11, -5, -1, 22, 24, 16}, {76, -12, -9, -7, 17, 19, 13}};
    loft(b, body, 7, shell);
    const Ring cab[] = {{-34, 17, 18, 19.5f, 20, 20, 16}, {-16, 16, 21, 27, 22, 21, 13}, {-10, 16, 21, 28, 22, 21, 13}, {4, 13, 19, 27, 22, 21, 13}, {36, 6, 8, 10.5f, 18, 18, 13}};
    loft(b, cab, 5, [](int i, Part p) {
        if (i == 1) return PAINT;                 // roll hoop
        if (i == 0) return p == TOP ? CARBON : PAINT2;
        return p == TOP && i == 3 ? GLASS : p == SHOULDER && i == 3 ? SHINE : GLASS;
    });
    // Front wings over the wheels, fatter arches behind
    arch(b, 49.97f, -4.5f, 12.5f, 25, 45, 4);
    arch(b, -35.43f, 0, 17, 25, 46, 4.5f);
    // Nose: splitter, slim lamps, stripe
    slab(b, 58, 81, -10, -12, -36, 36, 2.2f, CARBON, TRIM);
    for (float q : {-1.f, 1.f}) {
        b.quad({64, q * 21.6f, -3.6f}, {52, q * 24.2f, 3.4f}, {52, q * 19.5f, 6}, {66, q * 17.6f, -.6f}, {.4f, q, 1}, LAMP);
        slab(b, 70, 76, -9, -10, q * 34 - 1, q * 34 + 1, -5, PAINT, PAINT3);  // splitter ends
    }
    slab(b, 38, 72, 10.6f, -2.4f, -4.5f, 4.5f, 1.6f, CHALK, CHALK);
    pair(b, {3, 41, 2}, {13, .8f, 1.3f}, STRIP);
    // Side pod intakes and mirrors
    pair(b, {17, 36.5f, 2.5f}, {2, 3.6f, 3.2f}, TRIM);
    pair(b, {22, 28, 14}, {2.4f, 4, 1.6f}, PAINT2);
    // Spine fin, wing on two posts with end plates
    b.quad({-52, -.9f, 18}, {-14, -.9f, 26}, {-34, -.9f, 32}, {-52, -.9f, 32}, {0, -1, 0}, PAINT2);
    b.quad({-52, .9f, 18}, {-14, .9f, 26}, {-34, .9f, 32}, {-52, .9f, 32}, {0, 1, 0}, PAINT2);
    b.quad({-14, -.9f, 26}, {-14, .9f, 26}, {-34, .9f, 32}, {-34, -.9f, 32}, {1, 0, 1}, PAINT);
    pair(b, {-52, 17, 24}, {3, 1.2f, 9}, CARBON);
    slab(b, -64, -45, 36, 32.5f, -40, 40, 2.4f, PAINT, PAINT3);
    pair(b, {-55, 40.5f, 32}, {10.5f, 1, 6}, PAINT2);
    // Tail: thin light strip, diffuser, booster
    b.box({-59, -33, 11}, {-56, 33, 14}, TAIL);
    b.box({-58, -30, -8}, {-50, 30, 0}, TRIM);
    for (float y : {-22.f, -13.f, 13.f, 22.f}) b.box({-61, y - .8f, -10}, {-50, y + .8f, -1}, CARBON);
    tube(b, {-64, 0, 4}, 11, 7, 9, CARBON, TRIM);
}

void buildCar(MeshBuilder& b, int body) {
    if (body == 1) buildBrawler(b); else if (body == 2) buildWedge(b); else buildScout(b);
}

// Radius 15, axle along Y: chamfered tyre, dished rim, five spokes
void buildWheel(MeshBuilder& b) {
    b.begin(1 / CAR_SCALE);
    const int N = 15;
    const uint32_t tyre = rgba(0x26233d), tread = rgba(0x322f4c), well = rgba(0x15132a);
    for (int i = 0; i < N; i++) {
        float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float r, float y) { return V3(cosf(t) * r, y, sinf(t) * r); };
        V3 o = P((t0 + t1) / 2, 1, 0);
        b.quad(P(t0, 15, -4.6f), P(t1, 15, -4.6f), P(t1, 15, 4.6f), P(t0, 15, 4.6f), o, i & 1 ? tyre : tread);
        for (float s : {-1.f, 1.f}) {
            V3 n(0, s, 0);
            b.quad(P(t0, 15, 4.6f * s), P(t1, 15, 4.6f * s), P(t1, 13.4f, 6.6f * s), P(t0, 13.4f, 6.6f * s), o + n, tyre);
            b.quad(P(t0, 13.4f, 6.6f * s), P(t1, 13.4f, 6.6f * s), P(t1, 11.4f, 6.7f * s), P(t0, 11.4f, 6.7f * s), n, tyre);
            b.quad(P(t0, 11.4f, 6.7f * s), P(t1, 11.4f, 6.7f * s), P(t1, 9.2f, 6.2f * s), P(t0, 9.2f, 6.2f * s), n, STRIP);
            b.quad(P(t0, 9.2f, 6.2f * s), P(t1, 9.2f, 6.2f * s), P(t1, 9.2f, 3.4f * s), P(t0, 9.2f, 3.4f * s), -o, well);
            b.tri({0, 3.4f * s, 0}, P(t0, 9.2f, 3.4f * s), P(t1, 9.2f, 3.4f * s), n, well);
        }
    }
    for (int i = 0; i < 5; i++) {
        float t = 2 * float(M_PI) * i / 5;
        V3 d(cosf(t), 0, sinf(t)), e(-sinf(t), 0, cosf(t));
        for (float s : {-1.f, 1.f}) {
            V3 y(0, 5.9f * s, 0);
            b.quad(y + e * 2.6f, y - e * 2.6f, y + d * 9.6f - e * 1.5f, y + d * 9.6f + e * 1.5f, {0, s, 0}, CHALK);
            b.tri({0, 6.6f * s, 0}, V3(0, 6.3f * s, 0) + d * 3.4f, V3(0, 6.3f * s, 0) + V3(cosf(t + 1.2566f), 0, sinf(t + 1.2566f)) * 3.4f, {0, s, 0}, PAINT);
        }
    }
    mWheel = b.end();
}
// Boost flame: a white-hot core inside a team-coloured cone, pointing back from the origin
void buildFlame(MeshBuilder& b) {
    b.begin(1 / CAR_SCALE);
    const int N = 7;
    for (int i = 0; i < N; i++) {
        float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float r, float x) { return V3(x, cosf(t) * r, sinf(t) * r); };
        V3 o = P((t0 + t1) / 2, 1, 0);
        for (int k = 0; k < 2; k++) {
            float r = k ? 4.6f : 7.6f, w = k ? 5.2f : 8.8f, mid = k ? -9.f : -12.f, tip = k ? -26.f : -44.f;
            // The core sits just behind the outer cone's mouth, seen from the rear
            uint32_t c = k ? rgba(0xfffbe6, GLOW) : i & 1 ? rgba(C_YELLOW, GLOW) : rgba(0xff9a1f, GLOW);
            float lift = k ? -14.f : 0;
            b.quad(P(t0, r, lift), P(t1, r, lift), P(t1, w, mid + lift), P(t0, w, mid + lift), o, c);
            b.tri(P(t0, w, mid + lift), P(t1, w, mid + lift), {tip + lift * (k ? 1.6f : 1), 0, 0}, o - V3(.3f, 0, 0), c);
        }
    }
    mFlame = b.end();
}

uint32_t shadeOf(const Tri& t, V3 mid) {
    bool blue = mid.y < 0;
    switch (t.surf) {
    case S_RAMP: return blue ? rgba(0x2358e0) : rgba(0xf2561f);
    case S_TRIM: return rgba(NEON[!blue], GLOW);
    case S_WALL: return t.shade & 1 ? rgba(0x5546c4) : rgba(0x4a3cb0);
    case S_TOP: return t.shade & 1 ? rgba(0x4334a2) : rgba(0x3b2d94);
    case S_POST: return rgba(C_WHITE);
    case S_NET: return blue ? (t.shade == 2 ? rgba(0x4b9bff) : t.shade ? rgba(0x3a86f5) : rgba(0x3f8dfb))
                            : (t.shade == 2 ? rgba(0xffa04a) : t.shade ? rgba(0xf98e36) : rgba(0xff963e));
    default: return rgba(C_WHITE);
    }
}

void clipHalf(std::vector<V3>& p, float s, float y) {  // keep s*y' >= s*y
    std::vector<V3> o;
    for (size_t i = 0; i < p.size(); i++) {
        V3 a = p[i], b = p[(i + 1) % p.size()];
        float da = s * (a.y - y), db = s * (b.y - y);
        if (da >= 0) o.push_back(a);
        if ((da >= 0) != (db >= 0)) o.push_back(lerp(a, b, da / (da - db)));
    }
    p.swap(o);
}

void buildModels(MeshBuilder& b) {
    using namespace field;
    const V3 UP(0, 0, 1);
    {
        ArenaMesh m;
        buildArena(m);
        auto add = [&](int goal) {  // 0 or 1 for that goal's net, -1 for everything else
            for (auto& t : m.tris) {
                V3 p = m.verts[t.a], q = m.verts[t.b], r = m.verts[t.c];
                if ((t.surf == S_NET ? int(p.y + q.y + r.y > 0) : -1) != goal) continue;
                b.tri(p, q, r, cross(q - p, r - p), shadeOf(t, (p + q + r) * (1 / 3.f)));
            }
        };
        for (int i = 0; i < 2; i++) {
            const float s = i ? 1.f : -1.f;
            b.begin(1);
            add(i);
            b.quad({-GOAL_X, s * Y, 0}, {GOAL_X, s * Y, 0}, {GOAL_X, s * GOAL_Y, 0}, {-GOAL_X, s * GOAL_Y, 0}, UP,
                   i ? rgba(0xe06416) : rgba(0x2458c8));
            // Light strips round the net, a little inside it
            const float w = 9, x = GOAL_X - 4;
            const uint32_t c = rgba(NEON[i], GLOW);
            for (float g : {-600.f, -300.f, 0.f, 300.f, 600.f})
                b.quad({g - w, s * (Y + 874), 180}, {g + w, s * (Y + 874), 180}, {g + w, s * (Y + 860), 400}, {g - w, s * (Y + 860), 400}, {0, -s, 0}, c);
            for (float q : {-1.f, 1.f})
                b.quad({q * x, s * Y, 330 - w}, {q * x, s * Y, 330 + w}, {q * x, s * (Y + 850), 290 + w}, {q * x, s * (Y + 850), 290 - w}, {-q, 0, 0}, c);
            mGoals[i] = b.end();
        }
        b.begin(1);
        add(-1);
        std::vector<V3> edge, top;
        floorOutline(edge, top);
        const int BANDS = 14;
        auto turf = [](int i) { return i < BANDS / 2 ? (i & 1 ? 0x1c46bd : 0x193dab) : (i & 1 ? 0xa033cc : 0x922bbd); };
        for (int i = 0; i < BANDS; i++) {
            float y0 = -Y + 2 * Y * i / BANDS, y1 = -Y + 2 * Y * (i + 1) / BANDS;
            auto poly = edge;
            clipHalf(poly, 1, y0);
            clipHalf(poly, -1, y1);
            for (size_t k = 1; k + 1 < poly.size(); k++) b.tri(poly[0], poly[k], poly[k + 1], UP, rgba(turf(i)));
        }
        for (float s : {-1.f, 1.f})
            b.quad({-GOAL_X, s * (Y - RAMP_POST), 0}, {GOAL_X, s * (Y - RAMP_POST), 0}, {GOAL_X, s * Y, 0}, {-GOAL_X, s * Y, 0}, UP,
                   rgba(turf(s < 0 ? 0 : BANDS - 1)));
        // Ceiling
        for (size_t k = 1; k + 1 < top.size(); k++) b.tri(top[0], top[k], top[k + 1], -UP, rgba(0x33277f));
        mShell = b.end();
    }
    {  // The ground outside, seen once the camera has gone through a wall: the same grid, dimmer
        b.begin(1);
        const float CELL = 2 * Y / 14, R = 14 * CELL;
        for (int i = 0; i < 2; i++) {
            const float y0 = i ? 0 : -R, y1 = i ? R : 0;
            b.quad({-R, y0, 0}, {R, y0, 0}, {R, y1, 0}, {-R, y1, 0}, UP, i ? rgba(0x4a2182) : rgba(0x1f2f86));
            for (int k = -14; k <= 14; k++) {
                const uint32_t c = i ? rgba(0xa8489e, GLOW) : rgba(0x2f7be0, GLOW);
                b.quad({k * CELL - 8, y0, 0}, {k * CELL + 8, y0, 0}, {k * CELL + 8, y1, 0}, {k * CELL - 8, y1, 0}, UP, c);
                float y = k * CELL;
                if (i ? k > 0 : k < 0) b.quad({-R, y - 8, 0}, {R, y - 8, 0}, {R, y + 8, 0}, {-R, y + 8, 0}, UP, c);
            }
        }
        mGround = b.end();
    }
    {  // Painted lines, over a grid of light
        b.begin(1);
        std::vector<V3> edge, top, wall;
        floorOutline(edge, top);
        const float CELL = 2 * Y / 14;
        // Each light is a wide dim band with a bright core, so it reads as a glow without any blending
        for (int pass = 0; pass < 2; pass++) {
            const float w = pass ? 5 : 15;
            const uint32_t dim[2] = {0x2a78ea, 0xd2479e}, wallDim[2] = {0x3f6fe0, 0xa8509e};
            for (int axis = 0; axis < 2; axis++)
                for (int k = -6; k <= 6; k++) {
                    if (axis && !k) continue;  // the halfway line is painted
                    if (!axis && abs(k) > 5) continue;
                    for (int half = 0; half < 2; half++) {
                        auto poly = edge;
                        for (V3& p : poly) if (!axis) std::swap(p.x, p.y);
                        clipHalf(poly, 1, k * CELL - w);
                        clipHalf(poly, -1, k * CELL + w);
                        for (V3& p : poly) if (!axis) std::swap(p.x, p.y);
                        clipHalf(poly, half ? 1 : -1, 0);
                        for (size_t i = 1; i + 1 < poly.size(); i++) b.tri(poly[0], poly[i], poly[i + 1], UP, rgba(pass ? NEON[half] : dim[half], GLOW));
                    }
                }
            wall.clear();
            wallLines(wall, w);
            for (size_t i = 0; i < wall.size(); i += 4) {
                V3 mid = (wall[i] + wall[i + 2]) * .5f;
                b.quad(wall[i], wall[i + 1], wall[i + 2], wall[i + 3], V3(0, 0, H / 2) - mid, rgba(pass ? NEON[mid.y > 0] : wallDim[mid.y > 0], GLOW));
            }
        }
        auto line = [&](float x0, float y0, float x1, float y1, uint32_t c) { b.quad({x0, y0, 0}, {x1, y0, 0}, {x1, y1, 0}, {x0, y1, 0}, UP, c); };
        const uint32_t w = rgba(C_WHITE, GLOW);
        for (float s : {-1.f, 1.f}) {
            for (int k = 0; k < 3; k++) {  // Chevrons pointing at each goal
                float y = s * (1500 + 620 * k);
                uint32_t c = s < 0 ? rgba(0x2355d6) : rgba(0xb83fd8);
                for (float q : {-1.f, 1.f})
                    b.quad({0, y + s * 420, 0}, {q * 900, y - s * 80, 0}, {q * 900, y - s * 330, 0}, {0, y + s * 170, 0}, UP, c);
            }
            line(-1500, s * 3560, 1500, s * 3600, w);
            line(-1500, s * 3560, -1460, s * (Y - RAMP_BACK), w);
            line(1460, s * 3560, 1500, s * (Y - RAMP_BACK), w);
            line(-GOAL_X, s * (Y - 30), GOAL_X, s * (Y + 10), w);
        }
        line(-(X - RAMP), -20, X - RAMP, 20, w);
        const int SEG = 48;
        for (int i = 0; i < SEG; i++) {
            float a = 2 * float(M_PI) * i / SEG, c = 2 * float(M_PI) * (i + 1) / SEG;
            auto P = [](float t, float r) { return V3(cosf(t) * r, sinf(t) * r, 0); };
            b.quad(P(a, 880), P(c, 880), P(c, 920), P(a, 920), UP, w);
            b.tri({0, 0, 0}, P(a, 120), P(c, 120), UP, w);
        }
        for (float s : {-1.f, 1.f}) {  // Goal frames
            const float T = 46;
            uint32_t c = s < 0 ? rgba(NEON[0], GLOW) : rgba(NEON[1], GLOW);
            V3 in(0, -s, 0);
            float y = s * Y;
            b.quad({-GOAL_X - T, y, GOAL_Z}, {GOAL_X + T, y, GOAL_Z}, {GOAL_X + T, y, GOAL_Z + T}, {-GOAL_X - T, y, GOAL_Z + T}, in, c);
            for (float q : {-1.f, 1.f})
                b.quad({q * GOAL_X, y, RAMP_POST}, {q * (GOAL_X + T), y, RAMP_POST}, {q * (GOAL_X + T), y, GOAL_Z}, {q * GOAL_X, y, GOAL_Z}, in, c);
        }
        mDecals = b.end();
    }
    {  // Ball: a twice-divided icosahedron, dark patches where the 12 corners were
        b.begin(1 / BALL_SCALE);
        const float g = 1.618034f, R = 91.25f;
        const V3 v[12] = {{-1, g, 0}, {1, g, 0}, {-1, -g, 0}, {1, -g, 0}, {0, -1, g}, {0, 1, g}, {0, -1, -g}, {0, 1, -g}, {g, 0, -1}, {g, 0, 1}, {-g, 0, -1}, {-g, 0, 1}};
        const uint8_t f[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                                  {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
        struct Div {
            MeshBuilder& b; const V3* v; float R;
            void go(V3 a, V3 c, V3 d, int n) {
                if (n) {
                    V3 ac = norm(a + c), cd = norm(c + d), da = norm(d + a);
                    go(a, ac, da, n - 1); go(c, cd, ac, n - 1); go(d, da, cd, n - 1); go(ac, cd, da, n - 1);
                    return;
                }
                bool dark = false;
                for (int i = 0; i < 12; i++) for (V3 p : {a, c, d}) dark |= dot(p, norm(v[i])) > .9999f;
                b.tri(a * R, c * R, d * R, a, dark ? rgba(0x3a3560) : rgba(0xf6f4ff));
            }
        } div{b, v, R};
        for (auto& t : f) div.go(norm(v[t[0]]), norm(v[t[1]]), norm(v[t[2]]), 2);
        mBall = b.endOutlined();
    }
    {
        b.begin(1 / CAR_SCALE);
        const V3 a[6] = {{42, 0, 0}, {0, 42, 0}, {-42, 0, 0}, {0, -42, 0}, {0, 0, 58}, {0, 0, -58}};
        for (int i = 0; i < 4; i++)
            for (int k = 4; k < 6; k++) b.tri(a[i], a[(i + 1) & 3], a[k], a[i] + a[(i + 1) & 3] + a[k], i & 1 ? rgba(0xffb400) : rgba(C_YELLOW));
        mOrb = b.endOutlined();
    }
    buildWheel(b);
    buildFlame(b);
    for (int i = 0; i < 3; i++) {
        b.begin(1 / CAR_SCALE);
        buildCar(b, i);
        mBody[i] = b.endOutlined();
    }
}

// ---- Drawing --------------------------------------------------------------
M4 viewProj;

void bindStatic() {
    glBindBuffer(GL_ARRAY_BUFFER, vbStatic);
    for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, sizeof(SV), (void*)0);
    glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(SV), (void*)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SV), (void*)12);
    glVertexAttribPointer(3, 3, GL_BYTE, GL_TRUE, sizeof(SV), (void*)16);
}
void rgb3(GLint u, uint32_t c, float a) { glUniform4f(u, (c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, a); }
const V3 SUN = norm(V3(.35f, -.45f, .82f));

void draw(const Mesh& m, V3 pos, const Basis& r, float scale, uint32_t tint, float outline = 0, float ambient = .62f, float sun = .5f) {
    M4 mvp = mul(viewProj, model(pos, r, scale));
    glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp.m);
    if (outline > 0) {
        glUniform4f(uK, 1, 0, outline / scale, 0);
        rgb3(uOver, C_INK, 1);
        glCullFace(GL_FRONT);
        glDrawArrays(GL_TRIANGLES, m.first, m.count);
        glCullFace(GL_BACK);
        rgb3(uOver, 0, 0);
    }
    glUniform3f(uL, dot(SUN, r.f), dot(SUN, r.r), dot(SUN, r.u));
    glUniform4f(uK, ambient, sun, 0, 0);
    rgb3(uTint, tint, 1);
    glDrawArrays(GL_TRIANGLES, m.first, m.count);
}

void drawCar(const CarView& c, float roll, float dist, float time) {
    draw(mBody[c.body], c.pos, c.rot, CAR_SCALE, TEAM[c.team], clampf(dist * .0022f, .9f, 9), .74f, .44f);
    CarShape sh = physics::shape(c.body);
    for (int w = 0; w < 4; w++) {
        bool front = w < 2;
        float q = w & 1 ? 1.f : -1.f, rad = front ? sh.frontRad : sh.backRad;
        V3 lp(front ? sh.frontWheel.x : sh.backWheel.x, q * (sh.size.y / 2 - 5.5f), rad - 17 + c.wheel[w]);
        Basis b = c.rot;
        if (front) {
            float cs = cosf(c.steer), sn = sinf(c.steer);
            b.f = c.rot.f * cs + c.rot.r * sn;
            b.r = c.rot.r * cs - c.rot.f * sn;
        }
        float a = roll * 15 / rad, cs = cosf(a), sn = sinf(a);
        V3 f = b.f * cs - b.u * sn, u = b.u * cs + b.f * sn;
        b.f = f; b.u = u;
        draw(mWheel, c.pos + c.rot.f * lp.x + c.rot.r * lp.y + c.rot.u * lp.z, b, CAR_SCALE * rad / 15, TEAM[c.team], 0, .74f, .44f);
    }
    if (c.boosting) {
        static const V3 nozzle[3] = {{-52, 0, 9.5f}, {-62, 0, 5}, {-63, 0, 4}};
        V3 n = nozzle[c.body];
        Basis b = c.rot;
        b.f = b.f * (1 + .22f * sinf(time * 71) + .12f * sinf(time * 113));  // flicker
        draw(mFlame, c.pos + c.rot.f * n.x + c.rot.u * n.z, b, CAR_SCALE, 0, 0, 1, 0);
    }
}

M4 perspective(const Camera& cam, float aspect) {
    const float N = 12, F = 15000, tx = 1 / tanf(cam.fov * float(M_PI) / 360), ty = tx * aspect;
    const V3 r = cam.rot.r * tx, u = cam.rot.u * ty, f = cam.rot.f;
    const float a = (F + N) / (F - N), z = -2 * F * N / (F - N);
    return {{r.x, u.x, f.x * a, f.x, r.y, u.y, f.y * a, f.y, r.z, u.z, f.z * a, f.z,
             -dot(r, cam.pos), -dot(u, cam.pos), -dot(f, cam.pos) * a + z, -dot(f, cam.pos)}};
}

void dtri(V3 a, V3 b, V3 c, uint32_t col) {
    if (ndv + 3 > MAX_DV) return;
    for (V3 p : {a, b, c}) dv[ndv++] = {p.x, p.y, p.z, col};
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
void trail(const Trail& t, const CarView& c, const Camera& cam) {
    constexpr int N = Trail::N + 1;
    V3 p[N];
    uint8_t on[N];
    const V3 now = c.pos - c.rot.f * 34 - c.rot.u * 6, side = c.rot.r * 36;
    on[0] = uint8_t((c.supersonic ? 1 : 0) | (c.boosting ? 2 : 0));
    uint8_t any = on[0];
    for (int i = 1; i < N; i++) any |= on[i] = t.on[(t.head - i + Trail::N) % Trail::N];
    if (!any) return;
    auto place = [&](float s) {
        p[0] = now + side * s;
        for (int i = 1; i < N; i++) { int k = (t.head - i + Trail::N) % Trail::N; p[i] = t.p[k] + t.side[k] * s; }
    };
    if (any & 1)
        for (float s : {-1.f, 1.f}) {  // from the back wheels while supersonic
            place(s);
            ribbon(p, on, N, 1, cam, 10, NEON[c.team], 130);
            ribbon(p, on, N, 1, cam, 3.2f, C_WHITE, 230);
        }
    if (any & 2) {  // from the booster
        place(0);
        ribbon(p, on, N * 2 / 3, 2, cam, 8, NEON[c.team], 120);
    }
}
void drawDynamic(int first, int count) {
    if (count <= 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(3);
    glVertexAttrib4f(1, 0, 0, 0, 0);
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
}  // namespace

bool gfx::init() {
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

    GLuint b[4];
    glGenBuffers(4, b);
    vbStatic = b[0]; vbDyn = b[1]; vbUi = b[2]; ibQuad = b[3];
    {
        MeshBuilder mb;
        buildModels(mb);
        glBindBuffer(GL_ARRAY_BUFFER, vbStatic);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mb.out.size() * sizeof(SV)), mb.out.data(), GL_STATIC_DRAW);
    }  // the CPU copy is freed here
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

void gfx::begin(int w, int h, uint32_t background) {
    viewW = w;
    viewH = h;
    glViewport(0, 0, w, h);
    sx = 2.f / 1280;
    sy = 2.f / 720;
    nuv = ndv = 0;
    glDepthMask(GL_TRUE);
    glClearColor((background >> 16) / 255.f, (background >> 8 & 255) / 255.f, (background & 255) / 255.f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void gfx::scene(const Scene& sc) {
    const Camera& cam = sc.cam;
    const Snapshot& s = sc.s;
    viewProj = perspective(cam, 16 / 9.f);
    // Flat things on the floor
    for (int i = 0; i < NUM_PADS; i++) {
        bool on = s.pads >> i & 1, big = physics::padBig(i);
        V3 p = physics::padPos(i);
        p.z = 0;
        float r = big ? 150 : 74;
        disc(p, {r, 0, 0}, {0, r, 0}, 6, rgba(C_INK, 110));
        disc(p, {r * .74f, 0, 0}, {0, r * .74f, 0}, 6, on ? rgba(C_YELLOW) : rgba(0x6a6890, 160));
    }
    auto shadow = [&](V3 p, V3 ax, V3 ay) {
        float a = 120 * clampf(1 - p.z / 1900, .25f, 1);
        if (fabsf(p.y) < field::Y - 40) disc({p.x, p.y, 0}, flat(ax), flat(ay), 12, rgba(C_INK, int(a)));
    };
    for (int i = 0; i < s.numCars; i++)
        if (!s.cars[i].demoed) shadow(s.cars[i].pos, s.cars[i].rot.f * 74, s.cars[i].rot.r * 54);
    if (!sc.ballHidden) {
        shadow(s.ballPos, {90, 0, 0}, {0, 90, 0});
        if (s.ballPos.z > 180 && fabsf(s.ballPos.y) < field::Y - 40) {  // landing ring
            float r0 = 105 + s.ballPos.z * .05f, r1 = r0 + 16;
            for (int i = 0; i < 24; i++) {
                float t = 2 * float(M_PI) * i / 24, q = 2 * float(M_PI) * (i + 1) / 24;
                V3 c(s.ballPos.x, s.ballPos.y, 0), a(cosf(t), sinf(t), 0), b(cosf(q), sinf(q), 0);
                dtri(c + a * r0, c + a * r1, c + b * r1, rgba(C_WHITE, 200));
                dtri(c + a * r0, c + b * r1, c + b * r0, rgba(C_WHITE, 200));
            }
        }
    }
    int floorVerts = ndv;
    for (int i = 0; i < s.numCars; i++) if (!s.cars[i].demoed) trail(sc.trails[i], s.cars[i], cam);
    for (int i = 0; i < sc.numParts; i++) {
        const Particle& p = sc.parts[i];
        if (p.life <= 0) continue;
        float z = fminf(p.size * clampf(p.life / p.span, 0, 1), len(p.p - cam.pos) * .035f);
        V3 a = (cam.rot.r + cam.rot.u) * z, b = (cam.rot.u - cam.rot.r) * z;
        dtri(p.p + a, p.p + b, p.p - a, p.color);
        dtri(p.p + a, p.p - a, p.p - b, p.color);
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(ndv * sizeof(DV)), dv, GL_STREAM_DRAW);

    glUseProgram(p3);
    rgb3(uOver, 0, 0);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_DEPTH_TEST);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // The arena is convex, so its layers go down in order with no depth
    // comparison. That avoids shimmer between coplanar paint and floor.
    glDepthFunc(GL_ALWAYS);
    const Basis I;
    // Surfaces seen from behind are left out here. A goal is behind the walls,
    // unless the camera is in it or beyond that end of the arena.
    const int nearGoal = cam.pos.y > field::Y ? 1 : cam.pos.y < -field::Y ? 0 : -1;
    const bool outside = nearGoal >= 0 || len(keepInside(cam.pos, 0) - cam.pos) > 1;
    bindStatic();
    if (outside) draw(mGround, {}, I, 1, 0, 0, .8f, .3f);
    for (int i = 0; i < 2; i++) if (i != nearGoal) draw(mGoals[i], {}, I, 1, 0, 0, .8f, .3f);
    draw(mShell, {}, I, 1, 0, 0, .8f, .3f);
    draw(mDecals, {}, I, 1, 0, 0, .8f, .3f);
    drawDynamic(0, floorVerts);
    bindStatic();
    if (nearGoal >= 0) draw(mGoals[nearGoal], {}, I, 1, 0, 0, .8f, .3f);

    glDepthFunc(GL_LEQUAL);
    for (int i = 0; i < s.numCars; i++)
        if (!s.cars[i].demoed) drawCar(s.cars[i], sc.wheelSpin[i], len(s.cars[i].pos - cam.pos), sc.time);
    if (!sc.ballHidden) draw(mBall, s.ballPos, s.ballRot, BALL_SCALE, 0, clampf(len(s.ballPos - cam.pos) * .0028f, 2, 14));
    Basis spin;
    spin.f = {cosf(sc.time * 2), sinf(sc.time * 2), 0};
    spin.r = {-spin.f.y, spin.f.x, 0};
    for (int i = 0; i < NUM_PADS; i++)
        if (physics::padBig(i) && (s.pads >> i & 1)) {
            V3 p = physics::padPos(i);
            p.z = 110 + 10 * sinf(sc.time * 3 + i);
            draw(mOrb, p, spin, CAR_SCALE, 0, 5);
        }
    glDepthMask(GL_FALSE);
    drawDynamic(floorVerts, ndv - floorVerts);
    if (outside) {
        // The camera has passed through a wall or a net: show what is in the way as tinted glass
        bindStatic();
        glEnable(GL_BLEND);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        glCullFace(GL_FRONT);
        glBlendColor(0, 0, 0, .2f);
        draw(mShell, {}, I, 1, 0, 0, 1, .1f);
        if (nearGoal >= 0) draw(mGoals[nearGoal], {}, I, 1, 0, 0, 1, .1f);
        glBlendColor(0, 0, 0, .3f);
        draw(mDecals, {}, I, 1, 0, 0, 1, 0);
        glCullFace(GL_BACK);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_BLEND);
    }
}

// ---- Interface ------------------------------------------------------------
static void uiQuad(const V3* p, const float* t, float s, uint32_t c) {
    if (nuv + 4 > MAX_UQ * 4) return;
    for (int i = 0; i < 4; i++)
        uv[nuv++] = {p[i].x, p[i].y, uint16_t(t[i & 1 ? 2 : 0] * 65535 / FONT_W), uint16_t(t[i & 2 ? 3 : 1] * 65535 / FONT_H), s, c};
}
static const float SOLID[4] = {1, 1, 2, 2};
void gfx::quad(const V3* p, uint32_t c) { uiQuad(p, SOLID, 8, c); }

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
}

void gfx::preview(int body, int team, float angle, float x, float y, float w, float h, bool boosting) {
    int px = int(x / 1280 * viewW), pw = int(w / 1280 * viewW), ph = int(h / 720 * viewH), py = viewH - int(y / 720 * viewH) - ph;
    glViewport(px, py, pw, ph);
    glScissor(px, py, pw, ph);
    glEnable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    Camera cam;
    cam.pos = {-330, 0, 92};
    cam.rot.f = norm(V3(5, 0, 8) - cam.pos);
    cam.rot.r = norm(cross(V3(0, 0, 1), cam.rot.f));
    cam.rot.u = cross(cam.rot.f, cam.rot.r);
    float aspect = w / h;
    cam.fov = 2 * atanf(.185f * aspect) * 180 / float(M_PI);
    viewProj = perspective(cam, aspect);
    glUseProgram(p3);
    rgb3(uOver, 0, 0);
    bindStatic();
    CarView c;
    c.body = uint8_t(body);
    c.team = uint8_t(team);
    c.boosting = boosting;
    c.steer = -.35f;
    c.rot.f = {cosf(angle), sinf(angle), 0};
    c.rot.r = {-sinf(angle), cosf(angle), 0};
    c.pos = c.rot.f * -9;
    drawCar(c, 0, 330, angle);
    glViewport(0, 0, viewW, viewH);
}
