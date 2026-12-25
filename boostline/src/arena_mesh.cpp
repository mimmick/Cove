#include "arena_mesh.h"
using namespace field;

namespace {
// A point on the wall outline. Moving inwards by d is c + n * (round - d),
// which keeps the rounded corners concentric all the way up the ramps.
struct Edge { float cx, cy, nx, ny, ramp; bool mouthStart; float round = FILLET; };

// A straight piece of wall through p that faces away from n
Edge flatEdge(V3 p, V3 n, float ramp, bool mouth = false) { return {p.x - n.x * FILLET, p.y - n.y * FILLET, n.x, n.y, ramp, mouth}; }
V3 facing(float degrees) { return V3(cosf(degrees * float(M_PI) / 180), sinf(degrees * float(M_PI) / 180), 0); }
// Where the side wall and the end wall meet the corner wall
V3 cornerSide() { const float y = (CORNER - X) / (1 - SIDE_TAN); return {CORNER - y, y, 0}; }
V3 cornerEnd() { const float x = (CORNER - Y - END_TAN * BEND) / (1 - END_TAN); return {x, CORNER - x, 0}; }

// Ramps of the back wall tighten towards the posts
float backRamp(float x) {
    static const float K[][2] = {{GOAL_X, RAMP_POST}, {960, RAMP_POST}, {1024, 101}, {1152, 128}, {1344, RAMP_BACK}};
    for (int i = 1; i < 5; i++) if (x <= K[i][0]) return lerpf(K[i - 1][1], K[i][1], clampf((x - K[i - 1][0]) / (K[i][0] - K[i - 1][0]), 0, 1));
    return RAMP_BACK;
}

void outline(std::vector<Edge>& o) {
    const V3 S = cornerSide(), C = cornerEnd();
    // Each corner of the outline, counter-clockwise: where, the way the wall faces after it, how round, how many pieces
    struct Corner { V3 p; float after, round; int seg; };
    const Corner v[14] = {{S, 45, FILLET, 6}, {C, 82, FILLET, 6}, {{BEND, Y, 0}, 90, 1200, 3},
                          {{-BEND, Y, 0}, 98, 1200, 3}, {{-C.x, C.y, 0}, 135, FILLET, 6}, {{-S.x, S.y, 0}, 174, FILLET, 6}, {{-X, 0, 0}, 186, 3000, 6},
                          {{-S.x, -S.y, 0}, 225, FILLET, 6}, {{-C.x, -C.y, 0}, 262, FILLET, 6}, {{-BEND, -Y, 0}, 270, 1200, 3},
                          {{BEND, -Y, 0}, 278, 1200, 3}, {{C.x, -C.y, 0}, 315, FILLET, 6}, {{S.x, -S.y, 0}, 354, FILLET, 6}, {{X, 0, 0}, 366, 3000, 6}};
    float before = 6;
    for (int i = 0; i < 14; i++) {
        const V3 n0 = facing(before), n1 = facing(v[i].after), c = v[i].p - (n0 + n1) * (v[i].round / (1 + dot(n0, n1)));
        for (int s = 0; s <= v[i].seg; s++) {
            const V3 n = facing(lerpf(before, v[i].after, float(s) / v[i].seg));
            const bool side = i == 5 || i == 6 || i == 7 || i == 12 || i == 13 || i == 0;
            // Ramps tighten from the side walls round to the back walls
            const float t = float(s) / v[i].seg, x = fabsf(c.x + n.x * v[i].round);
            const float ramp = i == 1 || i == 8 ? lerpf((RAMP + RAMP_BACK) / 2, RAMP_BACK, t) : i == 4 || i == 11 ? lerpf(RAMP_BACK, (RAMP + RAMP_BACK) / 2, t)
                             : i == 0 || i == 7 ? lerpf(RAMP, (RAMP + RAMP_BACK) / 2, t) : i == 5 || i == 12 ? lerpf((RAMP + RAMP_BACK) / 2, RAMP, t) : side ? RAMP : backRamp(x);
            o.push_back({c.x, c.y, n.x, n.y, ramp, false, v[i].round});
        }
        before = v[i].after >= 360 ? v[i].after - 360 : v[i].after;
        if (i == 1 || i == 8) {  // where the ramp starts to tighten
            const float q = i == 1 ? 1.f : -1.f;
            o.push_back(flatEdge({q * 1344, q * (Y - END_TAN * (1344 - BEND)), 0}, n1, RAMP_BACK));
        }
        if (i == 3 || i == 10) {
            const float q = i == 3 ? 1.f : -1.f;
            o.push_back(flatEdge({-q * 1344, q * (Y - END_TAN * (1344 - BEND)), 0}, n1, RAMP_BACK));
        }
        if (i == 2 || i == 9) {  // Split the back walls at the goal posts
            const float q = i == 2 ? 1.f : -1.f;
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
constexpr int RING_SEG = 6;
std::vector<Ring> goalRings() {
    std::vector<Ring> o;
    for (float d : {0.f, 70.f, 140.f, 210.f, 280.f}) { const float t = d / 280; o.push_back({Y + d, 0, GOAL_RAMP * t * t * (3 - 2 * t)}); }
    const int SEG = 8;
    for (int i = 0; i <= SEG; i++) {
        const float t = float(M_PI) / 2 * i / SEG;
        o.push_back({GOAL_Y - GOAL_RAMP * (1 - sinf(t)), GOAL_RAMP * (1 - cosf(t)), GOAL_RAMP * cosf(t)});
    }
    return o;
}
V3 ringAt(const Ring& g, int k) {
    k %= 4 * (RING_SEG + 1);
    const int c = k / (RING_SEG + 1);
    const float a = float(M_PI) / 2 * (c + float(k % (RING_SEG + 1)) / RING_SEG);
    const float w = GOAL_X - g.inset - g.round, h = GOAL_Z / 2 - g.inset - g.round;
    return {(c == 0 || c == 3 ? w : -w) + g.round * cosf(a), g.y, GOAL_Z / 2 + (c < 2 ? h : -h) + g.round * sinf(a)};
}
}  // namespace

void buildArena(ArenaMesh& out) {
    Builder b{out};
    std::vector<Edge> e;
    outline(e);

    // s is the surface above this row. The first rows are the ramp, in units of its radius
    struct Row { float d, z; Surface s; };
    std::vector<Row> rows;
    const int RSEG = 8;
    for (int i = 0; i <= RSEG; i++) {
        float t = float(M_PI) / 2 * i / RSEG;
        rows.push_back({1 - sinf(t), 1 - cosf(t), i < RSEG ? S_RAMP : S_TRIM});
    }
    rows.push_back({0, RAMP + 36, S_WALL});
    rows.push_back({0, GOAL_Z, S_WALL});
    for (int i = 0; i <= RSEG; i++) {
        float t = float(M_PI) / 2 * i / RSEG;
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
        const std::vector<Ring> rings = goalRings();
        const int K = 4 * (RING_SEG + 1);
        for (size_t i = 0; i + 1 < rings.size(); i++)
            for (int k = 0; k < K; k++) {
                const V3 p = ringAt(rings[i], k), q = ringAt(rings[i], k + 1), r = ringAt(rings[i + 1], k + 1), t = ringAt(rings[i + 1], k);
                if (p.z + q.z + r.z + t.z < .1f) continue;  // the floor is there already
                const V3 mid = (p + q + r + t) * .25f, hint = V3(0, GOAL_Y - 400, GOAL_Z / 2) - mid;
                auto side = [&](V3 v) { return V3(v.x, sy * v.y, v.z); };
                b.quad(side(p), side(q), side(r), side(t), side(hint), S_NET, uint8_t(k % (RING_SEG + 1) == RING_SEG ? i & 1 : 2));
            }
        const V3 end(0, sy * GOAL_Y, GOAL_Z / 2);
        for (int k = 0; k < K; k++) {
            const V3 p = ringAt(rings.back(), k), q = ringAt(rings.back(), k + 1);
            b.tri(b.vert(end), b.vert({p.x, sy * p.y, p.z}), b.vert({q.x, sy * q.y, q.z}), {0, -sy, 0}, S_NET, 1);
        }
    }
}

void floorOutline(std::vector<V3>& floor, std::vector<V3>& ceiling) {
    std::vector<Edge> e;
    outline(e);
    for (auto& ed : e) {
        floor.push_back(at(ed, ed.ramp, 0));
        ceiling.push_back(at(ed, RAMP_TOP, H));
    }
}

void wallLines(std::vector<V3>& q, float w) {
    std::vector<Edge> e, up;
    outline(e);
    const V3 S = cornerSide(), C = cornerEnd();
    for (float s : {-1.f, 1.f}) {
        up.push_back(flatEdge({s * (X - 3000 * (1 / SIDE_C - 1)), 0, 0}, {s, 0, 0}, RAMP));
        for (int i = 1; i <= 5; i++)
            for (float t : {-1.f, 1.f}) up.push_back(flatEdge({s * halfWidth(i * GRID), t * i * GRID, 0}, {s * SIDE_C, t * SIDE_S, 0}, RAMP));
        for (float x : {-731.4f, 0.f, 731.4f}) up.push_back(flatEdge({x, s * Y, 0}, {0, s, 0}, RAMP_BACK, true));
        for (float t : {-1.f, 1.f}) {
            up.push_back(flatEdge({t * 1462.9f, s * (Y - END_TAN * (1462.9f - BEND)), 0}, {t * END_S, s * END_C, 0}, RAMP_BACK));
            up.push_back(flatEdge({s * (S.x + C.x) / 2, t * (S.y + C.y) / 2, 0}, {s * sqrtf(.5f), t * sqrtf(.5f), 0}, (RAMP + RAMP_BACK) / 2));  // the middle of each corner wall
        }
    }
    auto strip = [&](const Edge& d, float d0, float z0, float d1, float z1) {
        V3 side(-d.ny * w, d.nx * w, 0), a = at(d, d0, z0), b = at(d, d1, z1);
        for (V3 p : {a - side, a + side, b + side, b - side}) q.push_back(p);
    };
    const int N = 8;
    for (auto& d : up) {
        if (!d.mouthStart)  // over a goal the strip starts above the frame
            for (int i = 0; i < N; i++) {
                float t0 = float(M_PI) / 2 * i / N, t1 = float(M_PI) / 2 * (i + 1) / N;
                strip(d, (1 - sinf(t0)) * d.ramp, (1 - cosf(t0)) * d.ramp, (1 - sinf(t1)) * d.ramp, (1 - cosf(t1)) * d.ramp);
            }
        strip(d, 0, d.mouthStart ? GOAL_Z + 46 : d.ramp, 0, H - RAMP_TOP);
        for (int i = 0; i < N; i++) {
            float t0 = float(M_PI) / 2 * i / N, t1 = float(M_PI) / 2 * (i + 1) / N;
            strip(d, RAMP_TOP * (1 - cosf(t0)), H - RAMP_TOP + RAMP_TOP * sinf(t0), RAMP_TOP * (1 - cosf(t1)), H - RAMP_TOP + RAMP_TOP * sinf(t1));
        }
    }
    for (int i = -6; i <= 6; i++) {  // across the open roof
        const float y = i * GRID, x = fminf(halfWidth(y), CORNER - fabsf(y) - 200) - RAMP_TOP;
        for (V3 p : {V3(-x, y - w, H), V3(-x, y + w, H), V3(x, y + w, H), V3(x, y - w, H)}) q.push_back(p);
    }
    for (size_t i = 0; i < e.size(); i++) {
        const Edge &a = e[i], &b = e[(i + 1) % e.size()];
        for (V3 p : {at(a, 0, H - RAMP_TOP - w), at(b, 0, H - RAMP_TOP - w), at(b, 0, H - RAMP_TOP + w), at(a, 0, H - RAMP_TOP + w)}) q.push_back(p);
    }
}

void goalLines(std::vector<V3>& q, int end, float w) {
    const float s = end ? 1.f : -1.f, IN = 4;
    auto put = [&](V3 a, V3 b, V3 c, V3 d) { for (V3 p : {a, b, c, d}) q.push_back({p.x, s * p.y, p.z}); };
    const int K = 4 * (RING_SEG + 1);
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
