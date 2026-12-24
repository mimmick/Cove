// Turns shapes into triangles for the renderer: the same builder and paints as Boostline's, so that a
// car made for one game can be handed to the other.
#pragma once
#include "render.h"
#include <array>
#include <map>
#include <vector>

struct SV { int16_t x, y, z, layer; int8_t nx, ny, nz, nw; uint32_t c; int8_t ox, oy, oz, ow; };  // static models, 20 bytes
struct Mesh { int first, count, ink, base = 0; };  // the outline is drawn from the first `ink` corners
constexpr float CAR_SCALE = 1 / 64.f;

constexpr uint32_t GLOW = 254;  // this alpha marks lamps and flames: always fully lit
constexpr uint32_t TUBE = 78;   // and this one marks light strips: fully lit, in a pale version of the team colour
struct MeshBuilder {
    std::vector<SV> out;
    float scale = 1;
    int start = 0, ink = 0;
    int16_t layer = 0;  // of paint lying on a surface: the higher one wins, however far away it is. See VS3 in render.cpp
    void begin(float s) { scale = s; start = int(out.size()); ink = 0; }
    void lights() { ink = int(out.size()) - start; }  // flat strips follow, which need no outline of their own
    Mesh end() { const int n = int(out.size()) - start; return {start, n, ink ? ink : n}; }
    // For a backdrop built from back to front: turns the order round, see backdrop()
    Mesh endReversed() {
        for (size_t i = start, j = out.size() - 3; i < j; i += 3, j -= 3) std::swap_ranges(&out[i], &out[i] + 3, &out[j]);
        return end();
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
    void tri(V3 a, V3 b, V3 c, V3 outward, uint32_t col) {
        V3 n = cross(b - a, c - a);
        if (len(n) < 1e-3f) return;
        if (dot(n, outward) < 0) { std::swap(b, c); n = -n; }
        n = norm(n) * 127;
        for (V3 p : {a, b, c})
            out.push_back({int16_t(lrintf(p.x * scale)), int16_t(lrintf(p.y * scale)), int16_t(lrintf(p.z * scale)), layer,
                           int8_t(n.x), int8_t(n.y), int8_t(n.z), int8_t(col >> 24 == GLOW || col >> 24 == TUBE ? 127 : 0), col, 0, 0, 0, 0});
    }
    void quad(V3 a, V3 b, V3 c, V3 d, V3 o, uint32_t col) { tri(a, b, c, o, col); tri(a, c, d, o, col); }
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
template <class F> inline void loft(MeshBuilder& b, const Ring* s, int n, F colour) {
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
constexpr uint32_t BODY = rgba(0x2f2868), BODY2 = rgba(0x241e54), BODY3 = rgba(0x1a1642), TRIM = rgba(0x15122f), GLASS = rgba(0x101a44),
                   VISOR = rgba(0x274a94), STRIP = rgba(0xffffff, TUBE), LAMP = rgba(0xf2fcff, GLOW), TAIL = rgba(0xff2f7e, GLOW), SLAT = rgba(0xe03aa8, GLOW);

inline uint32_t shell(int, Part p) { return p == TOP ? BODY : p == SHOULDER ? BODY2 : p == SIDE ? BODY2 : p == SILL ? BODY3 : TRIM; }
inline uint32_t dark(int, Part) { return TRIM; }

// A light strip from p to q, w wide, on both sides of the car
inline void line(MeshBuilder& b, V3 p, V3 q, V3 w, V3 out, uint32_t col = STRIP) {
    for (float s : {1.f, -1.f}) {
        auto M = [&](V3 v) { return V3(v.x, v.y * s, v.z); };
        b.quad(M(p), M(q), M(q + w), M(p + w), M(out), col);
    }
}
// Light along a loft: under the shoulder, or on top at the edge of the roof or bonnet
enum Edge { UNDER, OVER };
inline void rail(MeshBuilder& b, const Ring* s, int from, int to, Edge e, float w) {
    for (int i = from; i < to; i++) {
        const Ring &p = s[i], &q = s[i + 1];
        if (e == UNDER) line(b, {p.x, p.ws + .4f, p.zs}, {q.x, q.ws + .4f, q.zs}, {0, 0, -w}, {0, 1, 0});
        else line(b, {p.x, p.wt, p.z1 + .4f}, {q.x, q.wt, q.z1 + .4f}, {0, -w, 0}, {0, 0, 1});
    }
}
// A strip straight across the car, facing forwards or back
inline void across(MeshBuilder& b, float x, float y, float z0, float z1, float facing, uint32_t col) {
    b.quad({x, -y, z0}, {x, y, z0}, {x, y, z1}, {x, -y, z1}, {facing, 0, 0}, col);
}
// A flared arch over a wheel, from bumper round to sill, with a lit rim
inline void arch(MeshBuilder& b, float x, float z, float r, float in, float out, float flare) {
    const int N = 6;
    for (float q : {-1.f, 1.f})
        for (int i = 0; i < N; i++) {
            float t0 = lerpf(-.12f, float(M_PI) + .12f, float(i) / N), t1 = lerpf(-.12f, float(M_PI) + .12f, float(i + 1) / N);
            auto P = [&](float t, float rad, float y) { return V3(x + cosf(t) * rad, q * y, z + sinf(t) * rad); };
            V3 o(cosf((t0 + t1) / 2), 0, sinf((t0 + t1) / 2));
            float r0 = r + 2, r1 = r + 2 + flare;
            b.quad(P(t0, r1, in), P(t1, r1, in), P(t1, r1, out), P(t0, r1, out), o, PAINT);
            b.quad(P(t0, r1, out), P(t1, r1, out), P(t1, r0, out), P(t0, r0, out), {0, q, 0}, STRIP);
        }
}
// The booster: a tapered tube along X with a lit mouth
inline void tube(MeshBuilder& b, V3 c, float len, float r0, float r1) {
    const int N = 8;
    for (int i = 0; i < N; i++) {
        float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float r, float x) { return c + V3(x, cosf(t) * r, sinf(t) * r); };
        V3 o(0, cosf((t0 + t1) / 2), sinf((t0 + t1) / 2)), back(-1, 0, 0);
        b.quad(P(t0, r1, 0), P(t1, r1, 0), P(t1, r0, len), P(t0, r0, len), o, BODY3);
        b.quad(P(t0, r1, 0), P(t1, r1, 0), P(t1, r1 * .7f, 0), P(t0, r1 * .7f, 0), back, STRIP);
        b.tri(c + V3(1.2f, 0, 0), P(t0, r1 * .7f, 0), P(t1, r1 * .7f, 0), back, TRIM);
    }
}
// A flat plate with thickness, slanted front to back. Used for wings, panels and splitters
inline void slab(MeshBuilder& b, float x0, float x1, float z0, float z1, float y0, float y1, float thick, uint32_t top, uint32_t edge) {
    const V3 p[8] = {{x0, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z0},
                     {x0, y0, z0 - thick}, {x1, y0, z1 - thick}, {x1, y1, z1 - thick}, {x0, y1, z0 - thick}};
    V3 c;
    for (V3 v : p) c += v * .125f;
    const int f[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
    for (int i = 0; i < 6; i++)
        b.quad(p[f[i][0]], p[f[i][1]], p[f[i][2]], p[f[i][3]], (p[f[i][0]] + p[f[i][2]]) * .5f - c, i ? edge : top);
}
inline void pair(MeshBuilder& b, V3 c, V3 half, uint32_t col) {  // the same box on both sides
    for (float q : {-1.f, 1.f}) b.box(V3(c.x, q * c.y, c.z) - half, V3(c.x, q * c.y, c.z) + half, col);
}
// A flat panel laid on the bonnet or roof, narrowing from y0 at x0 to y1 at x1
inline void panel(MeshBuilder& b, float x0, float x1, float z0, float z1, float y0, float y1, uint32_t col) {
    b.quad({x0, -y0, z0}, {x0, y0, z0}, {x1, y1, z1}, {x1, -y1, z1}, {0, 0, 1}, col);
}

// A half cowl over a wheel: dark, with a lit rim and a second, thinner arc inside it, like a light cycle's hub
inline void cowl(MeshBuilder& b, float x, float z, float r, float in, float out, bool lit) {
    const int N = 8;
    for (float q : {-1.f, 1.f})
        for (int i = 0; i < N; i++) {
            const float t0 = lerpf(-.1f, float(M_PI) + .1f, float(i) / N), t1 = lerpf(-.1f, float(M_PI) + .1f, float(i + 1) / N);
            auto P = [&](float t, float rad, float y) { return V3(x + cosf(t) * rad, q * y, z + sinf(t) * rad); };
            auto arc = [&](float r0, float r1, float y, uint32_t col) { b.quad(P(t0, r1, y), P(t1, r1, y), P(t1, r0, y), P(t0, r0, y), {0, q, 0}, col); };
            if (lit) {
                arc(r + 6, r + 8.4f, out + .4f, STRIP);
                arc(r + 1.6f, r + 2.8f, out + .4f, STRIP);
            } else {
                b.quad(P(t0, r + 9, in), P(t1, r + 9, in), P(t1, r + 9, out), P(t0, r + 9, out), V3(cosf((t0 + t1) / 2), 0, sinf((t0 + t1) / 2)), i & 1 ? BODY : PAINT);
                arc(r + 1, r + 9, out, BODY3);
            }
        }
}
// A flat ring or, with r0 = 0, a plate, tilted back by `up` per unit of length
inline void ringPlate(MeshBuilder& b, V3 c, float up, float r0, float r1, int N, uint32_t col) {
    for (int i = 0; i < N; i++) {
        const float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float r) { return c + V3(cosf(t) * r, sinf(t) * r, cosf(t) * r * up); };
        if (r0 > 0) b.quad(P(t0, r1), P(t1, r1), P(t1, r0), P(t0, r0), {0, 0, 1}, col);
        else b.tri(c, P(t0, r1), P(t1, r1), {0, 0, 1}, col);
    }
}

