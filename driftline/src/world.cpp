#include "world.h"
#include <algorithm>

Mesh Pack::add(const MeshBuilder& b, const Mesh& m) {
    Mesh o = m;
    o.first = int(index.size());
    o.base = int(points.size());
    size_t slots = 64;
    while (slots < size_t(m.count) * 2) slots *= 2;
    std::vector<int32_t> slot(slots, -1);
    index.reserve(index.size() + m.count);
    for (int c = 0; c < m.count; c++) {
        const SV& p = b.out[m.first + c];
        uint32_t w[5], h = 2166136261u;
        memcpy(w, &p, sizeof w);
        for (uint32_t k : w) h = (h ^ k) * 16777619u, h ^= h >> 15;
        size_t i = h & (slots - 1);
        while (slot[i] >= 0 && memcmp(&points[slot[i]], &p, sizeof p)) i = (i + 1) & (slots - 1);
        if (slot[i] < 0) { slot[i] = int32_t(points.size()); points.push_back(p); }
        index.push_back(uint16_t(slot[i] - o.base));
    }
    return o;
}

// The sky surrounds the camera at a fixed distance, as over Boostline's arena: a dead city of concrete under
// a black sky, with an eclipse on one side, a gate of light on the other, or both. Each track has its own colours.
// The ground below is one great circuit board, whose traces run out to the horizon.
void buildSky(MeshBuilder& b, const Theme& th) {
    const float R = 4000, D = float(M_PI) / 180;
    auto at = [&](float az, float el, float r) { return V3(cosf(az * D) * cosf(el * D), sinf(az * D) * cosf(el * D), sinf(el * D)) * r; };
    auto warmth = [&](float az) { return .5f + .5f * sinf(az * D); };  // 1 towards the orange goal, 0 towards the blue one
    b.begin(4);
    // Each band goes from cold to warm on its way round
    // el: height in degrees. k: how far the colour has gone from the horizon's to the zenith's. Below it, to black
    static const struct { float el, k; } BAND[] = {{-90, -1}, {-30, -.95f}, {-6, -.87f}, {-.6f, -.78f}, {.4f, 0}, {7, .35f}, {19, .68f}, {36, .88f}, {55, .96f}, {90, 1}};
    const int SEG = 24;
    for (int i = 0; i + 1 < int(sizeof BAND / sizeof *BAND); i++)
        for (int k = 0; k < SEG; k++) {
            const float a = 360.f * k / SEG, c = 360.f * (k + 1) / SEG;
            auto col = [&](int j, float az) { const uint32_t h = mix(th.cold, th.warm, warmth(az)); return BAND[j].k < 0 ? mix(h, 0x02030a, -BAND[j].k) : mix(h, th.zenith, BAND[j].k); };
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
    // Circuit traces, etched so faintly in the sky that they read as constellations. Each ends in a ring, like a via.
    auto trace = [&](float az, float el, float az1, float el1, float w, uint32_t c) {
        const V3 p = at(az, el, R - 30), q = at(az1, el1, R - 30), s = norm(cross(p, q - p)) * w;
        b.quad(p - s, q - s, q + s, p + s, -(p + q), rgba(c, GLOW));
    };
    auto via = [&](float az, float el, float s, uint32_t c) {
        const V3 o = at(az, el, R - 35), r = norm(cross(V3(0, 0, 1), o)) * s, u = norm(cross(o, r)) * s;
        for (int i = 0; i < 6; i++) {
            const float t = i * float(M_PI) / 3, q = t + float(M_PI) / 3;
            const V3 d = r * cosf(t) + u * sinf(t), e = r * cosf(q) + u * sinf(q);
            b.quad(o + d * .5f, o + e * .5f, o + e, o + d, -o, rgba(c, GLOW));
        }
    };
    for (int i = 0; i < 26; i++) {
        float az = i * 360.f / 26 + 9 * rnd(), el = 20 + 8 * rnd();
        const uint32_t c = mix(mix(th.cold, th.warm, warmth(az)), th.zenith, .45f + .3f * rnd());
        via(az, el, 17, mix(c, 0x9fe8ff, .3f));
        for (int k = 0, n = 2 + i % 3; k < n; k++) {
            const float up = 6 + 9 * rnd(), side = (rnd() < .5f ? -1 : 1) * (3 + 5 * rnd());
            trace(az, el, az, el + up, 2.4f, c);
            el += up;
            trace(az, el, az + side / cosf(el * D), el + fabsf(side), 2.4f, c);  // traces turn by 45 degrees
            az += side / cosf(el * D);
            el += fabsf(side);
        }
        via(az, el, 13, c);
    }
    if (th.sky != 1) {  // The eclipse: a thin burning rim round nothing
        const int N = 48;
        const float EL = th.sky == 3 ? 38 : 19, S = th.sky == 3 ? 21 : 11;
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
        static const float TOP[3] = {.72f, .85f, .95f}, FOOT[3] = {.32f, .62f, .86f};
        const float r = R - 90 - 40 * layer, m = az + w / 2, k = warmth(m);
        const uint32_t haze = mix(th.cold, th.warm, k), foot = mix(haze, 0x03040c, FOOT[layer]), top = mix(haze, 0x03040c, TOP[layer]);
        const V3 p = at(az, lo, r), q = at(az + w, lo, r), t = at(az + w, hi, r), u = at(az, hi, r);
        b.fade(p, q, t, u, -(p + t), mix(foot, top, clampf(lo / 14, 0, 1)), mix(foot, top, clampf(hi / 14, 0, 1)));
    };
    auto light = [&](float az, float w, float lo, float hi, uint32_t c) {
        const float r = R - 100 - 40 * layer;
        const V3 p = at(az, lo, r), q = at(az + w, lo, r), t = at(az + w, hi, r), u = at(az, hi, r);
        b.quad(p, q, t, u, -(p + t), rgba(c, GLOW));
    };
    auto neon = [&](float az, float dim) { return mix(mix(th.left, th.right, warmth(az)), 0x05060f, dim); };
    for (layer = 0; layer < 3; layer++) {
        const float tall = layer == 0 ? 25.f : layer == 1 ? 16.f : 8.f;
        for (float az = 3 * layer; az < 360 + 3 * layer;) {
            const float w = (layer == 2 ? 7 : 4) + 7 * rnd(), away = fabsf(sinf((az + w / 2) * D));  // lower towards the eclipse and the gate
            const float h = tall * (.35f + .65f * rnd()) * (1.1f - .5f * away * away * away);
            const int kind = int(rnd() * 5);
            slab(az, w, -3, h * (kind == 1 ? .62f : 1));
            if (kind == 0) slab(az + w * .22f, w * .5f, h, h * 1.28f);                               // stepped top
            else if (kind == 1) { slab(az - w * .16f, w * 1.32f, h * .62f, h); light(az - w * .1f, w * 1.2f, h * .6f, h * .615f, neon(az, .45f)); }  // top-heavy
            else if (kind == 2) for (int i = 0; i < 4; i++) slab(az + w * (.06f + .25f * i), w * .12f, h, h * 1.16f);  // fins
            else if (kind == 3) { slab(az + w * .7f, w * .16f, h, h * 1.7f); light(az + w * .77f, .14f, h * 1.66f, h * 1.72f, 0xff3a4a); }           // a mast with a red lamp
            else if (h < 9) slab(az + w, 5, h * .55f, h * .82f);                                    // a bridge to the next
            if (layer < 2) {  // a slit of light down the face, and a few windows
                if (rnd() < .5f) light(az + w * (.15f + .6f * rnd()), .12f + .1f * layer, h * .25f, h * .93f, neon(az, .3f + .3f * rnd()));
                for (int i = 0; i < 3; i++) {
                    const float x = az + w * (.08f + .7f * rnd()), z = h * (.3f + .6f * rnd());
                    light(x, .3f + .6f * rnd(), z, z + .13f, neon(az, .5f + .25f * rnd()));
                }
            }
            az += w + (layer == 2 ? 2 + 7 * rnd() : 1.5f * rnd());
        }
    }
    if (th.sky == 1 || th.sky == 2) {  // The gate: two pylons and a lintel, with a beam into the dark
        layer = 1;
        const uint32_t core = rgba(0xe6fdff, GLOW);
        const float r = R - 150;
        b.fade(at(268.2f, 6, r), at(271.8f, 6, r), at(271, 78, r), at(269, 78, r), -at(270, 40, 1), mix(th.left, th.zenith, .45f), th.zenith);
        b.quad(at(269.65f, 6, r - 5), at(270.35f, 6, r - 5), at(270.12f, 60, r - 5), at(269.88f, 60, r - 5), -at(270, 30, 1), core);
        layer = 2;
        for (float s : {-1.f, 1.f}) {
            slab(270 + (s > 0 ? 6.f : -13.f), 7, -3, 25);
            slab(270 + (s > 0 ? 11.f : -20.f), 9, -3, 15);
            light(270 + s * 6.3f - .15f, .3f, 1, 24.4f, th.left);
            light(270 + s * 12.4f - .08f, .16f, 1, 24.4f, mix(th.left, 0x05060f, .5f));
        }
        slab(255, 30, 21, 27.5f);
        slab(262, 16, 27.5f, 30);
        light(263.8f, 12.4f, 20.6f, 21, th.left);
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
    recognizer(38, 23, 1.5f, 0xff5a3c); recognizer(141, 27, 1.1f, 0xff5a3c); recognizer(222, 25, 1.35f, 0x55e6ff); recognizer(318, 21, 1.7f, 0x55e6ff);

    // The ground, seen from one unit up: concrete plates with traces between them
    auto G = [&](float x, float y) { return norm(V3(x, y, -1)) * (R - 45); };
    auto run = [&](float x0, float y0, float x1, float y1, float w, uint32_t c) {
        const float l = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)), nx = -(y1 - y0) / l * w, ny = (x1 - x0) / l * w;
        const V3 p = G(x0 - nx, y0 - ny), q = G(x1 - nx, y1 - ny), t = G(x1 + nx, y1 + ny), u = G(x0 + nx, y0 + ny);
        b.quad(p, q, t, u, -(p + t), rgba(c, GLOW));
    };
    for (int i = 0; i < 44; i++) {
        const float a = i * 2 * float(M_PI) / 44 + .05f * rnd();
        const bool x = fabsf(cosf(a)) > fabsf(sinf(a));  // buses leave along one axis and turn by 45 degrees
        const float sx = cosf(a) > 0 ? 1.f : -1.f, sy = sinf(a) > 0 ? 1.f : -1.f;
        const uint32_t c = mix(neon(a / D, .5f), 0x04061a, .25f * rnd());
        float px = 2.2f * cosf(a) * 1.4f, py = 2.2f * sinf(a) * 1.4f;
        for (int k = 0; k < 4; k++) {
            const float l = 1.5f + 2.6f * k * (.6f + rnd()), j = (.5f + rnd()) * (k + 1) * .7f, w = .022f + .012f * k;
            const float ex = px + (x ? sx * l : 0), ey = py + (x ? 0 : sy * l), fx = ex + sx * j, fy = ey + sy * j;
            run(px, py, ex, ey, w, c);
            run(ex, ey, fx, fy, w, c);
            px = fx; py = fy;
        }
        for (int k = 0; k < 6; k++) {  // a solder pad at each end
            const float t = k * float(M_PI) / 3, q = t + float(M_PI) / 3, s = .5f;
            const V3 o = G(px, py);
            b.tri(o, G(px + cosf(t) * s, py + sinf(t) * s), G(px + cosf(q) * s, py + sinf(q) * s), -o, rgba(c, GLOW));
        }
    }
}

