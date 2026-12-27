#include "arena_mesh.h"
#include "arcade.h"
#include <array>
#include <algorithm>
#include <initializer_list>
using namespace field;

namespace {
constexpr int RAMP_DRAWN = 5;
// A point on the wall outline. Moving inwards by d is c + n * (round - d),
// which keeps the rounded corners concentric all the way up the ramps.
struct Edge { float cx, cy, nx, ny, ramp; bool mouthStart; float round = FILLET; };

// A straight piece of wall through p that faces away from n
Edge flatEdge(V3 p, V3 n, float ramp, bool mouth = false) { return {p.x - n.x * FILLET, p.y - n.y * FILLET, n.x, n.y, ramp, mouth}; }
V3 facing(float degrees) { return V3(cosf(degrees * float(M_PI) / 180), sinf(degrees * float(M_PI) / 180), 0); }
// Where the side wall and the end wall meet the corner wall
V3 cornerSide() { const float y = (CORNER - X - SIDE_TAN * FLAT) / (1 - SIDE_TAN); return {CORNER - y, y, 0}; }
V3 cornerEnd() { const float x = (CORNER - Y - END_TAN * BEND) / (1 - END_TAN); return {x, CORNER - x, 0}; }

// Ramps of the back wall tighten towards the posts
float backRamp(float x) {
    static const float K[][2] = {{GOAL_X, RAMP_POST}, {960, RAMP_POST}, {1024, 101}, {1152, 128}, {1344, RAMP_BACK}};
    for (int i = 1; i < 5; i++) if (x <= K[i][0]) return lerpf(K[i - 1][1], K[i][1], clampf((x - K[i - 1][0]) / (K[i][0] - K[i - 1][0]), 0, 1));
    return RAMP_BACK;
}

void outline(std::vector<Edge>& o, bool fine = false) {
    const V3 S = cornerSide(), C = cornerEnd();
    const float MID = (RAMP + RAMP_BACK) / 2, POSTS = -1;
    // Each corner of the outline, counter-clockwise: where, the way the wall faces after it, how round, how many pieces, and
    // the ramp from its start to its end. The ramps tighten from the side walls round to the back walls, and again at the posts.
    struct Corner { V3 p; float after, round; int seg; float ramp0, ramp1; };
    const Corner v[16] = {
        {{S.x, S.y, 0}, 45, FILLET, 6, RAMP, MID},    {{C.x, C.y, 0}, 82, FILLET, 6, MID, RAMP_BACK},
        {{BEND, Y, 0}, 90, 1200, 3, POSTS, POSTS},    {{-BEND, Y, 0}, 98, 1200, 3, POSTS, POSTS},
        {{-C.x, C.y, 0}, 135, FILLET, 6, RAMP_BACK, MID}, {{-S.x, S.y, 0}, 174, FILLET, 6, MID, RAMP},
        {{-X, FLAT, 0}, 180, 3000, 6, RAMP, RAMP},    {{-X, -FLAT, 0}, 186, 3000, 6, RAMP, RAMP},
        {{-S.x, -S.y, 0}, 225, FILLET, 6, RAMP, MID}, {{-C.x, -C.y, 0}, 262, FILLET, 6, MID, RAMP_BACK},
        {{-BEND, -Y, 0}, 270, 1200, 3, POSTS, POSTS}, {{BEND, -Y, 0}, 278, 1200, 3, POSTS, POSTS},
        {{C.x, -C.y, 0}, 315, FILLET, 6, RAMP_BACK, MID}, {{S.x, -S.y, 0}, 354, FILLET, 6, MID, RAMP},
        {{X, -FLAT, 0}, 360, 3000, 6, RAMP, RAMP},    {{X, FLAT, 0}, 366, 3000, 6, RAMP, RAMP}};
    float before = 6;
    auto pieces = [&](const Corner& c) { return fine ? c.seg : c.round == FILLET ? 4 : 2; };
    for (int i = 0; i < 16; i++) {
        const V3 n0 = facing(before), n1 = facing(v[i].after), c = v[i].p - (n0 + n1) * (v[i].round / (1 + dot(n0, n1)));
        const int seg = pieces(v[i]);
        for (int s = 0; s <= seg; s++) {
            const float t = float(s) / seg;
            const V3 n = facing(lerpf(before, v[i].after, t));
            o.push_back({c.x, c.y, n.x, n.y, v[i].ramp0 < 0 ? backRamp(fabsf(c.x + n.x * v[i].round)) : lerpf(v[i].ramp0, v[i].ramp1, t), false, v[i].round});
        }
        before = v[i].after > 360 ? v[i].after - 360 : v[i].after;
        const float q = i < 8 ? 1.f : -1.f, slope = q * (Y - END_TAN * (1344 - BEND));
        if (i % 8 == 1) o.push_back(flatEdge({q * 1344, slope, 0}, n1, RAMP_BACK));   // where the ramp starts to tighten
        if (i % 8 == 3) o.push_back(flatEdge({-q * 1344, slope, 0}, n1, RAMP_BACK));
        if (!fine && i % 8 == 6) o.push_back(flatEdge({-q * X, 0, 0}, n1, RAMP));  // the colours change sides halfway
        if (i % 8 == 2) {  // Split the back walls at the goal posts
            const V3 n(0, q, 0);
            o.push_back(flatEdge({q * 960, q * Y, 0}, n, RAMP_POST));
            o.push_back(flatEdge({q * GOAL_X, q * Y, 0}, n, RAMP_POST, true));
            o.push_back(flatEdge({-q * GOAL_X, q * Y, 0}, n, RAMP_POST));
            o.push_back(flatEdge({-q * 960, q * Y, 0}, n, RAMP_POST));
        }
    }
}
V3 at(const Edge& e, float d, float z) {
    return {e.cx + e.nx * (e.round - d), e.cy + e.ny * (e.round - d), z};
}
struct Builder {
    ArenaMesh& m;
    uint16_t vert(V3 p) { m.verts.push_back(p); return uint16_t(m.verts.size() - 1); }
    // Winds the triangle so its normal points along hint (into the arena).
    void tri(uint16_t a, uint16_t b, uint16_t c, V3 hint, Surface s, uint8_t shade) {
        V3 n = cross(m.verts[b] - m.verts[a], m.verts[c] - m.verts[a]);
        if (len(n) < 1) return;
        if (dot(n, hint) < 0) std::swap(b, c);
        m.tris.push_back({a, b, c, s, shade});
    }
    void quad(V3 a, V3 b, V3 c, V3 d, V3 hint, Surface s, uint8_t shade) {
        uint16_t i = vert(a), j = vert(b), k = vert(c), l = vert(d);
        tri(i, j, k, hint, s, shade);
        tri(i, k, l, hint, s, shade);
    }
};
// An outline round the inside of a goal: a rectangle with rounded corners
struct Ring { float y, inset, round; };
constexpr int RING_FINE = 6, RING_DRAWN = 3;
std::vector<Ring> goalRings(bool fine) {
    std::vector<Ring> o;
    for (float d = 0; d < 281; d += fine ? 70 : 140) { const float t = d / 280; o.push_back({Y + d, 0, GOAL_RAMP * t * t * (3 - 2 * t)}); }
    const int SEG = fine ? 8 : 4;
    for (int i = 0; i <= SEG; i++) {
        const float t = float(M_PI) / 2 * i / SEG;
        o.push_back({GOAL_Y - GOAL_RAMP * (1 - sinf(t)), GOAL_RAMP * (1 - cosf(t)), GOAL_RAMP * cosf(t)});
    }
    return o;
}
V3 ringAt(const Ring& g, int k, int RING_SEG = RING_DRAWN) {
    k %= 4 * (RING_SEG + 1);
    const int c = k / (RING_SEG + 1);
    const float a = float(M_PI) / 2 * (c + float(k % (RING_SEG + 1)) / RING_SEG);
    const float w = GOAL_X - g.inset - g.round, h = GOAL_Z / 2 - g.inset - g.round;
    return {(c == 0 || c == 3 ? w : -w) + g.round * cosf(a), g.y, GOAL_Z / 2 + (c < 2 ? h : -h) + g.round * sinf(a)};
}
}  // namespace

