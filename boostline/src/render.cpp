#include "render.h"
#include "arena_mesh.h"
#include "font_data.h"
#include <GLES2/gl2.h>
#include <cstdio>
#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <thread>
#include <vector>
#ifdef __ANDROID__
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_WARN, "Boostline", __VA_ARGS__)
#else
#define LOG(...) fprintf(stderr, __VA_ARGS__)
#endif

namespace {
struct SV { int16_t x, y, z, w; int8_t nx, ny, nz, nw; uint32_t c; int8_t ox, oy, oz, ow; };  // static models, 20 bytes
// The same in two streams, as the graphics chip gets them: it reads where all points are first, and how they look only for those in view
struct Place { int16_t x, y, z; int8_t ox, oy, oz, pad[3]; };
struct Look { int8_t nx, ny, nz, nw; uint32_t c; };
size_t looks = 0, landLooks = 0;  // where the second begins
struct DV { float x, y, z; uint32_t c; };                              // per-frame world geometry, 16 bytes
struct UV { float x, y; uint16_t u, v; float s; uint32_t c; };         // interface, 20 bytes
constexpr int MAX_DV = 12000, MAX_DI = 21000, MAX_UQ = 1400;
// The world and the interface take turns in the same memory: a scene has gone to the driver before the interface over it
// is drawn, and gfx::area() sends that off before the next scene
static union { DV dv[MAX_DV]; UV uv[MAX_UQ * 4]; };
static_assert(sizeof(DV) * MAX_DV >= sizeof(UV) * MAX_UQ * 4);
uint16_t di[MAX_DI];  // the corners of the triangles over them
int ndv = 0, ndi = 0, nuv = 0;

GLuint p3, p2, ibStatic, vbStatic, ibLand, vbLand, vbDyn, ibDyn, vbUi, ibQuad, font;
struct BallProgram { GLuint p; GLint mvp, eye, hue, phase; } pBall[2];  // the ball, and the plainer one of the Boomers
GLint uMvp, uL, uScale;
// Values that every model needs, sent only when they differ from what the chip has already
struct Told {
    GLint at;
    float is[4];
    void find(GLuint p, const char* name) { at = glGetUniformLocation(p, name); is[0] = NAN; }
    void set(float a, float b, float c, float d) {
        if (is[0] == a && is[1] == b && is[2] == c && is[3] == d) return;
        is[0] = a; is[1] = b; is[2] = c; is[3] = d;
        glUniform4f(at, a, b, c, d);
    }
} uK, uTint, uOver, uFlare;
GLint uZone;
struct Mesh { int first, count, ink, part, parts, edge; };  // the outline has `ink` corners of its own, from `edge` on
// The arena and the city come in parts, in the order they are drawn in, so that those out of the picture can be left out
struct Piece { int first, count; V3 mid; float reach; };
// Everything that makes one arena look different from another. Only the one in use is in memory, in buffers of its own
struct Land {
    std::vector<Piece> parts;
    Mesh sky, abyss, glass, goals[2], nets[2], windows, shell, decals, creature[2] = {};
} land;
constexpr int PLATE_WAVES = 3;  // the parts of a target that light up one after the other
Mesh mBall, mPlate[arcade::TARGETS][PLATE_WAVES], mHolo, mHoloFar, mBattery, mWheel, mWheelFar, mWheelBoth, mHoop, mHoopFar, mBars, mFlame, mBody[3][NUM_BODIES];  // three versions of each body, for close by, further off and far away
float sx = 1, sy = 1;
int viewW = 1, viewH = 1;
float uiW = 1280, uiH = 720;
// Keep 3D full bleed. Only the overlay uses a centered, uniform scale.
int frameX, frameY, frameW, frameH;
void frame(int x, int y, int w, int h) {
    frameX = x; frameY = y; frameW = w; frameH = h;
    glViewport(x, y, w, h);
}
float uiScale() { return fminf(frameW / uiW, frameH / uiH); }

constexpr float CAR_SCALE = 1 / 64.f, BALL_SCALE = 1 / 128.f;
const uint32_t TEAM[2] = {C_BLUE, C_ORANGE};

// `show` turns a colour into what the screen is sent. For a normal picture that is the colour itself. For HDR it is HLG, which
// for all but the brightest is close to what a normal picture holds, so that light still adds up the way it does there. It is
// done to the corners, and costs the pixels nothing, except on the balls, which are coloured pixel by pixel. White on the
// interface gets the brightness of paper, and what glows several times that. The colours are taken as if meant for a wider screen
struct Tune { float paper, glow, toe; };  // in thousands of nits, how much brighter than paper a lamp is, and what sinks into black
constexpr Tune TUNES[2] = {{.19f, 3.4f, .0005f},   // OLED: the darkest parts sink all the way to its real black
                           {.25f, 3.8f, .0014f}};  // mini-LED: brighter, and darker still in the dark, so that no zone of its light stays on for next to nothing
int hdrMode = 0;
const char* PLAIN = "#define show(c,g) (c)\n";
const char* HLG = R"(vec3 show(vec3 c,float g){c=clamp(c,0.,1.);float m=max(c.r,max(c.g,c.b));
vec3 l=mat3(.7538,.0457,-.0012,.1986,.9418,.0176,.0476,.0125,.9836)*(c*c*(.75+.25*c)*(PAPER*(1.+GLOWS*g*m*m*m)));
float y=max(dot(l,vec3(.2627,.678,.0593)),1e-6);l=clamp(l*(y/(y+TOE)*pow(y,-.16667)),0.,1.);
return mix(sqrt(3.*l),.17883277*log(max(12.*l-.28466892,.1))+.55991073,step(.0833333,l));}
)";
const char* VS3 = R"(attribute vec3 p;attribute vec4 n;attribute vec4 c;attribute vec3 o;
uniform mat4 mvp;uniform vec3 L;uniform vec4 k;uniform vec4 tint;uniform vec4 over;uniform vec4 flare;uniform vec2 zone;varying lowp vec4 v;
void main(){gl_Position=mvp*vec4(p+o*k.z,1.);
float d=max(floor(max(dot(n.xyz,L),0.)*4.+.5)*.25,n.w);
vec3 b=mix(tint.rgb*c.rgb,c.rgb,max(c.a,k.w))*(k.x+k.y*d);
b=mix(b,flare.rgb*(max(b.r,max(b.g,b.b))+.04),flare.a*clamp(p.y*zone.x+zone.y,0.,1.));
v=vec4(show(mix(b,over.rgb,over.a),max(step(.996,n.w),max(k.w*.25,step(k.y,.001)*.4))),mix(1.,c.a,k.w));})";
// The ball: threads of light adrift in a dark liquid, under a rim like a disc's. e points
// from the surface to the eye and d to the point on the ball, both in its own frame.
// ph is the time, wrapped at three speeds so that it stays exact on 16-bit GPUs.
const char* VSB = R"(attribute vec3 p;uniform mat4 mvp;uniform vec3 eye;uniform mediump vec3 ph;varying mediump vec3 d;varying mediump vec3 e;
void main(){d=p*8.5616e-5;
vec3 w=d*(1.+.02*sin(d.x*5.+ph.x*3.)*sin(d.y*4.-ph.x*2.)+.01*sin(d.z*9.+ph.x*4.));
e=normalize(eye-w);gl_Position=mvp*vec4(w*11680.,1.);})";
const char* FSB = R"(precision mediump float;varying mediump vec3 d;varying mediump vec3 e;uniform mediump vec3 hue;uniform mediump vec3 ph;
void main(){vec3 n=normalize(d),v=normalize(e);float f=max(dot(n,v),0.);
vec3 q=n*2.4-v*.9;
q+=.75*sin(q.yzx*1.6+vec3(ph.x,ph.y,-ph.x));q+=.4*sin(q.zxy*2.7+vec3(-ph.y*2.,ph.x,ph.z));
float a=abs(sin(q.x)+sin(q.y)+sin(q.z)),b=abs(sin(q.x*1.9+q.z)+sin(q.y*2.1-ph.x));
float wisp=.12/(a+.12),thin=.045/(b+.045);
float rim=1.-f;rim*=rim*rim;
float band=abs(n.z),ring=smoothstep(.085,.05,band),groove=smoothstep(.15,.12,band);
vec3 c=hue*(.10+.2*f+wisp*1.1)+vec3(.85,.95,1.)*(thin*.6+wisp*wisp*.7)+vec3(.45,.1,.35)*thin;
c=mix(c,vec3(.01,.01,.04),groove*.85);
c=mix(c,vec3(1.),ring*.92)+(hue*.9+.25)*rim*1.3;
gl_FragColor=vec4(show(c,.5),1.);})";
// The same with fewer threads, for the Boomers
const char* FSB2 = R"(precision mediump float;varying mediump vec3 d;varying mediump vec3 e;uniform mediump vec3 hue;uniform mediump vec3 ph;
void main(){vec3 n=normalize(d);float f=max(dot(n,normalize(e)),0.);
vec3 q=n*2.6;q+=.8*sin(q.yzx*1.7+vec3(ph.x,ph.y,-ph.x));
float a=abs(sin(q.x)+sin(q.y)+sin(q.z)),wisp=.12/(a+.12);
float rim=1.-f;rim*=rim*rim;
float band=abs(n.z),ring=smoothstep(.085,.05,band),groove=smoothstep(.15,.12,band);
vec3 c=hue*(.12+.2*f+wisp*1.1)+wisp*wisp*.7;
c=mix(c,vec3(.01,.01,.04),groove*.85);
c=mix(c,vec3(1.),ring*.92)+(hue*.9+.25)*rim*1.3;
gl_FragColor=vec4(show(c,.5),1.);})";
const char* FS3 = "varying lowp vec4 v;void main(){gl_FragColor=v;}";
const char* VS2 = R"(attribute vec2 p;attribute vec2 t;attribute float s;attribute vec4 c;uniform vec2 scale;
varying mediump vec3 u;varying lowp vec4 v;
void main(){gl_Position=vec4(p.x*scale.x-1.,1.-p.y*scale.y,0.,1.);u=vec3(t,s);v=vec4(show(c.rgb,0.),c.a);})";
const char* FS2 = R"(precision mediump float;varying mediump vec3 u;varying lowp vec4 v;uniform sampler2D f;
void main(){float a=clamp((texture2D(f,u.xy).a-.5)*u.z+.5,0.,1.);gl_FragColor=vec4(v.rgb,v.a*a);})";