namespace {
constexpr uint32_t CONCRETE = 0x15122f;
// A box in the frame of a stretch of road: along it, across it and up from its surface
struct Frame {
    V3 o, f, r, u;
    V3 at(float x, float y, float z) const { return o + f * x + r * y + u * z; }
};
void obox(MeshBuilder& b, const Frame& k, V3 lo, V3 hi, uint32_t col, uint32_t top = 0, bool foot = true) {
    auto P = [&](int i) { return k.at(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z); };
    const V3 c = k.at((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2);
    const int f[6][4] = {{0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6}};
    for (int i = 0; i < 6; i++) if (i != 4 || foot) { auto& q = f[i]; b.quad(P(q[0]), P(q[1]), P(q[2]), P(q[3]), (P(q[0]) + P(q[2])) * .5f - c, i == 5 && top ? top : col); }
}
uint32_t lit(uint32_t c) { return rgba(c, GLOW); }
struct Rnd {
    uint32_t s;
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s & 0xffff) / 65535.f; }
};

struct Builder {
    const Track& t;
    const Theme& th;
    World& w;
    MeshBuilder b;
    int n;
    float ground;          // how far down the grid lies
    uint32_t left, right;  // the edge colours, swapped when the track is mirrored
    Builder(const Track& track, World& world) : t(track), th(THEMES[track.id]), w(world), n(track.n()), ground(track.lo.z - 2400 - world.origin.z) {
        left = t.mirror ? th.right : th.left;
        right = t.mirror ? th.left : th.right;
    }
    V3 P(const Sample& k, float lat, float up) const { return k.pos - w.origin + k.r * lat + k.u * up; }
    V3 S(const Sample& k, float lat, float up = 0) const { return P(k, lat, Track::height(k, lat) + up); }
    Frame frame(const Sample& k, float lat = 0) const { return {S(k, lat), k.f, k.r, k.u}; }

    // The strips that one side of a stretch of road is made of: where each begins and ends across it, at both of its ends.
    // A road that twists or curls up needs more of them to stay smooth
    struct Strip { float a0, b0, a1, b1; };
    int strips(const Sample& k, const Sample& q, float side, Strip* out) const {
        const float in = k.flags & TF_SPLIT ? Track::SPINE : 0, e0 = k.half - Track::KERB, e1 = q.half - Track::KERB;
        const bool plain = k.bowl < 1 && q.bowl < 1 && fabsf(dot(k.r, q.u)) < .006f;
        static constexpr float X[4] = {0, .36f, .56f, .76f};
        int c = 0;
        if (plain) out[c++] = {in, e0, in, e1};
        else for (int j = 0; j < 4; j++) out[c++] = {j ? k.half * X[j] : in, j == 3 ? e0 : k.half * X[j + 1], j ? q.half * X[j] : in, j == 3 ? e1 : q.half * X[j + 1]};
        for (int j = 0; j < c; j++) { Strip& o = out[j]; o.a0 *= side; o.b0 *= side; o.a1 *= side; o.b1 *= side; }
        return c;
    }
    // Paints a flat shape on the road, given as places along it and across it. It is cut along the road's own triangles,
    // so that it lies on every one of them exactly, however the road bends and twists
    struct Spot { float s, lat; };
    void paint(std::initializer_list<Spot> shape, uint32_t col, int layer = 1) {
        const float step = t.length / n;
        float from = 1e9f, to = -1e9f;
        for (const Spot& p : shape) { from = fminf(from, p.s); to = fmaxf(to, p.s); }
        b.layer = int16_t(layer);
        for (int i = int(floorf(from / step)); i * step < to; i++) {
            const Sample &k = t.sample[t.wrap(i)], &q = t.sample[t.wrap(i + 1)];
            if (k.flags & TF_GAP) continue;
            for (float side : {-1.f, 1.f}) {
                Strip c[6];
                int m = strips(k, q, side, c);
                c[m++] = {side * (k.half - Track::KERB), side * k.half, side * (q.half - Track::KERB), side * q.half};
                for (int j = 0; j < m; j++) {
                    const Spot e[4] = {{i * step, c[j].a0}, {i * step, c[j].b0}, {(i + 1) * step, c[j].b1}, {(i + 1) * step, c[j].a1}};
                    const V3 at[4] = {S(k, c[j].a0), S(k, c[j].b0), S(q, c[j].b1), S(q, c[j].a1)};
                    for (int half = 0; half < 2; half++) {
                        const int I[3] = {0, half + 1, half + 2};
                        Spot poly[2][12];
                        int count = 0;
                        for (const Spot& p : shape) poly[0][count++] = p;
                        auto turn = [](Spot a, Spot b, Spot p) { return (b.s - a.s) * (p.lat - a.lat) - (b.lat - a.lat) * (p.s - a.s); };
                        const float area = turn(e[I[0]], e[I[1]], e[I[2]]);
                        if (fabsf(area) < 1) continue;
                        int now = 0;
                        for (int d = 0; d < 3 && count; d++) {
                            const Spot a = e[I[d]], z = e[I[(d + 1) % 3]];
                            int got = 0;
                            for (int v = 0; v < count; v++) {
                                const Spot p = poly[now][v], w = poly[now][(v + 1) % count];
                                const float x = turn(a, z, p) / area, y = turn(a, z, w) / area;
                                if (x >= 0) poly[now ^ 1][got++] = p;
                                if ((x > 0) != (y > 0) && x != y && fminf(x, y) < 0) { const float f = x / (x - y); poly[now ^ 1][got++] = {lerpf(p.s, w.s, f), lerpf(p.lat, w.lat, f)}; }
                            }
                            now ^= 1; count = got;
                        }
                        if (count < 3) continue;
                        V3 out[12];
                        for (int v = 0; v < count; v++) {
                            const Spot p = poly[now][v];
                            const float w1 = turn(e[I[2]], e[I[0]], p) / area, w2 = turn(e[I[0]], e[I[1]], p) / area;
                            out[v] = at[I[0]] * (1 - w1 - w2) + at[I[1]] * w1 + at[I[2]] * w2 + k.u * float(layer);
                        }
                        for (int v = 1; v + 1 < count; v++) b.tri(out[0], out[v], out[v + 1], k.u, col);
                    }
                }
            }
        }
        b.layer = 0;
    }
    void patch(float s0, float s1, float l0, float l1, uint32_t col, int layer = 1) { paint({{s0, l0}, {s0, l1}, {s1, l1}, {s1, l0}}, col, layer); }

    uint32_t sludge(int i, int j) const {
        static constexpr uint32_t C[4] = {0x2e1a0e, 0x3c220f, 0x24140c, 0x4a2a10};
        const uint32_t h = (i * 73856093u ^ j * 19349663u) >> 4;
        return h % 9 == 0 ? lit(0xb8621a) : h % 9 == 1 ? lit(0x7a3f12) : rgba(C[h & 3]);
    }