void buildArena(ArenaMesh& out, bool fine) {
    Builder b{out};
    std::vector<Edge> e;
    outline(e, fine);

    // s is the surface above this row. The first rows are the ramp, in units of its radius
    struct Row { float d, z; Surface s; };
    std::vector<Row> rows;
    const int RSEG = fine ? 8 : RAMP_DRAWN, RING_SEG = fine ? RING_FINE : RING_DRAWN;
    for (int i = 0; i <= RSEG; i++) {
        float t = float(M_PI) / 2 * i / RSEG;
        rows.push_back({1 - sinf(t), 1 - cosf(t), i < RSEG ? S_RAMP : S_TRIM});
    }
    rows.push_back({0, RAMP + 36, S_WALL});
    rows.push_back({0, GOAL_Z, S_WALL});
    const int TSEG = fine ? RSEG : 2;  // of the curve under the ceiling, as in the lights and plates on it
    for (int i = 0; i <= TSEG; i++) {
        float t = float(M_PI) / 2 * i / TSEG;
        rows.push_back({RAMP_TOP * (1 - cosf(t)), H - RAMP_TOP + RAMP_TOP * sinf(t), S_TOP});
    }

    const int R = int(rows.size()), N = int(e.size());
    for (auto& ed : e)
        for (int r = 0; r < R; r++) b.vert(r <= RSEG ? at(ed, rows[r].d * ed.ramp, rows[r].z * ed.ramp) : at(ed, rows[r].d, rows[r].z));
    for (int i = 0; i < N; i++) {
        int j = (i + 1) % N;
        V3 in(-(e[i].nx + e[j].nx), -(e[i].ny + e[j].ny), 0);
        for (int r = 0; r + 1 < R; r++) {
            if (e[i].mouthStart && rows[r + 1].z <= GOAL_Z + 1) continue;
            uint16_t a = i * R + r, c = j * R + r;
            V3 hint = in * 0.5f + V3(0, 0, rows[r].s == S_RAMP ? 1.f : rows[r].s == S_TOP ? -1.f : 0.f);
            b.tri(a, a + 1, c + 1, hint, rows[r].s, uint8_t(i));
            b.tri(a, c + 1, c, hint, rows[r].s, uint8_t(i));
        }
    }

    for (float sy : {-1.f, 1.f}) {
        for (float sx : {-1.f, 1.f}) {
            float x = sx * GOAL_X;
            // Close the open end of the ramp beside each post
            uint16_t corner = b.vert({x, sy * Y, 0});
            for (int r = 0; r < RSEG; r++) {
                uint16_t p = b.vert({x, sy * (Y - rows[r].d * RAMP_POST), rows[r].z * RAMP_POST});
                uint16_t q = b.vert({x, sy * (Y - rows[r + 1].d * RAMP_POST), rows[r + 1].z * RAMP_POST});
                b.tri(corner, p, q, {-sx, 0, 0}, S_POST, 0);
            }
        }
        // The goal is a box with rounded edges. The rounding fades out towards the mouth,
        // which stays square. At the back the outline shrinks as it curves into the end wall.
        const std::vector<Ring> rings = goalRings(fine);
        const int K = 4 * (RING_SEG + 1);
        for (size_t i = 0; i + 1 < rings.size(); i++)
            for (int k = 0; k < K; k++) {
                const V3 p = ringAt(rings[i], k, RING_SEG), q = ringAt(rings[i], k + 1, RING_SEG), r = ringAt(rings[i + 1], k + 1, RING_SEG), t = ringAt(rings[i + 1], k, RING_SEG);
                if (p.z + q.z + r.z + t.z < .1f) continue;  // the floor is there already
                const V3 mid = (p + q + r + t) * .25f, hint = V3(0, GOAL_Y - 400, GOAL_Z / 2) - mid;
                auto side = [&](V3 v) { return V3(v.x, sy * v.y, v.z); };
                b.quad(side(p), side(q), side(r), side(t), side(hint), S_NET, uint8_t(k % (RING_SEG + 1) == RING_SEG ? i & 1 : 2));
            }
        const V3 end(0, sy * GOAL_Y, GOAL_Z / 2);
        for (int k = 0; k < K; k++) {
            const V3 p = ringAt(rings.back(), k, RING_SEG), q = ringAt(rings.back(), k + 1, RING_SEG);
            b.tri(b.vert(end), b.vert({p.x, sy * p.y, p.z}), b.vert({q.x, sy * q.y, q.z}), {0, -sy, 0}, S_NET, 1);
        }
    }
}

