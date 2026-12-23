#include "arena_mesh.h"
using namespace field;

namespace {
// A point on the wall outline. Moving inwards by d is c + n * (FILLET - d),
// which keeps the rounded corners concentric all the way up the ramps.
struct Edge { float cx, cy, nx, ny; bool mouthStart; };

void outline(std::vector<Edge>& o) {
    const float k = CORNER;
    const V3 v[8] = {{X, k - X, 0}, {k - Y, Y, 0}, {Y - k, Y, 0}, {-X, k - X, 0},
                     {-X, X - k, 0}, {Y - k, -Y, 0}, {k - Y, -Y, 0}, {X, X - k, 0}};
    const int SEG = 6;
    for (int i = 0; i < 8; i++) {
        float a0 = float(M_PI) / 4 * i, a1 = a0 + float(M_PI) / 4;
        V3 n0(cosf(a0), sinf(a0), 0), n1(cosf(a1), sinf(a1), 0);
        V3 c = v[i] - (n0 + n1) * (FILLET / (1 + dot(n0, n1)));
        for (int s = 0; s <= SEG; s++) {
            float a = lerpf(a0, a1, float(s) / SEG);
            o.push_back({c.x, c.y, cosf(a), sinf(a), false});
        }
        // Split the side walls at halfway, where the team colours meet
        if (i == 3) o.push_back({-(X - FILLET), 0, -1, 0, false});
        if (i == 7) o.push_back({X - FILLET, 0, 1, 0, false});
        if (i == 1 || i == 5) {  // Split the back walls at the goal posts
            float s = i == 1 ? 1.f : -1.f;
            o.push_back({s * GOAL_X, s * (Y - FILLET), 0, s, true});
            o.push_back({-s * GOAL_X, s * (Y - FILLET), 0, s, false});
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
}  // namespace

void buildArena(ArenaMesh& out) {
    Builder b{out};
    std::vector<Edge> e;
    outline(e);

    struct Row { float d, z; Surface s; };  // s is the surface above this row
    std::vector<Row> rows;
    const int RSEG = 10;
    for (int i = 0; i <= RSEG; i++) {
        float t = float(M_PI) / 2 * i / RSEG;
        rows.push_back({RAMP * (1 - sinf(t)), RAMP * (1 - cosf(t)), i < RSEG ? S_RAMP : S_TRIM});
    }
    rows.push_back({0, RAMP + 36, S_WALL});
    rows.push_back({0, GOAL_Z, S_WALL});
    for (int i = 0; i <= RSEG; i++) {
        float t = float(M_PI) / 2 * i / RSEG;
        rows.push_back({RAMP * (1 - cosf(t)), H - RAMP + RAMP * sinf(t), S_TOP});
    }

    const int R = int(rows.size()), N = int(e.size());
    for (auto& ed : e)
        for (auto& r : rows) b.vert(at(ed, r.d, r.z));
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
                uint16_t p = b.vert({x, sy * (Y - rows[r].d), rows[r].z});
                uint16_t q = b.vert({x, sy * (Y - rows[r + 1].d), rows[r + 1].z});
                b.tri(corner, p, q, {-sx, 0, 0}, S_POST, 0);
            }
            b.quad({x, sy * Y, 0}, {x, sy * GOAL_Y, 0}, {x, sy * GOAL_Y, GOAL_Z}, {x, sy * Y, GOAL_Z},
                   {-sx, 0, 0}, S_NET, 1);
        }
        // Net: curved bottom and top, straight back, flat roof
        std::vector<V3> p;
        const int NS = 6;
        for (int i = 0; i <= NS; i++) {
            float t = float(M_PI) / 2 * i / NS;
            p.push_back({0, GOAL_Y - NET_RAMP * (1 - sinf(t)), NET_RAMP * (1 - cosf(t))});
        }
        for (int i = 0; i <= NS; i++) {
            float t = float(M_PI) / 2 * i / NS;
            p.push_back({0, GOAL_Y - NET_RAMP * (1 - cosf(t)), GOAL_Z - NET_RAMP * (1 - sinf(t))});
        }
        p.push_back({0, Y, GOAL_Z});
        for (size_t i = 0; i + 1 < p.size(); i++) {
            V3 mid = (p[i] + p[i + 1]) * 0.5f, hint = V3(0, (Y + 300) - mid.y, GOAL_Z / 2 - mid.z);
            hint.y *= sy;
            b.quad({-GOAL_X, sy * p[i].y, p[i].z}, {GOAL_X, sy * p[i].y, p[i].z},
                   {GOAL_X, sy * p[i + 1].y, p[i + 1].z}, {-GOAL_X, sy * p[i + 1].y, p[i + 1].z},
                   hint, S_NET, uint8_t(i & 1 ? 2 : 0));
        }
    }
}

void floorOutline(std::vector<V3>& out) {
    std::vector<Edge> e;
    outline(e);
    for (auto& ed : e) out.push_back(at(ed, RAMP, 0));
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