    void segment(int i) {
        const Sample &k = t.sample[i], &q = t.sample[t.wrap(i + 1)];
        if (k.flags & TF_GAP) return;
        constexpr float H = Track::WALL, W = 15, DEEP = 70;
        const uint32_t a = i / 6 & 1 ? th.road2 : th.road;
        const bool split = k.flags & TF_SPLIT;
        const V3 up = k.u;
        auto strip = [&](float a0, float b0, float a1, float b1, float z, uint32_t c) { b.quad(S(k, a0, z), S(k, b0, z), S(q, b1, z), S(q, a1, z), up, c); };
        // The road itself
        for (float s : {-1.f, 1.f}) {
            const float e0 = s * (k.half - Track::KERB), e1 = s * (q.half - Track::KERB);
            Strip c4[4];
            const int m = strips(k, q, s, c4);
            for (int j = 0; j < m; j++) strip(c4[j].a0, c4[j].b0, c4[j].a1, c4[j].b1, 0, rgba(k.bowl > 1 && j & 1 ? mix(a, th.accent, .05f) : a));
            // The edge: a bright core with a wide dim band beside it, so that it glows without any blending
            const uint32_t c = s < 0 ? left : right;
            const bool open = k.flags & (s < 0 ? TF_OPEN_L : TF_OPEN_R);
            const float out = s < 0 ? k.outL : k.outR, out1 = s < 0 ? q.outL : q.outR;
            const bool door = k.flags & (s < 0 ? TF_DOOR_L : TF_DOOR_R);  // no wall here, but the way to a backdoor
            strip(e0, e0 + s * 26, e1, e1 + s * 26, 0, door ? rgba(a) : lit(mix(c, a, i & 1 ? .62f : .7f)));
            strip(e0 + s * 26, s * k.half, e1 + s * 26, s * q.half, 0, door ? lit(mix(0x5dff6a, a, .35f)) : lit(open && i & 1 ? mix(c, 0xffffff, .6f) : c));
            const float o0 = s * (k.half + out), o1 = s * (q.half + out1);
            if (out > 1 || out1 > 1) {  // slow ground: sludge, in blotches
                const int N = std::max(3, int(fmaxf(out, out1) / 190));
                for (int j = 0; j < N; j++) strip(lerpf(s * k.half, o0, float(j) / N), lerpf(s * k.half, o0, float(j + 1) / N), lerpf(s * q.half, o1, float(j) / N), lerpf(s * q.half, o1, float(j + 1) / N), 0, sludge(i, j));
            }
            // The wall: clear at the foot, a rail of light on top
            const V3 in = k.r * -s, away = k.r * s;
            const float h0 = Track::height(k, s * k.half), h1 = Track::height(q, s * q.half);
            const float sink0 = -DEEP, sink1 = -DEEP;
            if (door) {  // the way into a backdoor, or out of it: see backdoor()
            } else if (!open) {
                b.fade(P(k, o0, h0), P(q, o1, h1), P(q, o1, h1 + H * .8f), P(k, o0, h0 + H * .8f), in, mix(c, CONCRETE, .82f), mix(c, CONCRETE, .5f));
                b.quad(P(k, o0, h0 + H * .8f), P(q, o1, h1 + H * .8f), P(q, o1, h1 + H), P(k, o0, h0 + H), in, lit(c));
                b.quad(P(k, o0, h0 + H), P(q, o1, h1 + H), P(q, o1 + s * W, h1 + H), P(k, o0 + s * W, h0 + H), up, lit(mix(c, 0xffffff, .55f)));
                b.quad(P(k, o0 + s * W, sink0), P(q, o1 + s * W, sink1), P(q, o1 + s * W, h1 + H), P(k, o0 + s * W, h0 + H), away, rgba(mix(c, CONCRETE, .84f)));
            } else {
                b.quad(P(k, o0, h0), P(q, o1, h1), P(q, o1 + s * W, h1 - 24), P(k, o0 + s * W, h0 - 24), away + up, lit(mix(c, 0xffffff, .3f)));
                b.quad(P(k, o0 + s * W, h0 - 24), P(q, o1 + s * W, h1 - 24), P(q, o1 + s * W, sink1), P(k, o0 + s * W, sink0), away, rgba(mix(c, CONCRETE, .8f)));
            }
            if (door) continue;
            b.layer = 1;
            b.quad(P(k, o0 + s * W, sink0 + 26), P(q, o1 + s * W, sink1 + 26), P(q, o1 + s * W, sink1 + 12), P(k, o0 + s * W, sink0 + 12), away, lit(mix(c, CONCRETE, .25f)));
            b.layer = 0;
        }
        // Underneath, with a spine of light, for whoever looks up at it
        const float l0 = -k.half - k.outL - W, l1 = -q.half - q.outL - W, r0 = k.half + k.outR + W, r1 = q.half + q.outR + W;
        b.quad(P(k, l0, -DEEP), P(k, r0, -DEEP), P(q, r1, -DEEP), P(q, l1, -DEEP), -up, rgba(mix(CONCRETE, th.cold, .12f)));
        if (i % 4 < 2) {
            b.layer = 1;
            b.quad(P(k, -40, -DEEP - 1), P(k, 40, -DEEP - 1), P(q, 40, -DEEP - 1), P(q, -40, -DEEP - 1), -up, lit(mix(th.accent, CONCRETE, .45f)));
            b.layer = 0;
        }
        if (split) {  // the barrier between two lanes, and the side of the raised one
            const float hi = k.lift, hq = q.lift, S0 = Track::SPINE;
            b.quad(P(k, -S0, 0), P(q, -S0, 0), P(q, -12, hq + 130), P(k, -12, hi + 130), -k.r, rgba(mix(th.accent, CONCRETE, .72f)));
            b.quad(P(k, S0, hi), P(q, S0, hq), P(q, 12, hq + 130), P(k, 12, hi + 130), k.r, rgba(mix(th.accent, CONCRETE, .72f)));
            b.quad(P(k, -12, hi + 130), P(q, -12, hq + 130), P(q, 12, hq + 130), P(k, 12, hi + 130), up, lit(mix(th.accent, 0xffffff, .4f)));
            if (hi > 60 && hq > 60) {  // threads of light along the tall side, and a rib between its plates
                auto side = [&](const Sample& e, float q, float top) { return P(e, lerpf(-S0, -12, q) - 1, q * (top + 130)); };
                b.layer = 2;
                for (float z : {.12f, .45f, .78f}) b.quad(side(k, z, hi), side(q, z, hq), side(q, z + 9 / (hq + 130), hq), side(k, z + 9 / (hi + 130), hi), -k.r, lit(mix(z < .2f ? left : th.accent, CONCRETE, .35f)));
                b.layer = 1;
                if (i % 2 == 0) b.quad(side(k, 0, hi), side(k, 0, hi) + k.f * 14, side(k, 1, hi) + k.f * 14, side(k, 1, hi), -k.r, rgba(mix(th.accent, CONCRETE, .88f)));
                b.layer = 0;
            }
            const Sample &before = t.sample[t.wrap(i - 1)];
            auto cap = [&](const Sample& e, float dir) {
                const V3 tip = e.pos - w.origin + e.f * (dir * 420);
                b.tri(P(e, -S0, 0), tip, P(e, 0, e.lift + 130), e.r * -1 + e.f * dir, rgba(mix(th.accent, CONCRETE, .4f)));
                b.tri(P(e, S0, e.lift), tip, P(e, 0, e.lift + 130), e.r + e.f * dir, rgba(mix(th.accent, CONCRETE, .4f)));
            };
            if (!(before.flags & TF_SPLIT)) cap(k, -1);
            if (!(q.flags & TF_SPLIT)) cap(q, 1);
        } else if (i % 4 < 2) patch(k.s, k.s + t.length / n, -9, 9, lit(mix(th.accent, a, .35f)));
        if (i % 6 == 0)  // a thread of light straight across
            for (float s : {-1.f, 1.f}) patch(k.s, k.s + 8, split ? s * Track::SPINE : i % 4 < 2 ? s * 9 : 0, s * (k.half - Track::KERB), lit(mix(s < 0 ? left : right, a, .66f)));
        // A sharp bend has boards round the outside
        if (fabsf(k.bend) > 1 / 2300.f && i % 5 == 0 && !(k.flags & TF_MAG)) {
            const float s = k.bend > 0 ? -1.f : 1.f;  // turning right, they stand on the left
            if (!(k.flags & (s < 0 ? TF_OPEN_L | TF_DOOR_L : TF_OPEN_R | TF_DOOR_R))) {
                const float at = s * (k.half + (s < 0 ? k.outL : k.outR) + 80);  // clear of the wall, though it leans in
                const V3 o = P(k, at, 150 + Track::height(k, s * k.half)), x = norm(k.f - k.r * (s * .35f)), z = k.u, in = k.r * -s;
                auto Q = [&](float px, float pz, float lift) { return o + x * px + z * pz + in * lift; };
                b.quad(Q(-150, -50, 0), Q(150, -50, 0), Q(150, 70, 0), Q(-150, 70, 0), in, rgba(CONCRETE));
                b.quad(Q(-150, -50, -8), Q(150, -50, -8), Q(150, 70, -8), Q(-150, 70, -8), -in, rgba(CONCRETE));
                b.layer = 1;
                for (int j = 0; j < 3; j++) {
                    const float px = -105 + j * 85.f;
                    b.quad(Q(px, -38, 4), Q(px + 34, -38, 4), Q(px + 66, 10, 4), Q(px + 32, 10, 4), in, lit(th.accent));
                    b.quad(Q(px + 32, 10, 4), Q(px + 66, 10, 4), Q(px + 34, 58, 4), Q(px, 58, 4), in, lit(th.accent));
                }
                b.layer = 0;
                // On a post, on an arm that the wall carries
                const float h = Track::height(k, s * k.half), wall = at - s * 72;
                const Frame g{P(k, 0, h), k.f, k.r, k.u};
                obox(b, g, {-9, fminf(at + s * 12, at + s * 30), 44}, {9, fmaxf(at + s * 12, at + s * 30), 190}, rgba(0x241e54));
                obox(b, g, {-9, fminf(wall, at + s * 20), 44}, {9, fmaxf(wall, at + s * 20), 62}, rgba(0x241e54));
            }
        }
        // Hoops of light where the road grips the car
        if ((k.flags & TF_MAG && i % 9 == 0) || (k.flags & TF_TUNNEL && i % 6 == 0)) {
            const float R = k.half + 170;
            const int N = 12;
            const V3 along = k.f * 26;
            for (int j = 0; j < N; j++) {
                const float a0 = float(M_PI) * j / N, a1 = float(M_PI) * (j + 1) / N;
                auto Q = [&](float an, float r) { return P(k, -cosf(an) * r, sinf(an) * r * .82f - 60); };
                const V3 out = Q((a0 + a1) / 2, R) - P(k, 0, 0);
                b.quad(Q(a0, R), Q(a1, R), Q(a1, R) + along, Q(a0, R) + along, -out, lit(mix(left, right, float(j) / (N - 1))));
                b.quad(Q(a0, R + 34), Q(a1, R + 34), Q(a1, R + 34) + along, Q(a0, R + 34) + along, out, rgba(CONCRETE));
                b.quad(Q(a0, R), Q(a1, R), Q(a1, R + 34), Q(a0, R + 34), -k.f, rgba(0x241e54));
                b.quad(Q(a0, R) + along, Q(a1, R) + along, Q(a1, R + 34) + along, Q(a0, R + 34) + along, k.f, rgba(0x241e54));
            }
            for (float s : {-1.f, 1.f}) {  // its feet, which reach out from under the road
                const float e = s * (k.half + (s < 0 ? k.outL : k.outR)), f = s * (R + 34);
                obox(b, {P(k, 0, 0), k.f, k.r, k.u}, {-4, fminf(e, f), -66}, {30, fmaxf(e, f), -40}, rgba(CONCRETE));
            }
        }
        // Pillars down into the dark
        if (i % 22 == 4 && k.u.z > .8f) {
            const V3 o = P(k, 0, -DEEP);
            bool clear = true;  // nothing of the track is right below
            for (int j = 0; j < n && clear; j += 3) {
                const V3 d = t.sample[j].pos - k.pos;
                if (d.z < -300 && d.x * d.x + d.y * d.y < 2600.f * 2600.f) clear = false;
            }
            for (const Cut& c : t.cuts)
                for (const Sample& e : c.sample) { const V3 d = e.pos - k.pos; if (d.z < 100 && d.x * d.x + d.y * d.y < 700.f * 700.f) clear = false; }
            if (clear) {
                const float foot = ground - o.z;  // all the way to the grid
                const Frame g{o, norm(::flat(k.f)), norm(::flat(k.r)), {0, 0, 1}};
                obox(b, g, {-70, -210, foot}, {70, 210, 6}, rgba(mix(CONCRETE, th.cold, .16f)), 0, false);
                for (float s : {-1.f, 1.f}) obox(b, g, {-74, s * 120 - 9, foot}, {74, s * 120 + 9, -90}, lit(mix(s < 0 ? left : right, CONCRETE, .4f)), 0, false);
            }
        }
    }