int arcade::bumperAt(V3 p, V3 v, float seconds, const Bumpers& b) {
    static const struct Discs {  // worked out once: the bots follow the ball through here some 70 steps at a time
        V3 up[BUMPERS], at[BUMPERS];
        Discs() { for (int i = 0; i < BUMPERS; i++) { up[i] = bumperNormal(i); at[i] = bumperPos(i); } }
    } discs;
    const float most = BUMPER_RISE + CLOSE + len(v) * seconds;
    const bool low = p.z < most, side = fabsf(p.x) > field::halfWidth(p.y) - most * 1.01f;  // a wall that leans is a little nearer than it is along x
    for (int i = side ? 0 : WALL_BUMPERS; i < (low ? BUMPERS : WALL_BUMPERS); i++) {
        const bool wall = i < WALL_BUMPERS;
        const V3 d = p - discs.at[i];
        const float up = dot(d, discs.up[i]), into = -dot(v, discs.up[i]), r = BUMPER_R * BUMPER_RIM * REACH * bumperSize(i, b.rest[i]);
        if (into > (wall ? -500 : -1000) && up < bumperRise(i) + (wall ? CLOSE : LIFT_CLOSE) + fmaxf(0, into) * seconds && dot(d, d) - up * up < r * r) return i;
    }
    return -1;
}

