#include "cars.h"
#include "platform.h"
#include "world.h"
#include "../../boostline/src/font_data.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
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
struct UV { int16_t x, y; uint16_t u, v; float s; uint32_t c; };       // interface, 16 bytes. x and y in sixteenths of a pixel
constexpr int MAX_DV = 14000, MAX_DI = 24000, MAX_UQ = 2400;
DV dv[MAX_DV];
uint16_t di[MAX_DI];  // its triangles, so that corners which meet are sent and worked out once
UV uv[MAX_UQ * 4];
int ndv = 0, ndi = 0, nuv = 0;

// What draws the world: the plain programs, and the ones with the lines of an old screen
struct Solid { GLuint id = 0; GLint mvp, L, k, tint, over, bias, rows, part; } solids[2], sieve;
struct Boxes { GLuint id = 0; GLint mvp, L, hue, ph, rows; } boxes[2];
int lines = 0;  // which of the two is in use
// How large things are drawn, against a picture 1280 wide. Every distance at which something may be left out or drawn with less
// goes by this: twice the pixels show twice as far, and a smaller picture gets by with less close by
float sharp = 1;
float eye(float far) { return far / sharp; }
GLuint p2, pFlat, vbDyn, ibDyn, vbUi, ibQuad, font;
GLint uMvp, uL, uK, uTint, uOver, uScale, uFlatScale;
// Cars and items, and the track that is loaded. Where a point is comes first for all of them, and what it looks like after that
// for all of them: a tile-based graphics chip works out where a triangle is before it knows whether anything of it shows, and
// then never reads the second part of one that does not
struct Buffers { GLuint v = 0, i = 0; size_t looks = 0; bool inked = false; } models, place;
struct Where { int16_t x, y, z, layer; };
struct WhereInked { int16_t x, y, z, layer; int8_t ox, oy, oz, ow; };  // only the models have outlines
struct Looks { int8_t nx, ny, nz, nw; uint32_t c; };
Garage garage;
Mesh mBox, mBoxFar, mBoxDot, mModule, mModuleMid, mModuleFar, mDisc, mSeeker, mGlitch, mPurge;
World world, made;          // `made` belongs to the loading thread until useTrack() takes it
bool ready = false;
Pack modelPack;
std::thread builder;
GLint uBias;
float hair = 0;
float sx = 1, sy = 1;
int viewW = 1, viewH = 1, areaW = 1, areaH = 1;
float uiW = 1280, uiH = 720;
// Keep 3D full bleed. Only the overlay uses a centered, uniform scale.
int frameX, frameY, frameW, frameH;
void frame(int x, int y, int w, int h) {
    frameX = x; frameY = y; frameW = w; frameH = h;
    glViewport(x, y, w, h);
}
float uiScale() { return fminf(frameW / uiW, frameH / uiH); }

// p.w is the layer of paint that lies on a surface: it moves a hair towards the eye, so that it never flickers through what
// it is painted on, even far away where the depth buffer can't tell them apart. `bias` is that hair, see gfx::init
// `show` turns a colour into what the screen is sent. For a normal picture that is the colour itself. For HDR it is HLG, which
// for all but the brightest is close to what a normal picture holds, so that light still adds up the way it does there. It is
// done to the corners, and costs the pixels nothing. White on the interface gets the brightness of paper, and what glows gets
// several times that. The colours reach further out than a normal screen can: they are taken as if meant for a wider one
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
const char* VS3 = R"(attribute vec4 p;attribute vec4 n;attribute vec4 c;attribute vec3 o;
uniform mat4 mvp;uniform vec3 L;uniform vec4 k;uniform vec4 tint;uniform vec4 over;uniform float bias;varying lowp vec4 v;
void main(){gl_Position=mvp*vec4(p.xyz+o*k.z,1.);gl_Position.z-=p.w*bias*gl_Position.w;
float d=max(floor(max(dot(n.xyz,L),0.)*4.+.5)*.25,n.w);
vec3 b=mix(tint.rgb*c.rgb,c.rgb,max(c.a,k.w))*(k.x+k.y*d);
v=vec4(show(mix(b,over.rgb,over.a),max(step(.996,n.w),k.w*.25)),mix(1.,c.a,k.w));})";
// A Mystery Box: Boostline's ball of drifting light, cut into voxels that will not stay in place. All of it
// happens to the corners, so a box costs one draw call. o is the middle of a corner's voxel, c three random numbers,
// ph the time wrapped at three speeds, and a number that jumps for the glitches.
const char* VSB = R"(attribute vec3 p;attribute vec4 n;attribute vec4 c;attribute vec3 o;
uniform mat4 mvp;uniform vec3 L;uniform vec3 hue;uniform vec4 ph;varying lowp vec4 v;
void main(){float s=c.r*6.2832;vec3 d=normalize(o+vec3(.0001));vec3 at=o*3584.;
float core=step(dot(o,o),.01);
float loose=pow(max(0.,sin(ph.x*2.+s)*.5+sin(ph.y*3.+c.g*6.2832)*.5),7.)*(1.-core);
float tear=step(.9,fract(c.g*7.+ph.w))*(1.-core);
vec3 q=d*2.4;
q+=.75*sin(q.yzx*1.6+vec3(ph.x,ph.y,-ph.x));q+=.4*sin(q.zxy*2.7+vec3(-ph.y*2.,ph.x,ph.z));
float a=abs(sin(q.x)+sin(q.y)+sin(q.z)),b=abs(sin(q.x*1.9+q.z)+sin(q.y*2.1-ph.x));
float wisp=.14/(a+.14),thin=.06/(b+.06);
vec3 w=at+d*(120.*sin(ph.x*3.+s)+2300.*loose)+tear*(c.rgb-.5)*1700.+(p-at)*(1.-.55*loose);
gl_Position=mvp*vec4(w,1.);
float r=abs(d.z),ring=step(r,.1),groove=step(r,.36)*(1.-ring);
vec3 k=hue*(.5+wisp*1.1)+vec3(.85,.95,1.)*(thin*.5+wisp*wisp*.5);
k=mix(k,hue*.16+vec3(.02,.01,.06),groove);k=mix(k,vec3(1.),max(ring,tear));
k*=.74+.4*max(dot(n.xyz,L),0.);
v=vec4(show(mix(k,mix(hue,vec3(1.),.6),core),.35+.65*core),1.);})";
const char* FS3 = "varying lowp vec4 v;void main(){gl_FragColor=v;}";
// The same with the lines of an old tube: one row of pixels in every few is a little darker. Whatever is drawn darkens itself, so
// the lines cost no layer of their own. That holds for light as well, since it is scaled by what it adds
const char* FSC = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform vec2 rows;varying lowp vec4 v;
void main(){lowp float s=fract(gl_FragCoord.y*rows.x)<.34?rows.y:1.;gl_FragColor=vec4(v.rgb*s,v.a);})";
// For what gives way to a version with less of it: one keeps some of the pixels, in a fine pattern, and the other has the rest. So
// neither is ever seen to come or go. Only what is right at the change is drawn this way. part: how many pixels are left out, or
// kept if it is below 0
const char* FSD = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform vec2 rows;uniform float part;varying lowp vec4 v;
float two(vec2 a){return fract(a.x*.5+a.y*a.y*.75);}
void main(){vec2 p=floor(mod(gl_FragCoord.xy,4.));float b=two(floor(p*.5))*.25+two(mod(p,2.))+.03;
if(part>0.?b<part:b>=-part)discard;
lowp float s=fract(gl_FragCoord.y*rows.x)<.34?rows.y:1.;gl_FragColor=vec4(v.rgb*s,v.a);})";
const char* VS2 = R"(attribute vec2 p;attribute vec2 t;attribute float s;attribute vec4 c;uniform vec2 scale;
varying mediump vec3 u;varying lowp vec4 v;
void main(){gl_Position=vec4(p.x*scale.x-1.,1.-p.y*scale.y,0.,1.);u=vec3(t,s);v=vec4(show(c.rgb,0.),c.a);})";
const char* FS2 = R"(precision mediump float;varying mediump vec3 u;varying lowp vec4 v;uniform sampler2D f;
void main(){float a=clamp((texture2D(f,u.xy).a-.5)*u.z+.5,0.,1.);gl_FragColor=vec4(v.rgb,v.a*a);})";

GLuint program(const char* vs, const char* fs, const char* const* attrs, int n) {
    GLuint p = glCreateProgram();
    char tune[120] = "";
    if (hdrMode) { const Tune& t = TUNES[hdrMode - 1]; snprintf(tune, sizeof tune, "#define PAPER %.6f\n#define GLOWS %.6f\n#define TOE %.6f\n", t.paper, t.glow, t.toe); }
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        const char* src[3] = {tune, hdrMode ? HLG : PLAIN, i ? fs : vs};
        if (i) glShaderSource(s, 1, &src[2], nullptr); else glShaderSource(s, 3, src, nullptr);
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
    // Mystery Box: a ball of voxels round a bright core. Its shader does the rest
    for (Mesh* m : {&mBox, &mBoxFar, &mBoxDot}) {
        b.begin(1 / CAR_SCALE);
        const int N = m == &mBox ? 3 : m == &mBoxFar ? 2 : 1;  // voxels from the middle to the edge
        const float R = 54, E = R / (N + .5f);
        uint32_t seed = 77;
        for (int x = -N; x <= N; x++)
            for (int y = -N; y <= N; y++)
                for (int z = -N; z <= N; z++) {
                    const V3 at = {float(x), float(y), float(z)};
                    const float far = len(at);
                    const bool core = far < .5f;
                    if (!core && (far > N + .4f || far <= N - .75f)) continue;
                    const V3 c = at * E;
                    const float h = core ? R * .55f : E * .47f;
                    const size_t from = b.out.size();
                    for (int f = 0; f < 6; f++) {
                        const V3 n = V3(f / 2 == 0, f / 2 == 1, f / 2 == 2) * (f & 1 ? 1.f : -1.f), u(n.y, n.z, n.x), w = cross(n, u);
                        if (!core && dot(n, at) < .3f) continue;  // turned inwards
                        b.quad(c + (n - u - w) * h, c + (n + u - w) * h, c + (n + u + w) * h, c + (n - u + w) * h, n, 0);
                    }
                    seed = seed * 1664525u + 1013904223u;
                    for (size_t i = from; i < b.out.size(); i++) {
                        SV& q = b.out[i];
                        q.c = seed >> 8 | 0xff000000u;
                        const V3 o = c * (64 * 127 / 3584.f);
                        q.ox = int8_t(lrintf(o.x)); q.oy = int8_t(lrintf(o.y)); q.oz = int8_t(lrintf(o.z));
                    }
                }
        *m = b.end();
    }
    // Data Acceleration Module: a daughterboard that stands on its gold contacts, with parts on both faces. The second one has only what shows from some way off
    for (Mesh* m : {&mModule, &mModuleMid}) {
        const bool all = m == &mModule;
        b.begin(1 / CAR_SCALE);
        const uint32_t board = rgba(0x0e7a4a, GLOW), dark = rgba(0x085236, GLOW), copper = rgba(0xffc23d, GLOW), trace = rgba(0x7dffb2, GLOW), chip = rgba(0x120f2a, GLOW), grey = rgba(0x3a3560, GLOW);
        const float T = 3;  // half its thickness
        b.box({-T, -46, -26}, {T, 46, 32}, dark);
        for (float s : {-1.f, 1.f}) {  // a rim of gold, wide enough to read from far off
            b.box({-T - 1, s * 46 - 3, -26}, {T + 1, s * 46 + 3, 35}, copper);
            auto flat = [&](float y0, float z0, float y1, float z1, uint32_t c, int layer = 1) {
                b.layer = int16_t(layer);
                b.quad({s * (T + .3f * layer), y0, z0}, {s * (T + .3f * layer), y1, z0}, {s * (T + .3f * layer), y1, z1}, {s * (T + .3f * layer), y0, z1}, {s, 0, 0}, c);
                b.layer = 0;
            };
            auto part = [&](float y0, float z0, float y1, float z1, float high, uint32_t c) {  // a box without the side that lies on the board
                const float x = s * T, X = s * (T + high);
                b.quad({X, y0, z0}, {X, y1, z0}, {X, y1, z1}, {X, y0, z1}, {s, 0, 0}, c);
                for (float e : {-1.f, 1.f}) {
                    const float y = e < 0 ? y0 : y1, z = e < 0 ? z0 : z1;
                    b.quad({x, y, z0}, {X, y, z0}, {X, y, z1}, {x, y, z1}, {0, e, 0}, c);
                    b.quad({x, y0, z}, {X, y0, z}, {X, y1, z}, {x, y1, z}, {0, 0, e}, c);
                }
            };
            flat(-43, -26, 43, 32, board);
            if (all) {
                for (int i = 0; i < 9; i++) flat(-38 + i * 8.8f, -38, -32.5f + i * 8.8f, -24, copper, 2);  // the contacts, over the tongue below
                // Traces run from the contacts up to the processor, and on to the small chips
                for (int i = 0; i < 4; i++) { const float y = -9 + i * 6.f; flat(y - 1, -24, y + 1, -8, trace, 2); }
                for (float e : {-1.f, 1.f}) {
                    flat(fminf(e * 15, e * 30), 7, fmaxf(e * 15, e * 30), 9.5f, trace, 2); flat(fminf(e * 15, e * 34), 1, fmaxf(e * 15, e * 34), 3.5f, trace, 2);
                    flat(e * 34 - 1.2f, -20, e * 34 + 1.2f, 3.5f, trace, 2);
                    flat(e * 38 - 4, 23, e * 38 + 4, 31, copper, 2);  // the screw holes
                    part(e * 30 - 7, 8, e * 30 + 7, 20, 4, chip);
                    part(e * 24 - 5, -20, e * 24 + 5, -10, 7, rgba(0xb79bff, GLOW));  // capacitors
                }
                for (int i = 0; i < 3; i++) part(-14 + i * 11.f, 24, -8 + i * 11.f, 29, 3, grey);
            } else flat(-38, -38, 40, -24, copper, 2);
            // The processor, with the two arrows that say what it is for
            part(-16, -8, 16, 21, 6, chip);
            for (float z : {-6.f, 5.f})
                for (float e : {-1.f, 1.f}) { const float x = s * (T + 6.6f); b.layer = 1; b.quad({x, 0, z + 14}, {x, 0, z + 7}, {x, e * 12, z}, {x, e * 12, z + 7}, {s, 0, 0}, white); b.layer = 0; }
        }
        b.box({-T, -40, -39}, {T, 42, -26}, dark);
        b.box({-T - 1, -49, 32}, {T + 1, 49, 36}, copper);
        *m = b.end();
    }
    {   // From far away: the same colours in the same places
        b.begin(1 / CAR_SCALE);
        const uint32_t board = rgba(0x0e7a4a, GLOW), copper = rgba(0xffc23d, GLOW);
        const float T = 3;
        b.box({-T, -46, -26}, {T, 46, 32}, board);
        b.box({-T - 1, -49, 32}, {T + 1, 49, 38}, copper);
        b.box({-T - 1, -40, -39}, {T + 1, 42, -26}, copper);
        b.box({-T - 4, -18, -10}, {T + 4, 18, 22}, white);
        mModuleFar = b.end();
    }
    const V3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    {  // Disc: a thick wheel with eight teeth, like something out of a toy box
        b.begin(1 / CAR_SCALE);
        const uint32_t blue = rgba(0x2fb4ff, GLOW), orange = rgba(0xff7a1a, GLOW);
        const float T = 9;
        for (float s : {-1.f, 1.f}) {
            ngon(b, Z * (T * s), X, Y, 13, 24, 8, Z * s, core);
            ngon(b, Z * (T * s), X, Y, 24, 37, 16, Z * s, blue);
            ngon(b, Z * ((T + 4) * s), X, Y, 0, 13, 8, Z * s, orange);
            b.layer = 1; ngon(b, Z * (T * s), X, Y, 28, 32, 16, Z * s, white); b.layer = 0;
        }
        for (int i = 0; i < 16; i++) {
            const float a = 2 * float(M_PI) * i / 16, e = 2 * float(M_PI) * (i + 1) / 16;
            const V3 p = X * cosf(a) + Y * sinf(a), q = X * cosf(e) + Y * sinf(e);
            b.quad(p * 37 - Z * T, q * 37 - Z * T, q * 37 + Z * T, p * 37 + Z * T, p + q, i & 1 ? blue : core);
            if (i & 1) continue;
            const V3 t = q * 52;  // a tooth, hooked the way it turns
            for (float s : {-1.f, 1.f}) b.tri(p * 37 + Z * (T * s), q * 37 + Z * (T * s), t + Z * (T * .6f * s), Z * s, orange);
            b.quad(p * 37 - Z * T, t - Z * (T * .6f), t + Z * (T * .6f), p * 37 + Z * T, p, white);
            b.quad(q * 37 - Z * T, t - Z * (T * .6f), t + Z * (T * .6f), q * 37 + Z * T, q - p, orange);
        }
        mDisc = b.end();
    }
    {  // Seeker: a fat toy rocket with three fins
        b.begin(1 / CAR_SCALE);
        const uint32_t red = rgba(0xff5a1f, GLOW), lime = rgba(0x9dff2e, GLOW);
        const int N = 8;
        for (int i = 0; i < N; i++) {
            const float a = 2 * float(M_PI) * i / N, e = 2 * float(M_PI) * (i + 1) / N;
            auto P = [&](float t, float r, float x) { return V3(x, cosf(t) * r, sinf(t) * r); };
            const V3 o = P((a + e) / 2, 1, 0);
            b.tri(P(a, 19, 26), P(e, 19, 26), {62, 0, 0}, o + X * .3f, red);
            b.quad(P(a, 19, 26), P(e, 19, 26), P(e, 24, 4), P(a, 24, 4), o, white);
            b.quad(P(a, 24, 4), P(e, 24, 4), P(e, 22, -16), P(a, 22, -16), o, i & 1 ? lime : core);
            b.quad(P(a, 22, -16), P(e, 22, -16), P(e, 14, -36), P(a, 14, -36), o, i & 1 ? core : lime);
            b.tri({-36, 0, 0}, P(a, 14, -36), P(e, 14, -36), -X, red);
        }
        for (int i = 0; i < 3; i++) {
            const float a = 2 * float(M_PI) * i / 3;
            const V3 d(0, cosf(a), sinf(a)), t = cross(X, d) * 2;
            for (float s : {-1.f, 1.f}) b.quad(V3(4, 0, 0) + d * 13 + t * s, V3(-30, 0, 0) + d * 10 + t * s, V3(-46, 0, 0) + d * 36 + t * s, V3(-26, 0, 0) + d * 36 + t * s, t * s, red);
        }
        for (int i = 0; i < 12; i++) if (i % 3) {  // the sight it aims through
            const float a = 2 * float(M_PI) * i / 12, e = 2 * float(M_PI) * (i + 1) / 12;
            const V3 p(26, cosf(a), sinf(a)), q(26, cosf(e), sinf(e));
            for (float s : {-1.f, 1.f}) b.quad({26 + s, p.y * 34, p.z * 34}, {26 + s, q.y * 34, q.z * 34}, {26 + s, q.y * 41, q.z * 41}, {26 + s, p.y * 41, p.z * 41}, {s, 0, 0}, white);
        }
        mSeeker = b.endOutlined();
    }
    {  // Malware: a bug of voxels, with a hard shell, six legs and two eyes
        b.begin(1 / CAR_SCALE);
        auto cube = [&](float x, float y, float z, float hx, float hy, float hz, uint32_t c) { b.box({x - hx, y - hy, z - hz}, {x + hx, y + hy, z + hz}, c); };
        cube(-6, 0, 2, 26, 18, 11, core); cube(-6, -12, 15, 24, 9, 7, pink); cube(-6, 12, 15, 24, 9, 7, pink); cube(-8, 0, 20, 14, 5, 6, white);
        cube(27, 0, 4, 10, 13, 9, rgba(0x5a1a6a)); cube(34, -8, 9, 5, 4, 4, white); cube(34, 8, 9, 5, 4, 4, white);
        for (float s : {-1.f, 1.f}) {
            for (int i = 0; i < 3; i++) { const float x = 14 - i * 20.f; cube(x, s * 26, 2, 4, 9, 4, pink); cube(x + (1 - i) * 5, s * 38, -8, 4, 4, 10, white); }
            cube(42, s * 12, 18, 9, 2.5f, 2.5f, pink); cube(50, s * 15, 23, 3.5f, 3.5f, 3.5f, white);
        }
        for (int i = 0; i < 4; i++) cube(-24 + i * 17.f, (i & 1 ? 20 : -20), 30 + 6 * (i % 3), 5, 5, 5, i & 1 ? pink : rgba(0x5a1a6a));  // bits of it that will not stay on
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
uint32_t boxHue(float time, int c) {  // drifts from one neon colour to the next
    static const uint32_t H[4] = {0x55e6ff, 0xff4fa8, 0xffa83d, 0xb79bff};
    const float x = time * .5f + c * .5f;
    return mix(H[int(x) & 3], H[(int(x) + 1) & 3], smooth((x - floorf(x)) * 5 - 2));
}
M4 viewProj;
int boundBase = -1;
void use(const Solid& p);
Buffers bound;

void bind(const Buffers& s) {
    glBindBuffer(GL_ARRAY_BUFFER, s.v);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.i);
    for (int i = 0; i < 3; i++) glEnableVertexAttribArray(i);
    if (s.inked) glEnableVertexAttribArray(3);
    else { glDisableVertexAttribArray(3); glVertexAttrib4f(3, 0, 0, 0, 0); }
    boundBase = -1;
    bound = s;
}
void from(int base) {
    if (base == boundBase) return;
    boundBase = base;
    const GLsizei step = bound.inked ? sizeof(WhereInked) : sizeof(Where);
    const size_t o = size_t(base) * step, l = bound.looks + size_t(base) * sizeof(Looks);
    glVertexAttribPointer(0, 4, GL_SHORT, GL_FALSE, step, (void*)o);
    glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(Looks), (void*)l);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Looks), (void*)(l + 4));
    if (bound.inked) glVertexAttribPointer(3, 3, GL_BYTE, GL_TRUE, step, (void*)(o + 8));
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