GLuint program(const char* vs, const char* fs, const char* const* attrs, int n) {
    GLuint p = glCreateProgram();
    char tune[200] = "";
    if (hdrMode) { const Tune& t = TUNES[hdrMode - 1]; snprintf(tune, sizeof tune, "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#endif\n#define PAPER %.6f\n#define GLOWS %.6f\n#define TOE %.6f\n", t.paper, t.glow, t.toe); }
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        const bool per = i && (fs == FSB || fs == FSB2);  // coloured pixel by pixel
        const char* src[4] = {!i || per ? "" : fs, tune, hdrMode ? HLG : PLAIN, i ? fs : vs};
        if (i && !per) glShaderSource(s, 1, src, nullptr); else glShaderSource(s, 3, src + 1, nullptr);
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
const V3 SUN = norm(V3(.35f, -.45f, .82f));
constexpr uint32_t GLOW = 254;  // this alpha marks lamps and flames: always fully lit
constexpr uint32_t TUBE = 78;   // and this one marks light strips: fully lit, in a pale version of the team colour
struct MeshBuilder {
    std::vector<SV> out;
    float scale = 1;
    int start = 0, ink = 0;
    std::vector<Piece> parts;
    void begin(float s) { scale = s; start = int(out.size()); ink = 0; }
    void lights() { ink = int(out.size()) - start; }  // flat strips follow, which need no outline of their own
    Mesh end() {
        // What is always fully lit needs no normal, and without one its triangles can share their corners
        for (size_t i = start; i < out.size(); i++) if (out[i].nw == 127) out[i].nx = out[i].ny = out[i].nz = 0;
        const int n = int(out.size()) - start;
        return {start, n, ink ? ink : n, 0, 0, start};
    }
    // For what never turns: its light is worked out here, in the same steps as in the shader
    Mesh endStill() {
        for (size_t i = start; i < out.size(); i++) {
            SV& p = out[i];
            if (p.nw == 127) continue;
            const float d = floorf(fmaxf(dot(V3(p.nx, p.ny, p.nz) * (1 / 127.f), SUN), 0) * 4 + .5f) * .25f;
            p.nw = int8_t(fminf(d * 127, 126));  // 127 would make it a lamp
            p.nx = p.ny = p.nz = 0;
        }
        return split(end());
    }
    // Brings triangles that lie in the same direction from the middle together. Only for those that don't cover one another
    void gather(size_t from) {
        struct T { SV p[3]; };
        T* t = reinterpret_cast<T*>(out.data() + from);
        auto side = [](const T& a) { return int((atan2f(float(a.p[0].y + a.p[1].y + a.p[2].y), float(a.p[0].x + a.p[1].x + a.p[2].x)) + float(M_PI)) * (16 / float(M_PI))); };
        std::stable_sort(t, t + (out.size() - from) / 3, [&](const T& a, const T& b) { return side(a) < side(b); });
    }
    Mesh split(Mesh m) {
        constexpr int LEAST = 72;
        m.part = int(parts.size());
        for (int i = m.first, at = i; i < m.first + m.count; i += 3) {
            const bool last = i + 3 >= m.first + m.count;
            V3 lo(1e9f, 1e9f, 1e9f), hi = -lo;
            if (i + 3 - at < LEAST && !last) continue;
            for (int k = at; k < i + 3; k++) {
                const V3 p(out[k].x, out[k].y, out[k].z);
                lo = {fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z)};
                hi = {fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z)};
            }
            parts.push_back({at, i + 3 - at, (lo + hi) * .5f, len(hi - lo) * .5f});
            at = i + 3;
        }
        m.parts = int(parts.size()) - m.part;
        return m;
    }
    // For a backdrop built from back to front: turns the order round, see backdrop()
    Mesh endReversed() {
        for (size_t i = start, j = out.size() - 3; i < j; i += 3, j -= 3) std::swap_ranges(&out[i], &out[i] + 3, &out[j]);
        return split(end());
    }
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
    // Gives the outline corners of its own. It has one colour, so far more of its triangles share them
    Mesh withEdge(Mesh m) {
        m.edge = int(out.size());
        for (int i = m.first; i < m.first + m.ink; i++) { SV p = out[i]; p.nx = p.ny = p.nz = p.nw = 0; p.c = 0; out.push_back(p); }
        for (int i = m.first; i < m.first + m.count; i++) out[i].ox = out[i].oy = out[i].oz = 0;
        return m;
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
    void fan(const std::vector<V3>& p, V3 o, uint32_t col) { for (size_t i = 2; i < p.size(); i++) tri(p[0], p[i - 1], p[i], o, col); }
    // A quad whose colours blend from the a-b edge to the c-d edge, always fully lit
    void fade(V3 a, V3 b, V3 c, V3 d, V3 o, uint32_t ab, uint32_t cd) {
        const size_t at = out.size();
        quad(a, b, c, d, o, rgba(ab, GLOW));
        for (size_t i = at; i < out.size(); i++) {
            const V3 p = V3(out[i].x, out[i].y, out[i].z) * (1 / scale);
            if (len(p - c) < 1.5f / scale || len(p - d) < 1.5f / scale) out[i].c = rgba(cd, GLOW);
        }
    }
    // A quad with a colour at each corner, always fully lit
    void blend(V3 a, V3 b, V3 c, V3 d, V3 o, uint32_t ca, uint32_t cb, uint32_t cc, uint32_t cd) {
        const size_t at = out.size();
        quad(a, b, c, d, o, rgba(ca, GLOW));
        const V3 p[4] = {a, b, c, d};
        const uint32_t col[4] = {ca, cb, cc, cd};
        for (size_t i = at; i < out.size(); i++)
            for (int k = 1; k < 4; k++) if (len(V3(out[i].x, out[i].y, out[i].z) * (1 / scale) - p[k]) < 1.5f / scale) out[i].c = rgba(col[k], GLOW);
    }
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
// Dark bodies with team-coloured arches and panels, cut out by light strips.
constexpr uint32_t PAINT = paint(0xffffff), PAINT2 = paint(0xc4c4d0), PAINT3 = paint(0x8f8fa6);
constexpr uint32_t BODY = rgba(0x2f2868), BODY2 = rgba(0x241e54), BODY3 = rgba(0x1a1642), TRIM = rgba(0x15122f),
                   STRIP = rgba(0xffffff, TUBE), LAMP = rgba(0xf2fcff, GLOW), TAIL = rgba(0xff2f7e, GLOW), SLAT = rgba(0xe03aa8, GLOW);

uint32_t shell(int, Part p) { return p == TOP ? BODY : p == SHOULDER ? BODY2 : p == SIDE ? BODY2 : p == SILL ? BODY3 : TRIM; }
uint32_t dark(int, Part) { return TRIM; }

// A light strip from p to q, w wide, on both sides of the car
void line(MeshBuilder& b, V3 p, V3 q, V3 w, V3 out, uint32_t col = STRIP) {
    for (float s : {1.f, -1.f}) {
        auto M = [&](V3 v) { return V3(v.x, v.y * s, v.z); };
        b.quad(M(p), M(q), M(q + w), M(p + w), M(out), col);
    }
}
// Light along a loft: under the shoulder, or on top at the edge of the roof or bonnet
enum Edge { UNDER, OVER };
void rail(MeshBuilder& b, const Ring* s, int from, int to, Edge e, float w) {
    for (int i = from; i < to; i++) {
        const Ring &p = s[i], &q = s[i + 1];
        if (e == UNDER) line(b, {p.x, p.ws + .4f, p.zs}, {q.x, q.ws + .4f, q.zs}, {0, 0, -w}, {0, 1, 0});
        else line(b, {p.x, p.wt, p.z1 + .4f}, {q.x, q.wt, q.z1 + .4f}, {0, -w, 0}, {0, 0, 1});
    }
}
// A strip straight across the car, facing forwards or back
void across(MeshBuilder& b, float x, float y, float z0, float z1, float facing, uint32_t col) {
    b.quad({x, -y, z0}, {x, y, z0}, {x, y, z1}, {x, -y, z1}, {facing, 0, 0}, col);
}
// A flat plate with thickness, slanted front to back. Used for wings, panels and splitters
void slab(MeshBuilder& b, float x0, float x1, float z0, float z1, float y0, float y1, float thick, uint32_t top, uint32_t edge) {
    const V3 p[8] = {{x0, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z0},
                     {x0, y0, z0 - thick}, {x1, y0, z1 - thick}, {x1, y1, z1 - thick}, {x0, y1, z0 - thick}};
    V3 c;
    for (V3 v : p) c += v * .125f;
    const int f[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
    for (int i = 0; i < 6; i++)
        b.quad(p[f[i][0]], p[f[i][1]], p[f[i][2]], p[f[i][3]], (p[f[i][0]] + p[f[i][2]]) * .5f - c, i ? edge : top);
}
// A flat panel laid on the bonnet or roof, narrowing from y0 at x0 to y1 at x1
void panel(MeshBuilder& b, float x0, float x1, float z0, float z1, float y0, float y1, uint32_t col) {
    b.quad({x0, -y0, z0}, {x0, y0, z0}, {x1, y1, z1}, {x1, -y1, z1}, {0, 0, 1}, col);
}


#include "vehicles.h"

// A wheel at the side of a car grows outwards, not into it. half: how wide it was, from the middle
float outward(float y, float half) { return fabsf(y) > 20 ? y + copysignf(half * (WHEEL - 1), y) : y; }
Mesh buildCar(MeshBuilder& b, int body, int level) {
    static_assert(sizeof VEHICLES / sizeof *VEHICLES == NUM_BODIES);
    b.begin(1 / CAR_SCALE);
    Mesh m = buildVehicle(b, body, level);
    if (level == 2) {  // so far away it has its wheels in the same mesh: a dark hub in a hoop of light on the outside, and a tread that is just two plates
        auto wheel = [&](float x, float y, float rad, float half, float side) {
            y = outward(y, half);
            rad *= WHEEL;
            half *= WHEEL;
            const float z = rad - 17;
            const uint32_t tyre = rgba(0x15122f, GLOW);
            for (int part = 0; part < 2; part++)
                for (int i = 2; i < 6; i++) {
                    auto P = [&](int k) { const float t = float(M_PI) / 3 * k, q = part ? rad * .62f : rad; return V3(x + cosf(t) * q, y + side * (half + part), z + sinf(t) * q); };
                    b.tri(P(0), P(i - 1), P(i), {0, side, 0}, part ? tyre : STRIP);
                }
            for (float q : {-1.f, 1.f}) b.quad({x + q * rad * .8f, y - half, z - rad * .9f}, {x + q * rad * .8f, y + half, z - rad * .9f}, {x + q * rad * .8f, y + half, z + rad * .7f}, {x + q * rad * .8f, y - half, z + rad * .7f}, {q, 0, 0}, tyre);
        };
        const size_t from = b.out.size();
        if (body >= FIRST_ODD) {
            for (const OddWheel& o : ODD[body - FIRST_ODD]) if (o.rad) for (float q : {-1.f, 1.f}) wheel(o.x, o.y, o.rad, 6 * o.wide, q);
        } else if (body >= FIRST_CYCLE) {
            const CycleWheels& k = CYCLES[body - FIRST_CYCLE];
            for (float q : {-1.f, 1.f}) { wheel(k.frontX, 0, k.frontRad, 6 * k.frontWide, q); wheel(k.backX, 0, k.backRad, 6 * k.backWide, q); }
        } else {
            const CarShape sh = physics::shape(body);
            for (float q : {-1.f, 1.f}) { wheel(sh.frontWheel.x, q * (sh.size.y / 2 - 5.5f), sh.frontRad, 6, q); wheel(sh.backWheel.x, q * (sh.size.y / 2 - 5.5f), sh.backRad, 6, q); }
        }
        for (size_t i = from; i < b.out.size(); i++) b.out[i].nx = b.out[i].ny = b.out[i].nz = 0;
        m.count = int(b.out.size()) - m.first;
    }
    return b.withEdge(m);
}

// Radius 15, axle along Y: a dark disc inside a ring of light, with three lit slots to show it turning
void buildWheel(MeshBuilder& b) {
    const uint32_t tyre = rgba(0x15122f), tread = rgba(0x241e54);
    auto wheel = [&](int N, int slot, bool near, bool both) {  // its good side faces right. The other one is plain
        b.begin(1 / CAR_SCALE);
        for (int i = 0; i < N; i++) {
            const float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
            auto P = [&](float t, float r, float y) { return V3(cosf(t) * r, y, sinf(t) * r); };
            b.quad(P(t0, 15, -5.4f), P(t1, 15, -5.4f), P(t1, 15, 5.4f), P(t0, 15, 5.4f), P((t0 + t1) / 2, 1, 0), tread);
            for (float q : {-1.f, 1.f}) {
                const V3 n(0, q, 0);
                if (q < 0 && !both) { if (i > 1) b.tri(P(0, 15, -5.4f), P(t0, 15, -5.4f), P(t1, 15, -5.4f), n, tyre); continue; }
                if (!near) {
                    b.quad(P(t0, 15, 5.4f), P(t1, 15, 5.4f), P(t1, 10.5f, 5.4f), P(t0, 10.5f, 5.4f), n, STRIP);
                    if (i > 1) b.tri(P(0, 10.5f, 5.4f), P(t0, 10.5f, 5.4f), P(t1, 10.5f, 5.4f), n, tyre);
                    continue;
                }
                b.quad(P(t0, 15, 5.4f * q), P(t1, 15, 5.4f * q), P(t1, 12.6f, 6.7f * q), P(t0, 12.6f, 6.7f * q), n, tyre);
                b.quad(P(t0, 12.6f, 6.7f * q), P(t1, 12.6f, 6.7f * q), P(t1, 9.8f, 6.7f * q), P(t0, 9.8f, 6.7f * q), n, STRIP);
                b.tri({0, 5.2f * q, 0}, P(t0, 9.8f, 6.7f * q), P(t1, 9.8f, 6.7f * q), n, i % slot ? tyre : PAINT);
            }
        }
        return b.end();
    };
    mWheel = wheel(10, 5, true, false);
    mWheelFar = wheel(6, 2, false, false);  // for cars a long way off
    mWheelBoth = wheel(10, 5, true, true);  // for a cycle, which shows both sides
    b.begin(1 / CAR_SCALE);  // what a very wide tyre has on its tread, or it would be all dark from behind
    for (int i = 0; i < 10; i++) {
        auto P = [](float at, float y) { const float t = 2 * float(M_PI) * at / 10; return V3(cosf(t) * 15.1f, y, sinf(t) * 15.1f); };
        b.quad(P(i + .3f, -4.6f), P(i + .7f, -4.6f), P(i + .7f, 4.6f), P(i + .3f, 4.6f), P(i + .5f, 0), i & 1 ? PAINT3 : STRIP);
    }
    mBars = b.end();
}
// Boost flame: a white-hot core inside a cone of team colour and magenta, pointing back from the origin
void buildFlame(MeshBuilder& b) {
    b.begin(1 / CAR_SCALE);
    const int N = 8;
    for (int i = 0; i < N; i++) {
        float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float r, float x) { return V3(x, cosf(t) * r, sinf(t) * r); };
        V3 o = P((t0 + t1) / 2, 1, 0);
        for (int k = 0; k < 2; k++) {
            float r = k ? 4.6f : 7.6f, w = k ? 5.2f : 8.8f, mid = k ? -9.f : -12.f, tip = k ? -26.f : -44.f;
            // The core sits just behind the outer cone's mouth, seen from the rear
            uint32_t c = k ? rgba(0xfffbe6, GLOW) : i & 1 ? rgba(0xff4fa8, GLOW) : STRIP;
            float lift = k ? -14.f : 0;
            b.quad(P(t0, r, lift), P(t1, r, lift), P(t1, w, mid + lift), P(t0, w, mid + lift), o, c);
            b.tri(P(t0, w, mid + lift), P(t1, w, mid + lift), {tip + lift * (k ? 1.6f : 1), 0, 0}, o - V3(.3f, 0, 0), c);
        }
    }
    mFlame = b.end();
}

uint32_t mix(uint32_t a, uint32_t c, float t) {
    uint32_t o = 0;
    for (int s = 0; s < 24; s += 8) o |= uint32_t(lerpf(float(a >> s & 255), float(c >> s & 255), t)) << s;
    return o;
}
uint32_t shadeOf(const Tri& t, V3 mid, int arena) {
    bool blue = mid.y < 0;
    switch (t.surf) {
    case S_RAMP: if (arena) return blue ? rgba(0x3a44e4) : rgba(0xe04a16); return blue ? rgba(0x2358e0) : rgba(0xf2561f);
    case S_TRIM: return rgba(NEON[!blue], GLOW);
    case S_WALL: return t.shade & 1 ? rgba(0x5546c4) : rgba(0x4a3cb0);
    case S_POST: return rgba(NEON[!blue], GLOW);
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
// The same outline with only the corners that stand out from it by more than `by`
std::vector<V3> fewer(const std::vector<V3>& p, float by) {
    std::vector<V3> o;
    const size_t n = p.size();
    for (size_t from = 0, i = 1; i <= n; i++) {
        if (!from && o.empty()) o.push_back(p[0]);
        const V3 a = o.back(), c = p[(i + 1) % n], d = norm(c - a);
        bool out = false;
        for (size_t k = from + 1; k <= i && k < n; k++) out |= fabsf(d.x * (p[k].y - a.y) - d.y * (p[k].x - a.x)) > by;
        if (out && i < n) { o.push_back(p[i]); from = i; }
    }
    return o;
}
void clipLine(std::vector<V3>& p, float a, float b, float c) {  // keep a * x + b * y + c >= 0
    std::vector<V3> o;
    for (size_t i = 0; i < p.size(); i++) {
        const V3 u = p[i], v = p[(i + 1) % p.size()];
        const float du = a * u.x + b * u.y + c, dv = a * v.x + b * v.y + c;
        if (du >= 0) o.push_back(u);
        if ((du >= 0) != (dv >= 0)) o.push_back(lerp(u, v, du / (du - dv)));
    }
    p.swap(o);
}

// The sky surrounds the camera at a fixed distance: a dead city of concrete under a black
// sky. An eclipse hangs behind the orange goal and a gate of light behind the blue one.
// The ground below is one great circuit board, whose traces run out to the horizon.
void buildSky(MeshBuilder& b, Land& l, int arena) {
    const float R = 4000, D = float(M_PI) / 180;
    auto at = [&](float az, float el, float r) { return V3(cosf(az * D) * cosf(el * D), sinf(az * D) * cosf(el * D), sinf(el * D)) * r; };
    // The second arena: the last cups of Driftline, with the arcade behind the blue goal and the final level behind the orange one
    const bool cups = arena == 1;
    constexpr uint32_t COLD = 0x5a32c4, WARM = 0xb8441a, ZENITH = 0x0b0424, BLACK = 0x03040c;
    auto warmth = [&](float az) { return .5f + .5f * sinf(az * D); };  // 1 towards the orange goal, 0 towards the blue one
    b.begin(4);
    // Each band goes from cold to warm on its way round
    static const struct { float el; uint32_t cold, warm; } BAND[] = {{-90, 0x02030a, 0x02030a}, {-30, 0x04061a, 0x070414}, {-6, 0x070c26, 0x10081e}, {-.6f, 0x0a1433, 0x1a0b26},
        {.4f, 0x2a6288, 0x8a2f4a}, {7, 0x2a628c, 0x82305a}, {19, 0x1e4a80, 0x561f52}, {36, 0x163468, 0x361a48}, {55, 0x10244e, 0x24143a}, {90, 0x0c1838, 0x180f2c}};
    const int SEG = 16;
    for (int i = 0; i + 1 < int(sizeof BAND / sizeof *BAND); i++)
        for (int k = 0; k < SEG; k++) {
            const float a = 360.f * k / SEG, c = 360.f * (k + 1) / SEG;
            auto col = [&](int j, float az) {
                if (!cups) return mix(BAND[j].cold, BAND[j].warm, warmth(az));
                static constexpr float FAR[] = {1, .95f, .87f, .78f, 0, .35f, .68f, .88f, .96f, 1};  // from the horizon's colour to black below it, and to the zenith's above
                return mix(mix(COLD, WARM, warmth(az)), j < 4 ? BLACK : ZENITH, FAR[j]);
            };
            const V3 p = at(a, BAND[i].el, R), q = at(c, BAND[i].el, R), r = at(c, BAND[i + 1].el, R), t = at(a, BAND[i + 1].el, R);
            b.blend(p, q, r, t, -(p + r), col(i, a), col(i, c), col(i + 1, c), col(i + 1, a));
        }
    uint32_t rng = 77;
    auto rnd = [&] { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng & 0xffff) / 65535.f; };
    // Flat shapes on the sky, in degrees across and up from a centre
    auto patch = [&](float az, float el, V3 a, V3 c, V3 d, V3 e, uint32_t ab, uint32_t cd, float r) {
        auto P = [&](V3 p) { return at(az + p.x / cosf(el * D), el + p.y, r); };
        b.fade(P(a), P(c), P(d), P(e), -at(az, el, 1), ab, cd);
    };
    // Circuit traces, etched so faintly in the sky that they read as constellations. Each ends in a dot, like a via.
    auto trace = [&](float az, float el, float az1, float el1, float w, uint32_t c) {
        const V3 p = at(az, el, R - 30), q = at(az1, el1, R - 30), s = norm(cross(p, q - p)) * w;
        b.quad(p - s, q - s, q + s, p + s, -(p + q), rgba(c, GLOW));
    };
    auto via = [&](float az, float el, float s, uint32_t c) {
        const V3 o = at(az, el, R - 35), r = norm(cross(V3(0, 0, 1), o)) * s, u = norm(cross(o, r)) * s;
        b.quad(o + r, o + u, o - r, o - u, -o, rgba(c, GLOW));
    };
    // The first arena is closed but for its ends and some windows, so there is less of a city at its sides
    auto behind = [&](float az) { return cups || fabsf(sinf(az * D)) > .5f; };
    for (int i = 0; i < 18 && cups; i++) {
        float az = i * 360.f / 18 + 9 * rnd(), el = 20 + 8 * rnd();
        const uint32_t c = cups ? mix(mix(COLD, WARM, warmth(az)), ZENITH, .45f + .3f * rnd()) : mix(mix(0x1d4a72, 0x5a2244, warmth(az)), 0x04071a, .35f + .3f * rnd());
        via(az, el, 13, mix(c, 0x9fe8ff, .3f));
        for (int k = 0, n = 2 + i % 3; k < n; k++) {
            const float up = 6 + 9 * rnd(), side = (rnd() < .5f ? -1 : 1) * (3 + 5 * rnd());
            trace(az, el, az, el + up, 2.4f, c);
            el += up;
            trace(az, el, az + side / cosf(el * D), el + fabsf(side), 2.4f, c);  // traces turn by 45 degrees
            az += side / cosf(el * D);
            el += fabsf(side);
        }
        via(az, el, 10, c);
    }
    if (cups) {
        // Clouds that somebody has drawn with far too few pixels
        for (int i = 0; i < 11; i++) {
            const float az = i * 360.f / 11 + 14 * rnd(), el = 15 + 17 * rnd(), s = 1.1f + .9f * rnd();
            const uint32_t h = mix(mix(COLD, WARM, warmth(az)), ZENITH, .3f), low = mix(h, 0xff5fb0, .22f), top = mix(h, 0xffffff, .16f);
            for (int j = 0; j < 3; j++) {
                const float w = s * (6.5f - 1.8f * j) * (.8f + .4f * rnd()), x = s * (rnd() - .5f) * 3, y = j * s * 1.25f;
                patch(az, el, {x - w, y, 0}, {x + w, y, 0}, {x + w, y + s * 1.3f, 0}, {x - w, y + s * 1.3f, 0}, mix(low, top, j / 3.f), mix(low, top, (j + 1) / 3.f), R - 62);
            }
        }
        // The gates to the next levels, one behind the other, with a gem at the end
        for (int g = 0; g < 5; g++) {
            const float r1 = 23.f - g * 4.3f, r0 = r1 - 1.4f + g * .15f, x = g * 1.1f, y = 25 + g * 1.5f;
            const uint32_t c = mix(mix(0x3ee0ff, 0xffc22e, g / 4.f), mix(COLD, ZENITH, .5f), .6f - g * .13f);
            for (int k = 0; k < 6; k++) {
                const float a = (k + .5f + g * .12f) * float(M_PI) / 3, e = a + float(M_PI) / 3, m = a + (e - a) * (k % 2 ? .82f : 1);
                auto P = [&](float t, float r) { return V3(x + cosf(t) * r, y + sinf(t) * r * .92f, 0); };
                patch(270, 0, P(a, r0), P(m, r0), P(m, r1), P(a, r1), c, mix(c, 0xffffff, .12f), R - 66 - g);
            }
        }
        for (int k = 0; k < 4; k++) {
            const float t = k * float(M_PI) / 2, q = t + float(M_PI) / 2;
            const V3 o(5.4f, 31.6f, 0);
            patch(270, 0, o, o + V3(cosf(t), sinf(t), 0) * 1.8f, o + V3(cosf(q), sinf(q), 0) * 1.8f, o, 0xf2fcff, 0xff5fb0, R - 74);
        }
        {  // The core of the game: a cut stone as large as a moon, with its circuits lit
            static constexpr float V[7][2] = {{0, 0}, {1, .1f}, {.52f, .88f}, {-.48f, .92f}, {-1, .06f}, {-.55f, -.84f}, {.5f, -.9f}};
            constexpr float S = 17, EL = 28;
            const uint32_t dark = mix(ZENITH, 0x05040c, .4f), edge = 0xffd23f, core = 0x48e8ff;
            auto P = [&](int k) { return V3(V[k][0] * S, EL + V[k][1] * S, 0); };
            for (int k = 1; k <= 6; k++) {
                const int j = k % 6 + 1;
                const V3 o(3, EL + 3, 0), a = P(k), c = P(j), m0 = lerp(o, a, .56f), m1 = lerp(o, c, .56f);
                const uint32_t f = mix(dark, WARM, .16f + .13f * float(k * 5 % 6) / 2), g = mix(dark, WARM, .30f + .12f * float(k * 3 % 5) / 2);
                patch(90, 0, a, c, m1, m0, f, g, R - 66);
                patch(90, 0, m0, m1, lerp(m1, o, .999f), o, g, mix(g, core, .28f), R - 66);
                auto seam = [&](V3 p, V3 q, float w, uint32_t col) { const V3 d = norm(q - p), n(-d.y * w, d.x * w, 0); patch(90, 0, p - n, q - n, q + n, p + n, col, col, R - 70); };
                seam(a, c, .26f, mix(edge, dark, .15f)); seam(m0, m1, .16f, mix(core, dark, .25f)); seam(m0, a, .13f, mix(edge, dark, .45f));
                if (k & 1) { const V3 h = lerp(lerp(a, c, .5f), lerp(m0, m1, .5f), .5f); seam(lerp(a, c, .5f), h, .12f, mix(core, dark, .3f)); seam(h, h + V3(1.8f, 1.8f, 0), .12f, mix(core, dark, .3f)); }
            }
        }
        // Islands that hang in the air, with a town on them
        for (int i = 0; i < 8; i++) {
            const float az = (i < 4 ? 128 : 308) + (i % 4) * 28.f + 10 * rnd(), el = 15 + 13 * rnd(), s = 1.6f + 2.2f * rnd();
            const uint32_t haze = mix(mix(COLD, WARM, warmth(az)), ZENITH, .4f), top = mix(haze, BLACK, .55f), foot = mix(haze, BLACK, .82f), l = mix(mix(0x3ee0ff, 0xffc22e, warmth(az)), foot, .25f);
            patch(az, el, {-s * 1.5f, 0, 0}, {s * 1.5f, 0, 0}, {s * .7f, -s * .7f, 0}, {-s * .5f, -s * .8f, 0}, top, foot, R - 80);
            patch(az, el, {-s * .5f, -s * .8f, 0}, {s * .7f, -s * .7f, 0}, {s * .15f, -s * 1.7f, 0}, {s * .05f, -s * 1.7f, 0}, foot, foot, R - 80);
            patch(az, el, {-s * 1.5f, -.12f, 0}, {s * 1.5f, -.12f, 0}, {s * 1.5f, .1f, 0}, {-s * 1.5f, .1f, 0}, l, l, R - 84);
            for (int j = 0; j < 4; j++) { const float x = (-1.1f + j * .62f) * s, h = s * (.3f + .8f * rnd()); patch(az, el, {x, 0, 0}, {x + s * .42f, 0, 0}, {x + s * .42f, h, 0}, {x, h, 0}, top, mix(top, haze, .3f), R - 82); }
        }
    } else {  // The eclipse: a thin burning rim round nothing
        const int N = 32;
        const float EL = 19, S = 11;
        for (int i = 0; i < N; i++) {
            const float t = 2 * float(M_PI) * i / N, q = 2 * float(M_PI) * (i + 1) / N;
            auto ring = [&](float r0, float r1, uint32_t in, uint32_t out) {
                patch(90, EL, V3(cosf(t), sinf(t), 0) * r0, V3(cosf(q), sinf(q), 0) * r0, V3(cosf(q), sinf(q), 0) * r1, V3(cosf(t), sinf(t), 0) * r1, in, out, R - 60);
            };
            const float low = .5f - .5f * sinf((t + q) / 2);  // hottest at the bottom
            ring(S * 1.03f, S * 1.55f, mix(0x33122c, 0x7a2434, low), 0x190d28);
            ring(.01f, S, 0x020208, 0x04030c);
            ring(S, S * (1.02f + .05f * low), mix(0xb84a38, 0xffe0b0, low), mix(0x8a2a38, 0xff8a3c, low));
        }
    }

    // The city, back to front. Blocks stand in degrees: left edge, width, height
    int layer = 0;
    auto slab = [&](float az, float w, float lo, float hi) {
        static const uint32_t TOP[3][2] = {{0x0d1c3c, 0x210e2e}, {0x080f28, 0x140a20}, {0x03050f, 0x06040e}};
        static const uint32_t FOOT[3][2] = {{0x1b426a, 0x5a2042}, {0x0e2144, 0x2e1130}, {0x050a1c, 0x0d0716}};
        const float r = R - 90 - 40 * layer, m = az + w / 2, k = warmth(m);
        uint32_t foot = mix(FOOT[layer][0], FOOT[layer][1], k), top = mix(TOP[layer][0], TOP[layer][1], k);
        if (cups) {
            static constexpr float HIGH[3] = {.72f, .85f, .95f}, LOW[3] = {.32f, .62f, .86f};
            const uint32_t haze = mix(COLD, WARM, k);
            foot = mix(haze, BLACK, LOW[layer]); top = mix(haze, BLACK, HIGH[layer]);
        }
        const V3 p = at(az, lo, r), q = at(az + w, lo, r), t = at(az + w, hi, r), u = at(az, hi, r);
        b.fade(p, q, t, u, -(p + t), mix(foot, top, clampf(lo / 14, 0, 1)), mix(foot, top, clampf(hi / 14, 0, 1)));
    };
    auto light = [&](float az, float w, float lo, float hi, uint32_t c) {
        const float r = R - 100 - 40 * layer;
        const V3 p = at(az, lo, r), q = at(az + w, lo, r), t = at(az + w, hi, r), u = at(az, hi, r);
        b.quad(p, q, t, u, -(p + t), rgba(c, GLOW));
    };
    auto neon = [&](float az, float dim) { return mix(mix(cups ? 0x3ee0ff : 0x55e6ff, cups ? 0xffc22e : 0xff7a3c, warmth(az)), 0x05060f, dim); };
    for (layer = 0; layer < 3; layer++) {
        const float tall = (layer == 0 ? 25.f : layer == 1 ? 16.f : 8.f) * (cups ? .62f : 1);
        for (float az = 3 * layer; az < 360 + 3 * layer;) {
            const float w = (layer == 2 ? 7 : 4) + 7 * rnd(), away = fabsf(sinf((az + w / 2) * D));  // lower towards the eclipse and the gate
            float h = tall * (.35f + .65f * rnd()) * (1.1f - .5f * away * away * away);
            if (!cups && fabsf(az + w / 2 - 90) < 17) h = fminf(h, 7.5f);  // the eclipse stays in view
            const int kind = int(rnd() * 5);
            if (!behind(az + w / 2) && layer == 0) { az += w; continue; }
            slab(az, w, -3, h * (kind == 1 ? .62f : 1));
            if (kind == 0) slab(az + w * .22f, w * .5f, h, h * 1.28f);                               // stepped top
            else if (kind == 1) { slab(az - w * .16f, w * 1.32f, h * .62f, h); light(az - w * .1f, w * 1.2f, h * .6f, h * .615f, neon(az, .45f)); }  // top-heavy
            else if (kind == 2) for (int i = 0; i < 3; i++) slab(az + w * (.08f + .35f * i), w * .14f, h, h * 1.16f);  // fins
            else if (kind == 3) { slab(az + w * .7f, w * .16f, h, h * 1.7f); light(az + w * .77f, .14f, h * 1.66f, h * 1.72f, 0xff3a4a); }           // a mast with a red lamp
            else if (h < 9) slab(az + w, 5, h * .55f, h * .82f);                                    // a bridge to the next
            if (layer < 2) {  // a slit of light down the face, and a few windows
                if (rnd() < .5f) light(az + w * (.15f + .6f * rnd()), .12f + .1f * layer, h * .25f, h * .93f, neon(az, .3f + .3f * rnd()));
                for (int i = 0; i < 2; i++) {
                    const float x = az + w * (.08f + .7f * rnd()), z = h * (.3f + .6f * rnd());
                    light(x, .3f + .6f * rnd(), z, z + .13f, neon(az, .5f + .25f * rnd()));
                }
            }
            az += w + (layer == 2 ? 2 + 7 * rnd() : 1.5f * rnd());
        }
    }
    if (!cups) {  // The gate behind the blue goal: two pylons and a lintel, with a beam into the dark
        layer = 1;
        const uint32_t core = rgba(0xe6fdff, GLOW);
        const float r = R - 150;
        b.fade(at(268.2f, 6, r), at(271.8f, 6, r), at(271, 78, r), at(269, 78, r), -at(270, 40, 1), 0x2f86a8, 0x04071a);
        b.quad(at(269.65f, 6, r - 5), at(270.35f, 6, r - 5), at(270.12f, 60, r - 5), at(269.88f, 60, r - 5), -at(270, 30, 1), core);
        layer = 2;
        for (float s : {-1.f, 1.f}) {
            slab(270 + (s > 0 ? 6.f : -13.f), 7, -3, 25);
            slab(270 + (s > 0 ? 11.f : -20.f), 9, -3, 15);
            light(270 + s * 6.3f - .15f, .3f, 1, 24.4f, 0x55e6ff);
            light(270 + s * 12.4f - .08f, .16f, 1, 24.4f, 0x2a7f9c);
        }
        slab(255, 30, 21, 27.5f);
        slab(262, 16, 27.5f, 30);
        light(263.8f, 12.4f, 20.6f, 21, 0x55e6ff);
    }
    auto recognizer = [&](float az, float el, float s, uint32_t c) {  // a patrol craft: an arch that hangs in the air
        layer = 2;
        slab(az - 3 * s, 6 * s, el + 2.6f * s, el + 3.7f * s);
        slab(az - 1.3f * s, 2.6f * s, el + 3.7f * s, el + 4.5f * s);
        for (float q : {-1.f, 1.f}) {
            slab(az + q * 2.3f * s - .7f * s, 1.4f * s, el, el + 2.6f * s);
            slab(az + q * 2.5f * s - 1.05f * s, 2.1f * s, el - .5f * s, el);
            light(az + q * 2.3f * s - .1f * s, .2f * s, el + .2f * s, el + 2.4f * s, c);
        }
        slab(az - 1.6f * s, 3.2f * s, el + 1.3f * s, el + 1.9f * s);
        light(az - 1.1f * s, 2.2f * s, el + 2.9f * s, el + 3.1f * s, c);
    };
    if (cups) recognizer(38, 23, 1.5f, 0xff5a3c); recognizer(cups ? 141 : 112, cups ? 27 : 17, 1.1f, 0xff5a3c); recognizer(cups ? 222 : 246, cups ? 25 : 16, 1.35f, 0x55e6ff);
    if (cups) recognizer(318, 21, 1.7f, 0x55e6ff);

    // The ground, seen from one unit up: concrete plates with traces between them
    auto G = [&](float x, float y) { return norm(V3(x, y, -1)) * (R - 45); };
    auto run = [&](float x0, float y0, float x1, float y1, float w, uint32_t c) {
        const float l = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)), nx = -(y1 - y0) / l * w, ny = (x1 - x0) / l * w;
        const V3 p = G(x0 - nx, y0 - ny), q = G(x1 - nx, y1 - ny), t = G(x1 + nx, y1 + ny), u = G(x0 + nx, y0 + ny);
        b.quad(p, q, t, u, -(p + t), rgba(c, GLOW));
    };
    for (int i = 0; i < 30; i++) {
        const float a = i * 2 * float(M_PI) / 30 + .05f * rnd();
        if (!behind(a / D)) continue;
        const bool x = fabsf(cosf(a)) > fabsf(sinf(a));  // buses leave along one axis and turn by 45 degrees
        const float sx = cosf(a) > 0 ? 1.f : -1.f, sy = sinf(a) > 0 ? 1.f : -1.f;
        const uint32_t c = mix(neon(a / D, .5f), 0x04061a, .25f * rnd());
        float px = 2.2f * cosf(a) * 1.4f, py = 2.2f * sinf(a) * 1.4f;
        for (int k = 0; k < 3; k++) {
            const float l = 1.5f + 2.6f * k * (.6f + rnd()), j = (.5f + rnd()) * (k + 1) * .7f, w = .022f + .012f * k;
            const float ex = px + (x ? sx * l : 0), ey = py + (x ? 0 : sy * l), fx = ex + sx * j, fy = ey + sy * j;
            run(px, py, ex, ey, w, c);
            run(ex, ey, fx, fy, w, c);
            px = fx; py = fy;
        }
        constexpr float s = .5f;  // a solder pad at each end
        b.quad(G(px - s, py), G(px, py - s), G(px + s, py), G(px, py + s), -G(px, py), rgba(c, GLOW));
    }
    l.sky = b.endReversed();

    // The drop below the arena: its outline again and again, wider and dimmer with depth,
    // over a far grid. Stored at a quarter of its size.
    b.begin(1);
    std::vector<V3> edge, top;
    floorOutline(edge, top);
    edge = fewer(edge, 60);  // nobody can tell from up here
    const V3 UP(0, 0, 1);
    {
        const float G = 7600, Z = -1500;
        for (int k = -7; k <= 7; k++) {
            const float x = k * G / 7;
            const uint32_t c = rgba(0x16234e, GLOW);
            b.quad({x - 5, -G, Z}, {x + 5, -G, Z}, {x + 5, G, Z}, {x - 5, G, Z}, UP, c);
            b.quad({-G, x - 5, Z}, {G, x - 5, Z}, {G, x + 5, Z}, {-G, x + 5, Z}, UP, c);
        }
    }
    static const struct { float z, grow, w; uint32_t c[2]; } STEP[] = {{-1150, 1.95f, 24, {0x2a4ab8, 0x7a2f9a}}, {-720, 1.6f, 20, {0x2f6fdc, 0xa03a9e}},
                                                                       {-380, 1.32f, 16, {0x38a0f0, 0xd2479e}}, {-120, 1.12f, 13, {NEON[0], NEON[1]}}};
    static const uint32_t STEP2[4][2] = {{0x4a2ab0, 0x8a2f3a}, {0x6a3ad8, 0xb8441a}, {0x3ea0ff, 0xf07a20}, {NEON[0], NEON[1]}};
    for (auto& s : STEP)
        for (size_t i = 0; i < edge.size(); i++) {
            const V3 p = edge[i] * (.25f * s.grow), q = edge[(i + 1) % edge.size()] * (.25f * s.grow), z(0, 0, s.z);
            const V3 po = p + norm(p) * s.w, qo = q + norm(q) * s.w;
            const uint32_t c = rgba((cups ? STEP2[&s - STEP] : s.c)[p.y + q.y > 0], GLOW);
            b.quad(p + z, q + z, qo + z, po + z, UP, c);
            b.quad(p + z, q + z, q + z + V3(0, 0, s.w), p + z + V3(0, 0, s.w), p + q, c);
        }
    l.abyss = b.endReversed();
}