int arcade::bumperShot(V3 p, V3& v, float seconds, const Bumpers& b) {
    constexpr float G = 650, DRAG = .0305f;
    const int i = bumperAt(p, v, seconds, b);
    if (i < 0) return i;
    if (i >= WALL_BUMPERS) {
        const V3 along(v.x, b.by < 0 ? v.y : fabsf(v.y) * (b.by ? -1 : 1), 0);
        float lo = 0, hi = 3000;
        for (int k = 0; k < 14; k++) {  // the speed that rises that far against the drag
            const float mid = (lo + hi) / 2;
            (mid / DRAG - G / (DRAG * DRAG) * logf(1 + DRAG * mid / G) < LIFT_TOP - p.z ? lo : hi) = mid;
        }
        v = norm(along) * (len(along) > 1 ? fmaxf(LIFT_DRIFT, len(along) * LIFT_KEEP) : 0.f);
        v.z = hi;
        return i;
    }
    // For the end that the last team to touch it attacks. Before anyone has, the one that it is heading for
    const int team = b.by >= 0 ? b.by : (fabsf(v.y) > 60 ? v.y : p.y) < 0;
    const V3 to = targetPos(team, b.aim[i]) + targetNormal(team, b.aim[i]) * BALL_R - p;
    // The flight takes T seconds, with gravity and the ball's drag. A longer flight starts slower, so halving finds the
    // one with the right speed. The longest allowed still clears the ceiling, and is the slowest that gets there.
    const float speed = fminf(len(v) * BUMPER_BOOST, BALL_TOP);
    float lo = .3f, hi = fminf(4, sqrtf(2 * len(to) / G));
    auto shot = [&](float T) {
        const float reach = (1 - expf(-DRAG * T)) / DRAG;
        return V3(to.x / reach, to.y / reach, (to.z + G * (T - reach) / DRAG) / reach);
    };
    const float rise = sqrtf(2 * G * fmaxf(H - 1.5f * BALL_R - fmaxf(p.z, p.z + to.z), 50));  // how fast it may go up
    for (int k = 0; k < 14 && shot(hi).z > rise; k++) hi *= .93f;
    for (int k = 0; k < 14; k++) { const float T = (lo + hi) / 2; (len(shot(T)) > speed ? lo : hi) = T; }
    v = shot(hi);
    return i;
}