// What the program was told last. Every call to a slow TV's driver costs time, and the stretches of a track differ in nothing
// but their triangles, the wheels of a car in nothing but where they are
struct Told {
    bool any = false;
    V3 pos; Basis r; float scale = 0;
    float k[4]; uint32_t tint = 0, over = 0;
} told;
void tellK(float a, float b, float c, float d) {
    const float k[4] = {a, b, c, d};
    if (told.any && !memcmp(k, told.k, sizeof k)) return;
    memcpy(told.k, k, sizeof k);
    glUniform4f(uK, a, b, c, d);
}
void tellOver(uint32_t over) { if (told.any && told.over == over) return; told.over = over; rgb3(uOver, over & 0xffffff, over >> 24 ? 1 : 0); }

void draw(const Mesh& m, V3 pos, const Basis& r, float scale, uint32_t tint, float outline = 0, float ambient = .62f, float sun = .5f) {
    from(outline > 0 ? m.inkBase : m.base);
    const bool moved = !told.any || scale != told.scale || memcmp(&pos, &told.pos, sizeof pos) || memcmp(&r, &told.r, sizeof r);
    if (moved) {
        const M4 mvp = mul(viewProj, model(pos, r, scale));
        glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp.m);
        told.pos = pos; told.r = r; told.scale = scale;
    }
    if (outline > 0) {
        tellK(1, 0, outline / scale, 0);
        tellOver(rgba(C_INK));
        glCullFace(GL_FRONT);
        glDrawElements(GL_TRIANGLES, m.ink, GL_UNSIGNED_SHORT, (void*)(size_t(m.inkFirst) * 2));
        glCullFace(GL_BACK);
        from(m.base);
    }
    tellOver(0);
    if (moved) glUniform3f(uL, dot(SUN, r.f), dot(SUN, r.r), dot(SUN, r.u));
    tellK(ambient, sun, 0, 0);
    if (!told.any || told.tint != tint) rgb3(uTint, tint, 1);
    told.tint = tint;
    told.any = true;
    glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_SHORT, (void*)(size_t(m.first) * 2));
}

// Draws something in one of its versions, or in two of them while one gives way to the next. from: beyond which distances the
// second one comes, and the third. draw: what draws a version
template <class F> void levels(float far, std::initializer_list<float> from, F draw) {
    constexpr float WAY = .12f;  // how much further on the change is over
    int level = 0;
    for (float at : from) {
        if (far <= at) break;
        const float t = (far - at) / (at * WAY);
        if (t < 1) {
            use(sieve);
            glUniform1f(sieve.part, t); draw(level);
            glUniform1f(sieve.part, -t); draw(level + 1);
            use(solids[lines]);
            return;
        }
        level++;
    }
    draw(level);
}

uint32_t rainbow(float t) {
    auto w = [&](float o) { return uint32_t(clampf(.55f + .45f * sinf(t + o), 0, 1) * 255); };
    return w(0) << 16 | w(2.1f) << 8 | w(4.2f);
}

