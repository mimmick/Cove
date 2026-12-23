#include "arena_mesh.h"
using namespace field;

namespace {
// A point on the wall outline. Moving inwards by d is c + n * (FILLET - d),
// which keeps the rounded corners concentric all the way up the ramps.
struct Edge { float cx, cy, nx, ny, ramp; bool mouthStart; };

void outline(std::vector<Edge>& o) {
    const float k = CORNER;
    const V3 v[8] = {{X, k - X, 0}, {k - Y, Y, 0}, {Y - k, Y, 0}, {-X, k - X, 0},
                     {-X, X - k, 0}, {Y - k, -Y, 0}, {k - Y, -Y, 0}, {X, X - k, 0}};
    const int SEG = 7;
    for (int i = 0; i < 8; i++) {
        float a0 = float(M_PI) / 4 * i, a1 = a0 + float(M_PI) / 4;
        V3 n0(cosf(a0), sinf(a0), 0), n1(cosf(a1), sinf(a1), 0);
        V3 c = v[i] - (n0 + n1) * (FILLET / (1 + dot(n0, n1)));
        for (int s = 0; s <= SEG; s++) {
            float a = lerpf(a0, a1, float(s) / SEG);
            // Ramps tighten from the side walls round to the back walls
            float t = float(s) / SEG, back = i == 1 || i == 5 ? t : i == 2 || i == 6 ? 1 - t : 0;
            o.push_back({c.x, c.y, cosf(a), sinf(a), lerpf(RAMP, RAMP_BACK, back), false});
        }
        // Split the side walls at halfway, where the team colours meet
        if (i == 3) o.push_back({-(X - FILLET), 0, -1, 0, RAMP, false});
        if (i == 7) o.push_back({X - FILLET, 0, 1, 0, RAMP, false});
        if (i == 1 || i == 5) {  // Split the back walls at the goal posts
            float s = i == 1 ? 1.f : -1.f;
            const float px[4] = {1344, 1152, 1024, 960}, pr[4] = {RAMP_BACK, 128, 101, RAMP_POST};  // tighter still by the posts
            for (int k = 0; k < 4; k++) o.push_back({s * px[k], s * (Y - FILLET), 0, s, pr[k], false});
            o.push_back({s * GOAL_X, s * (Y - FILLET), 0, s, RAMP_POST, true});
            o.push_back({-s * GOAL_X, s * (Y - FILLET), 0, s, RAMP_POST, false});
            for (int k = 3; k >= 0; k--) o.push_back({-s * px[k], s * (Y - FILLET), 0, s, pr[k], false});
        }
    }
}
V3 at(const Edge& e, float d, float z) {
    return {e.cx + e.nx * (FILLET - d), e.cy + e.ny * (FILLET - d), z};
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
    const float s2 = sqrtf(.5f);
    for (float s : {-1.f, 1.f}) {
        for (float y : {0.f, 877.7f, 1755.4f, 2633.1f, 3510.9f})
            for (float t : {-1.f, 1.f}) if (y || t > 0) up.push_back({s * (X - FILLET), t * y, s, 0, RAMP, false});
        for (float x : {-2194.3f, -1462.9f, -731.4f, 0.f, 731.4f, 1462.9f, 2194.3f}) up.push_back({x, s * (Y - FILLET), 0, s, RAMP_BACK, fabsf(x) < GOAL_X});
        for (float t : {-1.f, 1.f}) {  // the middle of each corner wall
            float mx = (X + CORNER - Y) / 2, my = (Y + CORNER - X) / 2;
            up.push_back({s * (mx - s2 * FILLET), t * (my - s2 * FILLET), s * s2, t * s2, (RAMP + RAMP_BACK) / 2, false});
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
    for (float y : {-3510.9f, -2633.1f, -1755.4f, -877.7f, 0.f, 877.7f, 1755.4f, 2633.1f, 3510.9f}) {  // across the open roof
        const float x = X - RAMP_TOP;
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
    bool goal = ay > Y - m && ax < GOAL_X - m && p.z < GOAL_Z - m;
    ax = fminf(ax, X - m);
    ay = fminf(ay, goal ? GOAL_Y - m : Y - m);
    float over = ax + ay - (CORNER - 1.42f * m);
    if (over > 0 && !goal) { ax -= over / 2; ay -= over / 2; }
    return {copysignf(ax, p.x), copysignf(ay, p.y), p.z};
}