void floorOutline(std::vector<V3>& floor, std::vector<V3>& ceiling) {
    std::vector<Edge> e;
    outline(e);
    for (auto& ed : e) {
        floor.push_back(at(ed, ed.ramp, 0));
        ceiling.push_back(at(ed, RAMP_TOP, H));
    }
}

namespace {
// Lights along a side wall (s: which) or the ceiling (s: 0) through points of (y, z) or (x, y), split where a wall bends and where the colours change
struct Tracer {
    std::vector<V3>& q;
    float w;
    static V3 place(int s, float a, float b) { return s ? V3(s * halfWidth(a), a, b) : V3(a, b, H); }
    void line(int s, float a0, float b0, float a1, float b1) {
        const float along = s ? 0 : 1, p0 = along ? b0 : a0, p1 = along ? b1 : a1;
        float cut[5] = {0, 1, 1, 1, 1};
        int n = 1;
        for (float y : {-FLAT, 0.f, FLAT}) if (((!along || !y) && (p0 - y) * (p1 - y) < -1)) cut[n++] = (y - p0) / (p1 - p0);
        std::sort(cut + 1, cut + n);
        for (int i = 0; i < n; i++) {
            const float t0 = cut[i], t1 = i + 1 < n ? cut[i + 1] : 1;
            const V3 p = place(s, lerpf(a0, a1, t0), lerpf(b0, b1, t0)), r = place(s, lerpf(a0, a1, t1), lerpf(b0, b1, t1));
            const V3 d = norm(r - p), side = norm(cross(d, s ? V3(1, 0, 0) : V3(0, 0, 1))) * w, on = d * (w * .4f);
            for (V3 v : {p - side - on, p + side - on, r + side + on, r - side + on}) q.push_back(v);
        }
    }
    void path(int s, std::initializer_list<std::array<float, 2>> pts, float my = 1, float mx = 1) {
        const auto* p = pts.begin();
        for (size_t i = 0; i + 1 < pts.size(); i++) line(s, p[i][0] * mx, p[i][1] * my, p[i + 1][0] * mx, p[i + 1][1] * my);
    }
    void ring(int s, float a, float b, float r, int n, float turn) {
        for (int i = 0; i < n; i++) {
            const float t = (i + turn) * 2 * float(M_PI) / n, u = (i + 1 + turn) * 2 * float(M_PI) / n;
            line(s, a + cosf(t) * r, b + sinf(t) * r, a + cosf(u) * r, b + sinf(u) * r);
        }
    }
};
constexpr float HOOPS[] = {0, 1650, 3300, 4950};  // across the field, both ways from halfway. The third is only overhead
}  // namespace