// Two creatures out of an old arcade game, 11 by 8 pixels. `at` lays them down in the world
template <class F> void creature(MeshBuilder& b, int which, float size, F at, V3 out, uint32_t col, uint32_t crown = 0) {
    static constexpr uint16_t ROWS[2][8] = {{0x104, 0x088, 0x1fc, 0x376, 0x7ff, 0x5fd, 0x505, 0x0d8}, {0x401, 0x603, 0x7ff, 0x673, 0x673, 0x7ff, 0x3fe, 0x2aa}};
    for (int r = 0; r < 8; r++)
        for (int k = 0; k < 11;) {  // neighbours in a row are one piece
            if (!(ROWS[which][r] >> k & 1)) { k++; continue; }
            const int from = k;
            while (k < 11 && ROWS[which][r] >> k & 1) k++;
            const float x0 = (from - 5.5f) * size, x1 = (k - 5.5f) * size, y0 = (3 - r) * size, y1 = y0 + size;
            b.quad(at(x0, y0), at(x1, y0), at(x1, y1), at(x0, y1), out, crown && r < 3 ? crown : col);
        }
}

// The floor is laid out round the two goalkeepers' boxes: tiles in rings that follow their edges, one after the other up to the
// halfway line. Calls f with each piece of the floor that lies between `from` and `to` outside the box at that end
constexpr float FLOOR_RING = 545;
constexpr int FLOOR_RINGS = 8;
template <class F> void boxRing(const std::vector<V3>& floor, int half, float from, float to, F f) {
    const float s = half ? 1.f : -1.f;
    for (const arcade::BoxEdge& e : arcade::BOX) {
        auto poly = floor;
        clipHalf(poly, s, 0);
        const float a = e.a, b = -s * e.b, c = e.b * field::Y + e.c;
        clipLine(poly, a, b, c - from);
        clipLine(poly, -a, -b, to - c);
        for (const arcade::BoxEdge& o : arcade::BOX)  // each edge has the part that is the furthest outside of it
            if (&o != &e) clipLine(poly, a - o.a, b + s * o.b, c - o.b * field::Y - o.c);
        if (poly.size() > 2) f(poly);
    }
}
void floorTiles(MeshBuilder& b, const std::vector<V3>& edge, int arena) {
    using namespace field;
    const V3 UP(0, 0, 1);
    static constexpr uint32_t TILE[2][2][3] = {{{0x102676, 0x15338f, 0x0d1f66}, {0x5a187a, 0x6e2292, 0x4c1268}}, {{0x222070, 0x2d2b8c, 0x1b195c}, {0x4c1834, 0x64223f, 0x3f122b}}};
    static constexpr uint32_t BOX_TILE[2][2] = {{0x225aa4, 0x2e78b8}, {0x843d6c, 0x9f5562}};
    for (int half = 0; half < 2; half++) {
        const float s = half ? 1.f : -1.f;
        for (int k = 0; k < FLOOR_RINGS + 2; k++)
            boxRing(edge, half, k * FLOOR_RING, (k + 1) * FLOOR_RING, [&](const std::vector<V3>& poly) { b.fan(poly, UP, rgba(TILE[arena][half][k % 3])); });
        // The box itself has stripes that spread towards the back
        constexpr int STRIPES = 18;
        auto box = edge;
        for (const arcade::BoxEdge& e : arcade::BOX) clipLine(box, -e.a, s * e.b, -e.b * Y - e.c);
        b.fan(box, UP, rgba(BOX_TILE[half][0]));
        for (int k = 1; k < STRIPES; k += 2) {
            auto poly = box;
            for (int q = 0; q < 2; q++) {  // along the line from the front to the widest point, at `t` of the way across
                const float t = -1 + 2.f * (k + q) / STRIPES, keep = q ? -1 : 1;
                if (t >= 1) continue;
                const V3 p(t * arcade::KEEP_X, s * (Y - arcade::KEEP_DEPTH), 0), d = V3(t * 2440, s * (Y - 1000), 0) - p, n = V3(d.y, -d.x, 0) * (s * keep);
                clipLine(poly, n.x, n.y, -dot(n, p));
            }
            b.fan(poly, UP, rgba(BOX_TILE[half][1]));
        }
        b.quad({-GOAL_X, s * (Y - RAMP_POST), 0}, {GOAL_X, s * (Y - RAMP_POST), 0}, {GOAL_X, s * Y, 0}, {-GOAL_X, s * Y, 0}, UP, rgba(BOX_TILE[half][0]));
    }
}
// Dark lanes along the lines of boost from box to box, with a socket for every pad and bumper
void floorPaths(MeshBuilder& b, const std::vector<V3>& edge, int arena) {
    using namespace field;
    const V3 UP(0, 0, 1);
    static constexpr uint32_t LANE[2][2] = {{0x0a1650, 0x360d50}, {0x15134a, 0x33101f}}, SIDE[2][2] = {{0x2fb58e, 0x9a6ad0}, {0x4a9ad0, 0xd08a3a}};
    static constexpr float MAIN[][2] = {{1540, 4500}, {1891, 3820}, {2155, 3320}, {2250, 2800}, {2155, 2280}, {1892, 1780}, {930, 760}, {476, 380}, {476, 0}},
                           WING[][2] = {{2155, 2280}, {2650, 1450}, {2940, 1000}, {3000, 450}, {3000, 0}};
    // Straight from socket to socket: those cover the corners. Its bright sides are what a narrower lane on top leaves of it
    auto lane = [&](const float (*p)[2], int n, float sx, float sy, float half, uint32_t c) {
        for (int i = 0; i + 1 < n; i++) {
            const V3 u(p[i][0] * sx, p[i][1] * sy, 0), v(p[i + 1][0] * sx, p[i + 1][1] * sy, 0), d = norm(v - u), e = V3(-d.y, d.x, 0) * half;
            b.quad(u - e, v - e, v + e, u + e, UP, c);
        }
    };
    auto disc = [&](V3 o, float r, int n, uint32_t c) {
        std::vector<V3> p;
        for (int i = 0; i < n; i++) { const float a = (i + .5f) * 2 * float(M_PI) / n; p.push_back(o + V3(cosf(a) * r, sinf(a) * r, 0)); }
        b.fan(p, UP, c);
    };
    for (float sx : {-1.f, 1.f})
        for (float sy : {-1.f, 1.f}) {
            const int h = sy > 0;
            const uint32_t fill = rgba(LANE[arena][h]), rim = rgba(SIDE[arena][h], GLOW);
            for (bool in : {false, true}) {
                lane(MAIN, 9, sx, sy, in ? 118 : 132, in ? fill : rim);
                lane(WING, 5, sx, sy, in ? 118 : 132, in ? fill : rim);
            }
        }
    for (int i = 0; i < WALL_PADS; i++) {
        const V3 p = arcade::padSpot(i), o(p.x, p.y, 0);
        const int h = p.y > 0;
        const float r = i < 8 ? 255 : 165;
        const int n = i < 8 ? 8 : 6;
        disc(o, r, n, rgba(SIDE[arena][h], GLOW));
        disc(o, r - 14, n, rgba(LANE[arena][h]));
    }
    for (int i = arcade::WALL_BUMPERS; i < arcade::BUMPERS; i++) {
        const V3 o = arcade::bumperPos(i);
        const int h = o.y > 0;
        disc(o, 420, 12, rgba(NEON[h], GLOW));
        disc(o, 404, 12, rgba(LANE[arena][h]));
    }
}
// The parts of the first arena's walls and ceiling that you can see through. Calls f with each one, the way it faces and its half of the field
constexpr float WINDOW_LOW = 680;
template <class F> void gridWindows(F f) {
    using namespace field;
    constexpr float TOP = H - RAMP_TOP - 60, CUT = 170;
    for (int half = 0; half < 2; half++) {
        const float m = half ? 1.f : -1.f;
        for (float s : {-1.f, 1.f}) {
            for (float y0 : {847.f, 4147.f}) {  // in the side walls
                const float y1 = y0 < FLAT ? FLAT - 22 : y0 + 781;
                std::vector<V3> p;
                for (auto& c : {V3(y0 + CUT, WINDOW_LOW, 0), V3(y1, WINDOW_LOW, 0), V3(y1, TOP - CUT, 0), V3(y1 - CUT, TOP, 0), V3(y0, TOP, 0), V3(y0, WINDOW_LOW + CUT, 0)}) p.push_back({s * halfWidth(c.x), m * c.x, c.y});
                f(p, V3(-s, 0, 0), half);
            }
            {  // in the corners
                const V3 o(s * (CORNER / 2 - 1080), m * (CORNER / 2 + 1080), 0), along = V3(s, -m, 0) * sqrtf(.5f);
                std::vector<V3> p;
                for (auto& c : {V3(-330, 470, 0), V3(330, 470, 0), V3(330, TOP - CUT, 0), V3(330 - CUT, TOP, 0), V3(CUT - 330, TOP, 0), V3(-330, TOP - CUT, 0)}) p.push_back(o + along * c.x + V3(0, 0, c.y));
                f(p, V3(-s, -m, 0), half);
            }
            // and overhead, by the outer row of slabs
            std::vector<V3> p;
            for (auto& c : {V3(2480, 1740, 0), V3(3000, 1740, 0), V3(3000, 3030, 0), V3(2830, 3200, 0), V3(2480, 3200, 0)}) p.push_back({s * c.x, m * c.y, H});
            f(p, V3(0, 0, -1), half);
        }
        for (auto& q : {std::array<float, 3>{1000, 1740, 2500}, {700, 3400, 4860}}) {  // across the middle
            std::vector<V3> p;
            for (auto& c : {V3(-q[0] + CUT, q[1], 0), V3(q[0] - CUT, q[1], 0), V3(q[0], q[1] + CUT, 0), V3(q[0], q[2] - CUT, 0), V3(q[0] - CUT, q[2], 0), V3(-q[0] + CUT, q[2], 0), V3(-q[0], q[2] - CUT, 0), V3(-q[0], q[1] + CUT, 0)})
                p.push_back({c.x, m * c.y, H});
            f(p, V3(0, 0, -1), half);
        }
        std::vector<V3> p;  // half of the figure over the centre circle
        for (int i = 0; i < 4; i++) p.push_back({cosf(i * float(M_PI) / 3) * 620, m * sinf(i * float(M_PI) / 3) * 620, H});
        f(p, V3(0, 0, -1), half);
    }
}
// Inside the grid: panels, light bars in pairs and yellow marks along the side walls, and slabs, long bars and hatches on the ceiling
void gridWalls(MeshBuilder& b) {
    using namespace field;
    static constexpr uint32_t PANEL[2][2] = {{0x1f4350, 0x122a35}, {0x46283f, 0x2b1a2b}}, SLAB[2][2] = {{0x1a3642, 0x294f5e}, {0x35202f, 0x553248}}, LAMP[2] = {0xaefcff, 0xffd9a6};
    constexpr float LOW = RAMP + 45, HIGH = H - RAMP_TOP - 60, YELLOW_Z = RAMP + 14;
    for (int s : {-1, 1})
        for (int m : {-1, 1}) {
            const int h = m > 0;
            auto P = [&](float y, float z) { return V3(s * halfWidth(y), m * y, z); };
            auto box = [&](float y0, float y1, float z0, float z1, uint32_t low, uint32_t high) { b.fade(P(y0, z0), P(y1, z0), P(y1, z1), P(y0, z1), V3(-s, 0, 0), low, high); };
            static constexpr float SEAM[] = {0, 825, 1650, FLAT, 3300, 4125, 4950, 5460};
            for (int i = 0; i < 7; i++) {  // the panels lean on a dark wall. Some have a cut corner, and three only reach up to a window
                const float y0 = SEAM[i] + 22, y1 = SEAM[i + 1] - 22, cut = 190;
                const uint32_t low = PANEL[h][0], high = PANEL[h][1];
                if (i == 1 || i == 2 || i == 5) box(y0, y1, LOW, WINDOW_LOW - 30, low, mix(low, high, .3f));
                else if (i & 1) { box(y0, y1, LOW, HIGH - cut, low, high); box(y0, y1 - cut, HIGH - cut, HIGH, high, high); b.fade(P(y1 - cut, HIGH - cut), P(y1, HIGH - cut), P(y1 - cut, HIGH), P(y1 - cut, HIGH), V3(-s, 0, 0), high, high); }
                else box(y0, y1, LOW, HIGH, low, high);
            }
            const uint32_t bar = LAMP[h], glow = mix(NEON[h], PANEL[h][0], .55f);
            for (int i = 0; i < 6; i++) {  // pairs of bars with a square lamp between
                if (i == 3) continue;  // a bumper is there
                const float from = i * 825 + (i == 4 ? 200 : 100), to = i * 825 + 725;
                box(from - 22, to + 22, 372, 562, glow, glow);
                for (float z : {394.f, 488.f}) { box(from, to - 150, z, z + 52, bar, bar); box(to - 110, to, z - 8, z + 60, bar, bar); }
                box(from, to, 456, 478, PANEL[h][1], PANEL[h][1]);
            }
            for (int i = 0; i < 13; i++) box(i * 412.5f + 120, i * 412.5f + 290, YELLOW_Z, YELLOW_Z + 24, 0xffd21e, 0xffd21e);
            // The ceiling
            auto roof = [&](float x0, float x1, float y0, float y1, uint32_t c) { b.quad({s * x0, m * y0, H}, {s * x1, m * y0, H}, {s * x1, m * y1, H}, {s * x0, m * y1, H}, V3(0, 0, -1), rgba(c, GLOW)); };
            static constexpr float SLABS[][5] = {{1000, 1560, 60, 700, 0}, {1640, 3000, 260, 800, 1}, {1640, 2300, 880, 1560, 0}, {2380, 3000, 880, 1560, 0}, {1080, 1560, 1740, 3200, 0},
                                                 {0, 1000, 2580, 3200, 0}, {780, 1560, 3400, 4100, 1}, {2480, 2860, 3400, 4860, 1}, {0, 900, 5040, 5900, 1}};
            for (auto& q : SLABS) roof(q[0], q[1], q[2], q[3], SLAB[h][int(q[4])]);
            roof(1582, 1622, 60, 1560, bar); roof(1582, 1622, 1740, 3200, bar); roof(1582, 1622, 3400, 4860, bar);
            roof(2560, 2920, 340, 420, bar); roof(2560, 2920, 480, 560, bar);
            roof(900, 1440, 3560, 3940, mix(bar, SLAB[h][1], .55f));
        }
    gridWindows([&](const std::vector<V3>& poly, V3 in, int half) {  // their frames
        V3 mid;
        for (V3 p : poly) mid += p * (1.f / poly.size());
        for (size_t i = 0; i < poly.size(); i++) {
            const V3 p = poly[i], q = poly[(i + 1) % poly.size()], u = norm(mid - p) * 22, v = norm(mid - q) * 22;
            b.quad(p, q, q + v, p + u, in, rgba(NEON[half], GLOW));
        }
    });
}
void buildLand(MeshBuilder& b, Land& l, int arena) {
    using namespace field;
    const V3 UP(0, 0, 1);
    {
        ArenaMesh m;
        buildArena(m, false);
        auto add = [&](int goal) {  // 0 or 1 for that goal's net, 2 for the glass walls, -1 for the rest
            for (auto& t : m.tris) {
                V3 p = m.verts[t.a], q = m.verts[t.b], r = m.verts[t.c];
                const bool ends = fminf(fminf(fabsf(p.y), fabsf(q.y)), fabsf(r.y)) > Y - 360;  // the walls round the goals stay clear
                const bool solid = !arena && (t.surf == S_TOP || (t.surf == S_WALL && !ends));
                if (t.surf == S_TOP && !solid) continue;  // open to the sky
                if ((t.surf == S_NET ? int(p.y + q.y + r.y > 0) : t.surf == S_WALL && !solid ? 2 : -1) != goal) continue;
                if (solid) {
                    const V3 o = V3(0, 0, H / 2) - (p + q + r) * (1 / 3.f);
                    const uint32_t c = p.y + q.y + r.y < 0 ? 0x0c1c26 : 0x1e1220;
                    const float h = fmaxf(fmaxf(p.z, q.z), r.z) / H;  // the same for both halves of a piece
                    b.tri(p, q, r, o, rgba(mix(c, 0x05080c, h > .8f ? .5f : 0), GLOW));
                    continue;
                }
                b.tri(p, q, r, cross(q - p, r - p), shadeOf(t, (p + q + r) * (1 / 3.f), arena));
            }
        };
        for (int i = 0; i < 2; i++) {
            const float s = i ? 1.f : -1.f;
            b.begin(1);
            add(i);
            l.nets[i] = b.endStill();
            b.begin(1);
            b.quad({-GOAL_X, s * Y, 0}, {GOAL_X, s * Y, 0}, {GOAL_X, s * GOAL_Y, 0}, {-GOAL_X, s * GOAL_Y, 0}, UP,
                   i ? rgba(0xe06416) : rgba(0x2458c8));
            // Light strips round the net, a little inside it
            std::vector<V3> strips;
            goalLines(strips, i, 9);
            for (size_t k = 0; k < strips.size(); k += 4)
                b.quad(strips[k], strips[k + 1], strips[k + 2], strips[k + 3], V3(0, s * (Y + 440), GOAL_Z / 2) - (strips[k] + strips[k + 2]) * .5f, rgba(NEON[i], GLOW));
            l.goals[i] = b.endStill();
        }
        b.begin(1);
        const size_t walls = b.out.size();
        add(-1);
        b.gather(walls);
        std::vector<V3> edge, top;
        floorOutline(edge, top);
        floorTiles(b, edge, arena);
        for (int i = 0; i < 2 && !arena; i++) {
            auto poly = fewer(top, 1);
            clipHalf(poly, i ? 1.f : -1.f, 0);
            b.fan(poly, V3(0, 0, -1), rgba(i ? 0x150d17 : 0x0a141c, GLOW));
        }
        l.shell = b.endStill();
        b.begin(1);
        if (!arena) gridWindows([&](const std::vector<V3>& p, V3 in, int half) { b.fan(p, in, rgba(half ? 0x9a4a86 : 0x2f86b8, GLOW)); });
        l.windows = b.endStill();
        b.begin(1);
        add(2);
        l.glass = b.endStill();
    }
    buildSky(b, l, arena);
    {  // Painted lines, over a grid of light
        b.begin(1);
        std::vector<V3> edge, top, wall;
        floorOutline(edge, top);
        edge = fewer(edge, 1);
        if (!arena) gridWalls(b);
        roofPlates(wall, arena);
        for (size_t i = 0; i < wall.size(); i += 4) {
            const V3 mid = (wall[i] + wall[i + 2]) * .5f;
            static constexpr uint32_t PLATE[2][2] = {{0x0a1a46, 0x2a0e3c}, {0x2b2490, 0x6a2440}};
            b.quad(wall[i], wall[i + 1], wall[i + 2], wall[i + 3], V3(0, 0, H / 2) - mid, rgba(mix(PLATE[arena][mid.y > 0], 0x05060f, mid.z > H - 250 ? .35f : 0), GLOW));
        }
        // Each light is a wide dim band with a bright core, so it reads as a glow without any blending
        for (int pass = 0; pass < 2; pass++) {
            const float w = pass ? 5 : 15;
            const uint32_t dim[2] = {arena ? 0x5a4af0u : 0x2a78eau, arena ? 0xe0582au : 0xd2479eu}, wallDim[2] = {arena ? 0x6a5ae8u : 0x3f6fe0u, arena ? 0xb8543au : 0xa8509eu};
            for (int half = 0; half < 2; half++)
                for (int k = 0; k <= FLOOR_RINGS; k++)  // between the tiles, and round the box
                    boxRing(edge, half, k * FLOOR_RING - w * (k ? 1 : 2), k * FLOOR_RING + w, [&](const std::vector<V3>& poly) { b.fan(poly, UP, rgba(pass ? NEON[half] : dim[half], GLOW)); });
            wall.clear();
            wallLines(wall, w, arena, !pass);
            const size_t from = b.out.size();
            for (size_t i = 0; i < wall.size(); i += 4) {
                V3 mid = (wall[i] + wall[i + 2]) * .5f;
                b.quad(wall[i], wall[i + 1], wall[i + 2], wall[i + 3], V3(0, 0, H / 2) - mid, rgba(pass ? NEON[mid.y > 0] : wallDim[mid.y > 0], GLOW));
            }
            b.gather(from);
        }
        floorPaths(b, edge, arena);
        auto line = [&](float x0, float y0, float x1, float y1, uint32_t c) { b.quad({x0, y0, 0}, {x1, y0, 0}, {x1, y1, 0}, {x0, y1, 0}, UP, c); };
        const uint32_t w = rgba(C_WHITE, GLOW);
        for (float s : {-1.f, 1.f}) {
            boxRing(edge, s > 0, -735, -700, [&](const std::vector<V3>& poly) { b.fan(poly, UP, rgba(NEON[s > 0], GLOW)); });
            line(-GOAL_X, s * (Y - 30), GOAL_X, s * (Y + 10), w);
        }
        if (arena) creature(b, 0, 68, [](float x, float y) { return V3(x, y, 0); }, UP, rgba(0x7a3a9c));
        line(-(X - RAMP - 17), -20, X - RAMP - 17, 20, w);
        const int SEG = 24;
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
        l.decals = b.endStill();
    }
    if (arena)
        for (int i = 0; i < 2; i++) {  // the creatures that float about outside
            b.begin(1);
            for (float s : {-1.f, 1.f}) creature(b, i, 90, [&](float x, float z) { return V3(s * 12, x, z); }, V3(s, 0, 0), rgba(i ? 0xff4fc0 : 0x3ee0ff, GLOW), rgba(i ? 0x4ff0e0 : 0xffc22e, GLOW));
            l.creature[i] = b.end();
        }
}
// A target, for the orange end: one plate of a turtle's shell, made of light. Cells of about one size fill it, each with a thin bright
// edge and a haze that thins out towards its middle. It is added to what is behind it, so its greys say how bright each part is.
// The cells are in PLATE_WAVES groups, which brighten one after the other
void buildPlate(MeshBuilder& b, int which) {
    const arcade::Plate& t = arcade::PLATE[which == 1];
    const float flip = which == 0 ? -1.f : 1.f;
    std::vector<V3> rim, in;  // flat: x across, y up
    for (int i = 0; i < t.n; i++) rim.push_back({t.p[i][0] * flip, t.p[i][1], 0});
    if (flip < 0) std::reverse(rim.begin(), rim.end());
    const int n = t.n;
    constexpr float RIM = 46, SCUTE = 430, LINE = 14;
    auto edgeOf = [&](int i, V3& p, V3& nrm) { p = rim[i]; const V3 d = norm(rim[(i + 1) % n] - p); nrm = {d.y, -d.x, 0}; };  // clockwise: this points in
    auto inset = [&](float by) {  // where the edges on either side meet once both have moved in
        std::vector<V3> o;
        for (int i = 0; i < n; i++) {
            V3 p, a, q, c;
            edgeOf((i + n - 1) % n, q, c);
            edgeOf(i, p, a);
            o.push_back(rim[i] + (a + c) * (by / (1 + dot(a, c))));
        }
        return o;
    };
    in = inset(RIM);
    struct Flat { V3 p[3]; float light[3]; };
    std::vector<Flat> all[PLATE_WAVES];
    auto strip = [&](std::vector<Flat>& to, V3 p, V3 q, V3 u, V3 v, float outer, float inner) {
        to.push_back({{p, q, v}, {outer, outer, inner}});
        to.push_back({{p, v, u}, {outer, inner, inner}});
    };
    const std::vector<V3> line = inset(16), fade = inset(120);
    for (int i = 0; i < n; i++) {  // the outline, and its glow
        const int k = (i + 1) % n;
        const int parts = std::max(1, int(len(rim[k] - rim[i]) / 600));  // so that it can bend with the wall
        for (int j = 0; j < parts; j++) {
            const float a = float(j) / parts, c = float(j + 1) / parts;
            strip(all[0], lerp(rim[i], rim[k], a), lerp(rim[i], rim[k], c), lerp(line[i], line[k], a), lerp(line[i], line[k], c), 1, 1);
            strip(all[0], lerp(line[i], line[k], a), lerp(line[i], line[k], c), lerp(fade[i], fade[k], a), lerp(fade[i], fade[k], c), .3f, 0);
        }
    }
    // Cells: the parts nearest to each of some points, which move to the middle of theirs until all are about as big
    std::vector<V3> at;
    std::vector<std::vector<V3>> cell;
    for (int row = 0; row < 8; row++)
        for (int k = -9; k <= 9; k++) {
            const V3 p((which == 1 ? 0 : flip * 1150) + (k + (row & 1) * .5f) * SCUTE, 200 + row * SCUTE * .87f, 0);
            bool ok = true;
            for (int i = 0; i < n; i++) { V3 e, a; edgeOf(i, e, a); ok &= dot(p - e, a) > 132; }
            if (ok) at.push_back(p);
        }
    for (int turn = 0; turn < 14; turn++) {
        cell.assign(at.size(), in);
        for (size_t i = 0; i < at.size(); i++) {
            for (size_t j = 0; j < at.size(); j++) {
                if (i == j) continue;
                const V3 d = at[i] - at[j], m = (at[i] + at[j]) * .5f;
                clipLine(cell[i], d.x, d.y, -dot(d, m));
            }
            V3 sum;
            float area = 0;
            for (size_t k = 2; k < cell[i].size(); k++) {
                const V3 a = cell[i][k - 1] - cell[i][0], c = cell[i][k] - cell[i][0];
                const float w = fabsf(a.x * c.y - a.y * c.x);
                sum += (cell[i][0] * 3 + a + c) * (w / 3);
                area += w;
            }
            if (area > 0) at[i] = sum * (1 / area);
        }
    }
    for (size_t i = 0; i < cell.size(); i++) {
        std::vector<Flat>& to = all[i % PLATE_WAVES];
        for (size_t k = 0; k < cell[i].size(); k++) {
            const V3 p = cell[i][k] - at[i], q = cell[i][(k + 1) % cell[i].size()] - at[i];
            const float a = .93f, c = a - LINE / 200;
            strip(to, at[i] + p * a, at[i] + q * a, at[i] + p * c, at[i] + q * c, 1, 1);
            to.push_back({{at[i] + p * c, at[i] + q * c, at[i]}, {.36f, .36f, .05f}});
        }
    }
    std::vector<V3> flat;
    for (const auto& a : all) for (const Flat& f : a) for (V3 p : f.p) flat.push_back({p.x, 0, p.y});
    const std::vector<V3> whole = ontoWall(flat);
    const V3* on = whole.data();
    for (int w = 0; w < PLATE_WAVES; w++, on += 3 * all[w - 1].size()) {
        b.begin(1);
        for (size_t i = 0; i < all[w].size(); i++) {
            const size_t from = b.out.size();
            b.tri(on[i * 3], on[i * 3 + 1], on[i * 3 + 2], {0, -1, 0}, 0);
            for (size_t k = from; k < b.out.size(); k++) {
                float light = 0, near = 1e9f;
                for (int c = 0; c < 3; c++) { const float d = len(V3(b.out[k].x, b.out[k].y, b.out[k].z) - on[i * 3 + c]); if (d < near) { near = d; light = all[w][i].light[c]; } }
                const uint32_t g = uint32_t(255 * light);
                b.out[k].c = rgba(g << 16 | g << 8 | g, 0);
                b.out[k].nw = 127;
            }
        }
        mPlate[which][w] = b.end();
    }
}
void buildModels(MeshBuilder& b) {
    const V3 UP(0, 0, 1);
    for (int i = 0; i < arcade::TARGETS; i++) buildPlate(b, i);
    for (bool far : {false, true}) {
        using namespace arcade;
        const int K = far ? 8 : 16;
        const uint32_t tinted = rgba(C_WHITE, 0);
        auto at = [&](float r, int k, float up) { const float a = 2 * float(M_PI) * k / K; return V3(cosf(a) * r, sinf(a) * r, up); };
        auto high = [](float r) { return BUMPER_RISE * (1 - r * r / (BUMPER_R * BUMPER_R)); };
        // A bumper: only light, added to what is behind it, so its greys say how bright each part is. A bright rim, a haze that thins
        // out inwards, a second ring, spokes that show it turning, and a small eye
        b.begin(8);
        auto ring = [&](float r0, float r1, float in, float out, int from, int to) {
            const size_t first = b.out.size();
            for (int k = from; k < to; k++) b.quad(at(r0, k, high(r0)), at(r0, k + 1, high(r0)), at(r1, k + 1, high(r1)), at(r1, k, high(r1)), UP, tinted);
            for (size_t i = first; i < b.out.size(); i++) {
                const uint32_t g = uint32_t(255 * (hypotf(b.out[i].x, b.out[i].y) / 8 > (r0 + r1) / 2 ? out : in));
                b.out[i].c = rgba(g << 16 | g << 8 | g, 0);
            }
        };
        const float R = BUMPER_R, E = R * BUMPER_RIM;
        ring(E - (far ? 17 : 11), E, 1, 1, 0, K);
        ring(R * .5f, E - 18, .05f, .5f, 0, K);
        ring(R * .56f, R * (far ? .64f : .6f), .75f, .75f, 0, K);
        for (int k = 0; k < K; k += K / 4) ring(R * .66f, R * .94f, .2f, .75f, k, k + 1);
        if (!far) for (int k = 0; k < K; k += 2) ring(R * .36f, R * .4f, .6f, .6f, k, k + 1);
        ring(R * .02f, R * .15f, .9f, .25f, 0, K);
        (far ? mHoloFar : mHolo) = b.end();
    }
    {  // Ball: a twice-divided icosahedron. Its shader does the rest
        b.begin(1 / BALL_SCALE);
        const float g = 1.618034f, R = 91.25f;
        const V3 v[12] = {{-1, g, 0}, {1, g, 0}, {-1, -g, 0}, {1, -g, 0}, {0, -1, g}, {0, 1, g}, {0, -1, -g}, {0, 1, -g}, {g, 0, -1}, {g, 0, 1}, {-g, 0, -1}, {-g, 0, 1}};
        const uint8_t f[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                                  {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
        struct Div {
            MeshBuilder& b; float R;
            void go(V3 a, V3 c, V3 d, int n) {
                if (n) {
                    V3 ac = norm(a + c), cd = norm(c + d), da = norm(d + a);
                    go(a, ac, da, n - 1); go(c, cd, ac, n - 1); go(d, da, cd, n - 1); go(ac, cd, da, n - 1);
                    return;
                }
                b.tri(a * R, c * R, d * R, a, 0);
            }
        } div{b, R};
        for (auto& t : f) div.go(norm(v[t[0]]), norm(v[t[1]]), norm(v[t[2]]), 2);
        for (size_t i = b.start; i < b.out.size(); i++) b.out[i].nw = 127;  // its shader needs no normals
        mBall = b.end();
    }
    {
        b.begin(1 / CAR_SCALE);
        // A battery with three full cells, standing up
        constexpr float R = 33, TOP = 50, CAP = 13;
        auto side = [&](float r, float z0, float z1, uint32_t c) {
            const V3 a[4] = {{r, r, 0}, {-r, r, 0}, {-r, -r, 0}, {r, -r, 0}};
            for (int i = 0; i < 4; i++) {
                const V3 p = a[i], q = a[(i + 1) & 3];
                b.quad(p + V3(0, 0, z0), q + V3(0, 0, z0), q + V3(0, 0, z1), p + V3(0, 0, z1), p + q, c);
            }
        };
        auto lid = [&](float r, float z, float up) { b.quad({r, r, z}, {-r, r, z}, {-r, -r, z}, {r, -r, z}, {0, 0, up}, rgba(C_WHITE)); };
        static constexpr float Z[8] = {-58, -49, -23, -17, 9, 15, 41, TOP};  // white, then cells with a gap between them, then white
        for (int i = 0; i < 7; i++) side(R, Z[i], Z[i + 1], i == 0 || i == 6 ? rgba(C_WHITE) : i & 1 ? rgba(C_CHARGE) : rgba(C_INK));
        lid(R, -58, -1);
        lid(R, TOP, 1);
        side(CAP, TOP, 62, rgba(C_WHITE));
        lid(CAP, 62, 1);
        mBattery = b.withEdge(b.endOutlined());
    }
    buildWheel(b);
    for (Mesh* m : {&mHoop, &mHoopFar}) {
        b.begin(1 / CAR_SCALE);
        buildHoop(b, m == &mHoop ? 18 : 9);
        *m = b.end();
    }
    buildFlame(b);
    for (int level = 0; level < VEHICLE_LEVELS; level++) for (int i = 0; i < NUM_BODIES; i++) mBody[level][i] = buildCar(b, i, level);
}

// ---- Drawing --------------------------------------------------------------
M4 viewProj;

void bindModels(GLuint vb, GLuint ib, size_t looks) {
    glBindBuffer(GL_ARRAY_BUFFER, vb);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
    for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, sizeof(Place), (void*)0);
    glVertexAttribPointer(3, 3, GL_BYTE, GL_TRUE, sizeof(Place), (void*)6);
    glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(Look), (void*)looks);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Look), (void*)(looks + 4));
}
Flare flare;  // for the arena alone
void bindStatic() { bindModels(vbStatic, ibStatic, looks); uFlare.set(0, 0, 0, 0); }
void bindLand() {
    bindModels(vbLand, ibLand, landLooks);
    const float k = flare.power / 255;
    uFlare.set((flare.color >> 16 & 255) * k, (flare.color >> 8 & 255) * k, (flare.color & 255) * k, flare.much);
    if (flare.much > 0) glUniform2f(uZone, flare.slope, flare.from);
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
void rgb3(Told& u, uint32_t c, float a) { u.set((c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, a); }

void draw(const Mesh& m, V3 pos, const Basis& r, float scale, uint32_t tint, float outline = 0, float ambient = .62f, float sun = .5f, uint32_t ink = C_INK) {
    M4 mvp = mul(viewProj, model(pos, r, scale));
    glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp.m);
    if (outline > 0) {
        uK.set(1, 0, outline / scale, 0);
        rgb3(uOver, ink, 1);
        glCullFace(GL_FRONT);
        glDrawElements(GL_TRIANGLES, m.ink, GL_UNSIGNED_SHORT, (void*)(size_t(m.edge) * 2));
        glCullFace(GL_BACK);
        rgb3(uOver, 0, 0);
    }
    if (sun) glUniform3f(uL, dot(SUN, r.f), dot(SUN, r.r), dot(SUN, r.u));
    uK.set(ambient, sun, 0, 0);
    rgb3(uTint, tint, 1);
    if (!m.parts) { glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_SHORT, (void*)(size_t(m.first) * 2)); return; }
    // A gap this short costs less to draw than another call does. No part's place is turned, only moved and scaled
    constexpr int GAP = 220;
    int from = -1, to = 0;
    for (int i = m.part; i < m.part + m.parts; i++) {
        const Piece& p = land.parts[i];
        if (!seen(pos + p.mid * scale, p.reach * scale)) continue;
        if (from >= 0 && p.first - to > GAP) { glDrawElements(GL_TRIANGLES, to - from, GL_UNSIGNED_SHORT, (void*)(size_t(from) * 2)); from = -1; }
        if (from < 0) from = p.first;
        to = p.first + p.count;
    }
    if (from >= 0) glDrawElements(GL_TRIANGLES, to - from, GL_UNSIGNED_SHORT, (void*)(size_t(from) * 2));
}