    void furniture(const Feature& f) {
        const Sample k0 = t.at(f.s), k1 = t.at(f.s + f.len);
        const float s = f.s, L = f.len;
        if (f.kind == FT_DASH) {
            patch(s, s + L, f.lat - f.w, f.lat + f.w, rgba(0x2a1048), 2);
            for (int j = 0; j < 3; j++) {
                const float a = s + L * j / 3, m = a + L / 6, c = a + L / 3;
                for (float e : {-1.f, 1.f}) paint({{a, f.lat + e * f.w * .82f}, {m, f.lat + e * f.w * .82f}, {c, f.lat}, {m, f.lat}}, lit(j & 1 ? 0xff4fa8 : 0xffd21f), 3);
            }
            for (float e : {-1.f, 1.f}) patch(s, s + L, f.lat + e * f.w, f.lat + e * (f.w - 12), lit(0xff4fa8), 3);
        } else if (f.kind == FT_CHARGE) {  // a battery let into the road, with a bolt down its middle
            patch(s, s + L, f.lat - f.w, f.lat + f.w, rgba(0x0b2a2e), 2);
            for (float e : {-1.f, 1.f}) {
                patch(s, s + L, f.lat + e * f.w, f.lat + e * (f.w - 14), lit(0x7dffb2), 3);
                for (int j = 0; j < 5; j++) patch(s + L * (j + .12f) / 5, s + L * (j + 1) / 5, f.lat + e * f.w * .42f, f.lat + e * f.w * .86f, lit(0x1c6b58), 3);  // its cells, which the renderer lights one after another
            }
            auto Z = [&](float q, float x) { return Spot{s + L * q, f.lat + f.w * x}; };
            paint({Z(.95f, .16f), Z(.42f, -.3f), Z(.5f, .08f)}, lit(0xe9fff4), 3);
            paint({Z(.05f, -.16f), Z(.58f, .3f), Z(.5f, -.08f)}, lit(0xe9fff4), 3);
        } else if (f.kind == FT_SLUDGE) {
            const int NX = 9, NY = 8;
            auto wide = [&](float x) { return sqrtf(fmaxf(.02f, (1 - x * x) / (1 - .25f * x * x))); };
            for (int j = 0; j < NX; j++) {
                const float x0 = 2.f * j / NX - 1, x1 = 2.f * (j + 1) / NX - 1, w0 = f.w * wide(x0), w1 = f.w * wide(x1), a = s + L * j / NX, c = s + L * (j + 1) / NX;
                for (int y = 0; y < NY; y++) {
                    const float y0 = 2.f * y / NY - 1, y1 = 2.f * (y + 1) / NY - 1;
                    paint({{a, f.lat + y0 * w0}, {a, f.lat + y1 * w0}, {c, f.lat + y1 * w1}, {c, f.lat + y0 * w1}}, sludge(int(s) + j, y), 2);
                }
                for (float e : {-1.f, 1.f}) paint({{a, f.lat + e * w0}, {a, f.lat + e * (w0 + 13)}, {c, f.lat + e * (w1 + 13)}, {c, f.lat + e * w1}}, lit(0xff9a3a), 3);
            }
        } else if (f.kind == FT_CHAMBER) {
            patch(s, s + L, f.lat - f.w, f.lat + f.w, rgba(0x160f3c), 2);
            for (float e : {-1.f, 1.f}) patch(s, s + L, f.lat + e * f.w, f.lat + e * (f.w - 22), lit(e < 0 ? 0x55e6ff : 0xff4fa8), 3);
            // The coils float over it, high enough at their ends for a car to slip out underneath
            for (int c = 0; c < Track::COILS; c++) {
                const Sample k = t.at(f.s + f.len * (c + .5f) / Track::COILS);
                const V3 deep = k.f * 34;
                const int M = 10;
                for (int j = 0; j < M; j++) {
                    auto Q = [&](int i, float grow, V3 off) { return t.coil(f, k, float(i) / M, grow) - w.origin + off; };
                    const V3 out = Q(j, 0, {}) - (S(k, f.lat));
                    b.quad(Q(j, 40, -deep), Q(j + 1, 40, -deep), Q(j + 1, 40, deep), Q(j, 40, deep), out, rgba(j & 1 ? 0x2a2560 : 0x352f78));
                    b.quad(Q(j, 0, -deep), Q(j + 1, 0, -deep), Q(j + 1, 0, deep), Q(j, 0, deep), -out, rgba(0x120f33));
                    for (float s : {-1.f, 1.f}) b.quad(Q(j, 0, deep * s), Q(j + 1, 0, deep * s), Q(j + 1, 40, deep * s), Q(j, 40, deep * s), k.f * s, rgba(0x241e54));
                }
                for (int e : {0, M}) {  // a pole at each end: one blue, one pink
                    const V3 p = t.coil(f, k, float(e) / M, 20) - w.origin;
                    const Frame g{p, k.f, k.r, k.u};
                    obox(b, g, {-46, -30, -34}, {46, 30, 10}, lit(e ? 0xff4fa8 : 0x55e6ff));
                    const V3 base = S(k, clampf(dot(p + w.origin - k.pos, k.r), 40 - k.half, k.half - 40));  // held up by a beam, from an emitter in the road
                    const Frame h{base, k.f, k.r, k.u};
                    obox(b, h, {-34, -26, -4}, {34, 26, 7}, rgba(0x241e54));
                    const V3 x = k.f * 7, y = k.r * 7;
                    for (const V3& d : {x, y}) for (float q : {-1.f, 1.f}) b.quad(base - d, base + d, p + d, p - d, cross(d, k.u) * q, lit(e ? 0x9a3a78 : 0x3a8aa8));
                }
            }
        } else if (f.kind == FT_RAMP) {
            auto T = [&](float q, float lat, float up) { return lerp(S(k0, lat), S(k1, lat, f.h), q) + k0.u * up; };
            const float l = f.lat - f.w, r = f.lat + f.w;
            b.quad(T(0, l, 0), T(0, r, 0), T(1, r, 0), T(1, l, 0), k0.u, rgba(0x2358e0));
            b.layer = 1;
            for (int j = 0; j < 3; j++) {
                const float q0 = .1f + j * .25f, q1 = q0 + .11f, tip = q0 + .27f;
                for (float s : {-1.f, 1.f}) b.quad(T(q0, f.lat + s * f.w * .5f, 4), T(q1, f.lat + s * f.w * .5f, 4), T(tip, f.lat, 4), T(tip - .11f, f.lat, 4), k0.u, lit(j == 2 ? 0xffffff : 0x55e6ff));
            }
            for (float s : {-1.f, 1.f}) {
                const float e = f.lat + s * f.w;
                b.layer = 1;
                b.quad(T(0, e, 5), T(0, e - s * 16, 5), T(1, e - s * 16, 5), T(1, e, 5), k0.u, lit(0xffa83d));
                b.layer = 0;
                b.tri(S(k0, e), S(k1, e), T(1, e, 0), k0.r * s, rgba(0x1b43ae));
            }
            b.quad(S(k1, l), S(k1, r), T(1, r, 0), T(1, l, 0), k1.f, rgba(0x1a1642));
            b.layer = 1;
            b.quad(T(1, l, -26), T(1, r, -26), T(1, r, -4), T(1, l, -4), k1.f, lit(0xffa83d));
            b.layer = 0;
        }
    }

    void startLine() {
        const Sample k = t.at(0);
        const float W = k.half - Track::KERB;
        for (int r = 0; r < 2; r++)
            for (int c = 0; c < 16; c++) patch(r * 55.f, r * 55.f + 55, -W + 2 * W * c / 16, -W + 2 * W * (c + 1) / 16, (r + c) & 1 ? rgba(C_INK) : rgba(0xe9f2ff, GLOW), 2);
        for (int g = 0; g < MAX_CARS; g++) {  // the boxes on the grid
            const float a = -100 - 240.f * (g / 2) - (g & 1 ? 110 : 0), lat = g & 1 ? 330 : -330;
            const uint32_t c = lit(g & 1 ? right : left);
            patch(a - 14, a, lat - 80, lat + 80, c, 2);
            for (float s : {-80.f, 68.f}) patch(a - 150, a - 14, lat + s, lat + s + 12, c, 2);
        }
        // The gate over it, with an eclipse for a crown
        const Frame f = frame(k);
        for (float s : {-1.f, 1.f}) {
            const float y = s * (k.half + 110);
            obox(b, f, {-70, fminf(y - 60, y + 60), -170}, {70, fmaxf(y - 60, y + 60), 760}, rgba(CONCRETE));
            obox(b, f, {-46, fminf(y, y - s * 66), -60}, {46, fmaxf(y, y - s * 66), 700}, lit(s < 0 ? left : right));
            obox(b, f, {-100, fminf(y - s * 90, y + s * 110), 640}, {100, fmaxf(y - s * 90, y + s * 110), 720}, rgba(0x241e54));
        }
        obox(b, f, {-64, -k.half - 166, -190}, {64, k.half + 166, -72}, rgba(CONCRETE));  // the road rests on its sill
        obox(b, f, {-60, -k.half - 160, 720}, {60, k.half + 160, 930}, rgba(CONCRETE));
        for (float s : {-1.f, 1.f}) {
            const float x = s * 63;
            b.layer = 1;
            b.quad(f.at(x, -k.half - 160, 726), f.at(x, k.half + 160, 726), f.at(x, k.half + 160, 744), f.at(x, -k.half - 160, 744), f.f * s, lit(th.accent));
            b.quad(f.at(x, -k.half - 160, 908), f.at(x, k.half + 160, 908), f.at(x, k.half + 160, 926), f.at(x, -k.half - 160, 926), f.f * s, lit(th.accent));
            for (int r = 0; r < 2; r++)
                for (int c = 0; c < 12; c++)
                    if ((r + c) & 1) {
                        const float y0 = -k.half * .62f + k.half * 1.24f * c / 12, y1 = y0 + k.half * 1.24f / 12, z = 770 + r * 58.f;
                        b.quad(f.at(x, y0, z), f.at(x, y1, z), f.at(x, y1, z + 58), f.at(x, y0, z + 58), f.f * s, lit(0xe9f2ff));
                    }
            b.layer = 0;
        }
        const int N = 20;
        for (int i = 0; i < N; i++) {
            const float a0 = 2 * float(M_PI) * i / N, a1 = 2 * float(M_PI) * (i + 1) / N;
            auto Q = [&](float a, float r, float x) { return f.at(x, cosf(a) * r, 1090 + sinf(a) * r); };
            for (float s : {-1.f, 1.f}) {
                b.quad(Q(a0, 170, s * 20), Q(a1, 170, s * 20), Q(a1, 205, s * 20), Q(a0, 205, s * 20), f.f * s, lit(0xffe0b0));
                b.tri(f.at(s * 18, 0, 1090), Q(a0, 170, s * 18), Q(a1, 170, s * 18), f.f * s, rgba(0x06040e, GLOW));
            }
            b.quad(Q(a0, 205, -20), Q(a1, 205, -20), Q(a1, 205, 20), Q(a0, 205, 20), Q((a0 + a1) / 2, 1, 0) - f.at(0, 0, 1090), rgba(CONCRETE));
        }
    }

    // A backdoor: dark plates and green light, with a rail on either side
    void backdoor(const Cut& c) {
        const uint32_t dark = mix(th.road, 0x04140a, .6f), green = mix(0x5dff6a, dark, .4f);  // dim, to be found rather than seen
        constexpr float D = 40;
        // One length of rail. in: towards the driver
        auto rail = [&](V3 a, V3 z, V3 u, V3 in) {
            auto A = [&](float up, float d = 0) { return a + u * up + in * d; };
            auto Z = [&](float up, float d = 0) { return z + u * up + in * d; };
            b.quad(A(0), Z(0), Z(48), A(48), in, rgba(mix(dark, green, .12f)));
            b.quad(A(48), Z(48), Z(60), A(60), in, lit(green));
            b.quad(A(60), Z(60), Z(60, -8), A(60, -8), u, lit(green));
            b.quad(A(-D, -8), Z(-D, -8), Z(60, -8), A(60, -8), -in, rgba(mix(dark, green, .12f)));
            b.layer = 1;
            b.quad(A(1, 4), Z(1, 4), Z(1, 20), A(1, 20), u, lit(green));
            b.layer = 0;
        };
        for (int i = c.mouth[0].join; i < c.mouth[1].join; i++) {
            const Sample &k = c.sample[i], &q = c.sample[i + 1];
            const float W = k.half, V = q.half;
            b.quad(P(k, -W, 0), P(k, W, 0), P(q, V, 0), P(q, -V, 0), k.u, rgba(i & 1 ? dark : mix(dark, green, .07f)));
            b.quad(P(k, -W, -D), P(k, W, -D), P(q, V, -D), P(q, -V, -D), -k.u, rgba(mix(dark, 0, .3f)));
            for (float s : {-1.f, 1.f}) rail(P(k, s * W, 0), P(q, s * V, 0), k.u, k.r * -s);
            b.layer = 1;
            for (int j = 0; j < 3; j++) if ((i * 5 + j * 3) % 7 < 3) { const float y = -130.f + j * 110; b.quad(P(k, y, 1), P(k, y + 34, 1), lerp(P(k, y + 34, 1), P(q, y + 34, 1), .5f), lerp(P(k, y, 1), P(q, y, 1), .5f), k.u, lit(mix(green, dark, .45f))); }  // lines of code
            b.layer = 0;
        }
        for (const Cut::Mouth& m : c.mouth) {
            const V3 u = c.sample[m.join].u, o = V3() - w.origin;
            const int C = m.cols();
            for (int r = 0; r < Cut::Mouth::ROWS; r++) {
                for (int j = 0; j < C; j++) {
                    const V3 p[4] = {m.at(r, j) + o, m.at(r, j + 1) + o, m.at(r + 1, j + 1) + o, m.at(r + 1, j) + o};
                    b.quad(p[0], p[1], p[2], p[3], u, rgba(r & 1 ? dark : mix(dark, green, .07f)));
                    b.quad(p[0] - u * D, p[1] - u * D, p[2] - u * D, p[3] - u * D, -u, rgba(mix(dark, 0, .3f)));
                }
                const V3 across = norm(m.at(r, C) - m.at(r, 0));
                for (int j : {0, C}) {
                    const V3 a = m.at(r, j), z = m.at(r + 1, j), n = norm(cross(u, z - a));
                    rail(a + o, z + o, u, dot(n, across) * (j ? -1 : 1) > 0 ? n : -n);
                }
            }
        }
    }