// Two styles. 0: circuits that turn by 45 degrees, with chamfered panels. 1: the same out of right angles and steps, like the walls of an old game
void wallLines(std::vector<V3>& q, float w, int style, bool glow) {
    std::vector<Edge> e, up;
    outline(e);
    const V3 S = cornerSide(), C = cornerEnd();
    Tracer t{q, w};
    const float BELT = H - RAMP_TOP;
    for (float s : {-1.f, 1.f}) {
        for (int i = -3; i <= 3; i++) {
            const float y = copysignf(HOOPS[abs(i)], float(i));
            up.push_back(flatEdge({s * halfWidth(y), y, 0}, fabsf(y) < FLAT ? V3(s, 0, 0) : V3(s * SIDE_C, copysignf(SIDE_S, y), 0), RAMP, abs(i) == 2));
        }
        for (float k : {-1.f, 1.f}) up.push_back(flatEdge({s * (S.x + C.x) / 2, k * (S.y + C.y) / 2, 0}, {s * sqrtf(.5f), k * sqrtf(.5f), 0}, (RAMP + RAMP_BACK) / 2));  // the middle of each corner wall
    }
    auto strip = [&](const Edge& d, float d0, float z0, float d1, float z1) {
        V3 side(-d.ny * w, d.nx * w, 0), a = at(d, d0, z0), b = at(d, d1, z1);
        for (V3 p : {a - side, a + side, b + side, b - side}) q.push_back(p);
    };
    const int N = 3, TOP = 2;
    for (auto& d : up) {
        if (!d.mouthStart) {
            for (int i = 0; i < N; i++) {
                float t0 = float(M_PI) / 2 * i / N, t1 = float(M_PI) / 2 * (i + 1) / N;
                strip(d, (1 - sinf(t0)) * d.ramp, (1 - cosf(t0)) * d.ramp, (1 - sinf(t1)) * d.ramp, (1 - cosf(t1)) * d.ramp);
            }
            strip(d, 0, d.ramp, 0, BELT);
        }
        for (int i = 0; i < TOP; i++) {
            float t0 = float(M_PI) / 2 * i / TOP, t1 = float(M_PI) / 2 * (i + 1) / TOP;
            strip(d, RAMP_TOP * (1 - cosf(t0)), BELT + RAMP_TOP * sinf(t0), RAMP_TOP * (1 - cosf(t1)), BELT + RAMP_TOP * sinf(t1));
        }
    }
    for (size_t i = 0; i < e.size(); i++) {  // round the top of the walls
        const Edge &a = e[i], &b = e[(i + 1) % e.size()];
        for (V3 p : {at(a, 0, BELT - w), at(b, 0, BELT - w), at(b, 0, BELT + w), at(a, 0, BELT + w)}) q.push_back(p);
    }
    // On the side walls a conduit runs from bumper to bumper, round each of them, in front of large panels
    constexpr float R = 350, LOW = 760, MID = 1420;
    const int n = style ? 4 : 8;
    const float turn = .5f, R0 = style ? R * 1.25f : R / cosf(float(M_PI) / 8), IN = style ? R0 * sqrtf(.5f) : R;
    for (int s : {-1, 1}) {
        t.ring(s, 0, MID, R0, n, turn);
        const float LO = RAMP + 90, HI = BELT - 80, K = 250;
        for (float m : {-1.f, 1.f}) {
            t.ring(s, m * HOOPS[2], LOW, R0, n, turn);
            const float y0 = HOOPS[1] + 120, y1 = HOOPS[3] - 120;
            if (style) {
                t.path(s, {{IN, MID}, {640, MID}, {640, 1200}, {860, 1200}, {860, 980}, {1080, 980}, {1080, LOW}, {HOOPS[2] - IN, LOW}}, 1, m);
                t.path(s, {{HOOPS[2] + IN, LOW}, {4180, LOW}, {4180, 980}, {4400, 980}, {4400, 1200}, {4620, 1200}, {4620, 1420}, {5200, 1420}}, 1, m);
                if (!glow) t.path(s, {{y0, LO + 2 * K}, {y0, HI}, {y1 - K, HI}, {y1 - K, HI - K / 2}, {y1, HI - K / 2}, {y1, LO}, {y0 + K, LO}, {y0 + K, LO + K}, {y0, LO + K}, {y0, LO + 2 * K}}, 1, m);
            } else {
                t.path(s, {{IN, MID}, {620, MID}, {620 + MID - LOW, LOW}, {HOOPS[2] - IN, LOW}}, 1, m);
                t.path(s, {{HOOPS[2] + IN, LOW}, {4250, LOW}, {4250 + MID - LOW, MID}, {5300, MID}}, 1, m);
            }
        }
        // a frame under the bumper in the middle, open at its foot
        for (float m : {-1.f, 1.f}) if (style && !glow) t.path(s, {{1350, RAMP}, {1350, LO + 120}, {1100, LO + (style ? 120.f : 370.f)}, {520, LO + (style ? 120.f : 370.f)}}, 1, m);
    }
    // The ceiling: from a figure over the centre circle, lights lead by the pads there to the goals
    for (float r : {900.f, 620.f}) if (r > 800 || (style && !glow)) style ? t.ring(0, 0, 0, r * 1.25f, 4, .5f) : t.ring(0, 0, 0, r, 6, 0);
    for (int i = -3; i <= 3; i++) {
        const float y = copysignf(HOOPS[abs(i)], float(i)), x = fminf(halfWidth(y), CORNER - fabsf(y) - 200) - RAMP_TOP;
        for (float m : {-1.f, 1.f}) t.line(0, m * (i ? 0 : style ? 795 : 900), y, m * x, y);
    }
    for (float mx : {-1.f, 1.f})
        for (float my : {-1.f, 1.f}) {
            if (style) t.path(0, {{795, 795}, {1300, 795}, {1300, 1300}, {1800, 1300}, {1800, 1950}, {2250, 1950}, {2250, 2560}}, my, mx);
            else t.path(0, {{450, 780}, {2250, 2580}}, my, mx);
            if (style) t.path(0, {{2250, 3040}, {2250, 4100}, {1700, 4100}, {1700, 5400}, {1100, 5400}, {1100, 6500}}, my, mx);
            else t.path(0, {{2250, 3020}, {2250, 4200}, {1100, 5350}, {1100, 6500}}, my, mx);
        }
    for (float m : {-1.f, 1.f}) if (!glow) t.ring(0, 0, m * (Y - 640), 330, n, turn);  // where the Boomers hang
}