void drawBall(V3 at, const Basis& r, const Camera& cam, uint32_t hue, float time, float size = 1, bool plain = false) {
    const BallProgram& b = pBall[plain];
    const M4 mvp = mul(viewProj, model(at, r, BALL_SCALE * size));
    const V3 e = (cam.pos - at) * (1 / (91.25f * size));
    glUseProgram(b.p);
    glUniformMatrix4fv(b.mvp, 1, GL_FALSE, mvp.m);
    glUniform3f(b.eye, dot(e, r.f), dot(e, r.r), dot(e, r.u));
    glUniform3f(b.hue, (hue >> 16 & 255) / 255.f, (hue >> 8 & 255) / 255.f, (hue & 255) / 255.f);
    const float turn = 2 * float(M_PI);
    glUniform3f(b.phase, fmodf(time * 1.3f, turn), fmodf(time * .9f, turn), fmodf(time * 1.05f, turn));
    glDrawElements(GL_TRIANGLES, mBall.count, GL_UNSIGNED_SHORT, (void*)(size_t(mBall.first) * 2));
    glUseProgram(p3);
}

// Whether a Boomer shows at this moment. In its last seconds it blinks, faster and faster.
bool boomerLit(const CarView& c) { return c.boomer > arcade::BOOMER_WARN || (c.boomer > 0 && sinf(c.boomer * (62 - 12 * c.boomer)) > 0); }
// The colour that a car's outline glows in, or false for plain ink
bool rimOf(const CarView& c, const Flash& f, float time, uint32_t& color) {
    if (f.t > .25f) color = f.color;
    else if (boomerLit(c)) color = C_BOOMER;
    else if (c.overload) color = sinf(time * 40) > 0 ? C_FAULT : C_YELLOW;
    else if (c.reboot > 0) color = sinf(time * 13) > .3f ? 0x8f8ab8 : 0x3a3658;
    else if (c.aura) color = C_RESET;
    else return false;
    return true;
}