void drawKart(const Kart& k, const Sway& sway, int colour, float dist, float time) {
    if (!seen(k.pos, 190)) return;
    const bool cycle = slim(k.body);
    uint32_t tint = COLOURS[colour].paint;
    if (k.charge > 0) tint = rainbow(time * 14);
    else if (k.slow > 0) tint = int(time * 18) % 3 ? 0x4a3a78 : 0xb79bff;
    if (k.safe > 0 && k.spin <= 0 && k.charge <= 0 && int(time * 12) & 1) tint = mix(tint, 0xffffff, .6f);  // just hit: nothing can touch it yet
    // A drift that has built up shows in its paint, brighter with every step
    if (sway.built >= 1) tint = mix(tint, TIER[int(sway.built)], fminf(1, .22f + .16f * int(sway.built) + .1f * sinf(time * 22)));
    if (sway.charge > 0) tint = mix(tint, 0xffffff, .8f * sway.charge);
    // The whole car turns in a spin-out, a trick or a lean. Its physics keeps facing the way it did
    Basis car = k.rot;
    if (k.spun != 0) {
        if (k.tumble) {  // twice over its nose, with one roll about its length: both come out even
            car.f = turn(k.rot.f, k.rot.r, k.spun * 2); car.u = cross(car.f, car.r);
            car.r = turn(car.r, car.f, k.spun); car.u = cross(car.f, car.r);
        } else { car.f = turn(k.rot.f, k.rot.u, k.spun * 2); car.r = turn(k.rot.r, k.rot.u, k.spun * 2); }
    }
    car = sway.posed(car, cycle ? sway.lean : sway.lean * .12f);
    Basis body = car;  // tilted by its springs, while the wheels stay on the ground
    body.f = norm(car.f + car.u * sway.pitch);
    body.r = norm(car.r + car.u * sway.roll);
    body.u = cross(body.f, body.r);
    // A cycle leans about the line where its wheels touch the road
    const V3 seat = k.pos + k.rot.u * (sway.lift + (cycle ? 17 * (cosf(sway.lean) - 1) : 0)) - (cycle ? k.rot.r * (17 * sinf(sway.lean)) : V3());
    levels(eye(dist), {1250, 3000}, [&](int level) {
    const bool far = level > 0;
    draw(garage.body[level][k.body], seat, body, CAR_SCALE, tint, dist > 3200 ? 0 : clampf(dist * .0022f, .9f, 9), .74f, .44f);
    const float h = smooth(sway.hover);
    auto wheel = [&](V3 lp, float rad, float wide, bool hoop, bool front, float side) {
        Basis b = car;
        if (front) { b.f = car.f * cosf(k.steer) + car.r * sinf(k.steer); b.r = car.r * cosf(k.steer) - car.f * sinf(k.steer); }
        const bool both = k.body >= FIRST_CYCLE, turned = !both && side < 0;  // a car's wheel has one good side, and is turned round to show it
        if (turned) { b.f = -b.f; b.r = -b.r; }
        const float a = k.roll * (turned ? -15 : 15) / rad, cs = cosf(a), sn = sinf(a);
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
        draw(hoop ? far ? garage.hoopFar : garage.hoop : both ? far ? garage.fullWheelFar : garage.fullWheel : far ? garage.wheelFar : garage.wheel, at, b, CAR_SCALE * s, tint, 0, .74f, .44f);
        if (wide > 1.6f && !far && k.body >= FIRST_ODD) draw(garage.bars, at, b, CAR_SCALE * s, tint, 0, .74f, .44f);
    };
    if (level == 2) {  // its wheels are part of it
    } else if (k.body >= FIRST_ODD) {
        for (const OddWheel& o : ODD[k.body - FIRST_ODD]) {
            if (!o.rad) break;
            const int w = o.front ? 0 : 2;
            const float up = o.y == 0 ? (k.wheel[w] + k.wheel[w + 1]) * .5f : k.wheel[w + (o.y > 0)];
            wheel({o.x, o.y, o.rad - 17 + up}, o.rad, o.wide, o.hoop, o.front, o.y == 0 ? o.front ? 1.f : -1.f : o.y > 0 ? 1.f : -1.f);
        }
    } else if (cycle) {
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
    });
    if (k.boosting) {
        if (k.start > 0) tint = k.perfect ? int(time * 18) & 1 ? REV[2] : REV_GOLD : REV[1];
        const V3 n = VEHICLES[k.body].nozzle;
        Basis b = body;
        const float big = k.free > 0 ? 1.45f : 1;  // free boost burns longer
        b.f = b.f * (big * (1 + .22f * sinf(time * 71) + .12f * sinf(time * 113)));  // flicker
        b.r = b.r * (k.free > 0 ? 1.15f : 1); b.u = b.u * (k.free > 0 ? 1.15f : 1);
        draw(garage.flame, seat + body.f * n.x + body.r * n.y + body.u * n.z, b, CAR_SCALE, tint, 0, 1, 0);
        if (k.body == FIRST_ODD) draw(garage.flame, seat + body.f * n.x - body.r * n.y + body.u * n.z, b, CAR_SCALE, tint, 0, 1, 0);  // one on each side
        if (k.body == 9 || k.body == 7)  // the exhausts beside it
            for (float s : {-1.f, 1.f}) draw(garage.flame, seat + body.f * (-54.f) + body.r * (s * (k.body == 9 ? 13.f : 22.5f)) + body.u * (k.body == 9 ? 31.f : -1.f), b, CAR_SCALE * .6f, tint, 0, 1, 0);
    }
}
M4 perspective(const Camera& cam) {
    const float N = 20, F = 62000, tx = 1 / tanf(cam.fov * float(M_PI) / 360), ty = tx * cam.aspect;
    const V3 r = cam.rot.r * tx, u = cam.rot.u * ty, f = cam.rot.f;
    const float a = (F + N) / (F - N), z = -2 * F * N / (F - N);
    return {{r.x, u.x, f.x * a, f.x, r.y, u.y, f.y * a, f.y, r.z, u.z, f.z * a, f.z,
             -dot(r, cam.pos), -dot(u, cam.pos), -dot(f, cam.pos) * a + z, -dot(f, cam.pos)}};
}

bool room(int points, int corners) { return ndv + points <= MAX_DV && ndi + corners <= MAX_DI; }
int point(V3 p, uint32_t c) { dv[ndv] = {p.x, p.y, p.z, c}; return ndv++; }
void join(int a, int b, int c) { di[ndi++] = uint16_t(a); di[ndi++] = uint16_t(b); di[ndi++] = uint16_t(c); }
void dtri(V3 a, V3 b, V3 c, uint32_t col) {
    if (!room(3, 3)) return;
    const int i = point(a, col); point(b, col); point(c, col);
    join(i, i + 1, i + 2);
}
void dquad(V3 a, V3 b, V3 c, V3 d, uint32_t ca, uint32_t cb, uint32_t cc, uint32_t cd) {
    if (!room(4, 6)) return;
    const int i = point(a, ca); point(b, cb); point(c, cc); point(d, cd);
    join(i, i + 1, i + 2); join(i, i + 2, i + 3);
}
void dquad(V3 a, V3 b, V3 c, V3 d, uint32_t col) { dquad(a, b, c, d, col, col, col, col); }
// Things at the end of sight grow into view over the last part of the way, so that nothing pops up
float arrive(float far, float reach) { return smooth(clampf((reach - far) / (reach * .35f), 0, 1)); }
// A line of light, as wide from every side
void beam(V3 a, V3 b, float w, const Camera& cam, uint32_t c) {
    const V3 n = norm(cross(b - a, a - cam.pos)) * w;
    dquad(a - n, a + n, b + n, b - n, c);
}
// A ball of twenty flat panes in a frame of light
void ball(V3 o, V3 f, V3 u, float r, float w, const Camera& cam, uint32_t frame, uint32_t pane) {
    static constexpr float G = .8507f, H = .5257f;
    static constexpr float P[12][3] = {{-H, G, 0}, {H, G, 0}, {-H, -G, 0}, {H, -G, 0}, {0, -H, G}, {0, H, G}, {0, -H, -G}, {0, H, -G}, {G, 0, -H}, {G, 0, H}, {-G, 0, -H}, {-G, 0, H}};
    static constexpr uint8_t F[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8}, {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
    const V3 s = cross(u, f);
    V3 p[12];
    for (int i = 0; i < 12; i++) p[i] = o + (f * P[i][0] + s * P[i][1] + u * P[i][2]) * r;
    for (const auto& t : F) {
        dtri(p[t[0]], p[t[1]], p[t[2]], pane);
        for (int e = 0; e < 3; e++) if (t[e] < t[(e + 1) % 3]) beam(p[t[e]], p[t[(e + 1) % 3]], w, cam, frame);
    }
}
// A pool of light that fades out to its edge
// It stops short of the size asked for, where there would be next to nothing of it: every pixel of light is drawn on top of one
// that is there already, and the outer fifth is a third of them
void glow(V3 c, V3 ax, V3 ay, int n, uint32_t col, int alpha) {
    if (alpha < 8 || !room(n + 1, 3 * n)) return;
    const uint32_t in = rgba(col, alpha), out = rgba(col, 0);
    ax = ax * .82f; ay = ay * .82f;
    const float across = fmaxf(len(ax), len(ay)) * 640 * sharp / (view.tx * fmaxf(20, len(c - view.pos)));  // in pixels
    if (across < 1.5f) return;
    n = across < 9 ? 4 : across < 24 ? std::min(n, 6) : n;
    const float cs = cosf(2 * float(M_PI) / n), sn = sinf(2 * float(M_PI) / n);
    float x = 1, y = 0;
    const int mid = point(c, in), rim = mid + 1;
    for (int i = 0; i < n; i++) {
        point(c + ax * x + ay * y, out);
        join(mid, rim + i, i + 1 < n ? rim + i + 1 : rim);
        const float x1 = x * cs - y * sn;
        y = x * sn + y * cs; x = x1;
    }
}
void disc(V3 c, V3 ax, V3 ay, int n, uint32_t col) {
    if (!room(n + 1, 3 * n)) return;
    const int mid = point(c, col), rim = mid + 1;
    for (int i = 0; i < n; i++) {
        const float t = 2 * float(M_PI) * i / n;
        point(c + ax * cosf(t) + ay * sinf(t), col);
        join(mid, rim + i, i + 1 < n ? rim + i + 1 : rim);
    }
}
// A strip of light through past positions. It turns to face the camera and fades towards its tail
// How much of the light behind a car shows at p: nothing of what passes right by the camera, and little of your own in a jump
float veil = 1;
float seenBy(const Camera& cam, V3 p) { return veil * smooth(clampf((len(p - cam.pos) - 150) / 220, 0, 1)); }

void ribbon(const V3* p, const uint8_t* on, int n, uint8_t bit, const Camera& cam, float width, uint32_t rgb, int alpha) {
    int last = 0;  // the pair of points before
    bool open = false;
    for (int i = 0; i < n; i++) {
        V3 along = p[i ? i - 1 : 0] - p[i ? i : 1], face = cam.pos - p[i];
        if (!(on[i] & bit) || len(along) > 400) { open = false; continue; }
        const float left = 1 - float(i) / (n - 1), w = fmaxf(width * (.35f + .65f * left), len(face) * .0016f);
        V3 side = norm(cross(along, face)) * w, l = p[i] + side, r = p[i] - side;
        uint32_t c = rgba(rgb, int(alpha * left * seenBy(cam, p[i])));
        if (!room(2, 6)) return;
        const int k = point(l, c);
        point(r, c);
        if (open) { join(last, last + 1, k + 1); join(last, k + 1, k); }
        last = k; open = true;
    }
}
// One stretch of a wall of light between two posts
void lightPane(V3 a, V3 ua, V3 b, V3 ub, float low, float high, uint32_t rgb, float ka, float kb, int bottom, int top) {
    dquad(a + ua * low, b + ub * low, b + ub * high, a + ua * high, rgba(rgb, int(bottom * ka)), rgba(rgb, int(bottom * kb)), rgba(rgb, int(top * kb)), rgba(rgb, int(top * ka)));
}
// A flat ring between two fractions of an ellipse
// A warning sign that turns to face the eye: a triangle with a rim and an exclamation mark
void warning(V3 at, V3 up, float z, uint32_t rim, uint32_t face, uint32_t mark, int alpha, const Camera& cam) {
    const V3 x = norm(cross(at - cam.pos, up)), n = norm(cam.pos - at) * 3;
    auto P = [&](float a, float b, int layer) { return at + x * (a * z) + up * (b * z) + n * float(layer); };
    auto three = [&](float k, int layer, uint32_t c) { dtri(P(0, 1.1f * k, layer), P(-1 * k, -.62f * k, layer), P(k, -.62f * k, layer), rgba(c, alpha)); };
    three(1.16f, 0, C_INK); three(1, 1, rim); three(.74f, 2, face);
    dquad(P(-.11f, .5f, 3), P(.11f, .5f, 3), P(.06f, -.1f, 3), P(-.06f, -.1f, 3), rgba(mark, alpha));
    dquad(P(-.09f, -.2f, 3), P(.09f, -.2f, 3), P(.09f, -.37f, 3), P(-.09f, -.37f, 3), rgba(mark, alpha));
}
void band(V3 o, V3 ax, V3 ay, float in, float out, int n, uint32_t c) {
    if (!room(2 * n, 6 * n)) return;
    const float cs = cosf(2 * float(M_PI) / n), sn = sinf(2 * float(M_PI) / n);
    float x = 1, y = 0;
    const int first = ndv;
    for (int i = 0; i < n; i++) {
        const V3 q = ax * x + ay * y;
        const int k = point(o + q * in, c), next = i + 1 < n ? k + 2 : first;
        point(o + q * out, c);
        join(k, k + 1, next + 1); join(k, next + 1, next);
        const float x1 = x * cs - y * sn;
        y = x * sn + y * cs; x = x1;
    }
}
// What a supersonic car leaves behind it, and a Light Wall for longer. Cars do run into it. It fades just before it goes.
// A cycle leaves one wall, and a car one behind each of its rows of wheels
void lightWall(const LightWall& w, const Kart& c, const Camera& cam, uint32_t rgb, float clock, bool own, bool laying) {
    constexpr int N = LightWall::N;
    const float high = LightWall::high(c.body), row = LightWall::row(c.body);
    const int dim = int((own ? 135 : 205) * (row > 0 ? .8f : 1));
    for (float s : {-1.f, 1.f}) {
        V3 a = c.pos - c.rot.f * 66 - c.rot.u * 17 + c.rot.r * (s * row), ua = c.rot.u;
        float ka = laying ? 1 : 0;
        for (int k = 1; k < N; k++) {
            const LightWall::Post& q = w.post[(w.head - k + N) % N];
            const V3 b = q.p + q.r * (s * row);
            const float kb = q.kind ? clampf((q.until - clock) / .3f, 0, 1) : 0;
            const float gap = len(b - a);
            if (ka > 0 && kb > 0 && gap < 700 && seen((a + b) * .5f, gap)) {
                const float va = ka * seenBy(cam, a), vb = kb * seenBy(cam, b);
                lightPane(a, ua, b, q.up, LightWall::LOW, high, q.kind == 2 ? mix(rgb, 0xffa83d, .3f) : rgb, va, vb, dim * 3 / 5, std::min(dim + 60, 255));
                // A bright edge that faces the camera, white near by
                const V3 ra = a + ua * high, rb = b + q.up * high, eye = cam.pos - rb;
                const float far = len(eye);
                const V3 e = norm(cross(rb - ra, eye)) * fmaxf(row > 0 ? 2.8f : 3.4f, far * .0021f);
                const uint32_t ca = rgba(far < 3000 ? 0xe9fbff : rgb, int(255 * fminf(va, vb)));
                dquad(ra - e, ra + e, rb + e, rb - e, ca);
            }
            a = b; ua = q.up; ka = kb;
        }
        if (row <= 0) break;
    }
}
// A little cube that is always seen from its corner: three of its sides, in three shades
void cube(V3 o, float z, uint32_t color, const Camera& cam) {
    const V3 x = cam.rot.r * (z * 1.05f), y = cam.rot.u * (z * .6f), h = cam.rot.u * (z * 1.2f);
    const uint32_t al = color & 0xff000000u, lo = al | (color >> 1 & 0x7f7f7f), mid = al | ((color >> 1 & 0x7f7f7f) + (color >> 2 & 0x3f3f3f)), hi = al | ((color >> 1 & 0x7f7f7f) + 0x7f7f7f);
    dquad(o, o + x + y, o + h, o - x + y, hi);
    dquad(o, o - x + y, o - x - y, o - h, mid);
    dquad(o, o - h, o + x - y, o + x + y, lo);
}
void trail(const Trail& t, const Kart& c, const Camera& cam, uint32_t neon, bool lit) {
    constexpr int N = Trail::N + 1;
    V3 p[N];
    uint8_t on[N];
    const V3 now = c.pos - c.rot.f * 34 - c.rot.u * 12, side = c.rot.r * (slim(c.body) ? 9 : 33);
    on[0] = uint8_t((c.supersonic && lit ? 1 : 0) | (c.boosting && lit ? 2 : 0) | (c.drift && c.onGround ? 4 : 0));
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
            if (near) ribbon(p, on, N, 1, cam, 3.4f, C_WHITE, 160);
        }
    }
}

void drawDynamic(int first, int count) {
    if (count <= 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibDyn);
    boundBase = -1;
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(3);
    glVertexAttrib4f(1, 0, 0, 0, 0);
    glVertexAttrib4f(3, 0, 0, 0, 0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(DV), (void*)0);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(DV), (void*)12);
    glUniformMatrix4fv(uMvp, 1, GL_FALSE, viewProj.m);
    glUniform4f(uK, 1, 0, 0, 1);
    glUniform1f(uBias, hair * 5);  // light lies over all paint
    told.any = false;
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, (void*)(size_t(first) * 2));
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

// The engine as it revs on the grid, and the start turbo: a glow and tongues of fire behind the car, in the colours of REV
void ignition(const Kart& k, const Sway& sway, float revs, const Camera& cam, float time) {
    if ((revs <= 0 && k.start <= 0 && sway.ignite <= 0) || k.gone > 0 || !seen(k.pos, 600)) return;
    const bool off = k.start > 0 || sway.ignite > 0;
    const int at = off ? k.perfect ? 2 : 1 : Race::revved(revs);
    const float power = off ? fmaxf(sway.ignite, clampf(k.start * 1.6f, 0, 1)) : clampf(revs / Race::REV_BEST, 0, 1) * (at == 3 ? .55f + .45f * sinf(time * 45) : 1);
    const uint32_t c = REV[at], in = at == 2 ? REV_GOLD : C_WHITE;
    const V3 tail = k.pos - k.rot.f * 66 + k.rot.u * 4;
    glow(k.pos - k.rot.u * 12, k.rot.f * (150 + 50 * power), k.rot.r * (120 + 40 * power), 14, c, int(150 * power));  // on the road
    glow(tail, cam.rot.r * (70 + 60 * power), cam.rot.u * (55 + 45 * power), 12, c, int(170 * power));
    const float l = (off ? 330 : 95) * power;
    for (int i = 0; i < 4; i++) {  // a long one inside a wide one on each side
        const float s = slim(k.body) ? 0 : i & 1 ? 26.f : -26.f, beat = .8f + .2f * sinf(time * (61 + 13 * i) + i * 2), z = i < 2 ? 1 : .55f;
        const V3 o = tail + k.rot.r * s, d = k.rot.f * (-l * beat * (i < 2 ? 1 : .8f)) + k.rot.u * (l * .05f), n = norm(cross(d, cam.pos - o)) * (17 * z * (.6f + .4f * power));
        dtri(o + n, o - n, o + d, rgba(i < 2 ? c : in, 225));
    }
    if (sway.ignite > 0) {  // hoops that the car leaves behind as it takes off
        const float q = 1 - sway.ignite;
        for (int i = 0; i < (k.perfect ? 3 : 1); i++) {
            const float x = clampf(q * 1.5f - i * .2f, 0, 1);
            if (x > 0 && x < 1) band(k.pos - k.rot.f * (60 + 260 * x), k.rot.r * (60 + 70 * x), k.rot.u * (48 + 60 * x), .85f, 1, 12, rgba(i & 1 ? in : c, int(235 * (1 - x))));
        }
    }
}