void roofPlates(std::vector<V3>& q, int style) {
    const float BELT = H - RAMP_TOP, GAP = 70;
    auto plate = [&](float s, float y0, float y1, int from, int to) {
        const V3 n = (y0 + y1) / 2 > FLAT ? V3(SIDE_C, SIDE_S, 0) : (y0 + y1) / 2 < -FLAT ? V3(SIDE_C, -SIDE_S, 0) : V3(1, 0, 0);
        const Edge a = flatEdge({s * halfWidth(y0), y0, 0}, {n.x * s, n.y, 0}, RAMP), b = flatEdge({s * halfWidth(y1), y1, 0}, {n.x * s, n.y, 0}, RAMP);
        for (int i = from; i < to; i++) {
            const float t0 = float(M_PI) / 2 * i / 2, t1 = float(M_PI) / 2 * (i + 1) / 2;
            auto P = [&](const Edge& e, float t) { return at(e, RAMP_TOP * (1 - cosf(t)), BELT + RAMP_TOP * sinf(t)); };
            for (V3 p : {P(a, t0), P(b, t0), P(b, t1), P(a, t1)}) q.push_back(p);
        }
    };
    for (float s : {-1.f, 1.f})
        for (float m : {-1.f, 1.f}) {
            if (style) for (int k = 0; k < 6; k++) { const float y = k * 825.f; plate(s, m * (y + 12), m * fminf(y + 813, k == 2 ? FLAT : 9e9f), k & 1, (k & 1) + 1); }
            else for (auto& b : {std::array<float, 2>{GAP, HOOPS[1] - GAP}, {HOOPS[1] + GAP, FLAT}, {FLAT, HOOPS[2] - GAP}, {HOOPS[2] + GAP, HOOPS[3] - GAP}}) plate(s, m * b[0], m * b[1], 0, 2);
        }
    // the figure over the middle
    const int n = style ? 4 : 6;
    for (int i = 0; i < n; i++) {
        auto P = [&](int k, float r) { const float a = (k + (style ? .5f : 0)) * 2 * float(M_PI) / n; return V3(cosf(a) * r, sinf(a) * r, H); };
        const float k = style ? 1.25f : 1;
        for (V3 p : {P(i, 620 * k), P(i + 1, 620 * k), P(i + 1, 900 * k), P(i, 900 * k)}) q.push_back(p);
    }
}