void drawCar(const CarView& c, const Sway& sway, const Flash& flash, float roll, float dist, float time) {
    if (!seen(c.pos, 170)) return;
    const int level = dist > 4500 ? 2 : dist > 1500 ? 1 : 0;
    const bool far = level, cycle = slim(c.body), both = c.body >= FIRST_CYCLE;  // both: its wheels show both sides
    Basis car = c.rot;
    const float big = c.size, scale = CAR_SCALE * big;  // with a Boomer it grows, up from the ground
    V3 at = c.pos + c.rot.u * (17 * (big - 1));
    if (cycle && sway.lean != 0) {  // leaning into a bend, about the line where the tyres touch the ground
        const float cs = cosf(sway.lean), sn = sinf(sway.lean);
        car.r = c.rot.r * cs - c.rot.u * sn;
        car.u = c.rot.u * cs + c.rot.r * sn;
        at += (car.u - c.rot.u) * 17;
    }
    Basis body = car;  // tilted by its springs, while the wheels stay on the ground
    body.f = norm(car.f + car.u * sway.pitch);
    body.r = norm(car.r + car.u * sway.roll);
    body.u = cross(body.f, body.r);
    const V3 seat = at + car.u * sway.lift;
    uint32_t rim = C_INK;
    const bool lit = rimOf(c, flash, time, rim);
    // Far away only a coloured outline shows
    draw(mBody[level][c.body], seat, body, scale, TEAM[c.team], level == 2 && !lit ? 0 : clampf(dist * (lit ? .0045f : .0022f), lit ? 2.6f : .9f, lit ? 14 : 9), c.reboot > 0 ? .4f : .74f, c.reboot > 0 ? .25f : .44f, rim);
    auto wheel = [&](float x, float y, float spring, float rad, float wide, bool front, bool hoop) {
        y = outward(y, wide * rad * .4f);
        rad *= WHEEL;
        Basis b = car;
        const bool turned = !both && y < 0;  // the left ones are the right ones turned round
        if (front) {
            float cs = cosf(c.steer), sn = sinf(c.steer);
            b.f = car.f * cs + car.r * sn;
            b.r = car.r * cs - car.f * sn;
        }
        if (turned) { b.f = -b.f; b.r = -b.r; }
        float a = (turned ? -roll : roll) * 15 / rad, cs = cosf(a), sn = sinf(a);
        V3 f = b.f * cs - b.u * sn, u = b.u * cs + b.f * sn;
        b.f = f; b.u = u; b.r = b.r * wide;
        draw(hoop ? far ? mHoopFar : mHoop : both ? mWheelBoth : far ? mWheelFar : mWheel, at + (car.f * x + car.r * y + car.u * (rad - 17 + spring)) * big, b, scale * rad / 15, TEAM[c.team], 0, .74f, .44f);
        if (wide * rad / 15 > 1.6f * WHEEL && !far && c.body >= FIRST_ODD) draw(mBars, at + (car.f * x + car.r * y + car.u * (rad - 17 + spring)) * big, b, scale * rad / 15, TEAM[c.team], 0, .74f, .44f);
    };
    if (level == 2) {  // they are in its mesh
    } else if (c.body >= FIRST_ODD) {
        for (const OddWheel& o : ODD[c.body - FIRST_ODD]) {
            if (!o.rad) break;
            const int w = o.front ? 0 : 2;
            wheel(o.x, o.y, o.y == 0 ? (c.wheel[w] + c.wheel[w + 1]) * .5f : c.wheel[w + (o.y > 0)], o.rad, o.wide * 15 / o.rad, o.front, o.hoop);
        }
    } else if (cycle) {
        const CycleWheels& k = CYCLES[c.body - FIRST_CYCLE];
        wheel(k.frontX, 0, (c.wheel[0] + c.wheel[1]) * .5f, k.frontRad, k.frontWide * 15 / k.frontRad, true, k.hoop);
        wheel(k.backX, 0, (c.wheel[2] + c.wheel[3]) * .5f, k.backRad, k.backWide * 15 / k.backRad, false, k.hoop && k.backWide < 2);
    } else {
        const CarShape sh = physics::shape(c.body);
        for (int w = 0; w < 4; w++) {
            const bool front = w < 2;
            wheel(front ? sh.frontWheel.x : sh.backWheel.x, (w & 1 ? 1 : -1) * (sh.size.y / 2 - 5.5f), c.wheel[w], front ? sh.frontRad : sh.backRad, 1, front, false);
        }
    }
    if (c.boosting) {
        const V3 n = VEHICLES[c.body].nozzle;
        Basis b = body;
        b.f = b.f * (1 + .22f * sinf(time * 71) + .12f * sinf(time * 113));  // flicker
        draw(mFlame, seat + (body.f * n.x + body.r * n.y + body.u * n.z) * big, b, scale, TEAM[c.team], 0, 1, 0);
        if (c.body == FIRST_ODD) draw(mFlame, seat + (body.f * n.x - body.r * n.y + body.u * n.z) * big, b, scale, TEAM[c.team], 0, 1, 0);  // one on each side
    }
}

M4 perspective(const Camera& cam) {
    const float N = 12, F = 18000, tx = 1 / tanf(cam.fov * float(M_PI) / 360), ty = tx * cam.aspect;
    const V3 r = cam.rot.r * tx, u = cam.rot.u * ty, f = cam.rot.f;
    const float a = (F + N) / (F - N), z = -2 * F * N / (F - N);
    return {{r.x, u.x, f.x * a, f.x, r.y, u.y, f.y * a, f.y, r.z, u.z, f.z * a, f.z,
             -dot(r, cam.pos), -dot(u, cam.pos), -dot(f, cam.pos) * a + z, -dot(f, cam.pos)}};
}

bool room(int points, int corners) { return ndv + points <= MAX_DV && ndi + corners <= MAX_DI; }
void point(V3 p, uint32_t c) { dv[ndv++] = {p.x, p.y, p.z, c}; }
void dtri(V3 a, V3 b, V3 c, uint32_t col) {
    if (!room(3, 3)) return;
    for (V3 p : {a, b, c}) { di[ndi++] = uint16_t(ndv); point(p, col); }
}
// Four points in turn round the edge
void dquad(V3 a, V3 b, V3 c, V3 d, uint32_t ca, uint32_t cb, uint32_t cc, uint32_t cd) {
    if (!room(4, 6)) return;
    for (int i : {0, 1, 2, 0, 2, 3}) di[ndi++] = uint16_t(ndv + i);
    point(a, ca); point(b, cb); point(c, cc); point(d, cd);
}
void dquad(V3 a, V3 b, V3 c, V3 d, uint32_t col) { dquad(a, b, c, d, col, col, col, col); }
// The corners of a regular polygon. Glows, discs and rings ask for thousands of them every frame, so they are worked out once
constexpr int MAX_SIDES = 48;
struct V2 { float x, y; };
const V2* corners(int n) {
    static V2 all[MAX_SIDES + 1][MAX_SIDES + 1];
    V2* p = all[n];
    if (p[0].x == 0) for (int i = 0; i <= n; i++) p[i] = {cosf(2 * float(M_PI) * i / n), sinf(2 * float(M_PI) * i / n)};
    return p;
}
// A pool of light that fades out to its edge
void glow(V3 c, V3 ax, V3 ay, int n, uint32_t col, int alpha) {
    if (!room(n + 1, 3 * n)) return;
    const uint32_t in = rgba(col, alpha), out = rgba(col, 0);
    const V2* at = corners(n);
    const int o = ndv;
    point(c, in);
    for (int i = 0; i < n; i++) {
        point(c + ax * at[i].x + ay * at[i].y, out);
        di[ndi++] = uint16_t(o);
        di[ndi++] = uint16_t(o + 1 + i);
        di[ndi++] = uint16_t(o + 1 + (i + 1) % n);
    }
}
void disc(V3 c, V3 ax, V3 ay, int n, uint32_t col) {
    if (!room(n, 3 * n - 6)) return;
    const V2* at = corners(n);
    for (int i = 2; i < n; i++) for (int k : {0, i - 1, i}) di[ndi++] = uint16_t(ndv + k);  // from one corner, which needs two fewer triangles than from the middle
    for (int i = 0; i < n; i++) point(c + ax * at[i].x + ay * at[i].y, col);
}
// A strip of light through past positions. It turns to face the camera and fades towards its tail
void ribbon(const V3* p, const uint8_t* on, int n, uint8_t bit, const Camera& cam, float width, uint32_t rgb, int alpha) {
    bool open = false;
    for (int i = 0; i < n; i++) {
        V3 along = p[i ? i - 1 : 0] - p[i ? i : 1], face = cam.pos - p[i];
        if (!(on[i] & bit) || len(along) > 400 || !room(2, 6)) { open = false; continue; }
        const float left = 1 - float(i) / (n - 1), w = fmaxf(width * (.35f + .65f * left), len(face) * .0016f);
        const V3 side = norm(cross(along, face)) * w;
        const uint32_t c = rgba(rgb, int(alpha * left));
        if (open) for (int k : {-2, -1, 1, -2, 1, 0}) di[ndi++] = uint16_t(ndv + k);  // shares the two points before
        point(p[i] + side, c);
        point(p[i] - side, c);
        open = true;
    }
}
// One stretch of a wall of light between two posts
void lightPane(V3 a, V3 ua, V3 b, V3 ub, float low, float high, uint32_t rgb, float ka, float kb, int bottom, int top) {
    dquad(a + ua * low, b + ub * low, b + ub * high, a + ua * high,
          rgba(rgb, int(bottom * ka)), rgba(rgb, int(bottom * kb)), rgba(rgb, int(top * kb)), rgba(rgb, int(top * ka)));
}
// A bright edge along the top of a wall that faces the camera, white near by
void lightEdge(V3 a, V3 b, const Camera& cam, float width, uint32_t rgb, float k) {
    const V3 eye = cam.pos - b;
    const float far = len(eye);
    const V3 e = norm(cross(b - a, eye)) * fmaxf(width, far * .0021f);
    const uint32_t c = rgba(far < 3000 ? 0xe9fbff : rgb, int(255 * k));
    dquad(a - e, a + e, b + e, b - e, c);
}
// The short one behind any boosting car. It is only drawn: nothing can touch it.
void boostWall(const V3* p, const V3* up, const uint8_t* on, int n, float high, const Camera& cam, uint32_t rgb, float k) {
    V3 rim[Trail::N + 1];
    for (int i = 0; i < n; i++) rim[i] = p[i] + up[i] * high;
    for (int i = 1; i < n; i++)
        if (on[i] & on[i - 1] & 2 && len(p[i] - p[i - 1]) < 400)
            lightPane(p[i - 1], up[i - 1], p[i], up[i], -11, high, rgb, 1 - float(i - 1) / (n - 1), 1 - float(i) / (n - 1), int(90 * k), int(235 * k));
    ribbon(rim, on, n, 2, cam, 5, rgb, int(200 * k));
    ribbon(rim, on, n, 2, cam, 1.8f, C_WHITE, 255);
}
// What is left of one that somebody ran into: its panes sink and go out, in no order
void brokenWall(const LightWall& w, const CarView& c, uint32_t rgb) {
    const float left = float(w.falling) / LightWall::CRUMBLE, high = LightWall::high(c.body), row = LightWall::row(c.body);
    const int light = int(250 * fminf(1, left * 1.4f));
    for (uint64_t some = w.broken & w.broken >> 1 & ((1ull << (LightWall::N - 1)) - 2); some;) {
        const int k = LightWall::next(some), i = w.at(k), j = w.at(k + 1);
        for (int n = 0; n < (row > 0 ? 2 : 1); n++) {
            if (((i * 11 + n * 7) & 15) > left * 20 || !seen(w.p[i], 200)) continue;
            const float s = n ? row : -row;
            const V3 a = w.p[i] + w.r[i] * s, b = lerp(a, w.p[j] + w.r[j] * s, .35f + .6f * left);  // gaps open between them
            lightPane(a, w.up[i], b, w.up[j], LightWall::LOW, LightWall::LOW + (high - LightWall::LOW) * left, left > .75f ? 0xe9fbff : rgb, 1, 1, light * 2 / 3, light);
        }
    }
}
// The lasting one from boosting at supersonic speed, which cars do run into. It fades just before it goes. A light cycle
// leaves one, and a car two that are lower, behind its rows of wheels.
void lastingWall(const LightWall& w, const CarView& c, const Camera& cam, uint32_t rgb, bool own) {
    if (w.falling) brokenWall(w, c, rgb);
    if (!w.lit) return;
    const int N = LightWall::N - w.cut;
    const float high = LightWall::high(c.body), row = LightWall::row(c.body);
    const int dim = int((own ? 135 : 205) * (row > 0 ? .8f : 1));
    const bool laying = c.supersonic && c.boosting && !c.demoed && w.lit >> 1 & 1;
    for (float s : {-row, row}) {
        V3 a = c.pos - c.rot.f * LightWall::TAIL + c.rot.r * s, ua = c.rot.u;
        for (int k = laying ? 0 : 1; k < N - 1; k++) {
            const int i = w.at(k + 1);
            if (k == 1 && !laying) { const int f = w.at(1); a = w.p[f] + w.r[f] * s; ua = w.up[f]; }
            const V3 b = w.p[i] + w.r[i] * s, ub = w.up[i];
            if ((!k || w.solid(k)) && seen((a + b) * .5f, 200)) {
                const float ka = clampf((N - 1 - k) / 7.f, 0, 1), kb = clampf((N - 2 - k) / 7.f, 0, 1);
                lightPane(a, ua, b, ub, LightWall::LOW, high, rgb, ka, kb, dim * 3 / 5, std::min(dim + 60, 255));
                lightEdge(a + ua * high, b + ub * high, cam, row > 0 ? 2.8f : 3.4f, rgb, ka);
            }
            a = b; ua = ub;
        }
        if (row <= 0) break;
    }
}