    // Presses hang from a beam on two posts beside the road
    void gantry(const Hazard& z) {
        const Sample k = t.at(z.s);
        const Frame f = frame(k);
        const float l = -k.half - k.outL - 70, r = k.half + k.outR + 70;
        for (float s : {-1.f, 1.f}) {
            const float y = s < 0 ? l : r, in = s < 0 ? l + 100 : r - 100;
            obox(b, f, {-50, fminf(y, y - s * 48), -84}, {50, fmaxf(y, y - s * 48), 1160}, rgba(0x241e54));
            obox(b, f, {-54, y - s * 24 - 5, -40}, {54, y - s * 24 + 5, 1140}, lit(0xff6a2a));
            obox(b, f, {-46, fminf(y, in), -84}, {46, fmaxf(y, in), -50}, rgba(0x241e54));
        }
        obox(b, f, {-90, l - 30, 1150}, {90, r + 30, 1240}, rgba(CONCRETE));
        // A warning painted on the road
        for (int j = 0; j < 6; j++) {
            const float x0 = -z.len * .5f, x1 = z.len * .5f, y0 = -z.w + 2 * z.w * j / 6, y1 = y0 + z.w / 6;
            paint({{z.s + x0, z.lat + y0}, {z.s + x0, z.lat + y1}, {z.s + x1, z.lat + y1 + 40}, {z.s + x1, z.lat + y0 + 40}}, lit(mix(0xff6a2a, th.road, .45f)), 2);
        }
    }
    // The ring that the arms of a rotor reach to, painted on the road
    void dial(const Hazard& z) {
        const int N = 32;
        for (int j = 0; j < N; j++) {
            const float a = 2 * float(M_PI) * j / N, e = 2 * float(M_PI) * (j + .62f) / N, r0 = z.w + 18, r1 = z.w + 52;
            paint({{z.s + cosf(a) * r0, z.lat + sinf(a) * r0}, {z.s + cosf(a) * r1, z.lat + sinf(a) * r1}, {z.s + cosf(e) * r1, z.lat + sinf(e) * r1}, {z.s + cosf(e) * r0, z.lat + sinf(e) * r0}},
                  lit(mix(j & 1 ? 0xffd21f : 0xff7a1a, th.road, .3f)), 2);
        }
    }
    // The city's machines. Nobody sits in them: they are part of the grid, and run on two rails of light.
    // tow: what an engine or a tractor pulls. All of them look along x
    Mesh machine(Look look, bool tow) {
        const Build& z = BUILDS[look];
        const float L = z.len, W = z.w, H = z.h;
        const Frame f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        const uint32_t hull = rgba(0x2a245c), pale = rgba(0x3a3278), dark = rgba(0x1a1640), steel = rgba(0x4a4488);
        const uint32_t amber = lit(0xffa81f), lime = lit(0x9dff2e), white = lit(0xf2fcff), red = lit(0xff2a3c), blue = lit(0x2fb4ff);
        b.out.clear();
        b.begin(1);
        auto side = [&](float e, float x0, float z0, float x1, float z1, uint32_t c, float y) { b.quad({x0, e * y, z0}, {x1, e * y, z0}, {x1, e * y, z1}, {x0, e * y, z1}, {0, e, 0}, c); };
        auto face = [&](float x, float y0, float z0, float y1, float z1, uint32_t c) { b.quad({x, y0, z0}, {x, y1, z0}, {x, y1, z1}, {x, y0, z1}, {x < 0 ? -1.f : 1.f, 0, 0}, c); };
        auto rails = [&](float l) { for (float e : {-1.f, 1.f}) obox(b, f, {-l, e * W * .62f - 9, 6}, {l, e * W * .62f + 9, 20}, blue, 0, false); };
        auto tail = [&](float x, float z0, float z1) { b.layer = 1; for (float e : {-1.f, 1.f}) face(-x - 1.5f, fminf(e * W * .3f, e * W * .92f), z0, fmaxf(e * W * .3f, e * W * .92f), z1, red); b.layer = 0; };
        auto lamps = [&](float x, float z0, float z1) { b.layer = 1; for (float e : {-1.f, 1.f}) face(x + 1.5f, fminf(e * W * .35f, e * W * .92f), z0, fmaxf(e * W * .35f, e * W * .92f), z1, white); b.layer = 0; };
        auto hitch = [&] { obox(b, f, {L - 4, -12, 44}, {z.apart - L + 4, 12, 62}, steel); };
        if (look != LK_RAMP) rails(L * .95f);
        if (look == LK_TRAIN && !tow) {
            obox(b, f, {-L, -W, 26}, {L * .55f, W, H}, hull, pale);
            // The nose slopes back
            b.quad({L, -W, 26}, {L, W, 26}, {L, W, 80}, {L, -W, 80}, {1, 0, 0}, dark);
            b.quad({L, -W, 80}, {L, W, 80}, {L * .55f, W, H}, {L * .55f, -W, H}, {1, 0, 1}, pale);
            for (float e : {-1.f, 1.f}) { b.quad({L * .55f, e * W, 26}, {L, e * W, 26}, {L, e * W, 80}, {L * .55f, e * W, H}, {0, e, 0}, hull); }
            obox(b, f, {-L * .75f, -W * .45f, H}, {-L * .1f, W * .45f, H + 22}, dark, amber, false);
            b.layer = 1;
            for (float e : {-1.f, 1.f}) { side(e, -L, 66, L * .9f, 78, lime, W + 1); for (int j = 0; j < 4; j++) side(e, -L * .85f + j * 44, 100, -L * .85f + j * 44 + 24, H - 26, amber, W + 1); }
            b.layer = 0;
            lamps(L, 40, 66); tail(L, 40, 70);
        } else if (look == LK_TRAIN) {  // a flat wagon with cells of data on it
            obox(b, f, {-L, -W, 26}, {L, W, 58}, hull, dark);
            for (int j = 0; j < 3; j++)
                for (float e : {-1.f, 1.f}) {
                    const float x = -L + 12 + j * (2 * L - 12) / 3, y = e * W * .5f, q = (2 * L - 12) / 3 - 14, high = 58 + (j == 1 ? H - 58 : (H - 58) * .8f);
                    obox(b, f, {x, y - W * .42f, 58}, {x + q, y + W * .42f, high}, j == 1 ? lit(0xff7a1a) : lit(0x2fb4ff), white, false);
                    b.layer = 1;
                    side(e, x + 10, 74, x + q - 10, high - 16, rgba(0x1a1640), W * .92f + 1);
                    b.layer = 0;
                }
            b.layer = 1;
            for (float e : {-1.f, 1.f}) side(e, -L, 34, L, 48, lime, W + 1);
            b.layer = 0;
            tail(L, 32, 54); hitch();
        } else if (look == LK_RIG && !tow) {
            obox(b, f, {-L, -W * .8f, 26}, {L, W * .8f, 70}, dark);
            obox(b, f, {-L * .1f, -W, 60}, {L * .92f, W, H}, hull, pale);
            for (float e : {-1.f, 1.f}) {
                obox(b, f, {-L * .7f, e * W * .72f - 14, 70}, {-L * .5f, e * W * .72f + 14, H + 40}, steel, lit(0xff7a1a), false);  // exhausts
                b.layer = 1;
                side(e, 0, 76, L * .86f, 88, amber, W + 1); side(e, 0, H - 24, L * .86f, H - 12, amber, W + 1);
                b.layer = 0;
            }
            b.layer = 1;
            for (int j = 0; j < 5; j++) face(L * .92f + 1.5f, -W * .8f, 84 + j * 24.f, W * .8f, 96 + j * 24.f, j & 1 ? amber : white);
            b.layer = 0;
            lamps(L, 36, 62);
        } else if (look == LK_RIG) {  // a tank with something bright in it
            obox(b, f, {-L, -W * .8f, 26}, {L, W * .8f, 56}, dark);
            const int N = 10;
            const float R = (H - 56) * .5f, c = 56 + R;
            for (int j = 0; j < N; j++) {
                const float a0 = 2 * float(M_PI) * j / N, a1 = 2 * float(M_PI) * (j + 1) / N, k = W / R;
                auto Q = [&](float x, float a, float r) { return V3(x, cosf(a) * R * r * k, c + sinf(a) * R * r); };
                const V3 o(0, cosf(a0) + cosf(a1), sinf(a0) + sinf(a1));
                static constexpr float X[6] = {-1, -.62f, -.5f, .5f, .62f, 1};
                for (int i = 0; i < 5; i++) b.quad(Q(X[i] * L, a0, 1), Q(X[i + 1] * L, a0, 1), Q(X[i + 1] * L, a1, 1), Q(X[i] * L, a1, 1), o, i == 2 ? lit(j & 1 ? 0x7be01e : 0x9dff2e) : i & 1 ? steel : hull);
                for (float e : {-1.f, 1.f}) b.tri({e * L, 0, c}, Q(e * L, a0, 1), Q(e * L, a1, 1), {e, 0, 0}, j & 1 ? pale : hull);
            }
            tail(L, 30, 52); hitch();
            b.layer = 1;
            b.quad({-L - 1.5f, 0, c - 44}, {-L - 1.5f, 44, c}, {-L - 1.5f, 0, c + 44}, {-L - 1.5f, -44, c}, {-1, 0, 0}, amber);
            b.layer = 0;
        } else if (look == LK_RAMP) {
            constexpr float X[4] = {Hazard::UP, Hazard::FLAT, Hazard::KICK, Hazard::END};
            for (int j = 0; j < 3; j++) {
                const float x0 = X[j], x1 = X[j + 1], z0 = j ? Hazard::deck(x0) : 2, z1 = Hazard::deck(x1 - .1f);
                b.quad({x0, -W, z0}, {x1, -W, z1}, {x1, W, z1}, {x0, W, z0}, {0, 0, 1}, j == 1 ? pale : hull);
                for (float e : {-1.f, 1.f}) b.quad({x0, e * W, j ? 22.f : 1.f}, {x1, e * W, 22}, {x1, e * W, z1}, {x0, e * W, z0}, {0, e, 0}, dark);
                b.layer = 1;
                for (float e : {-1.f, 1.f}) {
                    b.quad({x0, e * (W - 16), z0}, {x1, e * (W - 16), z1}, {x1, e * W, z1}, {x0, e * W, z0}, {0, 0, 1}, j ? blue : lime);
                    b.quad({x0, e * (W + 1), fmaxf(z0 - 12, 1)}, {x1, e * (W + 1), z1 - 12}, {x1, e * (W + 1), z1}, {x0, e * (W + 1), z0}, {0, e, 0}, j ? blue : lime);
                }
                b.layer = 0;
            }
            b.layer = 2;
            for (int j = 0; j < 4; j++) {  // up here
                const float x = X[0] + 50 + j * 100.f;
                auto on = [&](float x, float y) { return V3(x, y, Hazard::deck(x)); };
                for (float e : {-1.f, 1.f}) b.quad(on(x + 46, 0), on(x + 78, 0), on(x + 26, e * 105), on(x - 6, e * 105), {0, 0, 1}, j & 1 ? white : amber);
            }
            b.layer = 1;
            for (float e : {-1.f, 1.f}) for (int j = 0; j < 5; j++) side(e, -40 + j * 78.f, 36, 4 + j * 78.f, 84, j & 1 ? amber : lit(0xff7a1a), W + 1);
            b.layer = 0;
            face(L, -W, 22, W, Hazard::LIP, hull);
            for (float e : {-1.f, 1.f}) obox(b, f, {-L * .3f, e * W * .7f - 12, 6}, {L * .96f, e * W * .7f + 12, 22}, blue, 0, false);
            lamps(L, 40, 74);
            b.layer = 1;
            for (int j = 0; j < 7; j++) b.quad({L + 1.5f, -W + 14 + j * 52.f, 100}, {L + 1.5f, -W + 40 + j * 52.f, 100}, {L + 1.5f, -W + 58 + j * 52.f, 136}, {L + 1.5f, -W + 32 + j * 52.f, 136}, {1, 0, 0}, amber);
            b.layer = 0;
        } else if (look == LK_SERVER) {  // a rack as high as a house
            obox(b, f, {-L, -W, 26}, {L, W, 64}, dark);
            for (int j = 0; j < 4; j++) {
                const float z0 = 64 + j * (H - 64) / 4, z1 = z0 + (H - 64) / 4 - 10, in = j == 3 ? 24 : 0;
                obox(b, f, {-L + in, -W + in, z0}, {L - in, W - in, z1}, j & 1 ? hull : pale, j == 3 ? pale : dark, false);
                b.layer = 1;
                for (float e : {-1.f, 1.f}) for (int i = 0; i < 6; i++) if ((i * 5 + j * 3) % 7) side(e, -L + 34 + i * 64, z0 + 14, -L + 74 + i * 64, z0 + 30, (i + j) % 3 == 0 ? amber : (i + j) % 3 == 1 ? lime : blue, W - in + 1);
                for (float e : {-1.f, 1.f}) for (int i = 0; i < 3; i++) face(e * (L - in + 1.5f), -W + 34 + i * 72.f, z0 + 14, -W + 84 + i * 72.f, z0 + 30, (i + j) & 1 ? amber : e < 0 ? red : white);
                b.layer = 0;
                obox(b, f, {-L + 30, -W + 30, z1}, {L - 30, W - 30, z1 + 10}, lime, 0, false);
            }
            obox(b, f, {-L * .5f, -8, H}, {-L * .5f + 16, 8, H + 110}, steel, red, false);
            lamps(L, 32, 58); tail(L, 32, 58);
        } else {  // a small one, with a beam that holds what it brings
            obox(b, f, {-L, -W, 26}, {L * .6f, W, H}, hull, pale);
            b.quad({L * .6f, -W, H}, {L * .6f, W, H}, {L, W * .8f, 60}, {L, -W * .8f, 60}, {1, 0, 1}, pale);
            b.quad({L, -W * .8f, 26}, {L, W * .8f, 26}, {L, W * .8f, 60}, {L, -W * .8f, 60}, {1, 0, 0}, dark);
            for (float e : {-1.f, 1.f}) { b.quad({L * .6f, e * W, 26}, {L, e * W * .8f, 26}, {L, e * W * .8f, 60}, {L * .6f, e * W, H}, {0, e, 0}, hull); b.layer = 1; side(e, -L, 56, L * .55f, 68, amber, W + 1); side(e, -L * .7f, 82, L * .2f, H - 14, lit(0xff4fa8), W + 1); b.layer = 0; }
            lamps(L, 34, 54); tail(L, 34, 60);
            for (float e : {-1.f, 1.f}) b.quad({-L, e * 26 - 4, 84}, {-L, e * 26 + 4, 84}, {-350, e * 8 + 3, 84}, {-350, e * 8 - 3, 84}, {0, 0, 1}, white);
            obox(b, f, {-L - 16, -36, 70}, {-L, 36, 98}, amber);
        }
        return w.pack.add(b, b.end());
    }
    void hazard(const Hazard& z) {
        if (z.kind == HZ_TANKER) { w.hazards.push_back({}); return; }
        const Frame f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        b.begin(1);
        if (z.kind == HZ_ROTOR) {  // a hub, and three arms with a weight at the end of each
            const int N = 10;
            auto Q = [&](int j, float r, float h) { const float a = 2 * float(M_PI) * j / N; return V3(cosf(a) * r, sinf(a) * r, h); };
            const float R = z.len, H = z.h;
            for (int j = 0; j < N; j++) {
                const V3 o = Q(j, 1, 0) + Q(j + 1, 1, 0);
                b.quad(Q(j, R, 0), Q(j + 1, R, 0), Q(j + 1, R, 22), Q(j, R, 22), o, lit(0xff7a1a));
                b.quad(Q(j, R, 22), Q(j + 1, R, 22), Q(j + 1, R * .8f, H + 60), Q(j, R * .8f, H + 60), o, rgba(j & 1 ? 0x2a245c : 0x3a2a6a));
                b.quad(Q(j, R * .8f, H + 60), Q(j + 1, R * .8f, H + 60), Q(j + 1, R * .62f, H + 74), Q(j, R * .62f, H + 74), o + V3(0, 0, 2), lit(0x9dff2e));
                b.tri({0, 0, H + 96}, Q(j, R * .62f, H + 74), Q(j + 1, R * .62f, H + 74), {0, 0, 1}, j & 1 ? lit(0xff4fa8) : rgba(0x241e54));
            }
            for (int j = 0; j < 3; j++) {
                const float a = 2 * float(M_PI) * j / 3, A = Hazard::ARM;
                const V3 x(cosf(a), sinf(a), 0), y(-sinf(a), cosf(a), 0);
                const Frame g{{0, 0, 0}, x, y, {0, 0, 1}};
                obox(b, g, {R * .7f, -A * .8f, 26}, {z.w - 60, A * .8f, H - 14}, rgba(0x241e54), rgba(0x3a3278));
                obox(b, g, {z.w - 110, -A * 1.5f, 14}, {z.w, A * 1.5f, H + 14}, rgba(0x3a2a6a), rgba(0x4a3a8a));
                b.layer = 1;
                b.quad(g.at(R * .7f, -9, H - 12), g.at(z.w - 112, -9, H - 12), g.at(z.w - 112, 9, H - 12), g.at(R * .7f, 9, H - 12), {0, 0, 1}, lit(0xff4fa8));
                for (float e : {-1.f, 1.f}) {
                    const float q = e * (A * .8f + 1.5f);
                    for (int i = 0; i < 5; i++) {  // warning stripes along it
                        const float x0 = R + 20 + (z.w - R - 160) * i / 5, x1 = x0 + (z.w - R - 160) * .11f;
                        b.quad(g.at(x0, q, 34), g.at(x1, q, 34), g.at(x1 + 24, q, H - 22), g.at(x0 + 24, q, H - 22), y * e, lit(i & 1 ? 0xffd21f : 0xff7a1a));
                    }
                    b.quad(g.at(z.w - 100, e * (A * 1.5f + 1.5f), 40), g.at(z.w - 10, e * (A * 1.5f + 1.5f), 40), g.at(z.w - 10, e * (A * 1.5f + 1.5f), H - 12), g.at(z.w - 100, e * (A * 1.5f + 1.5f), H - 12), y * e, lit(0xff3a4a));
                }
                b.quad(g.at(z.w + 1.5f, -A, 34), g.at(z.w + 1.5f, A, 34), g.at(z.w + 1.5f, A, H - 6), g.at(z.w + 1.5f, -A, H - 6), x, lit(0xffd21f));
                b.layer = 0;
            }
        } else if (z.kind == HZ_PRESS) {
            const float L = z.len * .5f, W = z.w;
            obox(b, f, {-L, -W, 14}, {L, W, 300}, rgba(0x2a245c), rgba(0x3a3278));
            obox(b, f, {-L - 14, -W - 14, 0}, {L + 14, W + 14, 34}, lit(0xff6a2a));
            obox(b, f, {-L * .4f, -W * .5f, 300}, {L * .4f, W * .5f, 1170}, rgba(CONCRETE));  // long enough to reach the beam when it is down
            for (float s : {-1.f, 1.f})
                {   // a skull of pixels: this one ends processes
                    b.layer = 1;
                    static const char* const SKULL[9] = {"..#######..", ".#########.", "###########", "##...#...##", "##...#...##", "#####.#####", ".#########.", "..#.#.#.#..", "..#.#.#.#.."};
                    const float p = 25;
                    b.quad({s * (L + 1), -W + 16, 46}, {s * (L + 1), W - 16, 46}, {s * (L + 1), W - 16, 288}, {s * (L + 1), -W + 16, 288}, {s, 0, 0}, lit(0x3a0a24));
                    b.layer = 2;
                    for (int j = 0; j < 9; j++)
                        for (int c = 0; c < 11; c++)
                            if (SKULL[j][c] == '#') { int e = c; while (e < 11 && SKULL[j][e] == '#') e++; b.quad({s * (L + 3), (c - 5.5f) * p, 280 - (j + 1) * p}, {s * (L + 3), (e - 5.5f) * p, 280 - (j + 1) * p}, {s * (L + 3), (e - 5.5f) * p, 280 - j * p}, {s * (L + 3), (c - 5.5f) * p, 280 - j * p}, {s, 0, 0}, lit(j > 6 ? 0xffd21f : 0xff6a2a)); c = e; }
                    b.layer = 0;
                }
        } else if (z.kind == HZ_FIREWALL) {  // two emitters and a beam between them. The light itself moves, see render.cpp
            const Sample k = t.at(z.s);
            const float Y = k.half + 40;
            for (float s : {-1.f, 1.f}) {
                const float y = s * Y;
                obox(b, f, {-60, y - 44, -160}, {60, y + 44, 470}, rgba(0x2a1230), rgba(0x4a2048));
                b.layer = 1;
                for (float x : {-1.f, 1.f})
                    for (int j = 0; j < 5; j++) b.quad({x * 62, y - 30, 40 + j * 84.f}, {x * 62, y + 30, 40 + j * 84.f}, {x * 62, y + 30, 92 + j * 84.f}, {x * 62, y - 30, 92 + j * 84.f}, {x, 0, 0}, lit(j & 1 ? 0xffa83d : 0xff3a4a));
                b.layer = 0;
            }
            obox(b, f, {-40, -Y, 400}, {40, Y, 460}, rgba(0x2a1230), rgba(0x4a2048));
            for (float x : {-1.f, 1.f}) {
                b.layer = 1;
                b.quad({x * 42, -Y, 404}, {x * 42, Y, 404}, {x * 42, Y, 416}, {x * 42, -Y, 416}, {x, 0, 0}, lit(0xff3a4a));
                for (int j = 0; j < 9; j++) {  // a padlock, then chevrons that point at the road
                    const float y = (j - 4) * 170.f;
                    if (j == 4) {
                        b.quad({x * 44, -46, 418}, {x * 44, 46, 418}, {x * 44, 46, 498}, {x * 44, -46, 498}, {x, 0, 0}, lit(0xffd21f));
                        for (float e : {-1.f, 1.f}) b.quad({x * 44, e * 20, 498}, {x * 44, e * 34, 498}, {x * 44, e * 34, 546}, {x * 44, e * 20, 546}, {x, 0, 0}, lit(0xffd21f));
                        b.quad({x * 44, -34, 540}, {x * 44, 34, 540}, {x * 44, 34, 556}, {x * 44, -34, 556}, {x, 0, 0}, lit(0xffd21f));
                        b.layer = 2;
                        b.quad({x * 46, -9, 440}, {x * 46, 9, 440}, {x * 46, 9, 474}, {x * 46, -9, 474}, {x, 0, 0}, rgba(0x2a1230)); b.layer = 1;
                    } else b.tri({x * 43, y - 30, 452}, {x * 43, y + 30, 452}, {x * 43, y, 422}, {x, 0, 0}, lit(0xff6a2a));
                }
                b.layer = 0;
            }
        } else if (z.kind == HZ_WORM) {  // one virus cell: a faceted ball with a spike at every corner
            const float g = 1.618f;
            const V3 V[12] = {{-1, g, 0}, {1, g, 0}, {-1, -g, 0}, {1, -g, 0}, {0, -1, g}, {0, 1, g}, {0, -1, -g}, {0, 1, -g}, {g, 0, -1}, {g, 0, 1}, {-g, 0, -1}, {-g, 0, 1}};
            static const uint8_t F[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8}, {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
            const V3 c(0, 0, 84);
            for (int j = 0; j < 20; j++) {
                const V3 p = V[F[j][0]] * 29, q = V[F[j][1]] * 29, r = V[F[j][2]] * 29, m = (p + q + r) * (1 / 3.f);
                b.tri(c + p, c + q, c + r, m, rgba(j % 3 ? 0x1c4a2c : 0x2a1a4a));
                b.layer = 1;
                b.tri(c + lerp(m, p, .52f) * 1.04f, c + lerp(m, q, .52f) * 1.04f, c + lerp(m, r, .52f) * 1.04f, m, lit(j % 4 ? 0x5dff6a : 0xff4fa8));
                b.layer = 0;
            }
            for (const V3& v : V) {
                const V3 n = norm(v), x = norm(cross(n, fabsf(n.z) < .8f ? V3(0, 0, 1) : V3(1, 0, 0))), y = cross(n, x);
                for (int j = 0; j < 3; j++) {
                    const float a = 2.0944f * j, e = a + 2.0944f;
                    const V3 p = c + n * 50 + (x * cosf(a) + y * sinf(a)) * 9, q = c + n * 50 + (x * cosf(e) + y * sinf(e)) * 9;
                    b.tri(p, q, c + n * 92, p + q - c * 2 - n * 100, lit(0xc8ff5a));
                }
            }
        } else if (z.kind == HZ_POPUP) {  // a window of the system, standing in its slot
            const float W = z.w, H = z.h, X = z.len * .5f;
            obox(b, f, {-X, -W, -30}, {X, W, H}, rgba(0x241e54), rgba(0x5a54a0));
            for (float s : {-1.f, 1.f}) {
                const float x = s * (X + 1);
                auto R = [&](float y0, float z0, float y1, float z1, uint32_t c, float o = 0) { b.layer = int16_t(1 + o); b.quad({x + s * o, y0, z0}, {x + s * o, y1, z0}, {x + s * o, y1, z1}, {x + s * o, y0, z1}, {s, 0, 0}, c); };
                R(-W + 6, 6, W - 6, H - 52, lit(0x140a24)); R(-W + 6, H - 48, W - 6, H - 6, lit(0xff3a4a));
                const float cx = s < 0 ? W - 32 : -W + 32;  // the cross is at the right of whoever looks at it
                R(cx - 18, H - 44, cx + 18, H - 10, lit(0xf2fcff), 1);
                b.layer = 3;
                for (float e : {-1.f, 1.f}) b.quad({x + s * 2, cx - 12 * e - 4, H - 39}, {x + s * 2, cx - 12 * e + 4, H - 39}, {x + s * 2, cx + 12 * e + 4, H - 15}, {x + s * 2, cx + 12 * e - 4, H - 15}, {s, 0, 0}, lit(0xc01028));
                const float tx = s < 0 ? -W + 84 : W - 84;  // a warning sign, lines of text and two buttons
                b.layer = 2;
                b.tri({x + s, tx - 56, 84}, {x + s, tx + 56, 84}, {x + s, tx, 188}, {s, 0, 0}, lit(0xffd21f));
                R(tx - 6, 112, tx + 6, 156, lit(0x140a24), 2); R(tx - 6, 94, tx + 6, 106, lit(0x140a24), 2);
                const float dir = s < 0 ? 1.f : -1.f, lx = tx + dir * 84;
                for (int j = 0; j < 4; j++) { const float l = (j == 3 ? .5f : j & 1 ? .8f : 1) * (W * 2 - 210); R(fminf(lx, lx + dir * l), 172 - j * 26.f, fmaxf(lx, lx + dir * l), 184 - j * 26.f, lit(j ? 0xb79bff : 0xff6a78), 1); }
                for (int j = 0; j < 2; j++) { const float bx = dir * (20 + j * 118.f); R(fminf(bx, bx + dir * 98), 24, fmaxf(bx, bx + dir * 98), 58, lit(j ? 0x55e6ff : 0xff4fa8), 1); }
                b.layer = 0;
            }
        } else if (z.kind == HZ_CORRUPT) {  // jammers at the corners. The broken ground between them flickers, see render.cpp
            for (float x : {0.f, z.len})
                for (float s : {-1.f, 1.f}) {
                    const Sample k = t.at(z.s + x);
                    const V3 o = t.surface(k, z.lat + s * (z.w + 14)) - t.surface(t.at(z.s), z.lat);
                    const Sample h = t.at(z.s);
                    const Frame g{{dot(o, h.f), dot(o, h.r), dot(o, h.u)}, f.f, f.r, f.u};
                    obox(b, g, {-13, -13, -20}, {13, 13, 26}, rgba(0x241e54));
                    obox(b, g, {-9, -9, 26}, {9, 9, 44}, lit(0x5dff6a));
                }
        } else if (z.kind == HZ_TROJAN) {  // drawn like a Mystery Box: only the plate below gives it away
            for (int j = 0; j < 4; j++) {
                const float a = 1.5708f * j, e = a + 1.0f;
                b.quad({cosf(a) * 46, sinf(a) * 46, 5}, {cosf(e) * 46, sinf(e) * 46, 5}, {cosf(e) * 62, sinf(e) * 62, 5}, {cosf(a) * 62, sinf(a) * 62, 5}, {0, 0, 1}, lit(0xff3a4a));
            }
        } else {  // a logic bomb: a core of plasma between two plates, with spikes
            const int N = 10;
            const float R = z.len;
            for (int j = 0; j < N; j++) {
                const float a0 = 2 * float(M_PI) * j / N, a1 = 2 * float(M_PI) * (j + 1) / N;
                auto Q = [&](float a, float r, float h) { return V3(cosf(a) * r, sinf(a) * r, h); };
                const V3 o = Q((a0 + a1) / 2, 1, 0);
                b.quad(Q(a0, R, 12), Q(a1, R, 12), Q(a1, R, 60), Q(a0, R, 60), o, rgba(j & 1 ? 0x241e54 : 0x3a2a6a));
                b.quad(Q(a0, R * .7f, 60), Q(a1, R * .7f, 60), Q(a1, R * .7f, 190), Q(a0, R * .7f, 190), o, lit(j & 1 ? 0xff4fa8 : 0xffa83d));
                b.quad(Q(a0, R, 190), Q(a1, R, 190), Q(a1, R, 236), Q(a0, R, 236), o, rgba(j & 1 ? 0x3a2a6a : 0x241e54));
                b.tri({0, 0, 236}, Q(a0, R, 236), Q(a1, R, 236), {0, 0, 1}, rgba(CONCRETE));
                b.quad(Q(a0, R, 60), Q(a1, R, 60), Q(a1, R * .7f, 60), Q(a0, R * .7f, 60), {0, 0, 1}, rgba(CONCRETE));
                b.quad(Q(a0, R, 190), Q(a1, R, 190), Q(a1, R * .7f, 190), Q(a0, R * .7f, 190), {0, 0, -1}, rgba(CONCRETE));
                if (j & 1) { const V3 q = Q((a0 + a1) / 2, R * 1.5f, 125); b.tri(Q(a0, R * .7f, 90), Q(a1, R * .7f, 90), q, {0, 0, -1}, rgba(0x3a0a24)); b.tri(Q(a0, R * .7f, 160), Q(a1, R * .7f, 160), q, {0, 0, 1}, lit(0xff3a4a)); b.tri(Q(a0, R * .7f, 90), Q(a0, R * .7f, 160), q, Q(a0 - 1.2f, 1, 0), rgba(0x5a1a3a)); b.tri(Q(a1, R * .7f, 90), Q(a1, R * .7f, 160), q, Q(a1 + 1.2f, 1, 0), rgba(0x5a1a3a)); }
                b.layer = 1;
                if (j % 5 == 0) b.quad(Q(a0, R + 1, 20), Q(a1, R + 1, 20), Q(a1, R + 1, 226), Q(a0, R + 1, 226), o, lit(0xe9fbff));
                b.layer = 0;
            }
        }
        w.hazards.push_back(w.pack.add(b, b.end()));
    }

    // What stands round the track depends on where it is
    void building(V3 o, float size, float high, float base, Rnd& rnd, int kind) {
        const float a = rnd() * 6.28f;
        const bool square = kind == 0 || kind == 3;
        const Frame f{o, square ? V3(1, 0, 0) : V3(cosf(a), sinf(a), 0), square ? V3(0, 1, 0) : V3(-sinf(a), cosf(a), 0), {0, 0, 1}};
        const uint32_t neon = rnd() < .5f ? left : rnd() < .7f ? right : th.accent, dark = mix(CONCRETE, rnd() < .5f ? th.cold : th.warm, .1f + .14f * rnd()), pale = mix(dark, 0xffffff, .06f);
        const float s = size;
        // They stand on the ground or on each other, so nobody sees their undersides
        auto tower = [](MeshBuilder& b, const Frame& f, V3 lo, V3 hi, uint32_t col, uint32_t top = 0) { obox(b, f, lo, hi, col, top, false); };
        if (kind == 0) {  // towers of the dead city, with slits of light
            const float d = s * (.6f + .6f * rnd());
            tower(b, f, {-s, -d, base}, {s, d, high}, rgba(dark), rgba(pale));
            float roof = high;
            if (rnd() < .6f) { roof += s * (.5f + rnd()); tower(b, f, {-s * .6f, -d * .6f, high}, {s * .5f, d * .6f, roof}, rgba(pale), rgba(dark)); }
            const int slits = 1 + int(rnd() * 3);
            for (int i = 0; i < slits; i++) {
                const float y = -d * .8f + d * 1.5f * rnd(), x = -s * .8f + s * 1.5f * rnd(), top = high - s * rnd(), w0 = 10 + 14 * rnd(), low = fmaxf(base, high - 5200);
                b.layer = int16_t(1 + i);
                for (float q : {-1.f, 1.f}) {
                    b.quad(f.at(q * (s + 3), y, low), f.at(q * (s + 3), y + w0, low), f.at(q * (s + 3), y + w0, top), f.at(q * (s + 3), y, top), f.f * q, lit(mix(neon, dark, .15f + .4f * rnd())));
                    b.quad(f.at(x, q * (d + 3), low), f.at(x + w0, q * (d + 3), low), f.at(x + w0, q * (d + 3), top), f.at(x, q * (d + 3), top), f.r * q, lit(mix(neon, dark, .15f + .4f * rnd())));
                }
            }
            for (int i = 0; i < 7; i++) {  // lit floors
                b.layer = int16_t(4 + i);
                const float z = lerpf(fmaxf(base, high - 4200), high - 60, rnd()), x0 = -s + s * 1.4f * rnd(), x1 = x0 + s * (.2f + .5f * rnd()), q = rnd() < .5f ? -1 : 1;
                if (rnd() < .5f) b.quad(f.at(x0, q * (d + 4), z), f.at(fminf(x1, s), q * (d + 4), z), f.at(fminf(x1, s), q * (d + 4), z + 26), f.at(x0, q * (d + 4), z + 26), f.r * q, lit(mix(th.accent, dark, .3f + .4f * rnd())));
                else b.quad(f.at(q * (s + 4), -d * .8f, z), f.at(q * (s + 4), -d * .8f + d * rnd() * 1.5f, z), f.at(q * (s + 4), -d * .8f + d * .8f, z + 26), f.at(q * (s + 4), -d * .8f, z + 26), f.f * q, lit(mix(neon, dark, .4f)));
            }
            b.layer = 0;
            if (rnd() < .35f) { tower(b, f, {-9, -9, roof}, {9, 9, roof + 700}, rgba(dark)); obox(b, f, {-14, -14, roof + 700}, {14, 14, roof + 740}, lit(0xff3a4a)); }
        } else if (kind == 1) {  // solar sails over the harbour
            tower(b, f, {-40, -14, base}, {40, 14, high + 900}, rgba(dark));
            for (float q : {-1.f, 1.f}) {
                const V3 foot = f.at(q * 38, 0, high * .1f), top = f.at(q * 38, 0, high + 890), out = f.at(q * (s * 1.5f), s * .25f, high * .1f + 250);
                b.tri(foot, top, out, f.r, lit(mix(neon, dark, .78f)));
                b.tri(foot, top, out, -f.r, lit(mix(neon, dark, .78f)));
                const V3 e = norm(out - top) * 1.f, side = norm(cross(e, f.r)) * 16;
                for (float z : {1.f, -1.f}) b.quad(top, out, out + side, top + side, f.r * z, lit(neon));
            }
        } else if (kind == 2) {  // mesas, with their layers traced in light
            const int N = 7;
            float r[4] = {s * 1.9f, s * 1.45f, s * 1.1f, s * .8f}, z[4] = {base, lerpf(base, high, .55f), lerpf(base, high, .8f), high};
            float j[N];
            for (float& x : j) x = .75f + .5f * rnd();
            for (int k = 0; k < 3; k++)
                for (int i = 0; i < N; i++) {
                    auto Q = [&](int c, int l) { const float an = 6.2832f * c / N; return f.at(cosf(an) * r[l] * j[c % N], sinf(an) * r[l] * j[c % N], z[l]); };
                    const V3 m = (Q(i, k) + Q(i + 1, k)) * .5f - f.at(0, 0, z[k]);
                    b.quad(Q(i, k), Q(i + 1, k), Q(i + 1, k + 1), Q(i, k + 1), m, rgba(mix(dark, th.warm, .1f + .08f * (i & 1))));
                    const V3 u(0, 0, 14), g = norm(m) * 5;
                    b.layer = 1;
                    if (k) b.quad(Q(i, k) + g, Q(i + 1, k) + g, Q(i + 1, k) + g + u, Q(i, k) + g + u, m, lit(mix(neon, dark, .25f)));
                    b.layer = 0;
                    if (k == 2) b.tri(f.at(0, 0, high), Q(i, 3), Q(i + 1, 3), {0, 0, 1}, rgba(pale));
                }
        } else if (kind == 3) {  // the foundry's stacks
            const int N = 8;
            const float R = s * .5f;
            for (int i = 0; i < N; i++) {
                const float a0 = 6.2832f * i / N, a1 = 6.2832f * (i + 1) / N;
                auto Q = [&](float an, float r, float z) { return f.at(cosf(an) * r, sinf(an) * r, z); };
                const V3 m = Q((a0 + a1) / 2, 1, 0) - f.o;
                b.quad(Q(a0, R * 1.3f, base), Q(a1, R * 1.3f, base), Q(a1, R, high), Q(a0, R, high), m, rgba(i & 1 ? dark : pale));
                b.layer = 1;
                b.quad(Q(a0, R * 1.02f, high - 60), Q(a1, R * 1.02f, high - 60), Q(a1, R * 1.02f, high), Q(a0, R * 1.02f, high), m, lit(0xff6a2a));
                b.tri(f.at(0, 0, high - 4), Q(a0, R, high - 4), Q(a1, R, high - 4), {0, 0, 1}, lit(0xffd27a));
                for (float q : {.45f, .7f}) { const float z = lerpf(base, high, q); b.quad(Q(a0, R * 1.32f, z), Q(a1, R * 1.32f, z), Q(a1, R * 1.32f, z + 20), Q(a0, R * 1.32f, z + 20), m, lit(mix(neon, dark, .4f))); }
                b.layer = 0;
            }
            tower(b, f, {-s, -s * .8f, base}, {s, s * .8f, base + (high - base) * .5f}, rgba(dark), rgba(pale));
        } else if (kind == 4) {  // broken slabs, leaning
            Frame g = f;
            const float tip = (rnd() - .5f) * .7f;
            g.u = norm(V3(0, 0, 1) + f.r * tip);
            g.r = cross(g.u, g.f);
            tower(b, g, {-s * .7f, -s * .22f, base - 600}, {s * .7f, s * .22f, high}, rgba(dark), lit(mix(neon, dark, .3f)));
            for (int i = 0; i < 4; i++) {
                const float z = high - 200 - 420.f * i * (.6f + rnd()), x0 = -s * .6f + s * .5f * rnd();
                b.layer = 1;
                for (float q : {-1.f, 1.f}) b.quad(g.at(x0, q * (s * .22f + 4), z), g.at(x0 + s * .5f, q * (s * .22f + 4), z), g.at(x0 + s * .5f, q * (s * .22f + 4), z + 18), g.at(x0, q * (s * .22f + 4), z + 18), g.r * q, lit(mix(neon, dark, .45f)));
                b.layer = 0;
            }
        } else {  // splinters that stand in the grid
            const float h = high + 1200 * rnd(), l = s * (1 + rnd());
            const V3 top = f.at(0, 0, h + l), low = f.at(0, 0, base), c[4] = {f.at(s * .5f, 0, h), f.at(0, s * .4f, h), f.at(-s * .5f, 0, h), f.at(0, -s * .4f, h)};
            for (int i = 0; i < 4; i++) {
                const V3 m = c[i] + c[(i + 1) & 3] - f.at(0, 0, h) * 2;
                b.tri(c[i], c[(i + 1) & 3], top, m, rgba(i & 1 ? dark : mix(dark, th.warm, .3f)));
                b.tri(c[i], c[(i + 1) & 3], low, m, rgba(i & 1 ? mix(dark, 0, .3f) : dark));
                const V3 e = norm(m) * 5, z(0, 0, 16);
                b.layer = 1;
                b.quad(c[i] + e, c[(i + 1) & 3] + e, c[(i + 1) & 3] + e + z, c[i] + e + z, m, lit(neon));
                b.layer = 0;
            }
        }
    }

    void surroundings() {
        Rnd rnd{uint32_t(t.id * 977 + 5)};
        static const uint8_t KIND[NUM_TRACKS] = {0, 1, 2, 0, 3, 4, 0, 5};
        const float M = 9000, CELL = 7000;
        struct Lot { V3 p; float size, high; int cell; };
        std::vector<Lot> lots;
        const float WIDE = KIND[t.id] == 2 ? 2.2f : 1.4f;  // mesas spread out at the foot
        const int want = 36 + th.city * 20;
        for (int tries = 0; tries < want * 6 && int(lots.size()) < want; tries++) {
            V3 p(lerpf(t.lo.x - M, t.hi.x + M, rnd()), lerpf(t.lo.y - M, t.hi.y + M, rnd()), 0);
            const float size = 420 + 620 * rnd();
            float near = 1e18f, level = 0;
            for (int i = 0; i < n; i += 2) {
                const V3 d = ::flat(t.sample[i].pos) - p;
                const float q = dot(d, d);
                if (q < near) { near = q; level = t.sample[i].pos.z; }
            }
            for (const Cut& c : t.cuts) for (const Sample& k : c.sample) { const V3 d = ::flat(k.pos) - p; near = fminf(near, dot(d, d)); }
            near = sqrtf(near);
            const float room = near - size * 2 - 1500;
            if (room < 0) continue;
            bool taken = false;
            for (const Lot& l : lots) taken |= len(l.p + ::flat(w.origin) - p) < (l.size + size) * WIDE + 200;
            if (taken) continue;
            const float high = level - w.origin.z + (room < 1800 ? 300.f : 900.f) + 3300 * rnd() * rnd() * clampf(room / 3500, .25f, 1);
            const int cx = int((p.x - t.lo.x + M) / CELL), cy = int((p.y - t.lo.y + M) / CELL);
            lots.push_back({{p.x - w.origin.x, p.y - w.origin.y, 0}, size, high, cy * 32 + cx});
        }
        for (int c = 0; c < 32 * 32; c++) {
            bool any = false;
            V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
            b.out.clear();
            b.begin(1);
            for (const Lot& l : lots)
                if (l.cell == c) { any = true; building(l.p, l.size, l.high, ground, rnd, KIND[t.id]); }
            if (!any) continue;
            for (const SV& p : b.out) { lo = {fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z)}; hi = {fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z)}; }
            w.city.push_back({(lo + hi) * .5f + w.origin, len(hi - lo) * .5f, w.pack.add(b, b.end())});
        }
        // Far below: the grid
        b.out.clear();
        b.begin(1);
        const uint32_t far = mix(0x02030a, th.cold, .13f), line = mix(th.cold, th.left, .35f);
        const float G = 30000, STEP = 2500;
        for (float x = -G; x <= G; x += STEP)
            for (int j = 0; j < 8; j++) {
                const float y0 = -G + 2 * G * j / 8, y1 = y0 + 2 * G / 8;
                auto fadeAt = [&](float y) { return mix(line, far, clampf(sqrtf(x * x + y * y) / 24000, .1f, 1)); };
                const float W = 26;
                b.fade({x - W, y0, ground}, {x + W, y0, ground}, {x + W, y1, ground}, {x - W, y1, ground}, {0, 0, 1}, fadeAt(y0), fadeAt(y1));
                b.layer = 1;
                b.fade({y0, x - W, ground}, {y0, x + W, ground}, {y1, x + W, ground}, {y1, x - W, ground}, {0, 0, 1}, fadeAt(y0), fadeAt(y1));
                b.layer = 0;
            }
        w.ground = w.pack.add(b, b.end());
    }
};
}  // namespace