void goalLines(std::vector<V3>& q, int end, float w) {
    const float s = end ? 1.f : -1.f, IN = 4;
    auto put = [&](V3 a, V3 b, V3 c, V3 d) { for (V3 p : {a, b, c, d}) q.push_back({p.x, s * p.y, p.z}); };
    const int K = 4 * (RING_DRAWN + 1);
    for (float y : {Y + 290, Y + 600})  // hoops round it
        for (int k = 0; k < K; k++) {
            const V3 a = ringAt({y, IN, GOAL_RAMP - IN}, k), b = ringAt({y, IN, GOAL_RAMP - IN}, k + 1), o(0, w, 0);
            put(a - o, b - o, b + o, a + o);
        }
    for (float x : {-600.f, -300.f, 0.f, 300.f, 600.f})  // up the back
        put({x - w, GOAL_Y - IN, GOAL_RAMP}, {x + w, GOAL_Y - IN, GOAL_RAMP}, {x + w, GOAL_Y - IN, GOAL_Z - GOAL_RAMP}, {x - w, GOAL_Y - IN, GOAL_Z - GOAL_RAMP});
    for (float t : {-1.f, 1.f})  // and along the sides
        put({t * (GOAL_X - IN), Y, GOAL_Z / 2 - w}, {t * (GOAL_X - IN), Y, GOAL_Z / 2 + w}, {t * (GOAL_X - IN), GOAL_Y - GOAL_RAMP, GOAL_Z / 2 + w}, {t * (GOAL_X - IN), GOAL_Y - GOAL_RAMP, GOAL_Z / 2 - w});
}

std::vector<V3> ontoWall(const std::vector<V3>& at) {
    ArenaMesh m;
    buildArena(m, false);
    std::vector<V3> o;
    for (V3 p : at) {
        p.y = 0;
        for (const Tri& t : m.tris) {
            const V3 a = m.verts[t.a], b = m.verts[t.b], c = m.verts[t.c];
            if (a.y < 0) continue;
            const float d = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
            if (fabsf(d) < 1) continue;  // seen from its edge
            const float u = ((b.z - c.z) * (p.x - c.x) + (c.x - b.x) * (p.z - c.z)) / d, v = ((c.z - a.z) * (p.x - c.x) + (a.x - c.x) * (p.z - c.z)) / d;
            if (u < -1e-3f || v < -1e-3f || u + v > 1.001f) continue;
            const float y = a.y * u + b.y * v + c.y * (1 - u - v);
            if (!p.y || y < p.y) p.y = y;
        }
        o.push_back(p);
    }
    return o;
}

V3 keepInside(V3 p, float m) {
    p.z = clampf(p.z, m, H - m);
    float ax = fabsf(p.x), ay = fabsf(p.y);
    if (ay > Y - m && ax < GOAL_X - m && p.z < GOAL_Z - m) return {p.x, copysignf(fminf(ay, GOAL_Y - m), p.y), p.z};
    for (int i = 0; i < 2; i++) {  // twice, since leaving one wall can lead into the next
        ay = fminf(ay, Y - m);
        for (const Wall& w : WALLS) {
            const float over = ax * w.nx + ay * w.ny - (w.d - m);
            if (over > 0) { ax -= w.nx * over; ay -= w.ny * over; }
        }
    }
    return {copysignf(ax, p.x), copysignf(ay, p.y), p.z};
}