void trail(const Trail& t, const CarView& c, const Camera& cam) {
    constexpr int MOST = Trail::N + 1;
    const int N = c.overload ? MOST / 3 : MOST;
    V3 p[MOST], up[MOST];
    uint8_t on[MOST];
    const float wide = Trail::wide(c.body);
    const V3 now = c.pos - c.rot.f * 34 - c.rot.u * 6, side = c.rot.r * wide;
    on[0] = uint8_t((c.supersonic ? 1 : 0) | (c.boosting ? 2 : 0));
    uint8_t any = on[0];
    for (int i = 1; i < N; i++) any |= on[i] = t.on[(t.head - i + Trail::N) % Trail::N];
    if (!any) return;
    const bool near = len(c.pos - cam.pos) < 3500, cycle = slim(c.body);
    auto place = [&](float s) {
        p[0] = now + side * s;
        up[0] = c.rot.u;
        for (int i = 1; i < N; i++) { int k = (t.head - i + Trail::N) % Trail::N; p[i] = t.p[k] + t.side[k] * s; up[i] = t.up[k]; }
    };
    if (any & 1)
        for (float s : {-1.f, 1.f}) {  // from the back wheels while supersonic
            place(s);
            ribbon(p, on, N, 1, cam, 12, NEON[c.team], 150);
            if (near) ribbon(p, on, N, 1, cam, 3.4f, C_WHITE, 160);
        }
    if (any & 2) {
        for (uint8_t& k : on) k = k == 2 ? 2 : 0;       // at supersonic speed the lasting wall takes over
        for (float s : {-1.f, 1.f}) {                   // under half a second
            place(cycle ? 0 : s * LightWall::row(c.body) / wide);
            boostWall(p, up, on, c.overload ? 6 : 16, cycle ? 32 : 23, cam, NEON[c.team], cycle ? 1 : .8f);
            if (cycle) break;
        }
    }
}
// A flat ring between two fractions of an ellipse
void band(V3 o, V3 ax, V3 ay, float in, float out, int n, uint32_t c) {
    if (!room(2 * n, 6 * n)) return;
    const V2* at = corners(n);
    const int first = ndv;
    for (int i = 0; i < n; i++) {
        const int a = first + 2 * i, b = first + 2 * ((i + 1) % n);
        for (int k : {a, a + 1, b + 1, a, b + 1, b}) di[ndi++] = uint16_t(k);
        const V3 p = ax * at[i].x + ay * at[i].y;
        point(o + p * in, c);
        point(o + p * out, c);
    }
}
// Where a boost pad lies, which way it faces and what spans it: on the floor, a side wall or the ceiling
struct PadPlace { V3 p, n, x, y; };
PadPlace padPlace(int i) {
    const V3 p = physics::padPos(i);
    if (i >= CEILING_PADS) return {{p.x, p.y, field::H}, {0, 0, -1}, {1, 0, 0}, {0, -1, 0}};
    if (i < WALL_PADS) return {{p.x, p.y, 0}, {0, 0, 1}, {1, 0, 0}, {0, 1, 0}};
    const float s = p.x > 0 ? -1.f : 1.f;
    return {{-s * field::X, p.y, p.z}, {s, 0, 0}, {0, s, 0}, {0, 0, 1}};
}
// Waves that spread from the point of contact. On the ball they follow its surface.
void pulse(const Pulse& p, V3 ball, const Camera& cam) {
    const V3 a = norm(cross(p.n, fabsf(p.n.z) < .8f ? V3(0, 0, 1) : V3(1, 0, 0))), b = cross(p.n, a);
    const float k = p.t / Pulse::LIFE;
    for (int w = 0; w < 3; w++) {
        const float t = (k - w * .16f) / .68f;
        if (t <= 0 || t >= 1) continue;
        const float go = 1 - (1 - t) * (1 - t), wide = .3f * (1 - t) + .05f;
        const uint32_t c = rgba(w == 1 ? C_WHITE : p.color, int(235 * (1 - t * t)));
        if (p.onBall) {
            const float R = 99 + w * 2, q0 = go * 2.5f, q1 = q0 + wide;
            V3 l0, l1;
            for (int i = 0; i <= 24; i++) {
                const float s = 2 * float(M_PI) * i / 24;
                const V3 d = a * cosf(s) + b * sinf(s);
                const V3 m0 = ball + (p.n * cosf(q0) + d * sinf(q0)) * R, m1 = ball + (p.n * cosf(q1) + d * sinf(q1)) * R;
                if (i) { dtri(l0, l1, m1, c); dtri(l0, m1, m0, c); }
                l0 = m0; l1 = m1;
            }
        }
        // and out into the air from the same point
        const V3 o = (p.onBall ? ball : V3()) + p.at;
        const float r = 40 + 170 * go;
        band(o, a * r, b * r, 1 - wide * .35f, 1, 20, c);
    }
    // Spokes flick outwards at the start
    if (k < .5f) {
        const V3 o = (p.onBall ? ball : V3()) + p.at;
        const float r0 = 60 + 300 * k, r1 = r0 + 60 * (1 - 2 * k), f = 1 - 2 * k;
        for (int i = 0; i < 12; i++) {
            const float s = 2 * float(M_PI) * (i + .5f) / 12;
            const V3 d = a * cosf(s) + b * sinf(s), e = norm(cross(d, cam.pos - o)) * (7 * f);
            dtri(o + d * r0 + e, o + d * r0 - e, o + d * r1, rgba(p.color, int(255 * f)));
        }
    }
}
// A jagged spark between two points. It takes a new shape many times a second.
void bolt(V3 a, V3 b, const Camera& cam, float width, uint32_t color, int seed) {
    const V3 along = b - a, side = norm(cross(along, cam.pos - a)), up = norm(cross(side, along));
    const float wild = len(along) * .16f;
    V3 p = a;
    for (int i = 1; i <= 4; i++) {
        const uint32_t h = uint32_t(seed * 7 + i) * 2654435761u;
        const V3 q = i == 4 ? b : a + along * (i / 4.f) + side * (wild * (float(h >> 16 & 255) / 127.5f - 1)) + up * (wild * (float(h >> 24) / 127.5f - 1));
        const V3 w = side * width;
        dquad(p - w, p + w, q + w, q - w, color);
        p = q;
    }
}
// Spikes that stick out from a point in every direction and turn about it
void spikes(V3 o, float in, float out, float wide, int n, float turn, const Camera& cam, uint32_t color) {
    for (int i = 0; i < n; i++) {
        const float z = 1 - 2 * (i + .5f) / n, r = sqrtf(1 - z * z), a = i * 2.39996f + turn;  // spread evenly over a sphere
        const V3 d(cosf(a) * r, sinf(a) * r, z), e = norm(cross(d, cam.pos - o)) * wide;
        dtri(o + d * in + e, o + d * in - e, o + d * out, color);
    }
}
// The goalkeeper's box, in its team's colour: a low curtain of light round the painted floor, up to where the corner walls begin. It
// is brighter while somebody keeps the goal
void keeperBox(int team, bool kept, const Camera& cam, float time) {
    const float s = team ? 1.f : -1.f, on = kept ? 1.35f + .1f * sinf(time * 4) : 1;
    if (!seen({0, s * (field::Y - 1900), 100}, 2650)) return;
    static constexpr float EDGE[5][2] = {{-2440, 1000}, {-arcade::KEEP_X, arcade::KEEP_DEPTH}, {0, arcade::KEEP_DEPTH + arcade::KEEP_POINT}, {arcade::KEEP_X, arcade::KEEP_DEPTH}, {2440, 1000}};
    const uint32_t low = rgba(NEON[team], int(fminf(255, 125 * on))), high = rgba(NEON[team], 0);
    for (int i = 0; i < 4; i++) {
        const V3 p(EDGE[i][0], s * (field::Y - EDGE[i][1]), 0), q(EDGE[i + 1][0], s * (field::Y - EDGE[i + 1][1]), 0), up(0, 0, 130);
        dquad(p, q, q + up, p + up, low, low, high, high);
    }
}
// What a car carries, seen from outside. All of it stays level with the ground, however the car turns
constexpr V3 FLAT_X(1, 0, 0), FLAT_Y(0, 1, 0), UP(0, 0, 1);
void carEffects(const CarView& c, const Flash& f, const Camera& cam, float time, int i, bool own) {
    const V3 o = c.pos + UP * 8;
    const float far = len(o - cam.pos);
    const int spark = int(time * 24) * 13 + i * 5;
    if (f.t > 0) {  // the colour of a shot spreads over the car and off it in two rings
        const float go = 1 - f.t;
        glow(o, cam.rot.r * 150, cam.rot.u * 110, 12, f.color, int(150 * f.t));
        for (float k : {1.f, .7f}) band(o, FLAT_X * (64 + 140 * go * k), FLAT_Y * (64 + 140 * go * k), .9f, 1, 20, rgba(f.color, int(230 * f.t)));
    }
    if (far > 6000) return;
    if (c.onGround && charging(c)) {  // green light climbs from the ground over the car, one hoop after the other. Only while it drives
        for (int k = 0; k < 2; k++) {
            const float t = fmodf(time * .8f + k * .5f, 1), w = 1 - .35f * t;
            band(c.pos + UP * (62 * t - 14), FLAT_X * (88 * w), FLAT_Y * (88 * w), .93f, 1, 18, rgba(C_CHARGE, int(230 * sinf(t * float(M_PI)))));
        }
    }
    if (c.keeper && own) {  // your own car: only rings on the ground and a faint shine, so that you see the play
        const V3 low = c.pos - UP * 14;
        glow(low, FLAT_X * 195, FLAT_Y * 195, 16, C_KEEP, 100);
        band(low, FLAT_X * 138, FLAT_Y * 138, .93f, 1, 24, rgba(C_KEEP, 190));
        for (int k = 0; k < 6; k++) {
            const float a = time * 1.2f + k * 1.0472f;
            const V3 out(cosf(a), sinf(a), 0), at = low + out * 130, x = out * 11, y = V3(-out.y, out.x, 0) * 7;
            disc(at, x, y, 4, rgba(k & 1 ? 0xd9a6ff : 0x8ff4ff, 200));
        }
    } else if (c.keeper) {  // the goalkeeper is enchanted: a tall halo, a double helix of runes and light that sweeps over it
        const float beat = 1 + .06f * sinf(time * 5);
        glow(o, cam.rot.r * (290 * beat), cam.rot.u * (235 * beat), 14, C_KEEP, 150);
        for (int k = 0; k < 4; k++) {  // hoops that rise round the car
            const float t = fmodf(time * .9f + k * .25f, 1), w = sinf(t * float(M_PI));
            band(c.pos + UP * (t * 130 - 24), FLAT_X * (74 + 40 * w), FLAT_Y * (74 + 40 * w), .93f, 1, 18, rgba(k & 1 ? C_KEEP : 0xffffff, int(210 * w)));
        }
        for (int k = 0; k < 10; k++) {
            const float t = fmodf(time * .45f + k / 10.f, 1), a = time * 1.8f + k * 2.0f + (k & 1 ? float(M_PI) : 0), rad = 125 - 45 * t;
            const V3 at = o + V3(cosf(a) * rad, sinf(a) * rad, t * 190 - 40);
            const float q = 9 * sinf(t * float(M_PI)) + 2;
            disc(at, cam.rot.r * q, cam.rot.u * (q * 1.7f), 4, rgba(k % 3 ? 0xd9a6ff : 0x8ff4ff, int(240 * sinf(t * float(M_PI)))));
        }
        for (int k = 0; k < 6; k++) {  // rays, turning slowly behind it
            const float a = time * .5f + k * 1.0472f, a1 = a + .13f;
            const V3 u = cam.rot.r * cosf(a) + cam.rot.u * sinf(a), v = cam.rot.r * cosf(a1) + cam.rot.u * sinf(a1);
            dtri(o + u * 90, o + v * 90, o + (u + v) * (150 + 25 * sinf(time * 3 + k)), rgba(C_KEEP, 110));
        }
    }
    if (c.aura) {  // a shell of light round the car, with level bands that run up and down it
        glow(o, cam.rot.r * 140, cam.rot.u * 105, 14, C_RESET, 80 + int(25 * sinf(time * 8)));
        for (int k = 0; k < 3; k++) {
            const float t = time * 2.6f + k * 2.0944f, wide = 60 + 32 * fabsf(cosf(t));
            band(o + UP * (sinf(t) * 52), FLAT_X * wide, FLAT_Y * wide, .95f, 1, 22, rgba(k ? C_RESET : C_WHITE, 170));
        }
    }
    if (boomerLit(c)) {
        const float beat = c.size * (1 + .1f * sinf(time * 15));
        glow(o, cam.rot.r * (170 * beat), cam.rot.u * (130 * beat), 14, C_BOOMER, 130);
        spikes(o, 62 * c.size, 112 * beat, 7, 14, time * 4, cam, rgba(C_BOOMER, 210));
        for (int k = 0; k < 2; k++) bolt(o + c.rot.f * (k ? 60 : -60), o + c.rot.r * (sinf(float(spark + k)) * 90) + c.rot.u * 55, cam, 1.8f, rgba(C_WHITE, 230), spark + k * 31);
    }
    if (c.overload) {
        glow(o, cam.rot.r * 150, cam.rot.u * 110, 12, C_FAULT, 110);
        for (int k = 0; k < 4; k++) {
            const float a = spark * 1.7f + k * 1.57f;
            bolt(o + V3(cosf(a), sinf(a), 0) * 56, o + V3(cosf(a + 1.9f) * 66, sinf(a + 1.9f) * 66, 34), cam, 2.2f, rgba(k & 1 ? C_YELLOW : 0xff8a5c, 240), spark + k * 17);
        }
    }
    if (c.reboot > 0) {  // a ring over the car that closes as its systems come back
        const V3 top = o + V3(0, 0, 58);
        const float full = 1 - c.reboot / arcade::REBOOT;
        const int N = 24;
        for (int k = 0; k < N; k++) {
            const float a = 2 * float(M_PI) * k / N, b = 2 * float(M_PI) * (k + .7f) / N;
            const V3 p = cam.rot.u * cosf(a) + cam.rot.r * sinf(a), q = cam.rot.u * cosf(b) + cam.rot.r * sinf(b);
            const uint32_t col = k < full * N ? rgba(NEON[c.team], 240) : rgba(0x3a3658, 200);
            dtri(top + p * 17, top + p * 24, top + q * 24, col);
            dtri(top + p * 17, top + q * 24, top + q * 17, col);
        }
        if (spark % 5 == 0) bolt(o - c.rot.r * 40, o + c.rot.r * 40 + c.rot.u * 20, cam, 1.4f, rgba(0x9ad8ff, 200), spark);
    }
}
// Where the ball is while it is out of view: a solid arrow that circles the car, on a piece of a ring. Three quarters
// see-through, with brighter edges so that it still reads as a solid
void seeker(const Scene& sc) {
    const V3 car = sc.s.cars[sc.car].pos, to = sc.s.ballPos - car, eye = sc.cam.pos;
    const float far = len(flat(to));
    const V3 way = far > 1 ? flat(to) * (1 / far) : V3(1, 0, 0), side(-way.y, way.x, 0);
    const float tilt = clampf(atan2f(to.z, far), -.5f, 1.2f), R = 112, S = .19f;
    const V3 f = way * cosf(tilt) + V3(0, 0, sinf(tilt)), u = cross(f, side), mid = car + V3(0, 0, 8), at = mid + way * R + V3(0, 0, R * .5f * sinf(tilt));
    const int a = int(64 * sc.seek);
    const V3 tip = at + f * (62 * S), left = at + side * (46 * S) - f * (34 * S), right = at - side * (46 * S) - f * (34 * S), top = at + u * (20 * S) - f * (10 * S), under = at - u * (20 * S) - f * (10 * S);
    auto face = [&](V3 p, V3 q, V3 r, uint32_t c) {  // only those that face the camera, so that every part lets the same through
        V3 n = cross(q - p, r - p);
        if (dot(n, (p + q + r) * (1 / 3.f) - at + f * 5) < 0) n = n * -1;
        if (dot(n, eye - p) > 0) dtri(p, q, r, rgba(c, a));
    };
    glow(at, sc.cam.rot.r * 26, sc.cam.rot.u * 26, 12, 0xffe600, a);
    face(tip, left, top, 0xfffb8a);
    face(tip, right, top, 0xfff000);
    face(tip, left, under, 0xffd800);
    face(tip, right, under, 0xffc400);
    face(left, top, under, 0xffe600);
    face(right, top, under, 0xffd000);
    const V3 near = dot(u, eye - at) > 0 ? top : under;
    auto edge = [&](V3 p, V3 q) {
        const V3 w = norm(cross(q - p, eye - p)) * .55f;
        dquad(p - w, p + w, q + w, q - w, rgba(0xfff94a, a * 3));
    };
    for (V3 p : {tip, left, right}) edge(p, near);
    edge(tip, left);
    edge(tip, right);
    V3 in, out;
    uint32_t was = 0;
    for (int i = 0; i <= 8; i++) {  // the ring, brightest next to the arrow
        const float w = (i - 4) * .08f;
        const V3 d = way * cosf(w) + side * sinf(w), p = mid + d * (R - 14), q = mid + d * (R - 12);
        const uint32_t c = rgba(0xfff000, a * (4 - abs(i - 4)) / 2);
        if (i) dquad(in, out, q, p, was, was, c, c);
        in = p; out = q; was = c;
    }
}
// Pink on the walls and light blue on the floor, and amber, rings and all, while it cools down from a hit
uint32_t bumperColor(int i, float rest) { return mix(i < arcade::WALL_BUMPERS ? C_BUMPER : C_LIFT, C_TIRED, arcade::tired(rest)); }
// The parts of the arena that the ball and the cars can hit or take
// Bumpers and targets. They go down with the paint, under everything that moves, and cars drive through their light
constexpr uint32_t PLATE_HUE[2][2] = {{0x3f86ff, 0x28d8ff}, {0xff3a2c, 0xff8a1e}};  // by who attacks it: the sides, the top
void bumpers(const Scene& sc) {
    using namespace arcade;
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = 0; i < BUMPERS; i++) {
        const V3 at = bumperPos(i), n = bumperNormal(i);
        if (!seen(at, 330)) continue;
        Basis b;
        const V3 y = i < WALL_BUMPERS ? V3(0, 0, 1) : V3(1, 0, 0), z = cross(n, y);
        const float rest = sc.s.bumpers.rest[i], size = bumperSize(i, rest);
        const float a = sc.time * (i & 1 ? .5f : -.5f), flicker = .06f * sinf(sc.time * 23 + i * 2) + .06f * sinf(sc.time * 3.1f + i);
        b.f = y * cosf(a) + z * sinf(a);
        b.r = cross(n, b.f);
        b.u = n * (bumperRise(i) / (BUMPER_RISE * size));
        draw(len(at - sc.cam.pos) > 2800 ? mHoloFar : mHolo, at + n * 6, b, .125f * size, bumperColor(i, rest), 0, .85f - .15f * tired(rest) + flicker + .9f * sc.bumped[i], 0);
    }
    for (int k = 0; k < 2 * TARGETS; k++) {  // each team's three are on the wall it attacks, in the other team's part of the rainbow
        const int side = k / TARGETS, i = k % TARGETS;
        if (!seen(targetPos(side, i), i == 1 ? 1950 : 1500)) continue;
        const bool done = sc.s.targets[side] >> i & 1;
        Basis turned;  // by half a turn, to the blue end
        turned.f = {-1, 0, 0};
        turned.r = {0, -1, 0};
        const Mesh* const m = mPlate[side ? 2 - i : i];
        if (len(targetPos(side, i) - sc.cam.pos) > 6500) {  // too far to see that: all of it at once
            Mesh all = m[0];
            all.count = m[PLATE_WAVES - 1].first + m[PLATE_WAVES - 1].count - all.first;
            draw(all, {}, side ? turned : Basis(), 1, PLATE_HUE[side][i == 1], 0, done ? .13f : .8f + .1f * sinf(sc.time * 1.9f + i), 0);
            continue;
        }
        for (int w = 0; w < PLATE_WAVES; w++) {  // light runs through the cells, with a flicker now and then
            const float wave = .5f + .5f * sinf(sc.time * 1.9f - w * 2 * float(M_PI) / PLATE_WAVES + i), flicker = .05f * sinf(sc.time * 31 + k) * (sinf(sc.time * 2.3f + k * 2) > .6f);
            draw(m[w], {}, side ? turned : Basis(), 1, PLATE_HUE[side][i == 1], 0, done ? .13f : .62f + (w ? .38f : .25f) * wave + flicker, 0);
        }
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
}
// A line of light that climbs up each target, with a haze under it
void plateScan(const Scene& sc) {
    using namespace arcade;
    for (int k = 0; k < 2 * TARGETS; k++) {
        const int side = k / TARGETS, i = k % TARGETS;
        if (sc.s.targets[side] >> i & 1 || !seen(targetPos(side, i), i == 1 ? 1950 : 1500)) continue;
        const Plate& t = PLATE[i == 1];
        const float s = side ? -1.f : 1.f, mirror = i == 0 ? -1.f : 1.f, T = fmodf(sc.time * .34f + i * .3f, 1);
        float low = 1e9f, high = 0;
        for (int c = 0; c < t.n; c++) { low = fminf(low, t.p[c][1]); high = fmaxf(high, t.p[c][1]); }
        auto across = [&](float z, float& x0, float& x1) {
            x0 = 1e9f; x1 = -1e9f;
            for (int c = 0; c < t.n; c++) {
                const float *a = t.p[c], *b = t.p[(c + 1) % t.n];
                if ((a[1] - z) * (b[1] - z) > 0 || a[1] == b[1]) continue;
                const float x = a[0] + (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1]);
                x0 = fminf(x0, x); x1 = fmaxf(x1, x);
            }
        };
        auto on = [&](float x, float z) {
            V3 p(x * mirror, s * field::Y, z);
            for (int c = 0; c < 3; c++) p.y -= s * (12 - plateGap(side, p));
            return p;
        };
        constexpr float HAZE = 210;
        const float top = lerpf(low + 2, high - 2, T), under = fmaxf(low + 1, top - HAZE);
        float a0, a1, b0, b1;
        across(top, a0, a1);
        across(under, b0, b1);
        if (a0 > a1 || b0 > b1) continue;
        const uint32_t hue = PLATE_HUE[side][i == 1];
        const int light = int(150 * fminf(1, fminf(T, 1 - T) * 8));
        const uint32_t bright = rgba(hue, light), white = rgba(mix(hue, 0xffffff, .6f), light), none = rgba(hue, 0);
        for (int c = 0; c < 4; c++) {
            const float f = c / 4.f, g = (c + 1) / 4.f;
            const V3 p = on(lerpf(a0, a1, f), top), q = on(lerpf(a0, a1, g), top), u = on(lerpf(b0, b1, f), under), v = on(lerpf(b0, b1, g), under), w(0, 0, 9);
            dquad(u, v, q, p, none, none, bright, bright);
            dquad(p, q, q + w, p + w, white, white, white, white);
        }
    }
}
void pinballParts(const Scene& sc) {
    using namespace arcade;
    const Camera& cam = sc.cam;
    for (int i = 0; i < BUMPERS; i++) {
        const V3 at = bumperPos(i), n = bumperNormal(i), y = i < WALL_BUMPERS ? norm(cross(V3(0, 0, 1), n)) : V3(0, 1, 0), z = cross(n, y);
        const bool lift = i >= WALL_BUMPERS;
        if (!seen(at + n * 330, 700)) continue;
        const float dist = len(at - cam.pos);
        const bool far = dist > 2800, tiny = dist > 5500;  // twenty of them have to stay cheap
        const float rest = sc.s.bumpers.rest[i], R0 = BUMPER_R * bumperSize(i, rest), RISE = bumperRise(i);
        const uint32_t rgb = bumperColor(i, rest), pulse = mix(C_PULSE, C_TIRED, tired(rest));
        const float hit = sc.bumped[i], beat = .5f + .5f * sinf(sc.time * 3 + i);
        glow(at + n * (RISE + 8), y * (R0 * 1.45f), z * (R0 * 1.45f), far ? 8 : 12, hit > .1f ? C_WHITE : rgb, int(22 + 14 * beat + 150 * hit));
        // Rings run over it. Off a wall they are purple, start together with a pulse, spread and rise as far as it reaches for the ball. On the floor they stay flat and close in
        for (int k = 0; k < (tiny ? 1 : far ? 2 : 3); k++) {
            const float t = fmodf(sc.time * (.55f + 1.2f * hit) + k / 3.f + (lift ? 0 : i * .13f), 1), R = R0 * (lift ? 1.4f - .8f * t : .8f + .5f * t);
            const float fade = (1 - t) * fminf(t * 6, 1);
            band(at + n * (RISE + 8 + (lift ? 0 : 2 * BALL_R) * t), y * R, z * R, lift ? .93f : .84f + .06f * t, 1, tiny ? 8 : far ? 10 : 14, rgba(lift ? rgb : pulse, int((lift ? 215 + 40 * hit : 255) * fade)));
        }
        if (!lift && !tiny) {  // a flash that swells out of the middle
            const float t = fmodf(sc.time * .55f + i * .13f, 1), R = R0 * (.5f + 1.1f * t);
            glow(at + n * (RISE + 20 + 80 * t), y * R, z * R, far ? 8 : 12, pulse, int((95 + 120 * hit) * (1 - t) * fminf(t * 8, 1)));
        }
        if (lift && !far)
            for (int k = 0; k < 4; k++) {  // arrows on the floor point in
                const float a = k * 1.5708f + .7854f;
                const V3 d = y * cosf(a) + z * sinf(a), e = z * cosf(a) - y * sinf(a), o = at + n * 7;
                dtri(o + d * (R0 + 55), o + d * (R0 + 120) + e * 45, o + d * (R0 + 120) - e * 45, rgba(rgb, int(150 + 90 * beat)));
            }
    }
    for (int i = 0; i < BOOMERS; i++) {
        const V3 at = boomerPos(i), roof(0, at.y, field::H - 6), x(1, 0, 0), y(0, -1, 0), down(0, 0, -1);
        const bool on = sc.s.boomers >> i & 1;
        if (!seen(at - V3(0, 0, 200), 900)) continue;
        const float beat = .5f + .5f * sinf(sc.time * 6), turn = sc.time * 1.1f;
        const uint32_t rgb = on ? C_BOOMER : 0x6a6890;
        // Its cradle on the ceiling: a dark plate in two rings, with hazard blocks that go round it
        const int N = len(at - cam.pos) > 5000 ? 12 : 24;
        disc(roof, x * 300, y * 300, N, rgba(0x1a0716, 225));
        band(roof - V3(0, 0, 3), x * 300, y * 300, .92f, 1.04f, N, rgba(rgb));
        const int BLOCKS = 12, lit = on ? BLOCKS : int(BLOCKS * (1 - sc.s.boomerIn[i] / BOOMER_BACK));  // they fill up while it comes back
        for (int k = 0; k < BLOCKS; k++) {
            const float a = 2 * float(M_PI) * k / BLOCKS + (on ? turn : 0), b = a + .34f;
            const V3 p = x * cosf(a) + y * sinf(a), q = x * cosf(b) + y * sinf(b), o = roof - V3(0, 0, 4);
            const uint32_t c = k < lit ? rgba(k & 1 ? C_YELLOW : C_BOOMER) : rgba(0x3a3658);
            dtri(o + p * 205, o + p * 262, o + q * 262, c);
            dtri(o + p * 205, o + q * 262, o + q * 205, c);
        }
        if (!on) continue;
        // Light pours down from it, and rays run out over the ceiling
        glow(roof - V3(0, 0, 2), x * 640, y * 640, 14, C_BOOMER, int(130 + 50 * beat));
        for (int k = 0; k < 8; k++) {
            const float a = k * .7854f - turn * .5f;
            const V3 d = x * cosf(a) + y * sinf(a), e = y * cosf(a) - x * sinf(a);
            dtri(roof + d * 330 + e * 34, roof + d * 330 - e * 34, roof + d * (560 + 90 * beat), rgba(k & 1 ? C_YELLOW : C_BOOMER, 215));
        }
        for (int k = 0; k < 16; k++) {
            const float a = 2 * float(M_PI) * k / 16, b = 2 * float(M_PI) * (k + 1) / 16;
            const V3 p = x * cosf(a) + y * sinf(a), q = x * cosf(b) + y * sinf(b);
            const uint32_t top = rgba(C_BOOMER, 105), end = rgba(C_BOOMER, 0);
            dquad(roof + p * 215, roof + q * 215, roof + q * 330 + down * 900, roof + p * 330 + down * 900, top, top, end, end);
        }
        // The bomb itself: long spikes in two colours, three hoops that tumble round it, and sparks up to the cradle
        const float big = 1 + .12f * beat, far = fmaxf(1, len(at - cam.pos) / 3500);
        glow(at, cam.rot.r * (320 * big), cam.rot.u * (320 * big), 14, C_BOOMER, 200);
        spikes(at, 80, 215 * big, 20, 18, sc.time * 1.6f, cam, rgba(C_BOOMER, 245));
        spikes(at, 80, 165, 11, 12, -sc.time * 2.3f, cam, rgba(C_YELLOW, 240));
        for (int k = 0; k < 3; k++) {
            const float a = sc.time * (1.3f + .4f * k) + k * 2.1f;
            const V3 p(cosf(a), sinf(a), 0), q = V3(-sinf(a) * cosf(a * .7f), cosf(a) * cosf(a * .7f), sinf(a * .7f));
            band(at, p * (175 + 18 * k), q * (175 + 18 * k), 1 - .06f * far, 1, N, rgba(k == 1 ? C_WHITE : k ? C_YELLOW : C_BOOMER, 240));
        }
        const int spark = int(sc.time * 20) * 7 + i;
        for (int k = 0; k < 3; k++) {
            const float a = turn * 2 + k * 2.0944f;
            bolt(roof + (x * cosf(a) + y * sinf(a)) * 200, at + (x * cosf(a) + y * sinf(a)) * 60, cam, 4 * far, rgba(k ? C_YELLOW : C_WHITE, 235), spark + k * 19);
        }
    }
    if (sc.mark.left > 0) {  // a red bullseye on the surface, with a ring that closes on it as the ball comes
        const Mark& m = sc.mark;
        const V3 y = norm(cross(m.n, fabsf(m.n.z) < .8f ? V3(0, 0, 1) : V3(1, 0, 0))), z = cross(m.n, y), o = m.at + m.n * 14;
        const float R = 125 * clampf(len(o - cam.pos) / 2600, 1, 3), beat = .5f + .5f * sinf(sc.time * 16);
        glow(o, y * (R * 2.2f), z * (R * 2.2f), 18, C_MARK, 130 + int(60 * beat));
        disc(o, y * (R * .3f), z * (R * .3f), 14, rgba(C_MARK));
        band(o, y * R, z * R, .62f, .8f, 24, rgba(C_WHITE, 235));
        band(o, y * R, z * R, .8f, 1.04f, 24, rgba(C_MARK));
        // Seen from low down the bullseye is a sliver, so a beam stands on it, with an arrow that bobs above
        const V3 w = norm(cross(m.n, cam.pos - o)) * (R * .2f), tip = o + m.n * (R * (.75f + .3f * beat)), top = tip + m.n * (R * 1.1f), end = o + m.n * (R * 5);
        lightPane(o - w, m.n, o + w, m.n, 0, R * 5, C_MARK, 1, 1, 190, 0);
        dtri(tip, top + w * 3.6f, top - w * 3.6f, rgba(C_MARK));
        dtri(top - w * 1.3f, top + w * 1.3f, end + w * 1.3f - m.n * (R * 2), rgba(C_MARK, 235));
        dtri(top - w * 1.3f, end + w * 1.3f - m.n * (R * 2), end - w * 1.3f - m.n * (R * 2), rgba(C_MARK, 235));
        const float open = 1.2f + 2.6f * m.left / m.whole;
        band(o, y * (R * open), z * (R * open), 1 - .13f / open, 1, 28, rgba(C_MARK, 235));
        for (int k = 0; k < 4; k++) {
            const float a = k * 1.5708f;
            const V3 d = y * cosf(a) + z * sinf(a), e = z * cosf(a) - y * sinf(a);
            dtri(o + d * (R * .5f), o + d * (R * 1.5f) + e * (R * .1f), o + d * (R * 1.5f) - e * (R * .1f), rgba(C_MARK));
        }
    }
}
// The tail of a fast ball: a wide veil in its colour, a bright middle and, at full speed, two strands that wind round them
void ballTail(const BallTail& t, V3 ball, V3 vel, uint32_t hue, float time, const Camera& cam, bool danger) {
    constexpr int N = BallTail::N + 1;
    V3 p[N], strand[N];
    uint8_t on[N];
    float most = BallTail::heat(vel);
    p[0] = ball;
    on[0] = most > 0;
    for (int i = 1; i < N; i++) {
        const int k = (t.head - i + BallTail::N) % BallTail::N;
        p[i] = t.p[k];
        on[i] = t.fast[k] > 0 && on[i - 1];
        if (on[i]) most = fmaxf(most, t.fast[k] * (1 - float(i) / N));
    }
    if (danger) { most = 1; for (uint8_t& k : on) k = 1; }  // at any speed
    if (!on[1]) return;
    ribbon(p, on, N, 1, cam, 84, hue, 60 + int(110 * most));
    ribbon(p, on, N, 1, cam, 46, hue, 90 + int(130 * most));
    ribbon(p, on, N, 1, cam, 16 + 14 * most, C_WHITE, 90 + int(150 * most));
    if (most < .35f) return;
    const V3 way = norm(p[0] - p[1] + vel * .001f), a = norm(cross(way, fabsf(way.z) < .8f ? V3(0, 0, 1) : V3(1, 0, 0))), b = cross(way, a);
    for (float s : {0.f, float(M_PI)}) {
        for (int i = 0; i < N; i++) {
            const float q = time * 14 - i * .55f + s, R = 88 * (1 - .5f * i / N);
            strand[i] = p[i] + (a * cosf(q) + b * sinf(q)) * R;
        }
        ribbon(strand, on, N, 1, cam, 9, s > 0 ? C_WHITE : hue, int(240 * most));
    }
}
// Shades the part of the ball that is over a goal line. It is a goal once all of it is dark.
void overLine(V3 ball) {
    constexpr float R = 94;  // just outside the ball
    const float s = ball.y > 0 ? 1.f : -1.f, d = field::Y - fabsf(ball.y);  // from its centre to the line
    if (d >= R || fabsf(ball.x) > field::GOAL_X || ball.z > field::GOAL_Z) return;
    const float cut = acosf(clampf(d / R, -1, 1));  // the angle from the far side of the ball to the line
    auto at = [&](float q, float a, float r) { return ball + V3(cosf(a) * sinf(q), s * cosf(q), sinf(a) * sinf(q)) * r; };
    const int N = 24, M = 6;
    for (int i = 0; i < N; i++) {
        const float a = 2 * float(M_PI) * i / N, b = 2 * float(M_PI) * (i + 1) / N;
        auto quad = [&](float q0, float q1, float r, uint32_t c) {
            V3 p = at(q0, a, r), t = at(q0, b, r), u = at(q1, b, r), v = at(q1, a, r);
            if (dot(cross(t - p, u - p) + cross(u - p, v - p), (p + u) * .5f - ball) < 0) std::swap(t, v);
            dquad(p, t, u, v, c);
        };
        for (int k = 0; k < M; k++) quad(cut * k / M, cut * (k + 1) / M, R, rgba(0x0c0a2a, 175));
        if (cut < 3.1f) quad(fmaxf(cut - .05f, 0), cut + .02f, R + .7f, rgba(NEON[s > 0]));
    }
}
void drawDynamic(int first, int count) {
    if (count <= 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibDyn);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(3);
    glVertexAttrib4f(1, 0, 0, 0, 0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(DV), (void*)0);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(DV), (void*)12);
    glUniformMatrix4fv(uMvp, 1, GL_FALSE, viewProj.m);
    uK.set(1, 0, 0, 1);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, (void*)(size_t(first) * 2));
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