// Everything that glows on or round one car
void aura(const Kart& k, const Sway& sway, const Racer& r, const Track& t, const Camera& cam, uint32_t neon, float time) {
    const float dist = len(k.pos - cam.pos);
    if (dist > 7000 || !seen(k.pos, 500)) return;
    const int n = dist < 2500 ? 14 : 8;
    // Light from under it, on the road
    const Sample road = t.road(k.at);
    const float near = 1 - k.at.up / 420;
    if (near > 0 && k.at.up > -40 && !(road.flags & TF_GAP) && fabsf(k.at.lat) < road.half + 200 && k.ride <= 0) {
        const V3 u = t.normal(road, k.at.lat), at = t.surface(road, k.at.lat) + u * 5;
        const V3 f = norm(k.rot.f - u * dot(k.rot.f, u)), s = cross(u, f);
        const uint32_t c = k.drift ? TIER[k.tier] : k.charge > 0 ? rainbow(time * 14) : neon;
        glow(at, f * 140, s * 118, n, c, int((k.drift ? 170 : 130) * near));
        disc(at + u, f * 72, s * (slim(k.body) ? 30 : 50), n, rgba(C_INK, int(130 * near)));
    }
    // A drift: its colour burns round both rear wheels and three lamps across the tail fill up one after another, so that
    // how far it has got is there to see from behind
    if (sway.built > .02f && k.gone <= 0) {
        const int full = int(sway.built);
        const float part = sway.built - full, beat = .85f + .15f * sinf(time * 40), wide = slim(k.body) ? 0.f : 34.f;
        const uint32_t c = TIER[full];
        const Basis b = k.rot;
        for (float e : {-1.f, 1.f}) {
            if (wide == 0 && e > 0) break;
            const V3 at = k.pos - b.f * 42 + b.r * (e * wide) - b.u * 8;
            const float z = (26 + 15 * full + 6 * part) * beat;
            glow(at, cam.rot.r * (z * 2.1f), cam.rot.u * (z * 1.7f), 10, c, 70 + 30 * full);
            glow(at, cam.rot.r * (z * .7f), cam.rot.u * (z * .7f), 8, C_WHITE, 200);
            for (int j = 0; j < 2 + full; j++) {  // flames that lick back from the wheel
                const float a = time * 31 + j * 2.1f + e, l = z * (1.7f + .8f * sinf(a * 1.7f));
                const V3 d = norm(b.f * -1.f + b.u * (.35f + .35f * sinf(a)) + b.r * (-k.drift * .5f + .4f * cosf(a * 1.3f))), n = norm(cross(d, cam.pos - at)) * (z * .22f);
                dtri(at + n, at - n, at + d * l, rgba(j & 1 ? C_WHITE : c, 225));
            }
        }
        const float w = slim(k.body) ? 13 : 19;
        const bool cycle = slim(k.body);
        const Basis l = sway.posed(k.rot, cycle ? sway.lean : sway.lean * .12f);  // the lamps are on the car, and lean with it
        const V3 tail = k.pos - l.f * 74 + l.u * 34 - (cycle ? k.rot.r * (17 * sinf(sway.lean)) : V3());
        for (int j = 0; j < 3; j++) {
            const float on = clampf(sway.built - j, 0, 1);
            const V3 at = tail + l.r * ((j - 1) * (w + 5)), x = l.r * (w * .5f), y = l.u * 7.f;
            dquad(at - x - y, at + x - y, at + x + y, at - x + y, rgba(C_INK, 200));
            if (on <= 0) continue;
            const uint32_t q = rgba(on >= 1 ? TIER[full] : TIER[j + 1], on >= 1 ? 255 : 190);
            const V3 m = at - l.f * 2, r = m - x + x * (2 * on);
            dquad(m - x - y, r - y, r + y, m - x + y, q);
            if (on >= 1) glow(m, l.r * (w * 1.3f), l.u * 22.f, 8, TIER[full], 150);
        }
        if (sway.charge > 0) glow(k.pos, cam.rot.r * (120 + 160 * (1 - sway.charge)), cam.rot.u * (90 + 120 * (1 - sway.charge)), 14, c, int(230 * sway.charge));
    }
    // A trick: the car wears a coat of light while it turns, and when it lands well, hoops run along it and stars fly off
    const uint32_t show = k.stunt == 3 ? rainbow(time * 9) : TIER[k.stunt];
    if (k.trick > 0) {
        const float in = clampf(k.trick * 6, 0, 1);
        glow(k.pos, cam.rot.r * 190, cam.rot.u * 150, 12, show, int(60 * in));
        for (int i = 0; i < 2; i++) {
            const float a = time * 9 + i * 3.1416f, z = 9 + 4 * sinf(time * 21 + i * 2);
            const V3 at = k.pos + cam.rot.r * (cosf(a) * 104) + cam.rot.u * (sinf(a) * 70), x = cam.rot.r * z, y = cam.rot.u * z;
            dtri(at + x * 2, at + y * .4f, at - y * .4f, rgba(C_WHITE, int(240 * in))); dtri(at - x * 2, at + y * .4f, at - y * .4f, rgba(C_WHITE, int(240 * in)));
            dtri(at + y * 2, at + x * .4f, at - x * .4f, rgba(show, int(240 * in))); dtri(at - y * 2, at + x * .4f, at - x * .4f, rgba(show, int(240 * in)));
        }
    }
    if (sway.flair > .01f) {
        const float q = 1 - sway.flair, a = sway.flair;
        for (int i = 0; i < 3; i++) {
            const float x = clampf(q * 1.7f - i * .22f, 0, 1);
            if (x <= 0 || x >= 1) continue;
            band(k.pos + k.rot.f * lerpf(110, -150, x), k.rot.r * (72 + 26 * x), k.rot.u * (58 + 26 * x), .84f, 1, 12, rgba(i == 1 ? C_WHITE : show, int(235 * sinf(x * float(M_PI)))));
        }
        glow(k.pos, cam.rot.r * (230 - 60 * a), cam.rot.u * (170 - 40 * a), 12, show, int(95 * a));
        for (float e : {-1.f, 1.f}) {  // wings of light that fold away
            const V3 root = k.pos + k.rot.r * (e * 40) - k.rot.f * 20, tip = root + k.rot.r * (e * 170 * a) + k.rot.u * (110 * a) - k.rot.f * (90 + 60 * q);
            dtri(root + k.rot.f * 40, root - k.rot.f * 50, tip, rgba(show, int(190 * a)));
            dtri(root + k.rot.f * 26, root - k.rot.f * 6, lerp(root, tip, .8f), rgba(C_WHITE, int(170 * a)));
        }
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
            const V3 at = k.pos + k.rot.f * x + k.rot.r * (s * (slim(k.body) ? 0 : 46)) - k.rot.u * 16;
            glow(at, cam.rot.r * (46 * h), cam.rot.u * (46 * h), 8, neon, int(130 * h));
            glow(at, cam.rot.r * (16 * h), cam.rot.u * (16 * h), 6, C_WHITE, int(255 * h));
        }
    }
    if (r.shield > 0) {
        const float k0 = r.shield < 2 && int(time * 10) & 1 ? .35f : 1, R = 105;
        glow(k.pos, cam.rot.r * (R * 1.25f), cam.rot.u * (R * 1.25f), 16, 0x7dffb2, int(40 * k0));
        ball(k.pos, turn(k.rot.f, k.rot.u, time * 1.6f), k.rot.u, R, 3, cam, rgba(0x9dff2e, int(235 * k0)), rgba(0x9dff2e, int(34 * k0)));
    }
    if (k.charge > 0) {
        const uint32_t c = rainbow(time * 14);
        glow(k.pos, cam.rot.r * 210, cam.rot.u * 210, 14, c, 90);
        for (int i = 0; i < 3; i++) {
            const float a = time * 5 + i * 1.9f, z = 7 + 5 * sinf(time * 13 + i);
            const V3 at = k.pos + k.rot.f * (cosf(a) * 96) + k.rot.r * (sinf(a) * 74) + k.rot.u * (22 * sinf(a * 1.7f)), x = cam.rot.r * z, y = cam.rot.u * z;
            dtri(at + x, at + y, at - x, rgba(C_WHITE, 240));
            dtri(at + x, at - x, at - y, rgba(c, 240));
        }
    }
    if (k.slow > 0)  // sparks crawl over a car hit by an EMP
        for (int i = 0; i < 2; i++) {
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
            band(k.pos + k.rot.f * (460 - 1100 * q), k.rot.r * 135, k.rot.u * 115, .9f, 1, 6, rgba(i & 1 ? C_WHITE : 0x22e6c8, int(220 * sinf(q * float(M_PI)))));
        }
        glow(k.pos, cam.rot.r * 260, cam.rot.u * 260, 14, 0x4fd0e0, 95);
    }
}

// The backdrop fills only what is still empty. All of it has the same depth, just short of the greatest, and is
// drawn front to back: the first triangle to reach a pixel keeps it, so no pixel is painted twice.
void backdrop(const Camera& cam) {
    glDepthFunc(GL_LESS);
    glDepthRangef(.99999f, .99999f);
    // The corners of the picture say how far round it goes. Not when the camera looks steeply up or down
    const float tx = tanf(cam.fov * float(M_PI) / 360), ty = tx / cam.aspect, ahead = atan2f(cam.rot.f.y, cam.rot.f.x);
    const int way = int(lroundf(ahead * World::WAYS / (2 * float(M_PI)))) + World::WAYS;
    const float middle = way * 2 * float(M_PI) / World::WAYS;
    bool narrow = fabsf(cam.rot.f.z) < .5f;
    for (int i = 0; i < 4 && narrow; i++) {
        const V3 d = cam.rot.f + cam.rot.r * (i & 1 ? tx : -tx) + cam.rot.u * (i & 2 ? ty : -ty);
        narrow = d.x * d.x + d.y * d.y > d.z * d.z * .5f && fabsf(remainderf(atan2f(d.y, d.x) - middle, 2 * float(M_PI))) < World::WIDE;
    }
    draw(narrow ? world.skyWay[way % World::WAYS] : world.sky, cam.pos, {}, .25f, 0, 0, 1, 0);
    glDepthRangef(0, 1);
}
void upload(const Pack& p, Buffers& to, bool inked) {
    if (!to.v) { GLuint b[2]; glGenBuffers(2, b); to.v = b[0]; to.i = b[1]; }
    const size_t n = p.points.size(), step = inked ? sizeof(WhereInked) : sizeof(Where);
    to.inked = inked;
    to.looks = n * step;
    glBindBuffer(GL_ARRAY_BUFFER, to.v);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(n * (step + sizeof(Looks))), nullptr, GL_STATIC_DRAW);
    constexpr size_t PART = 2048;  // piece by piece, so that it takes no second copy of it all
    uint8_t w[PART * sizeof(WhereInked)];
    Looks l[PART];
    for (size_t at = 0; at < n; at += PART) {
        const size_t m = std::min(PART, n - at);
        for (size_t i = 0; i < m; i++) {
            const SV& q = p.points[at + i];
            const WhereInked e = {q.x, q.y, q.z, q.layer, q.ox, q.oy, q.oz, 0};
            memcpy(w + i * step, &e, step);
            l[i] = {q.nx, q.ny, q.nz, q.nw, q.c};
        }
        glBufferSubData(GL_ARRAY_BUFFER, GLintptr(at * step), GLsizeiptr(m * step), w);
        glBufferSubData(GL_ARRAY_BUFFER, GLintptr(to.looks + at * sizeof(Looks)), GLsizeiptr(m * sizeof(Looks)), l);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, to.i);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(p.index.size() * 2), p.index.data(), GL_STATIC_DRAW);
    boundBase = -1;
}
// Where something that flies is, and which way it goes
V3 flight(const Mover& m, float time, V3& at) {
    const int N = World::AIR;
    float x = m.phase + time * m.speed; x = (x - floorf(x)) * N;
    const int i = int(x) % N; const float t = x - floorf(x);
    auto P = [&](int j) { return world.air[(i + j + N) % N]; };
    const V3 a = P(-1), b = P(0), c = P(1), d = P(2);
    at = (b * 2.f + (c - a) * t + (a * 2.f - b * 5.f + c * 4.f - d) * (t * t) + (b * 3.f - a - c * 3.f + d) * (t * t * t)) * .5f;
    const V3 f = norm((c - a) + (a * 2.f - b * 5.f + c * 4.f - d) * (2 * t) + (b * 3.f - a - c * 3.f + d) * (3 * t * t));
    at += cross(V3(0, 0, 1), f) * m.lat + V3(0, 0, m.height);
    return m.speed < 0 ? -f : f;
}
// The item that a car uses next floats along behind it. One that comes in threes goes round and round
struct Towed {
    V3 at, x, y;
    float size = 0;
    int n = 1;
    V3 each(int i, float time) const { if (n < 2) return at; const float a = time * 3 + i * 2 * float(M_PI) / n; return at + x * (cosf(a) * 34) + y * (sinf(a) * 20); }
};
Towed towed(const Kart& k, const Racer& r, const Sway& w, float time, int i) {
    Towed o;
    if (r.item == IT_NONE || k.gone > 0 || k.ride > 0 || k.charge > 0 || r.done) return o;
    o.size = smooth(clampf(w.tow, 0, 1));
    o.n = r.count > 1 ? r.count : 1;
    o.x = k.rot.r; o.y = k.rot.u;
    o.at = k.pos - k.rot.f * (112 + 30 * (1 - o.size)) + k.rot.r * w.trail + k.rot.u * (14 + 5 * sinf(time * 3.1f + i));
    return o;
}
void use(const Solid& p) {
    glUseProgram(p.id);
    uMvp = p.mvp; uL = p.L; uK = p.k; uTint = p.tint; uOver = p.over; uBias = p.bias;
    if (lines || &p == &sieve) glUniform2f(p.rows, 1.f / std::max(3, viewH / 240), lines ? .88f : 1);
    glUniform1f(uBias, hair);
    rgb3(uOver, 0, 0);
    told = Told();
}
void state() {
    use(solids[lines]);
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
        for (Mesh* m : {&mBox, &mBoxFar, &mBoxDot, &mModule, &mModuleMid, &mModuleFar, &mDisc, &mSeeker, &mGlitch, &mPurge, &garage.wheel, &garage.wheelFar, &garage.fullWheel, &garage.fullWheelFar, &garage.hoop, &garage.bars, &garage.hoopFar, &garage.flame}) *m = modelPack.add(b, *m);
        for (auto& level : garage.body) for (Mesh& m : level) m = modelPack.add(b, m);
    });
}

bool gfx::init(int hdr) {
    hdrMode = hdr;
    prepare();  // already running, unless the screen was lost and everything is needed again
    const char* a3[] = {"p", "n", "c", "o"};
    const char* a2[] = {"p", "t", "s", "c"};
    p2 = program(VS2, FS2, a2, 4);
    pFlat = program(VS2, FS3, a2, 4);  // the same without the letters: for what covers much of the picture
    if (!p2 || !pFlat) return false;
    for (int i = 0; i < 2; i++) {
        const GLuint a = program(VS3, i ? FSC : FS3, a3, 4), b = program(VSB, i ? FSC : FS3, a3, 4);
        if (!a || !b) return false;
        auto at = [](GLuint p, const char* name) { return glGetUniformLocation(p, name); };
        solids[i] = {a, at(a, "mvp"), at(a, "L"), at(a, "k"), at(a, "tint"), at(a, "over"), at(a, "bias"), at(a, "rows")};
        boxes[i] = {b, at(b, "mvp"), at(b, "L"), at(b, "hue"), at(b, "ph"), at(b, "rows")};
    }
    {
        const GLuint a = program(VS3, FSD, a3, 4);
        if (!a) return false;
        auto at = [&](const char* name) { return glGetUniformLocation(a, name); };
        sieve = {a, at("mvp"), at("L"), at("k"), at("tint"), at("over"), at("bias"), at("rows"), at("part")};
    }
    GLint bits = 24;
    glGetIntegerv(GL_DEPTH_BITS, &bits);
    hair = bits >= 24 ? 2e-6f : 5e-5f;
    uScale = glGetUniformLocation(p2, "scale");
    uFlatScale = glGetUniformLocation(pFlat, "scale");
    models = place = Buffers();
    ready = false;
    GLuint b[4];
    glGenBuffers(4, b);
    vbDyn = b[0]; vbUi = b[1]; ibQuad = b[2]; ibDyn = b[3];
    builder.join();
    upload(modelPack, models, true);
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
    upload(made.pack, place, false);
#ifndef __ANDROID__
    LOG("track model: %zu points, %zu triangles, %zu KB\n", made.pack.points.size(), made.pack.index.size() / 3, (made.pack.points.size() * (sizeof(Where) + sizeof(Looks)) + made.pack.index.size() * 2) / 1024);
#endif
    made.pack = Pack();
    world = std::move(made);
    made = World();
    ready = true;
}
bool gfx::hasTrack() { return ready; }