void buildWorld(const Track& t, World& w) {
    w = World();
    w.origin = {(t.lo.x + t.hi.x) / 2, (t.lo.y + t.hi.y) / 2, t.lo.z};
    Builder k(t, w);
    MeshBuilder& b = k.b;
    constexpr int LONG = 12;  // samples to a chunk
    for (int from = 0; from < t.n(); from += LONG) {
        b.out.clear();
        b.begin(1);
        const int to = std::min(from + LONG, t.n());
        V3 c;
        for (int i = from; i < to; i++) { k.segment(i); c += t.sample[i].pos * (1.f / (to - from)); }
        for (const Feature& f : t.features) { const int i = int(f.s / t.length * t.n()); if (i >= from && i < to) k.furniture(f); }
        for (const Hazard& z : t.hazards) { const int i = int(z.s / t.length * t.n()); if (i >= from && i < to) { if (z.kind == HZ_PRESS) k.gantry(z); if (z.kind == HZ_ROTOR) k.dial(z); } }
        if (from == 0) k.startLine();
        const Mesh m = b.end();
        if (!m.count) continue;
        float r = 0;
        for (const SV& p : b.out) r = fmaxf(r, len(V3(p.x, p.y, p.z) + w.origin - c));
        w.road.push_back({c, r, w.pack.add(b, m)});
    }
    for (const Cut& c : t.cuts) {
        b.out.clear();
        b.begin(1);
        k.backdoor(c);
        const V3 mid = c.sample[c.sample.size() / 2].pos;
        w.road.push_back({mid, c.length * .6f + 400, w.pack.add(b, b.end())});
    }
    for (const Hazard& z : t.hazards) { b.out.clear(); k.hazard(z); }
    for (int look = 0; look < NUM_LOOKS; look++) for (int tow = 0; tow < 2; tow++) if (!tow || BUILDS[look].parts > 1) w.traffic[look][tow] = k.machine(Look(look), tow);
    k.surroundings();
    b.begin(4);
    buildSky(b, THEMES[t.id]);
    w.sky = w.pack.add(b, b.endReversed());
}