// The models as triangles over a list of distinct points, so that a corner shared by
// several triangles is stored once and worked out once per frame
struct Models {
    std::vector<SV> points;
    std::vector<uint16_t> index;
};
Models indexed(const MeshBuilder& mb) {
    Models m;
    m.index.reserve(mb.out.size());
    const size_t SLOTS = 1 << 16;
    std::vector<int32_t> slot(SLOTS, -1);
    for (const SV& p : mb.out) {
        uint32_t w[5], h = 2166136261u;
        memcpy(w, &p, sizeof w);
        for (uint32_t k : w) h = (h ^ k) * 16777619u, h ^= h >> 15;
        size_t i = h % SLOTS;
        while (slot[i] >= 0 && memcmp(&m.points[slot[i]], &p, sizeof p)) i = (i + 1) % SLOTS;
        if (slot[i] < 0) { slot[i] = int32_t(m.points.size()); m.points.push_back(p); }
        m.index.push_back(uint16_t(slot[i]));
    }
#ifdef BOOSTLINE_TEST
    if (m.points.size() >= 65536 || getenv("MODELS")) printf("%s models: %zu corners, %zu points of 65536 at most\n", m.points.size() < 65536 ? "ok  " : "FAIL", mb.out.size(), m.points.size());
#endif
    return m;
}
// Hands them to the graphics chip. Returns where the second stream begins
size_t upload(GLuint vb, GLuint ib, const Models& m) {
    glBindBuffer(GL_ARRAY_BUFFER, vb);
    const size_t n = m.points.size(), second = n * sizeof(Place);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(second + n * sizeof(Look)), nullptr, GL_STATIC_DRAW);
    constexpr size_t BATCH = 512;  // a few at a time, so that no second copy of all of them is needed
    Place place[BATCH];
    Look look[BATCH];
    for (size_t at = 0; at < n; at += BATCH) {
        const size_t k = std::min(BATCH, n - at);
        for (size_t i = 0; i < k; i++) {
            const SV& p = m.points[at + i];
            place[i] = {p.x, p.y, p.z, p.ox, p.oy, p.oz, {}};
            look[i] = {p.nx, p.ny, p.nz, p.nw, p.c};
        }
        glBufferSubData(GL_ARRAY_BUFFER, GLintptr(at * sizeof(Place)), GLsizeiptr(k * sizeof(Place)), place);
        glBufferSubData(GL_ARRAY_BUFFER, GLintptr(second + at * sizeof(Look)), GLsizeiptr(k * sizeof(Look)), look);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(m.index.size() * 2), m.index.data(), GL_STATIC_DRAW);
    return second;
}
Models ready, landReady;
Land landNext;
std::thread builder, landBuilder;
std::atomic<bool> landDone{false};
int landWant = 0, landIs = -1;  // the arena that was asked for, and the one that is there or being built
void startLand() {
    landIs = landWant;
    landDone = false;
    landBuilder = std::thread([k = landIs] {
        MeshBuilder b;
        b.out.reserve(22400);
        landNext = Land();
        buildLand(b, landNext, k);
        landNext.parts = b.parts;
        landReady = indexed(b);
        landDone = true;
    });
}
// Puts a new arena in the place of the old one as soon as it is built, or waits for that
void takeLand(bool wait) {
    if (!landBuilder.joinable() || (!wait && !landDone)) return;
    landBuilder.join();
    landLooks = upload(vbLand, ibLand, landReady);
    landReady = Models();
    land = std::move(landNext);
    if (landIs != landWant) startLand();
}
}  // namespace

void gfx::prepare() {
    if (!builder.joinable()) builder = std::thread([] {
        MeshBuilder b;
        b.out.reserve(53200);
        buildModels(b);
        ready = indexed(b);
    });
}
void gfx::arena(int k) {
    landWant = k;
    if (landIs != k && !landBuilder.joinable()) startLand();
}

