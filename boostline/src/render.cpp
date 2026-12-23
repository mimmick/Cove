#include "render.h"
#include "arena_mesh.h"
#include "font_data.h"
#include <GLES2/gl2.h>
#include <cstdio>
#include <vector>
#ifdef __ANDROID__
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_WARN, "Boostline", __VA_ARGS__)
#else
#define LOG(...) fprintf(stderr, __VA_ARGS__)
#endif

namespace {
struct SV { int16_t x, y, z, w; int8_t nx, ny, nz, nw; uint32_t c; };  // static models, 16 bytes
struct DV { float x, y, z; uint32_t c; };                              // per-frame world geometry, 16 bytes
struct UV { float x, y; uint16_t u, v; float s; uint32_t c; };         // interface, 20 bytes
constexpr int MAX_DV = 4200, MAX_UQ = 1400;
DV dv[MAX_DV];
UV uv[MAX_UQ * 4];
int ndv = 0, nuv = 0;

GLuint p3, p2, vbStatic, vbDyn, vbUi, ibQuad, font;
GLint uMvp, uL, uK, uTint, uOver, uScale;
struct Mesh { int first, count; };
Mesh mGoals, mShell, mDecals, mBall, mOrb, mWheel, mBody[3];
float sx = 1, sy = 1;

constexpr float CAR_SCALE = 1 / 64.f, BALL_SCALE = 1 / 128.f;
const uint32_t TEAM[2] = {C_BLUE, C_ORANGE};

const char* VS3 = R"(attribute vec3 p;attribute vec3 n;attribute vec4 c;
uniform mat4 mvp;uniform vec3 L;uniform vec4 k;uniform vec4 tint;uniform vec4 over;varying lowp vec4 v;
void main(){vec3 q=p;if(k.z>0.)q+=normalize(p+vec3(.01))*k.z;gl_Position=mvp*vec4(q,1.);
float d=floor(max(dot(n,L),0.)*4.+.5)*.25;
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
struct MeshBuilder {
    std::vector<SV> out;
    float scale = 1;
    int start = 0;
    void begin(float s) { scale = s; start = int(out.size()); }
    Mesh end() { return {start, int(out.size()) - start}; }
    void tri(V3 a, V3 b, V3 c, V3 outward, uint32_t col) {
        V3 n = cross(b - a, c - a);
        if (len(n) < 1e-3f) return;
        if (dot(n, outward) < 0) { std::swap(b, c); n = -n; }
        n = norm(n) * 127;
        for (V3 p : {a, b, c})
            out.push_back({int16_t(lrintf(p.x * scale)), int16_t(lrintf(p.y * scale)), int16_t(lrintf(p.z * scale)), 0,
                           int8_t(n.x), int8_t(n.y), int8_t(n.z), 0, col});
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

struct Station { float x, wb, wt, z0, z1; };  // fractions of the hitbox
void loft(MeshBuilder& b, const Station* s, int n, V3 lo, V3 hi, uint32_t side, uint32_t top, uint32_t bottom) {
    float hw = (hi.y - lo.y) / 2;
    auto ring = [&](const Station& t, V3* p) {
        float x = lerpf(lo.x, hi.x, t.x), z0 = lerpf(lo.z, hi.z, t.z0), z1 = lerpf(lo.z, hi.z, t.z1), zm = lerpf(z0, z1, .55f);
        p[0] = {x, -hw * t.wb, z0}; p[1] = {x, -hw * fmaxf(t.wb, t.wt), zm}; p[2] = {x, -hw * t.wt, z1};
        p[3] = {x, hw * t.wt, z1}; p[4] = {x, hw * fmaxf(t.wb, t.wt), zm}; p[5] = {x, hw * t.wb, z0};
    };
    V3 a[6], c[6];
    for (int i = 0; i < n; i++) {
        ring(s[i], c);
        if (i) {
            V3 mid = (a[0] + a[3] + c[0] + c[3]) * .25f;
            for (int k = 0; k < 6; k++) {
                int l = (k + 1) % 6;
                b.quad(a[k], a[l], c[l], c[k], (a[k] + a[l] + c[l] + c[k]) * .25f - mid, k == 2 ? top : k == 5 ? bottom : side);
            }
        }
        if (i == 0 || i == n - 1)
            for (int k = 1; k + 1 < 6; k++) b.tri(c[0], c[k], c[k + 1], {i ? 1.f : -1.f, 0, 0}, side);
        memcpy(a, c, sizeof a);
    }
}

void buildCar(MeshBuilder& b, int body) {
    CarShape s = physics::shape(body);
    V3 lo = s.offset - s.size * .5f, hi = s.offset + s.size * .5f;
    static const Station hull[3][5] = {
        {{0, .78f, .60f, .2f, .70f}, {.12f, .92f, .74f, .08f, .74f}, {.55f, .92f, .76f, .05f, .64f}, {.85f, .86f, .66f, .08f, .46f}, {1, .62f, .46f, .16f, .34f}},
        {{0, .84f, .74f, .2f, .74f}, {.10f, .94f, .84f, .05f, .80f}, {.5f, .94f, .82f, .02f, .72f}, {.88f, .92f, .78f, .05f, .60f}, {1, .80f, .66f, .16f, .46f}},
        {{0, .90f, .80f, .2f, .80f}, {.15f, .98f, .84f, .02f, .84f}, {.5f, .98f, .74f, .02f, .66f}, {.85f, .94f, .60f, .05f, .34f}, {1, .84f, .50f, .10f, .20f}}};
    static const Station cabin[3][4] = {
        {{.08f, .58f, .46f, .66f, .82f}, {.24f, .62f, .44f, .66f, 1}, {.50f, .60f, .42f, .60f, .98f}, {.74f, .52f, .44f, .48f, .54f}},
        {{.06f, .60f, .54f, .74f, .80f}, {.24f, .62f, .46f, .74f, 1}, {.44f, .60f, .46f, .70f, 1}, {.62f, .58f, .54f, .64f, .70f}},
        {{.10f, .50f, .44f, .78f, .86f}, {.28f, .54f, .34f, .74f, 1}, {.44f, .54f, .34f, .68f, .98f}, {.70f, .46f, .40f, .44f, .50f}}};
    const uint32_t glass = rgba(0x1d1b3a);
    loft(b, hull[body], 5, lo, hi, paint(0xd8d8d8), paint(0xffffff), rgba(0x22203c));
    loft(b, cabin[body], 4, lo, hi, glass, glass, glass);
    float L = s.size.x, W = s.size.y, H = s.size.z;
    // Roof panel, exhaust, lights, bumper and spoiler
    b.box({lo.x + L * .25f, -W * .19f, hi.z - .4f}, {lo.x + L * .47f, W * .19f, hi.z + 1.2f}, paint(0xffffff));
    b.box({lo.x - 5, -9, lo.z + H * .30f}, {lo.x + 6, 9, lo.z + H * .62f}, rgba(0x2b2945));
    b.box({lo.x - 5.8f, -6, lo.z + H * .36f}, {lo.x - 4, 6, lo.z + H * .56f}, rgba(0xffc23a));
    for (float q : {-1.f, 1.f}) {
        V3 c(hi.x - 2, q * W * .24f, lo.z + H * (body == 2 ? .17f : .29f));
        b.box(c - V3(3, 6, 2), c + V3(3, 6, 2), rgba(0xfff6c9));
        c = {lo.x + 1, q * W * .30f, lo.z + H * .55f};
        b.box(c - V3(2, 5, 2.5f), c + V3(2, 5, 2.5f), rgba(0xff2d4e));
        if (body != 1) {
            c = {lo.x + 9, q * W * .27f, hi.z - H * .12f};
            b.box(c - V3(3, 1.6f, H * .18f), c + V3(3, 1.6f, H * .12f), rgba(0x22203c));
        }
    }
    if (body != 1) b.box({lo.x + 1, -W * .42f, hi.z - 1}, {lo.x + 16, W * .42f, hi.z + 2}, paint(0xffffff));
    b.box({hi.x - 8, -W * .34f, lo.z + 1}, {hi.x + 1.5f, W * .34f, lo.z + H * .14f}, rgba(0x22203c));
}

uint32_t shadeOf(const Tri& t, V3 mid) {
    bool blue = mid.y < 0;
    switch (t.surf) {
    case S_RAMP: return blue ? rgba(0x2a63e8) : rgba(0xff6d1f);
    case S_TRIM: return rgba(C_WHITE);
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
        auto add = [&](bool nets) {
            for (auto& t : m.tris) {
                if ((t.surf == S_NET) != nets) continue;
                V3 p = m.verts[t.a], q = m.verts[t.b], r = m.verts[t.c];
                b.tri(p, q, r, cross(q - p, r - p), shadeOf(t, (p + q + r) * (1 / 3.f)));
            }
        };
        b.begin(1);
        add(true);
        for (float s : {-1.f, 1.f})
            b.quad({-GOAL_X, s * Y, 0}, {GOAL_X, s * Y, 0}, {GOAL_X, s * GOAL_Y, 0}, {-GOAL_X, s * GOAL_Y, 0}, UP,
                   s < 0 ? rgba(0x2458c8) : rgba(0xe06416));
        mGoals = b.end();
        b.begin(1);
        add(false);
        std::vector<V3> edge;
        floorOutline(edge);
        const int BANDS = 14;
        auto grass = [](int i) { return i < BANDS / 2 ? (i & 1 ? 0x2cc4a0 : 0x27b594) : (i & 1 ? 0x8fce3f : 0x82c036); };
        for (int i = 0; i < BANDS; i++) {
            float y0 = -Y + 2 * Y * i / BANDS, y1 = -Y + 2 * Y * (i + 1) / BANDS;
            auto poly = edge;
            clipHalf(poly, 1, y0);
            clipHalf(poly, -1, y1);
            for (size_t k = 1; k + 1 < poly.size(); k++) b.tri(poly[0], poly[k], poly[k + 1], UP, rgba(grass(i)));
        }
        for (float s : {-1.f, 1.f})
            b.quad({-GOAL_X, s * (Y - RAMP), 0}, {GOAL_X, s * (Y - RAMP), 0}, {GOAL_X, s * Y, 0}, {-GOAL_X, s * Y, 0}, UP,
                   rgba(grass(s < 0 ? 0 : BANDS - 1)));
        // Ceiling
        for (size_t k = 1; k + 1 < edge.size(); k++)
            b.tri(edge[0] + V3(0, 0, H), edge[k] + V3(0, 0, H), edge[k + 1] + V3(0, 0, H), -UP, rgba(0x33277f));
        mShell = b.end();
    }
    {  // Painted lines
        b.begin(1);
        auto line = [&](float x0, float y0, float x1, float y1, uint32_t c) { b.quad({x0, y0, 0}, {x1, y0, 0}, {x1, y1, 0}, {x0, y1, 0}, UP, c); };
        const uint32_t w = rgba(C_WHITE);
        for (float s : {-1.f, 1.f}) {
            for (int k = 0; k < 3; k++) {  // Chevrons pointing at each goal
                float y = s * (1500 + 620 * k);
                uint32_t c = s < 0 ? rgba(0x1fa384) : rgba(0x73b02c);
                for (float q : {-1.f, 1.f})
                    b.quad({0, y + s * 420, 0}, {q * 900, y - s * 80, 0}, {q * 900, y - s * 330, 0}, {0, y + s * 170, 0}, UP, c);
            }
            line(-1500, s * 3560, 1500, s * 3600, w);
            line(-1500, s * 3560, -1460, s * (Y - RAMP), w);
            line(1460, s * 3560, 1500, s * (Y - RAMP), w);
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
            uint32_t c = s < 0 ? rgba(0x7db7ff) : rgba(0xffb066);
            V3 in(0, -s, 0);
            float y = s * Y;
            b.quad({-GOAL_X - T, y, GOAL_Z}, {GOAL_X + T, y, GOAL_Z}, {GOAL_X + T, y, GOAL_Z + T}, {-GOAL_X - T, y, GOAL_Z + T}, in, c);
            for (float q : {-1.f, 1.f})
                b.quad({q * GOAL_X, y, RAMP}, {q * (GOAL_X + T), y, RAMP}, {q * (GOAL_X + T), y, GOAL_Z}, {q * GOAL_X, y, GOAL_Z}, in, c);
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
        mBall = b.end();
    }
    {
        b.begin(1 / CAR_SCALE);
        const V3 a[6] = {{42, 0, 0}, {0, 42, 0}, {-42, 0, 0}, {0, -42, 0}, {0, 0, 58}, {0, 0, -58}};
        for (int i = 0; i < 4; i++)
            for (int k = 4; k < 6; k++) b.tri(a[i], a[(i + 1) & 3], a[k], a[i] + a[(i + 1) & 3] + a[k], i & 1 ? rgba(0xffb400) : rgba(C_YELLOW));
        mOrb = b.end();
    }
    {  // Wheel, radius 15, axle along Y
        b.begin(1 / CAR_SCALE);
        const int N = 10;
        for (int i = 0; i < N; i++) {
            float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
            auto P = [&](float t, float r, float y) { return V3(cosf(t) * r, y, sinf(t) * r); };
            V3 o = P((t0 + t1) / 2, 1, 0);
            b.quad(P(t0, 15, -6), P(t1, 15, -6), P(t1, 15, 6), P(t0, 15, 6), o, rgba(i & 1 ? 0x24213d : 0x2d2a4a));
            for (float s : {-1.f, 1.f}) {
                V3 n(0, s, 0);
                b.quad(P(t0, 9, 6 * s), P(t1, 9, 6 * s), P(t1, 15, 6 * s), P(t0, 15, 6 * s), n, rgba(0x24213d));
                b.tri({0, 6 * s, 0}, P(t0, 9, 6 * s), P(t1, 9, 6 * s), n, i & 1 ? rgba(0xffffff) : rgba(0xb9b6d6));
            }
        }
        mWheel = b.end();
    }
    for (int i = 0; i < 3; i++) {
        b.begin(1 / CAR_SCALE);
        buildCar(b, i);
        mBody[i] = b.end();
    }
}

// ---- Drawing --------------------------------------------------------------
M4 viewProj;

void bindStatic() {
    glBindBuffer(GL_ARRAY_BUFFER, vbStatic);
    for (int i = 0; i < 3; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, sizeof(SV), (void*)0);
    glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, sizeof(SV), (void*)8);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SV), (void*)12);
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
void drawDynamic(int first, int count) {
    if (count <= 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    glDisableVertexAttribArray(1);
    glVertexAttrib3f(1, 0, 0, 0);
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
    const char* a3[] = {"p", "n", "c"};
    const char* a2[] = {"p", "t", "s", "c"};
    p3 = program(VS3, FS3, a3, 3);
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

void gfx::begin(int w, int h) {
    glViewport(0, 0, w, h);
    sx = 2.f / 1280;
    sy = 2.f / 720;
    nuv = ndv = 0;
    glDepthMask(GL_TRUE);
    glClearColor(.09f, .07f, .22f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void gfx::scene(const Scene& sc) {
    const Camera& cam = sc.cam;
    const Snapshot& s = sc.s;
    {
        const float N = 12, F = 15000, tx = 1 / tanf(cam.fov * float(M_PI) / 360), ty = tx * 16 / 9;
        const V3 r = cam.rot.r * tx, u = cam.rot.u * ty, f = cam.rot.f;
        const float a = (F + N) / (F - N), z = -2 * F * N / (F - N);
        viewProj = {{r.x, u.x, f.x * a, f.x, r.y, u.y, f.y * a, f.y, r.z, u.z, f.z * a, f.z,
                     -dot(r, cam.pos), -dot(u, cam.pos), -dot(f, cam.pos) * a + z, -dot(f, cam.pos)}};
    }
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
    for (int i = 0; i < sc.numParts; i++) {
        const Particle& p = sc.parts[i];
        if (p.life <= 0) continue;
        float z = fminf(p.size * clampf(p.life / p.span, 0, 1), len(p.p - cam.pos) * .035f);
        V3 a = (cam.rot.r + cam.rot.u) * z, b = (cam.rot.u - cam.rot.r) * z;
        dtri(p.p + a, p.p + b, p.p - a, p.color);
        dtri(p.p + a, p.p - a, p.p - b, p.color);
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    glBufferData(GL_ARRAY_BUFFER, sizeof dv, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(ndv * sizeof(DV)), dv);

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
    bool inGoal = fabsf(cam.pos.y) > field::Y;
    bindStatic();
    if (!inGoal) draw(mGoals, {}, I, 1, 0, 0, .8f, .3f);
    draw(mShell, {}, I, 1, 0, 0, .8f, .3f);
    draw(mDecals, {}, I, 1, 0, 0, .8f, .3f);
    drawDynamic(0, floorVerts);
    bindStatic();
    if (inGoal) draw(mGoals, {}, I, 1, 0, 0, .8f, .3f);

    glDepthFunc(GL_LEQUAL);
    for (int i = 0; i < s.numCars; i++) {
        const CarView& c = s.cars[i];
        if (c.demoed) continue;
        float d = len(c.pos - cam.pos), line = clampf(d * .0022f, 1.2f, 9);
        draw(mBody[c.body], c.pos, c.rot, CAR_SCALE, TEAM[c.team], line);
        CarShape sh = physics::shape(c.body);
        for (int w = 0; w < 4; w++) {
            bool front = w < 2;
            float q = w & 1 ? 1.f : -1.f, rad = front ? sh.frontRad : sh.backRad;
            V3 lp(front ? sh.frontWheel.x : sh.backWheel.x, q * (sh.size.y / 2 - 5), rad - 17);
            Basis b = c.rot;
            if (front) {
                float cs = cosf(c.steer), sn = sinf(c.steer);
                b.f = c.rot.f * cs + c.rot.r * sn;
                b.r = c.rot.r * cs - c.rot.f * sn;
            }
            float cs = cosf(sc.wheelSpin[i]), sn = sinf(sc.wheelSpin[i]);
            V3 f = b.f * cs - b.u * sn, u = b.u * cs + b.f * sn;
            b.f = f; b.u = u;
            draw(mWheel, c.pos + c.rot.f * lp.x + c.rot.r * lp.y + c.rot.u * lp.z, b, CAR_SCALE * rad / 15, TEAM[c.team]);
        }
    }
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
}

// ---- Interface ------------------------------------------------------------
static void uiQuad(const V3* p, const float* t, float s, uint32_t c) {
    if (nuv + 4 > MAX_UQ * 4) return;
    for (int i = 0; i < 4; i++)
        uv[nuv++] = {p[i].x, p[i].y, uint16_t(t[i & 1 ? 2 : 0] * 65535 / FONT_W), uint16_t(t[i & 2 ? 3 : 1] * 65535 / FONT_H), s, c};
}
static const float SOLID[4] = {1, 1, 2, 2};

void gfx::rect(float x, float y, float w, float h, uint32_t c, float skew) {
    const V3 p[4] = {{x + skew, y, 0}, {x + w + skew, y, 0}, {x, y + h, 0}, {x + w, y + h, 0}};
    uiQuad(p, SOLID, 8, c);
}
float gfx::text(float x, float y, float size, uint32_t c, const char* str, int align) {
    float k = size / FONT_SIZE, w = 0;
    for (const char* s = str; *s; s++) if (*s >= 32 && *s < 127) w += FONT_GLYPHS[*s - 32].adv * k;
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
    glBufferData(GL_ARRAY_BUFFER, sizeof uv, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(nuv * sizeof(UV)), uv);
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