void gfx::begin(int w, int h, uint32_t background) {
    viewW = areaW = w;
    viewH = areaH = h;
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
void gfx::area(float x, float y, float w, float h, float W, float H) {
    end();
    const int x0 = int(x / 1280 * viewW + .5f), x1 = int((x + w) / 1280 * viewW + .5f), y0 = int(y / 720 * viewH + .5f), y1 = int((y + h) / 720 * viewH + .5f);
    frame(x0, viewH - y1, x1 - x0, y1 - y0);
    areaW = std::max(1, x1 - x0);
    areaH = std::max(1, y1 - y0);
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
    x = uiW * .5f + frameW / uiScale() * (.5f * k * dot(d, cam.rot.r) / z);
    y = uiH * .5f - frameH / uiScale() * (.5f * k * cam.aspect * dot(d, cam.rot.u) / z);
    return true;
}

void gfx::scene(const Scene& sc) {
    const Camera& cam = sc.cam;
    const Snapshot& s = sc.s;
    const Race& race = *sc.race;
    const Track& t = race.track;
    viewProj = perspective(cam);
    look(cam);
    lines = sc.crt;
    state();
    const Basis I;
    sharp = areaW / 1280.f;
    const float reach = sc.views == 1 ? 60000 : sc.views == 2 ? 26000 : 18000, glows = sc.views > 1 ? 5000 : 9500;

    // Boxes and modules that ride on the traffic: where each machine is gets worked out once
    static std::vector<Race::Danger> under;
    static std::vector<uint8_t> known;
    under.resize(t.hazards.size());
    known.assign(t.hazards.size(), 0);
    auto where = [&](const Cube& q) {
        if (q.on < 0) return q.pos;
        Race::Danger& d = under[q.on];
        if (!known[q.on]) { d = race.danger(t.hazards[q.on], s.clock); known[q.on] = 1; }
        return d.pos + d.rot.f * q.off.x + d.rot.r * q.off.y + d.rot.u * q.off.z;
    };
    // Solid things from near to far, so that most of what is hidden is never painted
    bind(models);
    if (sc.showCars)
        for (int i = 0; i < race.cars; i++)
            if (s.kart[i].gone <= 0) drawKart(s.kart[i], sc.sway[i], sc.colour[i], len(s.kart[i].pos - cam.pos), sc.time);
    for (size_t c = 0; c < t.data.size(); c++) {
        const Cube& q = t.data[c];
        const V3 at = where(q);
        const float far = len(at - cam.pos), back = (1 - clampf(race.dataWait[c] / .3f, 0, 1)) * arrive(far, sc.views > 1 ? 11000 : 22000);
        if (back <= 0 || !seen(at, 100)) continue;
        const Sample& k = t.sample[int(q.s / t.length * t.n()) % t.n()];
        const Basis b = facing(turn(k.f, q.up, sc.time * 2.8f + c * .35f), q.up);
        levels(eye(far), {900, 3300}, [&](int l) { draw(l == 0 ? mModule : l == 1 ? mModuleMid : mModuleFar, at, b, CAR_SCALE * back, 0, 0, 1, 0); });
    }
    for (const Race::Drop& d : race.drops) {
        if (d.age >= Race::DROP_LIFE || (d.age > Race::DROP_LIFE - 2.5f && fmodf(d.age * 6, 1) < .4f) || !seen(d.to, 330)) continue;
        const float far = len(d.to - cam.pos), back = arrive(far, sc.views > 1 ? 7000 : 14000), q = clampf(d.age / Race::DROP_HOP, 0, 1);
        if (back <= 0) continue;
        const V3 f = norm(cross(d.n, fabsf(d.n.x) < .9f ? V3(1, 0, 0) : V3(0, 1, 0)));
        draw(eye(far) < 1000 ? mModule : eye(far) < 2600 ? mModuleMid : mModuleFar, lerp(d.from, d.to, q) + d.n * (q * (1 - q) * 620), facing(turn(f, d.n, d.age * 5), d.n), CAR_SCALE * .92f * back, 0, 0, 1, 0);
    }
    if (!race.trial) {
        const Boxes& p = boxes[lines];
        glUseProgram(p.id);
        if (lines) glUniform2f(p.rows, 1.f / std::max(3, viewH / 240), .88f);
        const float turn1 = 2 * float(M_PI);
        const int jump = int(sc.time * 9);
        auto box = [&](size_t c, const Cube& q, float wait, bool fake) {
            const V3 at = where(q);
            const float far = len(at - cam.pos), back = (1 - clampf(wait / .35f, 0, 1)) * arrive(far, sc.views > 1 ? 12000 : 24000);
            if (back <= 0 || !seen(at, 150)) return;
            const V3 f = norm(cross(q.up, fabsf(q.up.x) < .9f ? V3(1, 0, 0) : V3(0, 1, 0)));
            Basis b = facing(turn(f, q.up, sc.time * 1.1f + c * .7f), q.up);
            b.u = norm(b.u + b.f * .35f); b.f = cross(b.r, b.u);
            const Mesh& m = eye(far) < 1200 ? mBox : eye(far) < 5500 ? mBoxFar : mBoxDot;
            from(m.base);
            const M4 mvp = mul(viewProj, model(at + q.up * (9 * sinf(sc.time * 2.6f + c)), b, CAR_SCALE * (1 + (1 - back) * .8f) * back));
            glUniformMatrix4fv(p.mvp, 1, GL_FALSE, mvp.m);
            glUniform3f(p.L, dot(SUN, b.f), dot(SUN, b.r), dot(SUN, b.u));
            const uint32_t h = fake && (jump + int(c)) % 7 < 2 ? 0xff2030 : boxHue(sc.time, int(c));  // a trojan gives itself away for an instant
            glUniform3f(p.hue, (h >> 16 & 255) / 255.f, (h >> 8 & 255) / 255.f, (h & 255) / 255.f);
            // Each has its own moment. Every so often one loses hold of a few voxels for an instant
            const float o = c * 1.7f, slip = (jump + int(c) * 5) % 4 ? fmodf((jump * 37 + int(c) * 11) % 101 / 101.f, 1) : -9;
            glUniform4f(p.ph, fmodf(sc.time * 1.3f + o, turn1), fmodf(sc.time * .9f + o, turn1), fmodf(sc.time * 1.05f + o, turn1), slip);
            glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_SHORT, (void*)(size_t(m.first) * 2));
        };
        for (size_t c = 0; c < t.cubes.size() && c < 160; c++) box(c, t.cubes[c], race.cubeWait[c], false);
        for (size_t n = 0; n < t.hazards.size(); n++)
            if (t.hazards[n].kind == HZ_TROJAN) {
                const Race::Danger d = race.danger(t.hazards[n], s.clock);
                Cube q{};
                q.pos = d.pos + d.rot.u * 78; q.up = d.rot.u; q.s = d.s; q.lat = d.lat;
                box(n, q, race.lure[n % 64], true);
            }
        glUseProgram(solids[lines].id);
    }
    if (sc.showCars)
        for (int i = 0; i < race.cars; i++) {  // what a car holds follows it
            const Kart& k = s.kart[i];
            const Racer& r = race.racer[i];
            const Towed o = towed(k, r, sc.sway[i], sc.time, i);
            if (!o.size || len(o.at - cam.pos) > 5000 || !seen(o.at, 120)) continue;
            const Mesh* m = r.item == IT_DISC ? &mDisc : r.item == IT_SEEKER ? &mSeeker : r.item == IT_GLITCH ? &mGlitch : r.item == IT_PURGE ? &mPurge : nullptr;
            Basis b = k.rot;
            if (r.item != IT_SEEKER) { b.f = turn(b.f, b.u, sc.time * 3.4f + i); b.r = cross(b.u, b.f); }
            if (m) for (int n = 0; n < o.n; n++) draw(*m, o.each(n, sc.time), b, CAR_SCALE * .58f * o.size, 0, 0, 1, 0);
        }
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot& q = race.shots[i];
        if (!q.kind || !seen(s.shot[i], 130)) continue;
        const Sample k = t.on(q.way, q.s);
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

    auto traffic = [&] {
        for (const Hazard& z : t.hazards) {
            if (z.kind != HZ_TANKER && z.kind != HZ_SLIDER) continue;  // the other platforms have models of their own
            for (int j = 0; j < z.parts(); j++) {
                const Race::Danger d = race.danger(z, s.clock, j);
                const float up = race.there(z);
                const Look look = z.kind == HZ_SLIDER ? LK_RAMP : z.look;
                if (up <= .02f || !seen(d.pos, z.len + 380) || len(d.pos - cam.pos) > fminf(reach, 30000)) continue;
                const V3 in = cam.pos - d.pos;  // never from the inside, which a crash can bring the camera to
                if (look != LK_RAMP && look != LK_STRIDER && fabsf(dot(in, d.rot.f)) < z.len + 60 && fabsf(dot(in, d.rot.r)) < z.w + 40 && dot(in, d.rot.u) < z.h + 30) continue;
                Basis b = d.rot; b.u = b.u * up;
                V3 at = d.pos;
                if (look == LK_ROLLER) { at += d.rot.u * (z.len * up); b.f = turn(d.rot.f, d.rot.r, fmodf((s.clock - race.late(z, s.clock)) * tempo * fabsf(z.period) / z.len, 2 * float(M_PI))); b.u = cross(b.f, d.rot.r); }
                draw(world.traffic[look][j > 0 && z.look != LK_SWARM], at, b, z.kind == HZ_SLIDER ? PLATE : BIG, 0, 0, .8f, .3f);
            }
        }
    };

    bind(place);
    traffic();
    for (size_t i = 0; i < world.features.size() && i < t.features.size(); i++) {  // the pads that move
        const Feature& f = t.features[i];
        if (!world.features[i].count) continue;
        const float up = f.there(s.phase);
        if (up <= .02f) continue;
        const Sample k = t.on(f.way, f.s);
        const float lat = f.here(s.clock, s.phase);
        const V3 at = t.surface(k, lat);
        if (len(at - cam.pos) > reach * .4f || !seen(at, f.w + f.len)) continue;
        const V3 u = k.curls() ? t.normal(k, lat) : k.u;
        float high = 3;  // flat as it is, it hangs above a road that curves up on both sides, or its corners would be in there
        for (float e : {-1.f, 1.f}) for (float x : {0.f, f.len}) { const Sample q = t.on(f.way, f.s + x); high = fmaxf(high, 3 + dot(t.surface(q, lat + e * f.w) - at - k.f * x, u)); }
        draw(world.features[i], at + u * (fminf(high, 45) * up), {k.f, cross(u, k.f), u * up}, 1, 0, 0, .82f, .26f);
    }
    // What moves in the background
    if (sc.views < 3)
        for (size_t i = 0; i < world.movers.size(); i++) {
            const Mover& m = world.movers[i];
            Basis b; V3 at = m.at;
            const float time = sc.time;
            if (m.flies) {
                const V3 f = flight(m, time, at);
                b = facing(f, norm(V3(0, 0, 1) + cross(V3(0, 0, 1), f) * (.12f * sinf(time * .9f + m.phase * 40))));
                at += V3(0, 0, 40 * sinf(time * 1.1f + m.phase * 50));
            } else { b.f = {cosf(m.yaw), sinf(m.yaw), 0}; b.r = {-sinf(m.yaw), cosf(m.yaw), 0}; }
            const float far = len(at - cam.pos), size = m.size * (m.flies ? arrive(far, 30000) : 1);
            if (size <= .02f || far > reach || !seen(at, 1900 * m.size)) continue;
            switch (m.kind) {
            case PR_RAY: b.u = b.u * (.35f + .75f * sinf(time * 2.3f + m.phase * 30)); if (fabsf(len(b.u)) < .05f) b.u = V3(0, 0, .05f); break;
            case PR_BLOCKS: { const float q = floorf(time * .8f + m.phase * 9), a = (q + smooth(clampf((time * .8f + m.phase * 9 - q) * 3, 0, 1))) * float(M_PI) / 2; b.r = turn(b.r, b.f, a); b.u = cross(b.f, b.r); break; }  // a quarter turn at a time
            case PR_CRITTER: { const float a = int(time * 2.2f + m.phase * 9) & 1 ? .16f : -.16f; b.r = turn(b.r, b.f, a); b.u = cross(b.f, b.r); break; }
            case PR_TOP: { const V3 up = norm(b.u + b.f * (.16f * sinf(time * 1.3f + m.phase * 9)) + b.r * (.16f * cosf(time * 1.3f + m.phase * 9))); b.f = turn(norm(cross(b.r, up)), up, time * 5 * m.speed); b.u = up; b.r = cross(up, b.f); break; }
            case PR_SHARD: b.f = turn(b.f, norm(V3(.3f, .5f, 1)), time * .7f); b.r = turn(b.r, norm(V3(.3f, .5f, 1)), time * .7f); b.u = cross(b.f, b.r); break;
            case PR_GEAR: b.r = turn(b.r, b.f, time * .5f * m.speed); b.u = cross(b.f, b.r); break;
            case PR_CRANE: { const float a = 1.3f * sinf(time * .22f * m.speed + m.phase * 6); b.f = turn(b.f, b.u, a); b.r = cross(b.u, b.f); break; }
            case PR_ROBOT: { const float a = .35f * sinf(time * .5f + m.phase * 9); b.f = turn(b.f, b.u, a); b.r = cross(b.u, b.f); break; }
            default: break;
            }
            draw(world.prop[m.kind], at, b, size, 0, 0, .8f, .3f);
            if (m.kind == PR_ROBOT) {  // it waves the cars on
                Basis a = b;
                const float w = -1.1f + .8f * sinf(time * 2.1f * m.speed + m.phase * 9);
                a.f = turn(b.f, b.r, w); a.u = cross(a.f, a.r);
                draw(world.prop[PR_ARMS], at + b.u * (1420 * m.size), a, size, 0, 0, .8f, .3f);
            }
        }
    for (size_t i = 0; i < world.hazards.size() && i < t.hazards.size(); i++) {
        const Hazard& z = t.hazards[i];
        if (z.kind == HZ_TANKER || z.kind == HZ_SLIDER || !seen(world.hazardAt[i], 3600)) continue;
        const float up = race.there(z);
        if (up <= .02f) continue;
        for (int j = 0; j < z.parts(); j++) {
            const Race::Danger d = race.danger(z, s.clock, z.kind == HZ_FIREWALL ? 0 : j);
            if (!seen(d.pos + d.rot.u * 300, z.kind == HZ_RING ? 2600 : z.kind == HZ_FIREWALL ? 1700 : z.kind == HZ_ROTOR || z.kind >= HZ_LIFT ? 1250 : 900) || len(d.pos - cam.pos) > reach) continue;
            Basis b = d.rot;
            V3 at = d.pos;
            float size = 1;
            switch (z.kind) {
            case HZ_SWEEPER: b.f = turn(b.f, b.u, s.clock * 5); b.r = cross(b.u, b.f); break;
            case HZ_PRESS: at += b.u * (d.h * 420); break;
            case HZ_FIREWALL: at = t.surface(t.on(z.way, z.s), 0); break;
            case HZ_WORM: b.f = turn(b.f, b.u, s.clock * 2.4f + j); b.r = cross(b.u, b.f); size = (j ? 1.f - .045f * j : 1.35f) * (1 + .07f * sinf(s.clock * 9 - j)); break;
            case HZ_POPUP: if (d.h <= 0) continue; b.u = b.u * d.h; break;  // it grows out of its slot, so that nothing hangs out under the road
            case HZ_TROJAN: if (race.lure[i % 64] > 0) continue; break;
            case HZ_LIFT: case HZ_FLAP: if (d.h <= .02f) continue; break;  // down in the road
            default: break;
            }
            if (up < 1) { b.u = b.u * up; }  // it rises out of the road when its lap comes, and sinks back
            draw(world.hazards[i], at, b, size, 0, 0, .8f, .3f);
        }
    }
    struct Order { float d; const Chunk* c; } list[220], shining[60];
    struct Fade { Mesh m; float part, ambient, sun; } fades[24];
    int fading = 0, lights = 0;
    auto stretch = [&](const Order& o, float ambient, float sun) {  // without what is too thin to be seen from there
        const float d = eye(o.d);
        const float turn = o.c->version[1].mesh.count ? clampf((d - Chunk::ROUGH) / Chunk::BLEND, 0, 1) : 0;
        for (int i = 0; i < 2; i++) {
            if (i ? turn <= 0 : turn >= 1) continue;
            const Chunk::Version& v = o.c->version[i];
            Mesh m = v.mesh;
            float left = 0;  // of the thinnest that is still there, on its way out
            int rest = 0;
            for (int k = Chunk::FINE; k-- > 0;)
                if (v.upTo[k] && d > Chunk::FROM[k]) {
                    const int all = k && v.upTo[k - 1] ? v.upTo[k - 1] : m.count;
                    left = 1 - (d - Chunk::FROM[k]) / (Chunk::FROM[k] * .1f);
                    m.count = v.upTo[k];
                    if (left > 0) rest = all - m.count;
                    break;
                }
            const bool part = turn > 0 && turn < 1;
            if (m.count && !part) draw(m, world.origin, I, 1, 0, 0, ambient, sun);
            if (m.count && part && fading < 24) fades[fading++] = {m, i ? -turn : turn, ambient, sun};
            if (rest > 0 && fading < 24) { m.first += m.count; m.count = rest; fades[fading++] = {m, part ? (i ? -turn : turn) : 1 - left, ambient, sun}; }
        }
    };
    auto faded = [&] {  // what is on its way in or out, after all that is there for good
        if (!fading) return;
        use(sieve);
        for (int i = 0; i < fading; i++) { glUniform1f(sieve.part, fades[i].part); draw(fades[i].m, world.origin, I, 1, 0, 0, fades[i].ambient, fades[i].sun); }
        use(solids[lines]);
        fading = 0;
    };
    int count = 0;
    for (const Chunk& c : world.road) if (count < 220 && seen(c.centre, c.radius)) { const float d = len(c.centre - cam.pos) - c.radius; if (d < reach) list[count++] = {d, &c}; }
    std::sort(list, list + count, [](const Order& a, const Order& b) { return a.d < b.d; });
    for (int i = 0; i < count; i++) stretch(list[i], .82f, .26f);
    for (int i = 0; i < count && lights < 60; i++) if (list[i].c->light.count && list[i].d < glows) shining[lights++] = list[i];
    count = 0;
    for (const Chunk& c : world.city) if (count < 220 && seen(c.centre, c.radius)) { const float d = len(c.centre - cam.pos) - c.radius; if (d < reach * (sc.views > 1 ? .8f : 1)) list[count++] = {d, &c}; }
    std::sort(list, list + count, [](const Order& a, const Order& b) { return a.d < b.d; });
    for (int i = 0; i < count; i++) stretch(list[i], .8f, .3f);
    faded();
    draw(world.ground, world.origin, I, 1, 0, 0, 1, 0);
    backdrop(cam);
    state();
    if (lights) {  // the glow round what lies on the road, and the glass: it stays where it is, and nothing is worked out or sent for it
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        for (int i = 0; i < lights; i++) {
            const Mesh& m = shining[i].c->light;
            from(m.base);
            if (!i) { const M4 mvp = mul(viewProj, model(world.origin, I, 1)); glUniformMatrix4fv(uMvp, 1, GL_FALSE, mvp.m); }
            tellK(arrive(shining[i].d, glows), 0, 0, 1);
            told.any = true;
            glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_SHORT, (void*)(size_t(m.first) * 2));
        }
        glDisable(GL_BLEND);
        state();
    }
    auto hidden = [&](size_t i, float far) { const V3 at = world.featureAt[i]; const V3 d = at - cam.pos; return dot(d, d) > far * far || !seen(at, t.features[i].w + t.features[i].len); };
    // Then everything made of light, over it. First the little bloom there is: round what is to be picked up, driven over or kept away from.
    // Edges, walls and signs are bright enough on their own
    ndv = ndi = 0;
    {
        for (size_t c = 0; c < t.data.size(); c++) {  // the modules, in a pale lime
            const Cube& q = t.data[c];
            const V3 at = where(q);
            const float d = len(at - cam.pos), reach = sc.views > 1 ? 5000 : 10000, k = (1 - clampf(race.dataWait[c] / .3f, 0, 1)) * arrive(d, reach);
            if (k <= 0 || !seen(at, 240)) continue;
            const float near = lerpf(.3f, 1, smooth(clampf((d - 250) / 1100, 0, 1)));  // softer close by, where it fills the view
            glow(at, cam.rot.r * 110, cam.rot.u * 110, 8, 0xa6dc84, int(70 * k * near));
        }
        for (const Race::Drop& d : race.drops)
            if (d.age < Race::DROP_LIFE && seen(d.to, 330) && len(d.to - cam.pos) < 5000) glow(lerp(d.from, d.to, clampf(d.age / Race::DROP_HOP, 0, 1)), cam.rot.r * 95, cam.rot.u * 95, 8, 0xc4ecae, 70);
        for (size_t i = 0; i < t.features.size(); i++) {  // and everything on the road that shines
            const Feature& f = t.features[i];
            const uint32_t c = glowOf(f.kind);
            if (!c || !world.features[i].count || hidden(i, 8500)) continue;  // the rest have theirs built in
            const Sample k = t.on(f.way, f.s + f.len / 2);
            const float d = len(k.pos - cam.pos), reach = sc.views > 1 ? 4500 : 8500;
            if (d > reach || !seen(k.pos, f.w + f.len)) continue;
            const float up = f.there(s.phase) * arrive(d, reach);
            const V3 at = t.surface(k, f.here(s.clock, s.phase)) + k.u * 14;
            glow(at, k.f * (f.len * .62f + 70), k.r * (f.w * 1.15f + 80), 10, c, int(95 * up));
        }
        if (sc.showCars)
            for (int i = 0; i < race.cars; i++) {
                const Kart& k = s.kart[i];
                const float d = len(k.pos - cam.pos);
                if (k.gone > 0 || d > 5000 || !seen(k.pos, 300)) continue;
                const uint32_t neon = COLOURS[sc.colour[i]].neon;
                if (k.boosting) glow(k.pos - k.rot.f * 70 + k.rot.u * 6, cam.rot.r * 105, cam.rot.u * 75, 10, mix(neon, 0xffffff, .3f), i == sc.car ? 75 : 120);
            }
    }
    const int soft = ndi;
    if (sc.showCars)
        for (int i = 0; i < race.cars; i++) {  // items that are not things are carried as a crystal in their own colour
            const ItemKind it = race.racer[i].item;
            if (it == IT_DISC || it == IT_SEEKER || it == IT_GLITCH || it == IT_PURGE) continue;
            const Towed o = towed(s.kart[i], race.racer[i], sc.sway[i], sc.time, i);
            if (!o.size || len(o.at - cam.pos) > 4000 || !seen(o.at, 100)) continue;
            const uint32_t c = ITEMS[it].color;
            const V3 f = turn(s.kart[i].rot.f, s.kart[i].rot.u, sc.time * 2.5f), u = s.kart[i].rot.u, r = cross(u, f);
            for (int n = 0; n < o.n; n++) {
                const V3 p = o.each(n, sc.time);
                const float z = (o.n > 1 ? 17 : 24) * o.size;
                const V3 q[4] = {f * z, r * z, f * -z, r * -z};
                for (int e = 0; e < 4; e++) for (float v : {-1.35f, 1.35f}) dtri(p + q[e], p + q[(e + 1) & 3], p + u * (z * v), rgba(mix(c, e & 1 ? 0xffffff : 0x120f2a, (e + (v > 0)) % 3 * .22f), 240));
            }
        }
    for (size_t i = 0; i < t.features.size(); i++) {
        const Feature& f = t.features[i];
        if ((f.kind != FT_CHARGE && f.kind != FT_CHAMBER) || hidden(i, 8000)) continue;
        const Sample mid = t.on(f.way, f.s + f.len / 2);
        if (len(mid.pos - cam.pos) > (sc.views > 1 ? 4500 : 8000) || !seen(mid.pos, f.w + f.len)) continue;
        if (f.kind == FT_CHARGE) {  // the cells fill up one after another, and all blink when they are full
            const float full = fmodf(sc.time * 1.3f, 1) * 7;
            for (int j = 0; j < 5; j++) {
                const float on = full > 6 ? .5f + .5f * sinf(sc.time * 40) : clampf(full - j, 0, 1);
                if (on <= 0) continue;
                const Sample a = t.on(f.way, f.s + 16 + (f.len - 32) * (j + .12f) / 5), c = t.on(f.way, f.s + 16 + (f.len - 32) * (j + 1) / 5);
                for (float s : {-1.f, 1.f}) {
                    const V3 p = t.surface(a, f.lat + s * f.w * .42f) + a.u * 16, q = t.surface(a, f.lat + s * f.w * .86f) + a.u * 16, r = t.surface(c, f.lat + s * f.w * .86f) + c.u * 16, o = t.surface(c, f.lat + s * f.w * .42f) + c.u * 16;
                    dquad(p, q, r, o, rgba(0x7dffb2, int(235 * on)));
                }
            }
        } else {  // a pulse runs from coil to coil, faster than the cars
            const float at = fmodf(sc.time * 2.2f, 1) * (Track::COILS + 2);
            for (int c = 0; c < Track::COILS; c++) {
                const Sample k = t.on(f.way, f.s + f.len * (c + .5f) / Track::COILS);
                const float on = clampf(1 - fabsf(at - c - .5f) * .7f, .22f, 1);
                V3 p0 = t.coil(f, k, 0, -5), p1 = t.coil(f, k, 0, 22);
                for (int j = 1; j <= 12; j++) {
                    const float q = j / 12.f;
                    const V3 q0 = t.coil(f, k, q, -5), q1 = t.coil(f, k, q, 22);
                    const uint32_t col = rgba(mix(mix(0x55e6ff, 0xff4fa8, q), C_WHITE, on * on * .7f), int(245 * on));
                    for (float s : {-36.f, 36.f}) { dquad(p0 + k.f * s, p1 + k.f * s, q1 + k.f * s, q0 + k.f * s, col); }
                    p0 = q0; p1 = q1;
                }
            }
        }
    }
    for (size_t i = 0; i < t.features.size(); i++) {  // bubbles come up in the sludge
        const Feature& f = t.features[i];
        if (f.kind != FT_SLUDGE || hidden(i, 3800) || f.there(s.phase) < .9f) continue;
        const Sample mid = t.on(f.way, f.s + f.len / 2);
        if (len(mid.pos - cam.pos) > 3800 || !seen(mid.pos, f.w + f.len)) continue;
        for (int j = 0; j < 3; j++) {
            const float q = fmodf(sc.time * .7f + j * .37f, 1), x = fmodf(j * .618f + floorf(sc.time * .7f + j * .37f) * .31f, 1) * .7f + .15f, y = fmodf(j * .381f + floorf(sc.time * .7f + j * .37f) * .47f, 1) * 1.2f - .6f, z = 26 * sinf(q * float(M_PI));
            const Sample k = t.on(f.way, f.s + f.len * x);
            const V3 p = t.surface(k, f.here(s.clock, s.phase) + f.w * y) + k.u * 16;
            const V3 a = k.f * z, b = k.r * z, top = p + k.u * (z * .9f);
            for (int e = 0; e < 4; e++) dtri(p + (e == 0 ? a : e == 1 ? b : e == 2 ? -a : -b), p + (e == 0 ? b : e == 1 ? -a : e == 2 ? -b : a), top, rgba(e & 1 ? 0xffa83d : 0x8a4a14));
        }
    }
    for (size_t i = 0; i < t.features.size(); i++) {  // dash panels run towards where they send you
        const Feature& f = t.features[i];
        if (hidden(i, 7500)) continue;
        const float up = f.there(s.phase), lat = f.here(s.clock, s.phase);
        if ((f.kind != FT_DASH && f.kind != FT_BELT && f.kind != FT_KICK) || up <= .3f) continue;
        const Sample k = t.on(f.way, f.s + f.len / 2);
        if (len(k.pos - cam.pos) > (f.kind == FT_BELT ? 6500 : 7500) || !seen(k.pos, f.w + f.len)) continue;
        if (f.kind == FT_KICK) {  // light that jumps off the end of it
            const Sample e = t.on(f.way, f.s + f.len);
            for (int j = 0; j < 3; j++) {
                const float q = fmodf(sc.time * 1.7f + j / 3.f, 1), w = f.w * (1 - .3f * q);
                const V3 o = t.surface(e, lat) + e.u * (60 + 190 * q);
                for (float z : {-1.f, 1.f}) { const V3 a = o + e.r * (z * w), h = e.u * 26; const uint32_t c = rgba(q < .3f ? 0xffffff : 0x5cffe0, int(230 * (1 - q))); dquad(a, o + e.u * 46, o + e.u * 46 + h, a + h, c); }
            }
            continue;
        }
        if (f.kind == FT_BELT) {  // arrows that ride on it, the way it runs
            const float run = f.run(s.phase), gap = 330;
            const int n = int(f.len / gap);
            if (fabsf(run) < 40) continue;
            const uint32_t c = run > 0 ? 0x5cffe0 : 0xff5a3c;
            for (int j = 0; j < n; j++) {
                const float at = fmodf(j / float(n) + s.clock * run * tempo / f.len + 64, 1), x = f.s + 60 + (f.len - 240) * at, d = run > 0 ? 1 : -1;
                const Sample a = t.on(f.way, x + (d > 0 ? 0 : 130)), b = t.on(f.way, x + (d > 0 ? 130 : 0));
                const uint32_t col = rgba(c, int(235 * fminf(1, 6 * fminf(at, 1 - at))));
                for (float e : {-1.f, 1.f}) {
                    const V3 p = t.surface(a, lat + e * f.w * .72f) + a.u * 12, m = t.surface(b, lat) + b.u * 12, w = a.f * (58 * d);
                    dquad(p, m, m + w, p + w, col);
                }
            }
            continue;
        }
        const float q = fmodf(sc.time * 2.6f, 1);
        for (int j = 0; j < 2; j++) {
            const float at = fmodf(q + j * .5f, 1), x = f.s + f.len * at;
            const Sample a = t.on(f.way, x), c = t.on(f.way, x + 60);
            const uint32_t col = rgba(C_WHITE, int(220 * sinf(at * float(M_PI))));
            for (float e : {-1.f, 1.f}) {
                const V3 p = t.surface(a, lat + e * f.w * .8f) + a.u * 18, m = t.surface(c, lat) + c.u * 18, b = c.f * 26;
                dquad(p, m, m + b, p + b, col);
            }
        }
    }
    // Other ways: a gate over the way in, high above any car, and arrows on the road that lead to it. The way out is just open.
    // One that is shut in this lap has a grille of red light across it
    for (const Cut& c : t.cuts) {
        const Sample mid = t.at(c.from);
        if (len(mid.pos - cam.pos) > (sc.views > 1 ? 5500 : 8000) || !seen(mid.pos, 1800)) continue;
        const float e = c.side, beat = fmodf(sc.time * 1.7f, 1);
        const bool open = c.open(s.phase);
        const uint32_t G = !open ? 0xff3a4a : c.route ? mix(THEMES[t.id].accent, 0xffffff, .25f) : 0x5dff6a;
        const Cut::Mouth& m = c.mouth[0];
        const int first = m.first, last = m.last;
        auto foot = [&](const Sample& k) { return t.surface(k, e * (k.half + (e < 0 ? k.outL : k.outR))); };
        auto pane = [&](V3 a, V3 ua, V3 b, V3 ub, float z0, float z1, uint32_t col) { dquad(a + ua * z0, b + ub * z0, b + ub * z1, a + ua * z1, col); };
        constexpr float TOP = 300;
        for (int i = first; i < last; i++) {
            const Sample &k = t.sample[t.wrap(i)], &q = t.sample[t.wrap(i + 1)];
            const V3 a = foot(k), b = foot(q);
            pane(a, k.u, b, q.u, TOP - 18, TOP, rgba(G));
            pane(a, k.u, b, q.u, TOP - 34, TOP - 24, rgba(mix(G, 0xffffff, .7f), 170));
        }
        for (int x : {first, last}) {  // its two posts, on the ends of the wall
            const Sample& k = t.sample[t.wrap(x)];
            const V3 p = foot(k) + k.r * (e * 12);
            for (const V3& w : {k.f * 9, k.r * 9}) pane(p - w, k.u, p + w, k.u, 0, TOP + 14, rgba(G));
        }
        if (!open) {
            for (int i = first; i < last; i++) {
                const Sample &k = t.sample[t.wrap(i)], &q = t.sample[t.wrap(i + 1)];
                const V3 a = foot(k), b = foot(q);
                for (int j = 0; j < 4; j++) { const float z = 14 + j * 66 + 8 * sinf(sc.time * 5 + j); pane(a, k.u, b, q.u, z, z + 13, rgba(0xff3a4a, 210)); }
                pane(a, k.u, b, q.u, 0, 270, rgba(0xff3a4a, 46));
            }
            continue;
        }
        for (int j = 0; j < 3; j++) {  // arrows that run in over its floor
            const float x = fmodf(beat + j / 3.f, 1) * (Cut::Mouth::ROWS - 1.2f);
            const int r = int(x), h = m.cols() / 2;
            const V3 p = lerp(m.at(r, h), m.at(r + 1, h), x - r) + mid.u * 9, f = norm(m.at(r + 1, h) - m.at(r, h)), side = cross(mid.u, f);
            const uint32_t col = rgba(C_WHITE, int(200 * sinf(x / (Cut::Mouth::ROWS - 1.2f) * float(M_PI))));
            for (float z : {-1.f, 1.f}) { const V3 o = p + side * (z * (c.route ? 190 : 80)) - f * 90; dquad(o, p, p + f * 56, o + f * 56, col); }
        }
        for (int j = 0; j < 5; j++) {  // on the road, one after the other, turning towards it
            const Sample k = t.at(t.sample[t.wrap(first)].s - 1500 + j * 330.f);
            const float lat = e * (k.half - 700 + j * 100);
            const V3 p = t.surface(k, lat) + k.u * 11, fwd = norm(k.f + k.r * (e * (.18f + j * .1f))), side = cross(k.u, fwd);
            const float on = fmodf(sc.time * 1.4f - j * .25f + 4, 1);
            const uint32_t col = rgba(mix(G, C_WHITE, .4f * (1 - on)), 90 + int(150 * (1 - on)));
            for (float z : {-1.f, 1.f}) { const V3 o = p + side * (z * 170) - fwd * 150; dquad(o, p, p + fwd * 90, o + fwd * 90, col); }
        }
    }
    for (size_t n = 0; n < t.hazards.size(); n++) {
        const Hazard& z = t.hazards[n];
        if (z.kind == HZ_RING || race.there(z) < .3f) continue;
        if (z.kind == HZ_TANKER || z.kind == HZ_SLIDER) {  // its lamps on the road
            for (int j = 0; j < z.parts(); j++) {
                const Race::Danger d = race.danger(z, s.clock, j);
                const float away = len(d.pos - cam.pos);
                if (d.air > 25 && away < (sc.views > 1 ? 6000 : 11000) && seen(d.pos, 900)) {  // off the ground: a field of force carries it, rings of light that run down from under it to the road
                    const Sample k = t.at(d.s);
                    const V3 u = t.normal(k, d.lat), floor = t.surface(k, d.lat) + u * fmaxf(0, d.air - 620), f = norm(d.rot.f - u * dot(d.rot.f, u)), r = cross(u, f);
                    const float mid = z.h * .5f, high = dot(d.pos + d.rot.u * mid - floor, u) - lerpf(z.w, mid, fabsf(dot(d.rot.u, u))), on = smooth(clampf(d.air / 170, 0, 1)) * arrive(away, sc.views > 1 ? 6000 : 11000);
                    const int N = away > 4500 || sc.views > 2 ? 8 : 12, rings = away > 4500 || sc.views > 2 ? 2 : 3;
                    const float L = z.len * .92f, W = z.w * (z.look == LK_STRIDER ? .95f : .85f);
                    const uint32_t c = j & 1 ? 0x9dff2e : 0x55e6ff;
                    if (!(k.flags & TF_GAP)) glow(floor + u * 9, f * (L * 1.25f), r * (W * 1.5f), N, c, int(150 * on));
                    for (int i = 0; i < rings; i++) {
                        const float x = fmodf(sc.time * 1.1f + float(i) / rings + j * .17f, 1), size = 1 + .28f * x;
                        band(floor + u * lerpf(fmaxf(high - 8, 12), 12, x), f * (L * size), r * (W * size), .9f, 1, N, rgba(mix(c, C_WHITE, .35f * (1 - x)), int(210 * on * sinf(float(M_PI) * fminf(x * 1.15f + .08f, 1)))));
                    }
                    if (rings > 2) for (int i = 0; i < 6; i++) {  // and thin walls of light at its corners and sides
                        const float x = (i % 3 - 1) * .8f, e = i < 3 ? -1.f : 1.f, q = .11f * (.7f + .3f * sinf(sc.time * 9 + i * 2.1f));
                        const V3 a = floor + u * high + f * (L * x) + r * (W * e * .8f), b = floor + u * 10 + f * (L * x * 1.15f) + r * (W * e * 1.1f), w = f * (L * q);
                        dquad(a - w, a + w, b + w, b - w, rgba(c, int(105 * on)), rgba(c, int(105 * on)), rgba(c, 0), rgba(c, 0));
                    }
                }
                if (away > (sc.views > 1 ? 4500 : 9000) || !seen(d.pos, 700)) continue;
                const V3 low = d.pos + d.rot.u * 7;
                const float lit = arrive(away, sc.views > 1 ? 4500 : 9000);
                if (j == 0) glow(low + d.rot.f * (z.len + 190), d.rot.f * 300, d.rot.r * (z.w * 1.5f), 10, 0xe9f4ff, int(80 * lit));
                if (j == z.parts() - 1 && z.look != LK_RAMP && z.kind != HZ_SLIDER) glow(low - d.rot.f * (z.len + 70), d.rot.f * 150, d.rot.r * (z.w * 1.4f), 8, 0xff2a3c, int(90 * lit));
            }
            continue;
        }
        if (z.kind == HZ_TROJAN && race.lure[n % 64] > 0) continue;
        const Sample k = t.on(z.way, z.kind == HZ_CORRUPT ? z.s + z.len / 2 : z.s);
        const float away = len(k.pos - cam.pos);
        if (away > (sc.views > 1 ? 4500 : 7000) || !seen(k.pos, 1300)) continue;
        const int beat = int(s.clock * 12);
        auto noise = [](int a, int b, int c) { uint32_t h = a * 374761393u + b * 668265263u + c * 2147483647u; h = (h ^ h >> 13) * 1274126177u; return ((h ^ h >> 16) & 1023) / 1023.f; };
        for (int j = 0; j < z.parts(); j++) {
            const Race::Danger d = race.danger(z, s.clock, j);
            const V3 low = d.pos + d.rot.u * 7;
            switch (z.kind) {
            case HZ_PRESS: glow(low, d.rot.f * (z.len * 1.1f), d.rot.r * (z.w * 1.5f), 12, 0xff6a2a, int(200 * (1 - d.h * .8f))); break;
            case HZ_HAMMER: case HZ_DIE: case HZ_BALL: {  // where it is above the road
                const float r = z.kind == HZ_HAMMER ? z.w : z.len, near = 1 - clampf((d.h - r) / 700, 0, .8f);
                glow(t.surface(k, d.lat) + k.u * 9, k.f * (r * 1.6f), k.r * (r * 1.6f), 12, z.kind == HZ_BALL ? 0xffa83d : 0xff3a4a, int(210 * near));
                break;
            }
            case HZ_LIFT: case HZ_FLAP:  // it lights up a moment before it comes
                if (const Race::Danger e = race.danger(z, s.clock + .7f); e.h > d.h || d.h > .6f) { const Sample q = t.on(z.way, z.s + DECKS[z.deck()].x[0]); glow(t.surface(q, z.lat) + q.u * 9, q.f * 160, q.r * DECKS[z.deck()].w, 10, z.kind == HZ_FLAP ? 0x55e6ff : 0xffd21f, d.h > .6f || beat & 1 ? 170 : 60); }
                break;
            case HZ_SWEEPER: glow(low, d.rot.f * 330, d.rot.r * 330, 12, 0xff3a4a, 130); break;
            case HZ_ROTOR:
                glow(low, d.rot.f * 330, d.rot.r * 330, 12, 0xff7a1a, 100);
                for (int a = 0; a < 3; a++) {  // light under each arm, and a tail of it behind the tip
                    const float at = a * 2 * float(M_PI) / 3, back = z.period < 0 ? 1.f : -1.f;
                    const V3 x = d.rot.f * cosf(at) + d.rot.r * sinf(at), y = (d.rot.r * cosf(at) - d.rot.f * sinf(at)) * back;
                    glow(low + x * (z.w * .55f), x * (z.w * .5f), y * 120, 8, 0xff4fa8, 100);
                    V3 p0 = low + x * z.w, p1 = low + x * (z.w - 100);
                    for (int i = 1; i <= 5; i++) {
                        const float w = back * i * .09f, f = 1 - i / 5.f;
                        const V3 v = turn(x, d.rot.u, w), q0 = low + v * z.w, q1 = low + v * (z.w - 100 * f);
                        const uint32_t c = rgba(i & 1 ? 0xffd21f : 0xff7a1a, int(60 + 170 * f));
                        dquad(p0, p1, q1, q0, c);
                        p0 = q0; p1 = q1;
                    }
                }
                break;
            case HZ_WORM: glow(low, d.rot.f * 170, d.rot.r * 170, 8, 0x5dff6a, 80); break;
            case HZ_TROJAN:
                glow(low, d.rot.f * 95, d.rot.r * 95, 8, beat % 7 ? boxHue(sc.time, int(n)) : 0xff3a4a, 90);
                warning(d.pos + d.rot.u * (186 + 8 * sinf(sc.time * 3 + n)), d.rot.u, clampf(away * .02f, 42, 80), 0xff2a3c, C_YELLOW, C_INK, int(245 * arrive(away, sc.views > 1 ? 4500 : 7000)), cam);
                break;
            case HZ_POPUP:  // its slot lights up before it comes
                if (d.h < 0) { const float on = beat & 1 ? 1 : .35f; glow(low, d.rot.f * 210, d.rot.r * (z.w * 1.25f), 12, 0xff3a4a, int(230 * on)); }
                for (float e : {-1.f, 1.f}) { const V3 p = low + d.rot.f * (e * 30), w = d.rot.r * z.w, h = d.rot.f * 5; dquad(p - w - h, p + w - h, p + w + h, p - w + h, rgba(0xff3a4a, d.h ? 255 : 110)); }
                break;
            case HZ_FIREWALL: {  // columns of falling code on both sides of the gap
                const float W = k.half - 6, C = away < 3000 ? 60 : 120;
                for (float y = -W; y < W; y += C) {
                    const float y0 = fmaxf(y, -W), y1 = fminf(y + C, W);
                    float a0 = y0, a1 = y1;
                    if (a1 > d.lat - Hazard::GATE && a0 < d.lat + Hazard::GATE) { if (a0 < d.lat - Hazard::GATE) a1 = d.lat - Hazard::GATE; else if (a1 > d.lat + Hazard::GATE) a0 = d.lat + Hazard::GATE; else continue; }
                    const V3 p = t.surface(k, a0), q = t.surface(k, a1), up = k.u * 400;
                    const int col = int((y + W) / C), a = 90 + int(60 * noise(col, beat, 3));
                    dtri(p, q, q + up, rgba(0xff3a4a, a)); dtri(p, q + up, p + up, rgba(col & 1 ? 0xff6a2a : 0xff3a4a, a));
                    if (away < 4200) for (int g = 0; g < 4; g++) {  // the code
                        const float fall = 1 - fmodf(s.clock * (.5f + .5f * noise(col, 1, 7)) + g * .25f + noise(col, 2, 9), 1), h = 16 + 22 * noise(col, g, beat / 3), in = (a1 - a0) * .2f;
                        const V3 b0 = p + k.r * in + k.u * (fall * 370) - k.f * 6, b1 = q - k.r * in + k.u * (fall * 370) - k.f * 6, e = k.u * h;
                        dquad(b0, b1, b1 + e, b0 + e, rgba(0xffe0b0, 230));
                    }
                }
                for (float e : {-1.f, 1.f}) {  // the way through
                    const float y = d.lat + e * Hazard::GATE;
                    if (fabsf(y) > W) continue;
                    const V3 p = t.surface(k, y), w = k.r * 7, up = k.u * 400;
                    dquad(p - w, p + w, p + w + up, p - w + up, rgba(0x7dffb2));
                }
                glow(d.pos + k.u * 8, k.f * 420, k.r * (Hazard::GATE * .9f), 10, 0x7dffb2, 100);
                break;
            }
            case HZ_CORRUPT: {  // the ground comes apart into cells
                const int NX = 6, NY = 8;
                for (int x = 0; x < NX; x++) {
                    const Sample a = t.on(z.way, z.s + z.len * x / NX), b = t.on(z.way, z.s + z.len * (x + 1) / NX);
                    for (int y = 0; y < NY; y++) {
                        const float v = noise(x, y, beat / 2 + int(n) * 31), on = d.h > 0 ? d.h : beat % 9 == 0 ? .25f : .12f;
                        if (v > (d.h > 0 ? .25f + .75f * d.h : .3f)) continue;
                        const float l0 = z.lat - z.w + 2 * z.w * (y + .06f) / NY, l1 = l0 + 2 * z.w * .88f / NY, up = 17 + (d.h > 0 ? 34 * d.h * noise(y, x, beat) * (v < .35f) : 0);
                        const uint32_t c = rgba(v < .2f ? 0xff4fa8 : v < .5f ? 0x5dff6a : v < .7f ? 0x0a1a10 : 0x2a8a4a, int(235 * on + 20));
                        const V3 p = t.surface(a, l0) + a.u * up + a.f * 6, q = t.surface(a, l1) + a.u * up + a.f * 6, r = t.surface(b, l1) + b.u * up - b.f * 6, o = t.surface(b, l0) + b.u * up - b.f * 6;
                        dquad(p, q, r, o, c);
                    }
                }
                glow(t.surface(k, z.lat) + k.u * 9, k.f * (z.len * .75f), k.r * (z.w * 1.3f), 10, 0x5dff6a, int(90 * fmaxf(d.h, 0)));
                // Its sign: small and dark while it sleeps, yellow and blinking for the last second before it breaks up, red while it is broken
                const bool on = d.h > .05f, soon = !on && race.danger(z, s.clock + 1.1f).h > 0, lit = soon && fmodf(s.clock * 5, 1) < .6f;
                const float size = clampf(away * .026f, 62, 120) * (on ? 1.15f + .06f * sinf(s.clock * 14) : soon ? 1.05f : .8f);
                warning(t.surface(k, z.lat) + k.u * (190 + size * .7f), k.u, size, on ? 0xffffff : soon ? C_YELLOW : 0x6a6494, on ? 0xe8182c : lit ? C_YELLOW : 0x1c1838, on ? 0xffffff : lit ? C_INK : soon ? C_YELLOW : 0x6a6494, int((on || soon ? 250 : 150) * arrive(away, sc.views > 1 ? 4500 : 7000)), cam);
                break;
            }
            default: break;
            }
        }
    }
    if (!race.trial)
        for (size_t c = 0; c < t.cubes.size() && c < 160; c++) {
            const Cube& q = t.cubes[c];
            const V3 at = where(q);
            const float far = len(at - cam.pos), near = arrive(far, sc.views > 1 ? 5000 : 9000), k = (1 - clampf(race.cubeWait[c] / .35f, 0, 1)) * near;
            if (k <= 0 || !seen(at, 200)) continue;
            glow(at, cam.rot.r * (115 * k), cam.rot.u * (115 * k), 10, boxHue(sc.time, int(c)), int((65 + 20 * sinf(sc.time * 7 + c)) * near));
        }
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot& q = race.shots[i];
        if (!q.kind || !seen(s.shot[i], 400)) continue;
        const uint32_t c = ITEMS[q.kind].color;
        const float size = q.kind == IT_PURGE ? 210 : q.kind == IT_GLITCH ? 95 : 110;
        glow(s.shot[i], cam.rot.r * (size * .8f), cam.rot.u * (size * .8f), 10, c, 85);
        if (q.kind == IT_GLITCH) continue;
        const Sample k = t.on(q.way, q.s);
        const V3 back = (k.f * -q.vs - k.r * q.vlat) * (q.kind == IT_PURGE ? .16f : .1f), w = norm(cross(back, cam.pos - s.shot[i])) * (size * .2f);
        if (room(6, 6)) {
            const V3 p = s.shot[i];
            for (float z : {1.f, .4f}) {  // a white tail inside a coloured one
                const uint32_t q = z == 1 ? c : C_WHITE;
                const int at = point(p + w * z, rgba(q, z == 1 ? 210 : 240));
                point(p - w * z, rgba(q, z == 1 ? 210 : 240)); point(p + back * (z == 1 ? 1.f : .7f), rgba(q, 0));
                join(at, at + 1, at + 2);
            }
        }
    }
    if (sc.showCars)
        for (int i = 0; i < race.cars; i++) {
            const Kart& k = s.kart[i];
            const uint32_t neon = COLOURS[sc.colour[i]].neon;
            const bool laying = race.lays(i);
            veil = i == sc.car ? 1 - .7f * sc.aloft : 1;
            lightWall(race.walls[i], k, cam, neon, s.clock, i == sc.car, laying);
            if (k.gone > 0) continue;
            aura(k, sc.sway[i], race.racer[i], t, cam, neon, sc.time);
            ignition(k, sc.sway[i], race.running || !race.racer[i].human ? 0 : race.revs[i], cam, sc.time);
            trail(sc.trails[i], k, cam, neon, s.clock >= Race::NO_WALLS);
            if (const Sway& w = sc.sway[i]; w.tips > 1 && seen(k.pos, 600))  // a fast trick winds two ribbons of light round itself
                for (int e = 0; e < 2; e++) {
                    V3 p[Sway::N]; uint8_t on[Sway::N];
                    for (int j = 0; j < w.tips; j++) p[j] = w.tip[(w.head - j + Sway::N) % Sway::N][e], on[j] = 1;
                    ribbon(p, on, w.tips, 1, cam, 5.f + k.stunt, e && k.stunt == 3 ? C_WHITE : TIER[k.stunt], 230);
                }
        }
    for (int i = 0; i < MAX_SHOCKS; i++) {
        const Shock& q = sc.shocks[i];
        if (q.t >= Shock::LIFE) continue;
        if (q.clash) {
            if (q.t >= Shock::FLASH) continue;
            const float a = 1 - q.t / Shock::FLASH, flick = .75f + .25f * sinf(q.t * 190), z = q.size * flick * (.5f + .5f * a);
            glow(q.at, cam.rot.r * (120 * z), cam.rot.u * (120 * z), 16, q.color, int(190 * a));
            glow(q.at, cam.rot.r * (40 * z), cam.rot.u * (40 * z), 12, C_WHITE, int(255 * a));
            for (int j = 0; j < 6; j++) {  // rays, longer and shorter by turns
                const float w = j * 1.047f + q.at.x * .37f + int(q.t * 30) * .5f, l = z * (70 + 60 * sinf(j * 2.4f + q.t * 90));
                const V3 d = cam.rot.r * cosf(w) + cam.rot.u * sinf(w), n = (cam.rot.u * cosf(w) - cam.rot.r * sinf(w)) * (3.2f * z);
                dtri(q.at + n, q.at - n, q.at + d * l, rgba(j & 1 ? C_WHITE : q.color, int(230 * a)));
            }
            continue;
        }
        if (q.boom) {
            // The cone of air round a car that breaks through, as rings and a few cubes: three rings, each wider and further back than the last.
            // Every cube keeps to a grid, so the cone grows in steps
            const float k = q.t / Shock::LIFE, go = 1 - (1 - k) * (1 - k) * (1 - k), cell = q.size * .05f;
            const V3 x = norm(cross(V3(0, 0, 1), q.n)), y = cross(q.n, x);
            for (int ring = 0; ring < 3; ring++) {
                const int n = 2;
                const float r = 40 + q.size * go * (.45f + .3f * ring), back = q.size * (ring * .32f * (.4f + go) - .1f), z = cell * (1.1f - .12f * ring) * fminf(1, (1 - k) * 1.8f);
                const uint32_t c = rgba(ring == 0 ? C_WHITE : ring == 1 ? mix(q.color, 0xffffff, .45f) : q.color, int(120 * fminf(1, (1 - k) * 2.2f)));
                band(q.at - q.n * back, x * r, y * r, 1 - .1f * (1 - k), 1, 12, rgba(q.color, int(90 * (1 - k))));
                for (int j = 0; j < n; j++) {
                    const float w = (j + .5f * (ring & 1)) * 2 * float(M_PI) / n, loose = r * (1 + .10f * float((j * 7 + ring * 3) % 5 - 2) * k);
                    cube(q.at - q.n * back + x * (floorf(cosf(w) * loose / cell + .5f) * cell) + y * (floorf(sinf(w) * loose / cell + .5f) * cell), z, c, cam);
                }
            }
            continue;
        }
        const float k = q.t / Shock::LIFE, go = 1 - (1 - k) * (1 - k), r = q.size * go + 30, a = 1 - k;
        const V3 x = norm(cross(q.n, fabsf(q.n.x) < .8f ? V3(1, 0, 0) : V3(0, 1, 0))), y = cross(q.n, x);
        glow(q.at, cam.rot.r * (r * .9f), cam.rot.u * (r * .9f), 14, q.color, int(95 * a));
        // Hard-edged, like the blasts of an old arcade game: hexagons that turn as they grow, and a square facing the eye
        const V3 x1 = turn(x, q.n, k * 1.2f), y1 = cross(q.n, x1), x2 = turn(x, q.n, -k * 1.6f), y2 = cross(q.n, x2);
        band(q.at, x1 * r, y1 * r, 1 - .24f * a, 1, 6, rgba(q.color, int(240 * a)));
        band(q.at, x2 * (r * .72f), y2 * (r * .72f), 1 - .16f * a, 1, 6, rgba(C_WHITE, int(220 * a)));
        const float w = k * 1.5f;
        band(q.at, (cam.rot.r * cosf(w) + cam.rot.u * sinf(w)) * (r * .85f), (cam.rot.u * cosf(w) - cam.rot.r * sinf(w)) * (r * .85f), 1 - .13f * a, 1, 4, rgba(mix(q.color, 0xffa81f, .35f), int(210 * a)));
    }
    for (int i = 0; i < sc.numParts; i++) {
        const Particle& p = sc.parts[i];
        if (p.life <= 0) continue;
        const float z = fminf(p.size * clampf(p.life / p.span, 0, 1), len(p.p - cam.pos) * .035f);
        if (p.dash.x != 0) {
            const V3 l = p.dash * clampf(p.life / p.span + .2f, 0, 1), n = norm(cross(l, p.p - cam.pos)) * z;
            dquad(p.p + l, p.p + n, p.p - l, p.p - n, p.color);
            continue;
        }
        if (z > 5) { cube(p.p, z, p.color, cam); continue; }
        const V3 a = (cam.rot.r + cam.rot.u) * z, b = (cam.rot.u - cam.rot.r) * z;
        dquad(p.p + a, p.p + b, p.p - a, p.p - b, p.color);
    }
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glBindBuffer(GL_ARRAY_BUFFER, vbDyn);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(ndv * sizeof(DV)), dv, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibDyn);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(ndi * 2), di, GL_STREAM_DRAW);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);  // the bloom adds to what is there
    drawDynamic(0, soft);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    drawDynamic(soft, ndi - soft);
    glDepthMask(GL_TRUE);
    lines = 0;
}