bool gfx::init(int hdr) {
    hdrMode = hdr;
    prepare();  // already running, unless the screen was lost and everything is needed again
    const char* a3[] = {"p", "n", "c", "o"};
    const char* a2[] = {"p", "t", "s", "c"};
    p3 = program(VS3, FS3, a3, 4);
    p2 = program(VS2, FS2, a2, 4);
    if (!p3 || !p2) return false;
    for (int i = 0; i < 2; i++) {
        const GLuint p = program(VSB, i ? FSB2 : FSB, a3, 1);
        if (!p) return false;
        pBall[i] = {p, glGetUniformLocation(p, "mvp"), glGetUniformLocation(p, "eye"), glGetUniformLocation(p, "hue"), glGetUniformLocation(p, "ph")};
    }
    uMvp = glGetUniformLocation(p3, "mvp");
    uL = glGetUniformLocation(p3, "L");
    uK.find(p3, "k");
    uTint.find(p3, "tint");
    uOver.find(p3, "over");
    uFlare.find(p3, "flare");
    uZone = glGetUniformLocation(p3, "zone");
    uScale = glGetUniformLocation(p2, "scale");

    GLuint b[8];
    glGenBuffers(8, b);
    vbStatic = b[0]; vbDyn = b[1]; vbUi = b[2]; ibQuad = b[3]; ibStatic = b[4]; ibDyn = b[5];
    vbLand = b[6]; ibLand = b[7];
    builder.join();
    looks = upload(vbStatic, ibStatic, ready);
    ready = Models();  // frees the CPU copy
    if (!landBuilder.joinable()) startLand();
    takeLand(true);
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

// Drivers finish a shader when it is first drawn with. Without this that happened as the first match began,
// and held it up. Now it is part of the launch.
void gfx::warm() {
    physics::init();  // the scene asks it for the boost pads
    const std::vector<Trail> trails(MAX_CARS);
    const Particle spark = {{0, 0, 200}, {}, 10, 1, 1, rgba(C_WHITE)};
    const Pulse pulse[MAX_PULSES] = {{{0, 0, 93}, {0, 0, 1}, .1f, true}, {{0, 0, 20}, {0, 0, 1}, .1f, false}};
    const Sway sway[MAX_CARS];
    const Flash flash[MAX_CARS] = {{.5f, C_BOOMER}};
    const float bumped[arcade::BUMPERS] = {};
    const BallTail tail;
    Scene sc = {};
    sc.s.numCars = 2;
    sc.s.cars[0].pos = {0, -300, 17};
    sc.s.cars[0].boosting = sc.s.cars[0].supersonic = true;
    sc.s.cars[1].pos = {200, 100, 17};
    sc.s.cars[1].team = 1;
    sc.s.pads = ~0ull;
    sc.cam.pos = {0, -700, 250};
    sc.cam.rot = {{0, .966f, -.259f}, {-1, 0, 0}, {0, .259f, .966f}};
    sc.trails = trails.data();
    sc.parts = &spark;
    sc.numParts = 1;
    sc.time = 1;
    sc.ballHidden = false;
    sc.pulses = pulse;
    sc.waveT = .2f;
    sc.mood = .5f;
    sc.sway = sway;
    sc.flash = flash;
    sc.bumped = bumped;
    sc.tail = &tail;
    begin(320, 180, 0);
    scene(sc);
    end();
    glFinish();
}

void gfx::begin(int w, int h, uint32_t background) {
    takeLand(false);
    viewW = w;
    viewH = h;
    frame(0, 0, w, h);
    nuv = ndv = ndi = 0;
    sx = 2.f / (uiW = 1280);
    sy = 2.f / (uiH = 720);
    glDepthMask(GL_TRUE);
    float c[3];
    for (int i = 0; i < 3; i++) {
        c[i] = (background >> (16 - 8 * i) & 255) / 255.f;
        if (hdrMode) c[i] = sqrtf(3 * powf(c[i] * c[i] * .75f * TUNES[hdrMode - 1].paper, .8333f));
    }
    glClearColor(c[0], c[1], c[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

// The backdrop fills only what is still empty. All of it has the same depth, just short of the greatest, and is
// drawn front to back: the first triangle to reach a pixel keeps it, so no pixel is painted twice.
void backdrop(const Camera& cam, bool abyss) {
    glDepthFunc(GL_LESS);
    glDepthRangef(.99995f, .99995f);
    if (abyss) draw(land.abyss, cam.pos * .5f, {}, 2, 0, 0, 1, 0);  // four times its size, at half scale from the camera so that it stays in range
    draw(land.sky, cam.pos, {}, .25f, 0, 0, 1, 0);
    glDepthRangef(0, 1);
}

void gfx::area(float x, float y, float w, float h, float W, float H) {
    end();
    const int x0 = int(x / 1280 * viewW + .5f), x1 = int((x + w) / 1280 * viewW + .5f), y0 = int(y / 720 * viewH + .5f), y1 = int((y + h) / 720 * viewH + .5f);
    frame(x0, viewH - y1, x1 - x0, y1 - y0);
    sx = 2.f / (uiW = W);
    sy = 2.f / (uiH = H);
}

void gfx::sky(const Camera& cam) {
    viewProj = perspective(cam);
    look(cam);
    glUseProgram(p3);
    rgb3(uOver, 0, 0);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_DEPTH_TEST);
    bindLand();
    backdrop(cam, false);
    glDisable(GL_DEPTH_TEST);
}

void gfx::scene(const Scene& sc) {
    const Camera& cam = sc.cam;
    flare = sc.flare;
    const Snapshot& s = sc.s;
    viewProj = perspective(cam);
    look(cam);
    ndv = ndi = 0;
    // Flat things on the floor
    for (int i = 0; i < NUM_PADS; i++) {
        const bool on = s.pads >> i & 1, big = physics::padBig(i);
        const PadPlace at = padPlace(i);
        const float r = i >= CEILING_PADS ? 195 : big ? 150 : 74;
        if (!seen(at.p, r)) continue;
        const int n = big ? 14 : 8;
        if (on && len(at.p - cam.pos) < 4500) glow(at.p, at.x * (r * 1.9f), at.y * (r * 1.9f), 8, C_CHARGE, 105);  // like bloom, for the price of eight triangles
        disc(at.p, at.x * r, at.y * r, n, rgba(C_INK, big ? 200 : 150));
        band(at.p, at.x * r, at.y * r, .84f, 1, n, on ? rgba(C_CHARGE) : rgba(0x6a6890, 160));
    }
    auto shadow = [&](V3 p, V3 ax, V3 ay) {
        float a = 120 * clampf(1 - p.z / 1900, .25f, 1);
        if (fabsf(p.y) < field::Y - 40) disc({p.x, p.y, 0}, flat(ax), flat(ay), 12, rgba(C_INK, int(a)));
    };
    for (int i = 0; i < s.numCars; i++)
        if (!s.cars[i].demoed) {
            const CarView& c = s.cars[i];
            const float near = 1 - c.pos.z / 140;  // light from under the car, on the floor
            if (near > 0 && fabsf(c.pos.y) < field::Y - 90) glow({c.pos.x, c.pos.y, 0}, FLAT_X * 118, FLAT_Y * 118, 12, c.onGround && charging(c) ? C_CHARGE : NEON[c.team], int(235 * near));
            shadow(c.pos, c.rot.f * 74, c.rot.r * 54);
        }
    if (!sc.ballHidden) {
        const float low = 1 - s.ballPos.z / 700;  // its light on the floor, then its shadow
        if (low > 0 && fabsf(s.ballPos.y) < field::Y - 120) glow({s.ballPos.x, s.ballPos.y, 0}, {260, 0, 0}, {0, 260, 0}, 14, sc.ballHue, int(170 * low));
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
    if (sc.keepers)
        for (int t = 0; t < 2; t++) {
            bool kept = false;
            for (int i = 0; i < s.numCars; i++) kept |= s.cars[i].keeper && s.cars[i].team == t;
            keeperBox(t, kept, cam, sc.time);
        }
    plateScan(sc);
    int floorCorners = ndi;
    if (!sc.ballHidden && seen(s.ballPos - s.ballVel * .15f, 700)) ballTail(*sc.tail, s.ballPos, s.ballVel, sc.ballHue, sc.time, cam, s.danger > 0);
    if (!sc.ballHidden && seen(s.ballPos, 260)) {
        // A halo, and sparks that circle the ball. Their orbits come from the clock, so nothing has to be stored.
        const V3 o = s.ballPos;
        const float far = len(o - cam.pos), size = fmaxf(1, far / 2600);
        glow(o, cam.rot.r * (200 * size), cam.rot.u * (200 * size), 14, sc.ballHue, s.holder >= 0 && s.holder == sc.car ? 45 : 120);
        for (int i = 0; i < 12 && far < 4500; i++) {
            const float t = sc.time * (.7f + .13f * (i % 5)) + i * 2.4f, tilt = i * 1.3f, r = 112 + 22 * sinf(t * 1.7f + i);
            const V3 at = o + V3(cosf(t), sinf(t) * cosf(tilt), sinf(t) * sinf(tilt)) * r;
            const float z = fmaxf(3.4f, far * .0016f) * (.35f + .65f * fabsf(sinf(t * 2.3f + i)));  // twinkling
            const V3 a = cam.rot.r * z, b = cam.rot.u * z;
            const uint32_t c = rgba(i % 3 ? 0xffffff : sc.ballHue, 235);
            dtri(at + a, at + b, at - a, c);
            dtri(at + a, at - a, at - b, c);
        }
    }
    if (!sc.ballHidden && s.holder >= 0 && seen(s.ballPos, 400)) {  // held: a ring round it that runs out, and sparks that tie it to the car
        const V3 b = s.ballPos, o = s.cars[s.holder].pos;
        const float left = clampf(s.hold / arcade::HOLD_TIME, 0, 1);
        const bool own = s.holder == sc.car;  // less of it when it is in front of your own eyes
        if (!own) glow(b, cam.rot.r * 250, cam.rot.u * 250, 16, C_KEEP, 120);
        const float out = own ? 130 : 138;
        const int N = 32, on = int(N * left + .99f);
        for (int k = 0; k < on; k++) {
            const float a0 = 1.5708f - 2 * float(M_PI) * k / N, a1 = a0 - 2 * float(M_PI) / N;
            const V3 u = cam.rot.r * cosf(a0) + cam.rot.u * sinf(a0), v = cam.rot.r * cosf(a1) + cam.rot.u * sinf(a1);
            const uint32_t c = rgba(s.hold < 1 && fmodf(sc.time * 8, 1) < .5f ? 0xffffff : C_KEEP, 240);
            dtri(b + u * 122, b + u * out, b + v * out, c);
            dtri(b + u * 122, b + v * out, b + v * 122, c);
        }
        const int seed = int(sc.time * 24) * 11;
        for (int k = 0; k < 3 && !own; k++) bolt(o + s.cars[s.holder].rot.r * ((k - 1) * 40.f), b + (cam.rot.r * float(k - 1) + cam.rot.u * (k == 1 ? .9f : -.3f)) * 80, cam, 2.6f, rgba(k == 1 ? 0xffffff : 0xd9a6ff, 230), seed + k * 17);
    }
    if (!sc.ballHidden && s.danger > 0 && seen(s.ballPos, 500)) {  // a dangerous one burns: nobody should miss it
        const V3 o = s.ballPos, x = cam.rot.r, y = cam.rot.u;
        const float beat = .5f + .5f * sinf(sc.time * 18), far = fmaxf(1, len(o - cam.pos) / 3000);
        const uint32_t team = s.dangerBy >= 0 ? NEON[s.cars[s.dangerBy].team] : C_WHITE;
        glow(o, x * ((420 + 90 * beat) * far), y * ((420 + 90 * beat) * far), 20, C_MARK, 210);
        glow(o, x * 230, y * 230, 16, C_YELLOW, 120 + int(90 * beat));
        spikes(o, 88, (190 + 50 * beat) * sqrtf(far), 22, 20, sc.time * 5, cam, rgba(C_MARK, 245));
        spikes(o, 88, 158 * sqrtf(far), 12, 14, -sc.time * 7, cam, rgba(C_YELLOW, 245));
        for (int k = 0; k < 3; k++) {  // hoops that tumble round it, one in the colour of the team that it belongs to
            const float a = sc.time * (4 + k) + k * 2.1f, R = (170 + 26 * k) * sqrtf(far);
            band(o, V3(cosf(a), sinf(a), 0) * R, V3(-sinf(a) * cosf(a * .7f), cosf(a) * cosf(a * .7f), sinf(a * .7f)) * R, .9f, 1, 24, rgba(k == 1 ? C_WHITE : k ? team : C_MARK, 240));
        }
    }
    if (!sc.ballHidden && sc.pinched > .05f && len(s.ballPos - cam.pos) < 7000) {  // a pinched ball crackles
        const int spark = int(sc.time * 26) * 11;
        const float reach = 120 + 90 * sc.pinched;
        for (int k = 0; k < 7; k++) {
            const float a = spark * .9f + k * .9f, z = sinf(spark * 1.3f + k * 2.1f), q = sqrtf(1 - z * z);
            const V3 d(cosf(a) * q, sinf(a) * q, z), e(cosf(a + .8f) * q, sinf(a + .8f) * q, -z * .4f);
            bolt(s.ballPos + d * 92, s.ballPos + e * reach, cam, 3.4f, rgba(k % 3 ? C_PINCH : 0xffffff, int(255 * fminf(1, sc.pinched * 2))), spark + k * 19);
        }
        glow(s.ballPos, cam.rot.r * (260 * sc.pinched + 100), cam.rot.u * (260 * sc.pinched + 100), 16, C_PINCH, int(170 * sc.pinched));
    }
    if (!sc.ballHidden) overLine(s.ballPos);
    pinballParts(sc);
    if (sc.waveT < 1.6f)  // gravity goes: a ring races out across the floor from the goal
        for (int k = 0; k < 3; k++) {
            const float t = sc.waveT - k * .13f, r = t * 8200;
            if (t > 0) band({sc.waveAt.x, sc.waveAt.y, 8}, {r, 0, 0}, {0, r, 0}, 1 - 120 / (r + 130), 1, 40, rgba(k ? 0xb48cff : 0xffffff, int((k ? 120 : 220) * (1 - t / 1.6f))));
        }
    for (int i = 0; i < MAX_PULSES; i++) if (sc.pulses[i].t < Pulse::LIFE) pulse(sc.pulses[i], s.ballPos, cam);
    for (int i = 0; i < s.numCars; i++) {  // a flip in hand is a ring of light under the wheels
        const CarView& c = s.cars[i];
        if (!(sc.charged >> i & 1) || c.demoed) continue;
        const V3 o = c.pos - UP * 24;
        const float k = 66 + 4 * sinf(sc.time * 9);
        band(o, FLAT_X * k, FLAT_Y * k, .84f, 1, 20, rgba(C_RESET, 220));
        band(o, FLAT_X * k, FLAT_Y * k, 1, 1.28f, 20, rgba(C_RESET, 70));
    }
    for (int i = 0; i < NUM_PADS; i++) {  // and light that stands on every full one, which shows it from far off, where the pad itself is a thin line
        const PadPlace at = padPlace(i);
        const float r = i >= CEILING_PADS ? 230 : physics::padBig(i) ? 190 : 105;
        if (!(s.pads >> i & 1) || !seen(at.p, r) || !room(6, 12)) continue;
        const V3 side = norm(cross(at.n, at.p - cam.pos)) * r, up = at.n * (r * .8f);
        const V2* half = corners(8);
        const int o = ndv;
        point(at.p, rgba(C_CHARGE, 95));
        for (int k = 0; k < 5; k++) point(at.p + side * half[k].x + up * half[k].y, rgba(C_CHARGE, 0));
        for (int k = 1; k < 5; k++) for (int j : {0, k, k + 1}) di[ndi++] = uint16_t(o + j);
    }
    for (int i = 0; i < s.numCars; i++) {
        lastingWall(physics::wall(i), s.cars[i], cam, NEON[s.cars[i].team], i == sc.car);
        if (s.cars[i].demoed) continue;
        trail(sc.trails[i], s.cars[i], cam);
        if (seen(s.cars[i].pos, 260)) carEffects(s.cars[i], sc.flash[i], cam, sc.time, i, i == sc.car);
    }
    for (int i = 0; i < sc.numParts; i++) {
        const Particle& p = sc.parts[i];
        if (p.life <= 0 || !seen(p.p, 30)) continue;
        float z = fminf(p.size * clampf(p.life / p.span, 0, 1), len(p.p - cam.pos) * .035f);
        V3 a = (cam.rot.r + cam.rot.u) * z, b = (cam.rot.u - cam.rot.r) * z;
        dquad(p.p + a, p.p + b, p.p - a, p.p - b, p.color);
    }
    if (sc.seek > 0) seeker(sc);
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(ndv * sizeof(DV)), dv, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibDyn);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(ndi * 2), di, GL_STREAM_DRAW);

    glUseProgram(p3);
    rgb3(uOver, 0, 0);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // The arena is convex, so its layers go down in order with no depth
    // comparison. That avoids shimmer between coplanar paint and floor.
    glDepthFunc(GL_ALWAYS);
    const Basis I;
    // Surfaces seen from behind are left out here. A goal is behind the walls,
    // unless the camera is in it or beyond that end of the arena.
    const int nearGoal = cam.pos.y > field::Y ? 1 : cam.pos.y < -field::Y ? 0 : -1;
    const bool outside = nearGoal >= 0 || len(keepInside(cam.pos, 0) - cam.pos) > 1;
    // Without gravity the lights fail, then settle into a dim violet. The shader already mixes in a colour, so this is free.
    auto dim = [&](uint32_t c, float k) { rgb3(uOver, c, k * sc.mood * (1 - .85f * sc.flare.much)); };  // after the lights of a goal
    bindLand();
    dim(0x0d0628, .5f);
    for (int i = 0; i < 2; i++) if (i != nearGoal && seen({0, i ? field::Y + 440 : -field::Y - 440, 430}, 1100)) draw(land.goals[i], {}, I, 1, 0, 0, .8f, .3f);
    draw(land.shell, {}, I, 1, 0, 0, .8f, .3f);
    if (land.windows.count) {  // holes, as far as depth goes, so that what is outside shows in them
        glDepthRangef(1, 1);
        draw(land.windows, {}, I, 1, 0, 0, 1, 0);
        glDepthRangef(0, 1);
    }
    dim(0x2a0f52, .35f);
    if (land.creature[0].count) {  // they move in steps, like their ancestors, and look at the field
        glDepthFunc(GL_LEQUAL);
        for (int i = 0; i < 6; i++) {
            const float beat = floorf(sc.time * 2 + i * .37f), step = fabsf(fmodf(beat, 16) - 8) - 4, s = i % 2 ? 1.f : -1.f;
            const V3 at(s * (5600 + 500 * (i % 3)), (i / 2 - 1) * 4700 + step * 190, 1750 + 330 * (i * 5 % 4) + (fmodf(beat, 2) ? 60 : 0));
            if (seen(at, 800)) draw(land.creature[i / 2 % 2 ^ (i & 1)], at, lookAlong(V3(-at.x, -at.y * .3f, 0)), 1, 0, 0, 1, 0);
        }
        glDepthFunc(GL_ALWAYS);
    }
    backdrop(cam, outside);
    // The walls of the goals are three quarters clear
    auto net = [&](int i) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        glBlendColor(0, 0, 0, .25f);
        glDepthMask(GL_FALSE);
        draw(land.nets[i], {}, I, 1, 0, 0, .8f, .3f);
        glDepthMask(GL_TRUE);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_BLEND);
    };
    bindLand();
    if (land.windows.count) {  // a hint of glass
        glEnable(GL_BLEND);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        glBlendColor(0, 0, 0, .1f);
        glDepthMask(GL_FALSE);
        draw(land.windows, {}, I, 1, 0, 0, 1, 0);
        glDepthMask(GL_TRUE);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_BLEND);
    }
    glDepthFunc(GL_LEQUAL);
    for (int i = 0; i < 2; i++) if (i != nearGoal && seen({0, i ? field::Y + 440 : -field::Y - 440, 430}, 1100)) net(i);
    glDepthFunc(GL_ALWAYS);
    // The upper walls are clear from inside: only their lights are drawn
    dim(0xa56bff, .6f);
    draw(land.decals, {}, I, 1, 0, 0, .8f, .3f);
    dim(0, 0);
    glDepthMask(GL_FALSE);  // the curtain round a goalkeeper's box hides nothing behind it
    uFlare.set(0, 0, 0, 0);
    drawDynamic(0, floorCorners);
    bindStatic();
    bumpers(sc);
    glDepthMask(GL_TRUE);
    if (nearGoal >= 0) { bindLand(); net(nearGoal); draw(land.goals[nearGoal], {}, I, 1, 0, 0, .8f, .3f); }
    bindStatic();

    glDepthFunc(GL_LEQUAL);
    for (int i = 0; i < s.numCars; i++)
        if (!s.cars[i].demoed) drawCar(s.cars[i], sc.sway[i], sc.flash[i], sc.wheelSpin[i], len(s.cars[i].pos - cam.pos), sc.time);
    const bool inHand = s.holder >= 0 && s.holder == sc.car;  // your own goalkeeper's: you see through it
    if (!sc.ballHidden && !inHand && seen(s.ballPos, 110)) drawBall(s.ballPos, s.ballRot, cam, sc.ballHue, sc.time);
    for (int i = 0; i < arcade::BOOMERS; i++)
        if (s.boomers >> i & 1 && seen(arcade::boomerPos(i), 100)) drawBall(arcade::boomerPos(i), {}, cam, C_BOOMER, sc.time * 2, 1.05f, true);
    Basis spin;
    spin.f = {cosf(sc.time * 2), sinf(sc.time * 2), 0};
    spin.r = {-spin.f.y, spin.f.x, 0};
    for (int i = 0; i < NUM_PADS; i++)
        if (physics::padBig(i) && (s.pads >> i & 1)) {
            const PadPlace at = padPlace(i);
            const V3 p = at.p + at.n * (i >= CEILING_PADS ? 140 : 90) + V3(0, 0, 10 * sinf(sc.time * 3 + i));
            if (seen(p, 130)) draw(mBattery, p, spin, CAR_SCALE * (i >= CEILING_PADS ? 1.45f : .7f), 0, 5);
        }
    glDepthMask(GL_FALSE);
    if (!sc.ballHidden && inHand && seen(s.ballPos, 110)) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        glBlendColor(0, 0, 0, .4f);
        drawBall(s.ballPos, s.ballRot, cam, sc.ballHue, sc.time);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_BLEND);
    }
    drawDynamic(floorCorners, ndi - floorCorners);
    if (outside && nearGoal < 0) {
        // The camera has passed through a wall: show what is in the way as tinted glass. From behind a goal nothing is
        bindLand();
        glEnable(GL_BLEND);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        glCullFace(GL_FRONT);
        glBlendColor(0, 0, 0, .2f);
        draw(land.shell, {}, I, 1, 0, 0, 1, .1f);
        draw(land.glass, {}, I, 1, 0, 0, 1, .1f);
        glBlendColor(0, 0, 0, .3f);
        draw(land.decals, {}, I, 1, 0, 0, 1, 0);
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
    int n = int(ceilf(fabsf(to - from) / fmaxf(.12f, .7f / sqrtf(r1))));
    if (!r0 && to - from > 6.28f) {  // a full disc is cut into bands from side to side: half as many as there are slices
        n = (n + 1) / 2;
        for (int i = 0; i < n; i++) {
            const float a = float(M_PI) * i / n, b = float(M_PI) * (i + 1) / n, x0 = r1 * cosf(a), y0 = r1 * sinf(a), x1 = r1 * cosf(b), y1 = r1 * sinf(b);
            const V3 p[4] = {{cx + x0, cy + y0, 0}, {cx + x1, cy + y1, 0}, {cx + x0, cy - y0, 0}, {cx + x1, cy - y1, 0}};
            uiQuad(p, SOLID, 8, c);
        }
        return;
    }
    for (int i = 0; i < n; i++) {
        float a = lerpf(from, to, float(i) / n), b = lerpf(from, to, float(i + 1) / n);
        const V3 p[4] = {{cx + cosf(a) * r0, cy + sinf(a) * r0, 0}, {cx + cosf(b) * r0, cy + sinf(b) * r0, 0},
                         {cx + cosf(a) * r1, cy + sinf(a) * r1, 0}, {cx + cosf(b) * r1, cy + sinf(b) * r1, 0}};
        uiQuad(p, SOLID, 8, c);
    }
}
void gfx::end(bool backdrop) {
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
    const float scale = uiScale();
    const int width = int(uiW * scale + .5f), height = int(uiH * scale + .5f);
    const bool fit = !backdrop && (width != frameW || height != frameH);
    if (fit) glViewport(frameX + (frameW - width)/2, frameY + (frameH - height)/2, width, height);
    glDrawElements(GL_TRIANGLES, nuv / 4 * 6, GL_UNSIGNED_SHORT, 0);
    if (fit) glViewport(frameX, frameY, frameW, frameH);
    glDisableVertexAttribArray(3);
    glDisable(GL_BLEND);
    nuv = 0;
}

void gfx::preview(int body, int team, float angle, float x, float y, float w, float h, bool boosting) {
    float scale = fminf(viewW / 1280.f, viewH / 720.f);
    const int pw = int(w * scale), ph = int(h * scale);
    const int px = int(viewW * .5f + (x - 640) * scale), py = int(viewH * .5f + (360 - y) * scale) - ph;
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
    cam.aspect = w / h;
    cam.fov = 2 * atanf(.185f * cam.aspect) * 180 / float(M_PI);
    viewProj = perspective(cam);
    look(cam);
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
    drawCar(c, Sway(), Flash(), 0, 330, angle);
    glViewport(0, 0, viewW, viewH);
}