// ---- Interface ------------------------------------------------------------
static void uiQuad(const V3* p, const float* t, float s, uint32_t c) {
    if (nuv + 4 > MAX_UQ * 4) return;
    for (int i = 0; i < 4; i++)
        uv[nuv++] = {int16_t(lrintf(clampf(p[i].x, -2000, 2000) * 16)), int16_t(lrintf(clampf(p[i].y, -2000, 2000) * 16)), uint16_t(t[i & 1 ? 2 : 0] * 65535 / FONT_W), uint16_t(t[i & 2 ? 3 : 1] * 65535 / FONT_H), s, c};
}
static const float SOLID[4] = {1, 1, 2, 2};
void gfx::quad(const V3* p, uint32_t c) { uiQuad(p, SOLID, 8, c); }

static void flush(bool flat);
void gfx::vignette(uint32_t rgb, int alpha, float deep) {
    const float X[2] = {0, uiW}, Y[2] = {0, uiH}, in = uiH * deep;
    const V3 o[4] = {{X[0], Y[0], 0}, {X[1], Y[0], 0}, {X[1], Y[1], 0}, {X[0], Y[1], 0}}, i[4] = {{in * 1.3f, in, 0}, {uiW - in * 1.3f, in, 0}, {uiW - in * 1.3f, uiH - in, 0}, {in * 1.3f, uiH - in, 0}};
    for (int k = 0; k < 4; k++) {
        const V3 p[4] = {o[k], o[(k + 1) & 3], i[k], i[(k + 1) & 3]};
        const int at = nuv;
        uiQuad(p, SOLID, 8, rgba(rgb, alpha));
        if (nuv == at + 4) uv[at + 2].c = uv[at + 3].c = rgba(rgb, 0);
    }
}
// The corners of an old tube, which fall off a little. Its lines are in the shaders of the world, see FSC
void gfx::corners(int alpha) {
    end();
    const float x = uiW * .28f, y = uiH * .3f;
    for (int k = 0; k < 4; k++) {
        const float X = k & 1 ? uiW : 0, Y = k & 2 ? uiH : 0, a = k & 1 ? -1 : 1, b = k & 2 ? -1 : 1;
        const V3 p[4] = {{X + a * x, Y, 0}, {X, Y, 0}, {X + a * x * .4f, Y + b * y * .4f, 0}, {X, Y + b * y, 0}};
        const int at = nuv;
        uiQuad(p, SOLID, 8, rgba(0x05030f, 0));
        if (nuv == at + 4) uv[at + 1].c = rgba(0x05030f, alpha);
    }
    flush(true);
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
    if (r0 <= 0 && to - from > 6.28f) {  // a full disc is cut into bands from top to bottom, for a third of the corners a fan has
        const int n = std::max(3, int(ceilf(float(M_PI) / clampf(sqrtf(3 / fmaxf(r1, 1)), .1f, .6f))));
        float y = -r1, x = 0;
        for (int i = 1; i <= n; i++) {
            const float a = float(M_PI) * i / n, y1 = -r1 * cosf(a), x1 = i == n ? 0 : r1 * sinf(a);
            const V3 p[4] = {{cx - x, cy + y, 0}, {cx + x, cy + y, 0}, {cx - x1, cy + y1, 0}, {cx + x1, cy + y1, 0}};
            uiQuad(p, SOLID, 8, c);
            y = y1; x = x1;
        }
        return;
    }
    const int n = int(ceilf(fabsf(to - from) / clampf(sqrtf(1.2f / fmaxf(r1, 1)), .1f, .5f)));  // small ones need fewer corners
    if (n < 1) return;
    const float cs = cosf((to - from) / n), sn = sinf((to - from) / n);  // each corner is the one before, turned
    float x = cosf(from), y = sinf(from);
    for (int i = 0; i < n; i++) {
        const float x1 = x * cs - y * sn, y1 = x * sn + y * cs;
        const V3 p[4] = {{cx + x * r0, cy + y * r0, 0}, {cx + x1 * r0, cy + y1 * r0, 0}, {cx + x * r1, cy + y * r1, 0}, {cx + x1 * r1, cy + y1 * r1, 0}};
        uiQuad(p, SOLID, 8, c);
        x = x1; y = y1;
    }
}
static void flush(bool flat) {
    if (!nuv) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(flat ? pFlat : p2);
    glUniform2f(flat ? uFlatScale : uScale, sx / 16, sy / 16);  // places come in sixteenths of a pixel
    glBindTexture(GL_TEXTURE_2D, font);
    glBindBuffer(GL_ARRAY_BUFFER, vbUi);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(nuv * sizeof(UV)), uv, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibQuad);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(0, 2, GL_SHORT, GL_FALSE, sizeof(UV), (void*)0);
    glVertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, GL_TRUE, sizeof(UV), (void*)4);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(UV), (void*)8);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(UV), (void*)12);
    const float scale = uiScale();
    const int width = int(uiW * scale + .5f), height = int(uiH * scale + .5f);
    const bool fit = !flat && (width != frameW || height != frameH);
    if (fit) glViewport(frameX + (frameW - width)/2, frameY + (frameH - height)/2, width, height);
    glDrawElements(GL_TRIANGLES, nuv / 4 * 6, GL_UNSIGNED_SHORT, 0);
    if (fit) glViewport(frameX, frameY, frameW, frameH);
    glDisableVertexAttribArray(3);
    glDisable(GL_BLEND);
    nuv = 0;
}
void gfx::end() { flush(false); }
void gfx::done() {
    // Nobody looks at the depths again: the graphics chip need not write them out to memory
    static auto drop = (PFNGLDISCARDFRAMEBUFFEREXTPROC)eglGetProcAddress("glDiscardFramebufferEXT");
    static const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    static const bool can = drop && ext && strstr(ext, "GL_EXT_discard_framebuffer");
    const GLenum depth = GL_DEPTH_EXT;
    if (can && !PC) drop(GL_FRAMEBUFFER, 1, &depth);  // on a PC the picture is no window, see main_windows.cpp
}

void gfx::line(float x0, float y0, float x1, float y1, float w, uint32_t c) {
    const float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < .01f) return;
    const float nx = -dy / l * w / 2, ny = dx / l * w / 2;
    const V3 p[4] = {{x0 + nx, y0 + ny, 0}, {x1 + nx, y1 + ny, 0}, {x0 - nx, y0 - ny, 0}, {x1 - nx, y1 - ny, 0}};
    uiQuad(p, SOLID, 8, c);
}

void gfx::preview(int body, int colour, float angle, float x, float y, float w, float h, bool boosting, float hover) {
    const float scale = fminf(viewW / 1280.f, viewH / 720.f);
    const int pw = int(w * scale), ph = int(h * scale);
    const int px = int(viewW * .5f + (x - 640) * scale), py = int(viewH * .5f + (360 - y) * scale) - ph;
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
