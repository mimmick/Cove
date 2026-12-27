#include "world.h"
#include <algorithm>

Mesh Pack::add(const MeshBuilder& b, const Mesh& m, bool still) {
    Mesh o = m;
    o.first = int(index.size());
    o.base = room(m.count);
    size_t slots = 64;
    while (slots < size_t(m.count) * 2) slots *= 2;
    std::vector<int32_t> slot(slots, -1);
    index.reserve(index.size() + m.count);
    for (int c = 0; c < m.count; c++) {
        SV p = b.out[m.first + c];
        if (p.nw == 127) p.nx = p.ny = p.nz = 0;  // always fully lit, so it does not matter where it faces
        else if (still) {  // as VS3 in render.cpp does
            const float d = floorf(fmaxf(dot(V3(p.nx, p.ny, p.nz) * (1 / 127.f), SUN), 0) * 4 + .5f) * .25f;
            p.nx = p.ny = p.nz = 0;
            p.nw = int8_t(lrintf(d * 126));  // 127 is kept for what glows
        }
        uint32_t w[5], h = 2166136261u;
        memcpy(w, &p, sizeof w);
        for (uint32_t k : w) h = (h ^ k) * 16777619u, h ^= h >> 15;
        size_t i = h & (slots - 1);
        while (slot[i] >= 0 && memcmp(&points[slot[i]], &p, sizeof p)) i = (i + 1) & (slots - 1);
        if (slot[i] < 0) { slot[i] = int32_t(points.size()); points.push_back(p); }
        index.push_back(uint16_t(slot[i] - o.base));
    }
    if (still || !m.count || !(b.out[m.first].ox | b.out[m.first].oy | b.out[m.first].oz)) return o;
    // The outline only needs to know where a corner is and which way is outwards
    o.inkFirst = int(index.size());
    o.inkBase = room(m.ink);
    const size_t from = points.size();
    for (int c = 0; c < m.ink; c++) {
        const SV& q = b.out[m.first + c];
        const SV p{q.x, q.y, q.z, 0, 0, 0, 0, 0, 0, q.ox, q.oy, q.oz, 0};
        size_t i = from;
        while (i < points.size() && memcmp(&points[i], &p, sizeof p)) i++;
        if (i == points.size()) points.push_back(p);
        index.push_back(uint16_t(i - o.inkBase));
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
        for (int i = 0; i < 5; i++) {
            const float t = i * float(M_PI) * .4f, q = t + float(M_PI) * .4f;
            const V3 d = r * cosf(t) + u * sinf(t), e = r * cosf(q) + u * sinf(q);
            b.quad(o + d * .5f, o + e * .5f, o + e, o + d, -o, rgba(c, GLOW));
        }
    };
    for (int i = 0; i < 18; i++) {
        float az = i * 360.f / 18 + 9 * rnd(), el = 20 + 8 * rnd();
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
    const bool further = th.sky >= 4;  // the last two cups lie further out: the black sun is small there, and other things hang in the same sky
    if (th.sky != 1) {  // The eclipse: a thin burning rim round nothing
        const int N = further ? 24 : 48;
        const float EL = further ? 30 : th.sky == 3 ? 38 : 19, S = further ? 3.4f : th.sky == 3 ? 21 : 11;
        for (int i = 0; i < N; i++) {
            const float t = 2 * float(M_PI) * i / N, q = 2 * float(M_PI) * (i + 1) / N;
            auto ring = [&](float r0, float r1, uint32_t in, uint32_t out) {
                patch(further ? 150.f : 90.f, EL, V3(cosf(t), sinf(t), 0) * r0, V3(cosf(q), sinf(q), 0) * r0, V3(cosf(q), sinf(q), 0) * r1, V3(cosf(t), sinf(t), 0) * r1, in, out, R - 60);
            };
            const float low = .5f - .5f * sinf((t + q) / 2);  // hottest at the bottom
            ring(S * 1.03f, S * 1.55f, mix(0x33122c, 0x7a2434, low), 0x190d28);
            ring(.01f, S, 0x020208, 0x04030c);
            ring(S, S * (1.02f + .05f * low), mix(0xb84a38, 0xffe0b0, low), mix(0x8a2a38, 0xff8a3c, low));
        }
    }

    if (further) {
        // Clouds that somebody has drawn with far too few pixels
        for (int i = 0; i < 13; i++) {
            const float az = i * 360.f / 13 + 14 * rnd(), el = 15 + 17 * rnd(), s = 1.1f + .9f * rnd();
            const uint32_t h = mix(mix(th.cold, th.warm, warmth(az)), th.zenith, .30f), low = mix(h, th.warm, .3f), top = mix(h, 0xffffff, .16f);
            for (int j = 0; j < 3; j++) {
                const float w = s * (6.5f - 1.8f * j) * (.8f + .4f * rnd()), x = s * (rnd() - .5f) * 3, y = j * s * 1.25f;
                patch(az, el, {x - w, y, 0}, {x + w, y, 0}, {x + w, y + s * 1.3f, 0}, {x - w, y + s * 1.3f, 0}, mix(low, top, j / 3.f), mix(low, top, (j + 1) / 3.f), R - 62);
            }
        }
        const float AZ = 90;
        if (th.sky == 4) {  // The gates to the next levels, one behind the other
            for (int g = 0; g < 5; g++) {
                const float r1 = 26.f - g * 4.9f, r0 = r1 - 1.5f + g * .16f, x = g * 1.3f, y = 27 + g * 1.7f;
                const uint32_t c = mix(mix(th.left, th.right, g / 4.f), mix(th.warm, th.zenith, .5f), .62f - g * .13f);
                for (int k = 0; k < 6; k++) {
                    const float a = (k + .5f + g * .12f) * float(M_PI) / 3, e = a + float(M_PI) / 3, m = a + (e - a) * (k % 2 ? .82f : 1);
                    auto P = [&](float t, float r) { return V3(x + cosf(t) * r, y + sinf(t) * r * .92f, 0); };
                    patch(AZ, 0, P(a, r0), P(m, r0), P(m, r1), P(a, r1), c, mix(c, 0xffffff, .12f), R - 66 - g);
                }
            }
            for (int k = 0; k < 4; k++) { const float t = k * float(M_PI) / 2, q = t + float(M_PI) / 2; patch(AZ, 0, {6.4f, 34.6f, 0}, V3(6.4f, 34.6f, 0) + V3(cosf(t), sinf(t), 0) * 2.f, V3(6.4f, 34.6f, 0) + V3(cosf(q), sinf(q), 0) * 2.f, {6.4f, 34.6f, 0}, 0xf2fcff, th.accent, R - 74); }
        } else {  // The core of the game: a cut stone as large as a moon, with its circuits lit
            static constexpr float V[7][2] = {{0, 0}, {1, .1f}, {.52f, .88f}, {-.48f, .92f}, {-1, .06f}, {-.55f, -.84f}, {.5f, -.9f}};
            const float S = 19, X = AZ, Y = 31;
            const uint32_t dark = mix(th.zenith, 0x05040c, .4f);
            auto P = [&](int k) { return V3(V[k][0] * S, Y + V[k][1] * S, 0); };
            for (int k = 1; k <= 6; k++) {
                const int j = k % 6 + 1;
                const V3 o(3, Y + 3, 0), a = P(k), c = P(j), m0 = lerp(o, a, .56f), m1 = lerp(o, c, .56f);
                const uint32_t f = mix(dark, th.warm, .16f + .13f * float(k * 5 % 6) / 2), g = mix(dark, th.warm, .30f + .12f * float(k * 3 % 5) / 2);
                patch(X, 0, a, c, m1, m0, f, g, R - 66);
                patch(X, 0, m0, m1, lerp(m1, o, .999f), o, g, mix(g, th.accent, .28f), R - 66);
                auto seam = [&](V3 p, V3 q, float w, uint32_t col) { const V3 d = norm(q - p), n(-d.y * w, d.x * w, 0); patch(X, 0, p - n, q - n, q + n, p + n, col, col, R - 70); };
                seam(a, c, .26f, mix(th.right, dark, .15f)); seam(m0, m1, .16f, mix(th.accent, dark, .25f)); seam(m0, a, .13f, mix(th.right, dark, .45f));
                if (k & 1) { const V3 h = lerp(lerp(a, c, .5f), lerp(m0, m1, .5f), .5f); seam(lerp(a, c, .5f), h, .12f, mix(th.accent, dark, .3f)); seam(h, h + V3(1.8f, 1.8f, 0), .12f, mix(th.accent, dark, .3f)); }
            }
        }
        // Islands that hang in the air, with a town on some of them
        for (int i = 0; i < 9; i++) {
            const float az = 118 + i * 34.f + 12 * rnd(), el = 17 + 15 * rnd(), s = 1.6f + 2.4f * rnd();
            if (fabsf(remainderf(az - AZ, 360)) < 27) continue;
            const uint32_t haze = mix(mix(th.cold, th.warm, warmth(az)), th.zenith, .4f), top = mix(haze, 0x03040c, .55f), foot = mix(haze, 0x03040c, .82f), l = mix(mix(th.left, th.right, warmth(az)), foot, .25f);
            patch(az, el, {-s * 1.5f, 0, 0}, {s * 1.5f, 0, 0}, {s * .7f, -s * .7f, 0}, {-s * .5f, -s * .8f, 0}, top, foot, R - 80);
            patch(az, el, {-s * .5f, -s * .8f, 0}, {s * .7f, -s * .7f, 0}, {s * .15f, -s * 1.7f, 0}, {s * .05f, -s * 1.7f, 0}, foot, foot, R - 80);
            patch(az, el, {-s * 1.5f, -.12f, 0}, {s * 1.5f, -.12f, 0}, {s * 1.5f, .1f, 0}, {-s * 1.5f, .1f, 0}, l, l, R - 84);
            for (int j = 0; j < 4; j++) { const float x = (-1.1f + j * .62f) * s, h = s * (.3f + .8f * rnd()); patch(az, el, {x, 0, 0}, {x + s * .42f, 0, 0}, {x + s * .42f, h, 0}, {x, h, 0}, top, mix(top, haze, .3f), R - 82); }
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
        const float tall = (layer == 0 ? 25.f : layer == 1 ? 16.f : 8.f) * (further ? .62f : 1);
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
                for (int i = 0; i < 2; i++) {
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
    for (int i = 0; i < 30; i++) {
        const float a = i * 2 * float(M_PI) / 30 + .05f * rnd();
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
        for (int k = 0; k < 4; k++) {  // a solder pad at each end
            const float t = k * float(M_PI) / 2, q = t + float(M_PI) / 2, s = .5f;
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
// A cross section of a hull that lies along x: half its width at the floor, at the waist and at the roof, and how high each is.
// Hulls made of these have leaning sides and pointed ends, for fewer corners than boxes would take
struct Rib { float x, z0, w0, z1, w1, z2, w2; };
Rib between(const Rib& a, const Rib& c, float u) { return {lerpf(a.x, c.x, u), lerpf(a.z0, c.z0, u), lerpf(a.w0, c.w0, u), lerpf(a.z1, c.z1, u), lerpf(a.w1, c.w1, u), lerpf(a.z2, c.z2, u), lerpf(a.w2, c.w2, u)}; }
// Bands of the sides from u0 to u1 along, and from v0 to v1 up them: 0 the floor, 1 the waist, 2 the roof
void band(MeshBuilder& b, const Rib& a, const Rib& c, float u0, float u1, float v0, float v1, uint32_t col, float y = 0) {
    const Rib p = between(a, c, u0), q = between(a, c, u1);
    for (float e : {-1.f, 1.f}) {
        auto P = [&](const Rib& r, float v) { return v < 1 ? V3(r.x, y + e * (lerpf(r.w0, r.w1, v) + 1.5f), lerpf(r.z0, r.z1, v)) : V3(r.x, y + e * (lerpf(r.w1, r.w2, v - 1) + 1.5f), lerpf(r.z1, r.z2, v - 1) + 1); };
        b.quad(P(p, v0), P(q, v0), P(q, v1), P(p, v1), {0, e, v0 >= 1 ? .4f : 0}, col);
    }
}
struct Paint { uint32_t low, high, roof, front, back; };
void loft(MeshBuilder& b, std::initializer_list<Rib> ribs, const Paint& c, uint32_t glass = 0, float y = 0) {  // glass: the roof of the last stretch
    const Rib* r = ribs.begin();
    const int n = int(ribs.size());
    for (int j = 0; j + 1 < n; j++) {
        const Rib &p = r[j], &q = r[j + 1];
        for (float e : {-1.f, 1.f}) {
            b.quad({p.x, y + e * p.w0, p.z0}, {q.x, y + e * q.w0, q.z0}, {q.x, y + e * q.w1, q.z1}, {p.x, y + e * p.w1, p.z1}, {0, e, -.2f}, c.low);
            b.quad({p.x, y + e * p.w1, p.z1}, {q.x, y + e * q.w1, q.z1}, {q.x, y + e * q.w2, q.z2}, {p.x, y + e * p.w2, p.z2}, {(p.w1 - q.w1) / (q.x - p.x), e, .4f}, c.high);
        }
        b.quad({p.x, y - p.w0, p.z0}, {q.x, y - q.w0, q.z0}, {q.x, y + q.w0, q.z0}, {p.x, y + p.w0, p.z0}, {0, 0, -1}, c.low);
        b.quad({p.x, y - p.w2, p.z2}, {q.x, y - q.w2, q.z2}, {q.x, y + q.w2, q.z2}, {p.x, y + p.w2, p.z2}, {(p.z2 - q.z2) / (q.x - p.x), 0, 1}, glass && j == n - 2 ? glass : c.roof);
    }
    for (int j : {0, n - 1}) {
        const Rib& p = r[j];
        const V3 out{j ? 1.f : -1.f, 0, 0};
        b.quad({p.x, y - p.w0, p.z0}, {p.x, y + p.w0, p.z0}, {p.x, y + p.w1, p.z1}, {p.x, y - p.w1, p.z1}, out, j ? c.front : c.back);
        b.quad({p.x, y - p.w1, p.z1}, {p.x, y + p.w1, p.z1}, {p.x, y + p.w2, p.z2}, {p.x, y - p.w2, p.z2}, out, j ? c.front : c.back);
    }
}
// A limb or a trunk: square sections one above the other, each with half its depth and its width
struct Slab { float z, x, y; };
void stack(MeshBuilder& b, float x, float y, std::initializer_list<Slab> q, uint32_t side, uint32_t top, bool lid = true) {
    const Slab* s = q.begin();
    const int n = int(q.size());
    for (int j = 0; j + 1 < n; j++) for (float e : {-1.f, 1.f}) {
        const Slab &p = s[j], &r = s[j + 1];
        b.quad({x + e * p.x, y - p.y, p.z}, {x + e * p.x, y + p.y, p.z}, {x + e * r.x, y + r.y, r.z}, {x + e * r.x, y - r.y, r.z}, {e, 0, (p.x - r.x) / (r.z - p.z)}, j & 1 ? top : side);
        b.quad({x - p.x, y + e * p.y, p.z}, {x + p.x, y + e * p.y, p.z}, {x + r.x, y + e * r.y, r.z}, {x - r.x, y + e * r.y, r.z}, {0, e, (p.y - r.y) / (r.z - p.z)}, j & 1 ? top : side);
    }
    const Slab& p = s[n - 1];
    if (lid) b.quad({x - p.x, y - p.y, p.z}, {x + p.x, y - p.y, p.z}, {x + p.x, y + p.y, p.z}, {x - p.x, y + p.y, p.z}, {0, 0, 1}, top);
}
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
        findBends();
        for (int r = 0; r < 2; r++) {
            joints[r].push_back(join(t.sample, r, 6, true));
            for (const Cut& c : t.cuts) joints[r].push_back(join(c.sample, r, STRIPE, false));
            findCorners(r);
        }
    }
    // What is collided with has a cross section at every sample. What is drawn leaves out those that it would look the same
    // without. It comes in two versions: one for close by, and a rougher one for further away
    int rough = 0;
    static constexpr float OFF[2] = {2.5f, 10}, ASIDE[2] = {8, 16};  // how far a surface may be from where it should be, up or down and sideways
    static constexpr int LONG = 12, LONG2 = 20;             // samples to a chunk, of the road and of a cut
    static constexpr int STRIPE = 4;                        // samples to a stripe on the floor of a cut
    struct Joints { std::vector<int> begin, size; };        // for every sample: at which one its piece begins, and how many it spans
    std::vector<Joints> joints[2];                          // of the road and of all cuts, for both versions
    Joints join(const std::vector<Sample>& s, int r, int block, bool round) const {  // a piece never reaches over the end of a block
        const int N = int(s.size());
        Joints j;
        j.begin.assign(N, 0); j.size.assign(N, 1);
        for (int i = 0; i < N;) {
            int most = 1;
            for (int e = i + 2; e <= std::min((i / block + 1) * block, round ? N : N - 1) && s[e - 1].flags == s[i].flags; e++) {
                const Sample &k = s[i], &q = s[e == N ? 0 : e];
                bool same = true;
                for (int m = i + 1; m < e && same; m++) {
                    const Sample& o = s[m];
                    const float f = float(m - i) / (e - i);
                    static constexpr float ACROSS[7] = {-1, -.84f, -.5f, 0, .5f, .84f, 1};
                    for (float x : ACROSS) {
                        auto at = [&](const Sample& c) { return t.surface(c, x * (c.half + (x <= -1 ? c.outL : x >= 1 ? c.outR : 0))); };
                        const V3 d = at(o) - lerp(at(k), at(q), f);
                        const float up = dot(d, o.u);
                        same &= fabsf(up) < OFF[r] && len(d - o.u * up) < ASIDE[r];
                    }
                }
                if (!same) break;
                most = e - i;
            }
            for (int m = i; m < i + most; m++) { j.begin[m] = i; j.size[m] = most; }
            i += most;
        }
        return j;
    }
    const Joints& piece(int way) const { return joints[rough][way + 1]; }
    V3 P(const Sample& k, float lat, float up) const { return k.pos - w.origin + k.r * lat + k.u * up; }
    V3 S(const Sample& k, float lat, float up = 0) const { return P(k, lat, Track::height(k, lat) + up); }
    Frame frame(const Sample& k, float lat = 0) const { return {S(k, lat), k.f, k.r, k.u}; }

    // Between its kerbs the road has up to eleven corners across it at every joint, as few as its shape allows. Two pieces that
    // meet have the same ones there, and so do both versions where a chunk ends: nothing shows through between them
    static constexpr int ACROSS = 11;
    std::vector<uint16_t> corners[2];                       // for every sample, a bit for each
    static float across(const Sample& c, int j) {
        static constexpr float X[ACROSS] = {-1, -.88f, -.76f, -.56f, -.36f, 0, .36f, .56f, .76f, .88f, 1};
        return j == 0 || j == ACROSS - 1 ? (c.half - Track::KERB) * X[j] : c.half * X[j];
    }
    void findCorners(int r) {
        corners[r].assign(n, 0);
        const Joints& cut = joints[r][0];
        for (int i = 0; i < n; i += cut.size[i]) {
            const Sample &k = t.sample[i], &q = t.sample[t.wrap(i + cut.size[i])];
            uint16_t set = 1;
            for (int from = 0, to; from < ACROSS - 1; from = to) {
                for (to = ACROSS - 1; to > from + 1; to--) {  // the widest strip that still lies on the road
                    bool flat = true;
                    for (int m = from + 1; m < to && flat; m++)
                        for (const Sample* o : {&k, &q}) {
                            const float a = across(*o, from), z = across(*o, to), x = across(*o, m);
                            flat &= fabsf(Track::height(*o, x) - lerpf(Track::height(*o, a), Track::height(*o, z), (x - a) / (z - a))) < OFF[r];
                        }
                    // Where it is twisted its two triangles meet in a fold, that lies a quarter of this off the middle of it
                    const V3 twist = t.surface(k, across(k, from)) - t.surface(k, across(k, to)) - t.surface(q, across(q, from)) + t.surface(q, across(q, to));
                    if (flat && fabsf(dot(twist, k.u)) < 4 * OFF[r]) break;
                }
                set |= uint16_t(1 << to);
            }
            corners[r][i] |= set;
            corners[r][t.wrap(i + cut.size[i])] |= set;
        }
        if (r) for (int i = 0; i < n; i += LONG) corners[r][i] |= corners[0][i];
    }
    // The triangles of a piece of road between its kerbs. s counts from its beginning
    struct Spot { float s, lat; };
    struct Pane { Spot p[3]; };
    int panes(int i, int to, Pane* out) const {
        const Sample &k = t.sample[t.wrap(i)], &q = t.sample[t.wrap(to)];
        const int a = corners[rough][t.wrap(i)], z = corners[rough][t.wrap(to)];
        const float L = t.length / n;
        auto after = [](int set, int j) { do j++; while (j < ACROSS && !(set >> j & 1)); return j; };
        int c = 0;
        for (int x = 0, y = 0; x < ACROSS - 1 || y < ACROSS - 1;) {  // from side to side, always on with the end that is behind
            const int x1 = after(a, x), y1 = after(z, y);
            const Spot A{i * L, across(k, x)}, Z{to * L, across(q, y)};
            if (x1 <= y1 && x1 < ACROSS) { out[c++] = {{A, {i * L, across(k, x1)}, Z}}; x = x1; }
            else { out[c++] = {{A, {to * L, across(q, y1)}, Z}}; y = y1; }
        }
        return c;
    }
    // Paints a flat shape on the road, given as places along it and across it. It is cut along the road's own triangles,
    // so that it lies on every one of them exactly, however the road bends and twists
    int way = -1;  // what is painted on: the road, or one of the cuts
    struct Rise { float s0, h0, s1, h1; };  // how high a slope is where it begins and where it ends
    void paint(std::initializer_list<Spot> shape, uint32_t col, int layer = 1, float high = -1, const Rise* rise = nullptr) {  // high: above the road, instead of a hair for every layer
        const Cut* c0 = way < 0 ? nullptr : &t.cuts[way];
        const float step = c0 ? c0->step() : t.length / n;
        float from = 1e9f, to = -1e9f;
        for (const Spot& p : shape) { from = fminf(from, p.s); to = fmaxf(to, p.s); }
        b.layer = int16_t(layer);
        const Joints& cut = piece(way);
        const int last = c0 ? int(c0->sample.size()) - 1 : 1 << 30;
        int i = int(floorf(from / step)), next;
        if (c0) i = std::max(i, 0);
        if (i >= last) { b.layer = 0; return; }
        const int first = c0 ? i : t.wrap(i);
        for (i += cut.begin[first] - first; i * step < to && i < last; i = next) {
            next = i + cut.size[c0 ? i : t.wrap(i)];
            const Sample &k = c0 ? c0->sample[i] : t.sample[t.wrap(i)], &q = c0 ? c0->sample[next] : t.sample[t.wrap(next)];
            if (k.flags & TF_GAP) continue;
            Pane c[2 * ACROSS + 4];
            int m = 0;
            auto quad = [&](float a0, float b0, float a1, float b1) { const Spot e[4] = {{i * step, a0}, {i * step, b0}, {next * step, b1}, {next * step, a1}}; c[m++] = {{e[0], e[1], e[2]}}; c[m++] = {{e[0], e[2], e[3]}}; };
            if (c0) quad(-k.half, k.half, -q.half, q.half);  // the floor of a cut is one piece
            else {
                m = panes(i, next, c);
                for (float e : {-1.f, 1.f}) quad(e * (k.half - Track::KERB), e * k.half, e * (q.half - Track::KERB), e * q.half);
            }
            for (int j = 0; j < m; j++) {
                const Spot* e = c[j].p;
                Spot poly[2][12];
                int count = 0;
                for (const Spot& p : shape) poly[0][count++] = p;
                auto turn = [](Spot a, Spot b, Spot p) { return (b.s - a.s) * (p.lat - a.lat) - (b.lat - a.lat) * (p.s - a.s); };
                const float area = turn(e[0], e[1], e[2]);
                if (fabsf(area) < 1) continue;
                int now = 0;
                for (int d = 0; d < 3 && count; d++) {
                    const Spot a = e[d], z = e[(d + 1) % 3];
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
                V3 at[3], out[12];
                for (int v = 0; v < 3; v++) at[v] = S(e[v].s < (i + next) * .5f * step ? k : q, e[v].lat);
                for (int v = 0; v < count; v++) {
                    const Spot p = poly[now][v];
                    const float w1 = turn(e[2], e[0], p) / area, w2 = turn(e[0], e[1], p) / area;
                    out[v] = at[0] * (1 - w1 - w2) + at[1] * w1 + at[2] * w2 + k.u * ((high < 0 ? float(layer) : high) + (rise ? lerpf(rise->h0, rise->h1, (p.s - rise->s0) / (rise->s1 - rise->s0)) : 0));
                }
                for (int v = 1; v + 1 < count; v++) b.tri(out[0], out[v], out[v + 1], k.u, col);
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
        const Sample& k = t.sample[i];
        if (k.flags & TF_GAP) return;
        if (piece(-1).begin[i] == i) stretch(i, i + piece(-1).size[i]);
        onStretch(i, k);
    }
    // The road and its walls from one sample to another
    void stretch(int i, int to) {
        const Sample &k = t.sample[i], &q = t.sample[t.wrap(to)];
        constexpr float H = Track::WALL, W = 15, DEEP = 70;
        const uint32_t a = i / 6 & 1 ? th.road2 : th.road;
        const V3 up = k.u;
        // The road itself
        Pane c4[2 * ACROSS];
        const int m = panes(i, to, c4);
        const float half = (i + to) * .5f * t.length / n;
        for (int j = 0; j < m; j++) {
            V3 p[3];
            for (int v = 0; v < 3; v++) p[v] = S(c4[j].p[v].s < half ? k : q, c4[j].p[v].lat);
            b.tri(p[0], p[1], p[2], up, rgba(a));
        }
        for (float s : {-1.f, 1.f}) {
            const float e0 = s * (k.half - Track::KERB), e1 = s * (q.half - Track::KERB);
            // The edge: light that swells towards the wall, so that it glows without any blending
            const uint32_t c = s < 0 ? left : right;
            const bool open = k.flags & (s < 0 ? TF_OPEN_L : TF_OPEN_R);
            const float out = s < 0 ? k.outL : k.outR, out1 = s < 0 ? q.outL : q.outR;
            const bool door = k.flags & (s < 0 ? TF_DOOR_L : TF_DOOR_R);  // no wall here, but the way to a backdoor
            if (door) {
                b.quad(S(k, e0), S(k, s * k.half), S(q, s * q.half), S(q, e1), up, rgba(a));
                b.layer = 1;
                b.quad(S(k, e0 + s * 26), S(k, s * k.half), S(q, s * q.half), S(q, e1 + s * 26), up, lit(mix(0x5dff6a, a, .35f)));
                b.layer = 0;
            } else {
                const uint32_t bright = open ? mix(c, 0xffffff, .4f) : c;
                b.fade(S(k, e0), S(q, e1), S(q, s * q.half), S(k, s * k.half), up, mix(bright, a, .85f), bright);
            }
            const float o0 = s * (k.half + out), o1 = s * (q.half + out1);
            if (out > 1 || out1 > 1) {  // slow ground: sludge, in blotches
                const int N = std::max(3, int(fmaxf(out, out1) / 190));
                auto lump = [&](int i, int j) { return j == 0 || j == N ? 0 : 3 + 13 * float((t.wrap(i) * 2654435761u ^ j * 40503u) >> 9 & 255) / 255; };
                for (int j = 0; j < N; j++) {
                    const float a0 = lerpf(s * k.half, o0, float(j) / N), b0 = lerpf(s * k.half, o0, float(j + 1) / N), a1 = lerpf(s * q.half, o1, float(j) / N), b1 = lerpf(s * q.half, o1, float(j + 1) / N);
                    b.quad(S(k, a0, lump(i, j)), S(k, b0, lump(i, j + 1)), S(q, b1, lump(to, j + 1)), S(q, a1, lump(to, j)), up, sludge(i, j));
                }
            }
            // The wall: clear at the foot, a rail of light on top
            const V3 in = k.r * -s, away = k.r * s;
            const float h0 = Track::height(k, s * k.half), h1 = Track::height(q, s * q.half);
            const float sink0 = -DEEP, sink1 = -DEEP;
            if (door) {  // the way into a backdoor, or out of it: see backdoor()
            } else if (!open) {
                b.fade(P(k, o0, h0), P(q, o1, h1), P(q, o1, h1 + H * .8f), P(k, o0, h0 + H * .8f), in, mix(c, CONCRETE, .82f), mix(c, CONCRETE, .5f));
                b.quad(P(k, o0, h0 + H * .8f), P(q, o1, h1 + H * .8f), P(q, o1, h1 + H), P(k, o0, h0 + H), in, lit(c));
                if (!rough) b.quad(P(k, o0, h0 + H), P(q, o1, h1 + H), P(q, o1 + s * W, h1 + H), P(k, o0 + s * W, h0 + H), up, lit(mix(c, 0xffffff, .55f)));
                b.quad(P(k, o0 + s * W, sink0), P(q, o1 + s * W, sink1), P(q, o1 + s * W, h1 + H), P(k, o0 + s * W, h0 + H), away, rgba(mix(c, CONCRETE, .84f)));
            } else {
                b.quad(P(k, o0, h0), P(q, o1, h1), P(q, o1 + s * W, h1 - 24), P(k, o0 + s * W, h0 - 24), away + up, lit(mix(c, 0xffffff, .3f)));
                b.quad(P(k, o0 + s * W, h0 - 24), P(q, o1 + s * W, h1 - 24), P(q, o1 + s * W, sink1), P(k, o0 + s * W, sink0), away, rgba(mix(c, CONCRETE, .8f)));
            }
        }
        // Underneath, with a spine of light, for whoever looks up at it
        const float l0 = -k.half - k.outL - W, l1 = -q.half - q.outL - W, r0 = k.half + k.outR + W, r1 = q.half + q.outR + W;
        b.quad(P(k, l0, -DEEP), P(k, r0, -DEEP), P(q, r1, -DEEP), P(q, l1, -DEEP), -up, rgba(mix(CONCRETE, th.cold, .12f)));
        if (i % 6 < 3) {
            b.layer = 1;
            b.quad(P(k, -40, -DEEP - 1), P(k, 40, -DEEP - 1), P(q, 40, -DEEP - 1), P(q, -40, -DEEP - 1), -up, lit(mix(th.accent, CONCRETE, .45f)));
            b.layer = 0;
        }
    }
    // What belongs to one sample of it
    // Round a road that turns over there is a cage: by turns of wire mesh and of glass. It hides nothing that is far away,
    // and shows which way is up and how fast you are going, where no ground does
    enum { NONE, WIRE, GLASS };
    static constexpr int BAYS = 10;  // from one side to the other
    std::vector<uint8_t> caged;      // for every third sample
    bool inside(const Sample& k) const {  // whether no other piece of the track runs through it. The road itself may well: it curls up in front, and over
        const float R = k.half + 260;
        auto hits = [&](const Sample& q) {
            for (float e : {-1.f, 0.f, 1.f}) {
                const V3 d = q.pos + q.r * (e * q.half) - k.pos;
                const float x = dot(d, k.r) / R, z = dot(d, k.u) / (R * .82f);
                if (fabsf(dot(d, k.f)) < 300 && z > .12f && x * x + z * z < 1) return true;
            }
            return false;
        };
        for (const Sample& q : t.sample) if (hits(q)) return false;
        for (const Cut& c : t.cuts) for (const Sample& q : c.sample) if (hits(q)) return false;
        return true;
    }
    int cageAt(int i) {
        if (caged.empty()) {
            caged.assign(n / 3, NONE);
            for (int j = 0; j < n / 3; j++) {
                bool all = true;
                for (int e = 0; e <= 3; e++) { const Sample& k = t.sample[t.wrap(j * 3 + e)]; all &= k.flags & TF_MAG && walled(k, -1) && walled(k, 1); }
                if (all && inside(t.sample[j * 3])) caged[j] = j / 12 & 1 ? GLASS : WIRE;
            }
        }
        return i / 3 < n / 3 ? caged[i / 3] : NONE;
    }
    V3 onCage(int i, int bay, float in = 0) const {
        const Sample& k = t.sample[t.wrap(i)];
        const float R = k.half + 166 - in, a = float(M_PI) * bay / BAYS;
        return P(k, -cosf(a) * R, sinf(a) * R * .82f - 60);
    }
    void cage(int i) {
        const int kind = cageAt(i);
        if (!kind) return;
        const V3 mid = (P(t.sample[i], 0, 300) + P(t.sample[t.wrap(i + 3)], 0, 300)) * .5f;
        // A strip between two places on it, as wide as w, that shows from inside and outside
        auto wire = [&](V3 a, V3 c, float w, uint32_t col) {
            const V3 in = norm(mid - (a + c) * .5f), side = norm(cross(c - a, in)) * w;
            for (float e : {-1.f, 1.f}) b.quad(a - side, a + side, c + side, c - side, in * e, col);
        };
        for (int j = 1; j < BAYS; j++) {  // rails from hoop to hoop, a few of them alight
            const bool bright = j == 2 || j == BAYS / 2 || j == BAYS - 2;
            if (!bright && (rough || kind == GLASS && j & 1)) continue;
            wire(onCage(i, j), onCage(i + 3, j), bright ? 13 : 8, bright ? lit(j == 2 ? left : j == BAYS / 2 ? th.accent : right) : rgba(mix(0x4a4488, th.cold, .3f)));
        }
        if (i % 9 == 6 && !rough) for (int j = 0; j < BAYS; j++) wire(onCage(i, j), onCage(i, j + 1), 12, lit(mix(left, right, (j + .5f) / BAYS)));  // a thin hoop between the thick ones
        if (kind == WIRE)
            for (int j = 0; j < BAYS; j++) {
                const uint32_t col = lit(mix(mix(left, right, (j + .5f) / BAYS), CONCRETE, .5f));
                const V3 p = onCage(i, j, 4), q = onCage(i, j + 1, 4), r = onCage(i + 3, j + 1, 4), o = onCage(i + 3, j, 4);
                const V3 pq = (p + q) * .5f, qr = (q + r) * .5f, ro = (r + o) * .5f, op = (o + p) * .5f;
                if (rough) { wire(p, r, 8, col); continue; }
                wire(p, r, 4, col); wire(q, o, 4, col);
                wire(pq, qr, 4, col); wire(qr, ro, 4, col); wire(ro, op, 4, col); wire(op, pq, 4, col);
            }
        if (i % 27 == 9)  // a box of machinery on the crown, with a lamp under it
            for (float s : {-1.f, 1.f}) {
                const Sample& k = t.sample[i];
                const Frame g{P(k, s * k.half * .42f, (k.half + 166) * .82f * .907f - 60), k.f, norm(k.r * .9f - k.u * (s * .43f)), norm(k.u * .9f + k.r * (s * .43f))};
                obox(b, g, {-190, -130, 6}, {190, 130, 120}, rgba(0x241e54), rgba(mix(CONCRETE, th.cold, .22f)));
                b.layer = 1;
                b.quad(g.at(-150, -90, 3), g.at(150, -90, 3), g.at(150, 90, 3), g.at(-150, 90, 3), -g.u, lit(mix(s < 0 ? left : right, 0xffffff, .5f)));
                b.layer = 0;
            }
    }
    // Its panes are light over what is behind them, with a streak across some
    void glass(int i) {
        if (cageAt(i) != GLASS) return;
        const V3 mid = P(t.sample[i], 0, 300);
        for (int j = 0; j < BAYS; j++) {
            const V3 p[4] = {onCage(i, j, -2), onCage(i, j + 1, -2), onCage(i + 3, j + 1, -2), onCage(i + 3, j, -2)};
            const uint32_t col = mix(mix(left, right, (j + .5f) / BAYS), 0xffffff, .25f);
            b.light(p, mid - p[0], col, {26, 46, 26, 46});
            if ((i / 3 + j * 2) % 5 == 0) {
                auto Q = [&](float a, float c) { return lerp(lerp(p[0], p[1], a), lerp(p[3], p[2], a), c); };
                b.light({Q(0, .1f), Q(0, .3f), Q(1, .75f), Q(1, .55f)}, mid - p[0], 0xe9f6ff, {44, 44, 10, 10});
            }
        }
    }
    // A glow round a rectangle on the road: strongest along its edge, so that it stands out from the ground, and gone `out` further on
    void halo(int on, float s0, float s1, float l0, float l1, float out, uint32_t col, int edge, int middle) {
        const int N = std::max(1, int((s1 - s0) / 190));
        auto at = [&](int r, int c, int& a) {
            const float s = r == 0 ? s0 - out : r == N + 2 ? s1 + out : lerpf(s0, s1, float(r - 1) / N), l = c == 0 ? l0 - out : c == 4 ? l1 + out : lerpf(l0, l1, (c - 1) / 2.f);
            const Sample k = t.on(on, s);
            a = r == 0 || r == N + 2 || c == 0 || c == 4 ? 0 : c == 2 && r > 1 && r < N + 1 ? middle : edge;
            return S(k, clampf(l, 6 - k.half, k.half - 6), 9);
        };
        b.layer = 3;
        for (int r = 0; r < N + 2; r++) for (int c = 0; c < 4; c++) {
            int a[4];
            const V3 p[4] = {at(r, c, a[0]), at(r, c + 1, a[1]), at(r + 1, c + 1, a[2]), at(r + 1, c, a[3])};
            b.light(p, t.on(on, (s0 + s1) / 2).u, col, a);
        }
        b.layer = 0;
    }
    // Everything flat that shines, on a stretch of a way
    void shine(int on, float s0, float s1) {
        auto here = [&](int way, float s) { return way == on && s >= s0 && s < s1; };
        for (const Feature& f : t.features) {
            if (!here(f.way, f.s) || loose(f)) continue;
            const uint32_t c = glowOf(f.kind);
            if (c) halo(f.way, f.s, f.s + f.len, f.lat - f.w, f.lat + f.w, f.kind == FT_BELT ? 60 : 110, c, f.kind == FT_BELT || f.kind == FT_SLUDGE || f.kind == FT_CHAMBER ? 64 : 105, f.kind == FT_DASH || f.kind == FT_KICK || f.kind == FT_CHARGE ? 60 : 0);
        }
        for (const Hazard& z : t.hazards) {
            if (!here(z.way, z.s)) continue;
            if (z.kind == HZ_ROTOR) {
                const Sample k = t.on(z.way, z.s);
                const int N = 20;
                b.layer = 3;
                for (int j = 0; j < N; j++) for (int c = 0; c < 2; c++) {
                    auto Q = [&](int e, float r) { const float a = 2 * float(M_PI) * e / N; const Sample q = t.on(z.way, z.s + cosf(a) * r); return S(q, clampf(z.lat + sinf(a) * r, 6 - q.half, q.half - 6), 9); };
                    const float r0 = z.w + (c ? 35 : -70), r1 = z.w + (c ? 140 : 35);
                    b.light({Q(j, r0), Q(j + 1, r0), Q(j + 1, r1), Q(j, r1)}, k.u, 0xff6a2a, {c ? 90 : 0, c ? 90 : 0, c ? 0 : 90, c ? 0 : 90});
                }
                b.layer = 0;
            } else if (z.kind == HZ_LIFT || z.kind == HZ_FLAP || z.kind == HZ_TILT) {
                const auto& d = DECKS[z.deck()];
                halo(z.way, z.s + d.x[0] - 40, z.s + d.x[3] + 40, z.lat - d.w - 40, z.lat + d.w + 40, 90, z.kind == HZ_FLAP ? 0x55e6ff : z.kind == HZ_TILT ? 0xff4fa8 : 0xffd21f, 80, 0);
            }
        }
        if (on < 0)
            for (const Bend& q : bends)  // the arrows that lead round a bend
                for (int j = 0; j < 3; j++) {
                    const Sample& k = t.sample[t.wrap(q.from - 13 + j * 4)];
                    if (!here(-1, k.s) || k.flags & TF_GAP) continue;
                    const float y = q.side * (j * 90.f - 90);
                    halo(-1, k.s - 200, k.s + 200, y - 170, y + 170, 130, q.angle > 1.9f ? 0xff4fa8 : th.accent, 40, 62);
                }
    }
    void onStretch(int i, const Sample& k) {
        constexpr float DEEP = 70;
        const uint32_t a = i / 6 & 1 ? th.road2 : th.road;
        bool clear = true;  // of the arrows in front of a bend
        for (const Bend& q : bends) for (int j = 0; j < 3; j++) clear &= std::abs(int(remainderf(float(i - (q.from - 13 + j * 4)), float(n)))) > 1;
        if (i % 4 == 0 && clear && t.sample[t.wrap(i + 1)].flags == k.flags) patch(k.s, k.s + 2 * t.length / n, -9, 9, lit(mix(th.accent, a, .35f)));
        if (i % 6 == 0)  // a thread of light straight across
            for (float s : {-1.f, 1.f}) patch(k.s, k.s + 8, i % 4 < 2 ? s * 9 : 0, s * (k.half - Track::KERB), lit(mix(s < 0 ? left : right, a, .66f)));
        // Hoops of light where the road grips the car
        if ((k.flags & TF_MAG && i % 9 == 0) || (k.flags & TF_TUNNEL && i % 6 == 0)) {
            const float R = k.half + 170;
            const int N = rough ? 7 : 12;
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
        if (i % 3 == 0) cage(i);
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

    // Whether a thing on the road is not always in the same place, or not in every lap. Then it is drawn on its own
    static bool loose(const Feature& f) { return f.moves() || (f.laps & 7) != 7; }
    // Everything on the road stands a little above it: plates with sloping sides, lumps of sludge, belts on rollers.
    // `level`: laid out flat round its own beginning instead of on the road, for what moves
    void furniture(const Feature& f, bool level = false) {
        const Sample k0 = t.on(f.way, f.s), k1 = t.on(f.way, f.s + f.len);
        const float s = f.s, L = f.len;
        way = f.way;
        auto at = [&](float x, float y, float z) { return level ? V3(x, y, z) : S(t.on(f.way, s + x), f.lat + y, z); };
        auto up = [&](float x) { return level ? V3(0, 0, 1) : t.on(f.way, s + x).u; };
        // A flat piece of it at height z. On the road it is cut along the road's own triangles, and lies on them however it bends
        auto lay = [&](V3 p, V3 q, V3 r, V3 o, float z, uint32_t c) {
            const int layer = b.layer;
            if (level) { b.quad({p.x, p.y, z}, {q.x, q.y, z}, {r.x, r.y, z}, {o.x, o.y, z}, {0, 0, 1}, c); return; }
            paint({{s + p.x, f.lat + p.y}, {s + q.x, f.lat + q.y}, {s + r.x, f.lat + r.y}, {s + o.x, f.lat + o.y}}, c, layer, z);
            b.layer = int16_t(layer);
        };
        auto flat = [&](float x0, float x1, float y0, float y1, float z, uint32_t c) {
            if (!level) { lay({x0, y0, 0}, {x0, y1, 0}, {x1, y1, 0}, {x1, y0, 0}, z, c); return; }
            const int X = std::max(1, int(ceilf((x1 - x0) / 170))), Y = std::max(1, int(ceilf((y1 - y0) / 230)));
            for (int i = 0; i < X; i++) for (int j = 0; j < Y; j++) {
                const float a = lerpf(x0, x1, float(i) / X), e = lerpf(x0, x1, float(i + 1) / X), l = lerpf(y0, y1, float(j) / Y), r = lerpf(y0, y1, float(j + 1) / Y);
                b.quad(at(a, l, z), at(a, r, z), at(e, r, z), at(e, l, z), up((a + e) / 2), c);
            }
        };
        // Its body, z high, with a slope all round
        auto plate = [&](float z, uint32_t top, uint32_t rim) {
            const float in = 5 + z * 1.6f, W = f.w;
            if (!level) {
                b.layer = 1; flat(0, L, -W, W, z * .4f, rim);
                b.layer = 2; flat(in, L - in, in - W, W - in, z, top);
                b.layer = 0;
                return;
            }
            flat(in, L - in, in - W, W - in, z, top);
            const int X = std::max(1, int(ceilf(L / 170))), Y = std::max(1, int(ceilf(2 * W / 230)));
            for (float e : {-1.f, 1.f}) for (int i = 0; i < X; i++) {
                const float a = L * i / X, c = L * (i + 1) / X, a1 = lerpf(in, L - in, float(i) / X), c1 = lerpf(in, L - in, float(i + 1) / X);
                const V3 r = at(a, W, 0) - at(a, 0, 0);
                b.quad(at(a, e * W, 0), at(c, e * W, 0), at(c1, e * (W - in), z), at(a1, e * (W - in), z), norm(r) * e + up(a), rim);
            }
            for (float e : {0.f, 1.f}) for (int j = 0; j < Y; j++) {
                const float l = lerpf(-W, W, float(j) / Y), r = lerpf(-W, W, float(j + 1) / Y), l1 = lerpf(in - W, W - in, float(j) / Y), r1 = lerpf(in - W, W - in, float(j + 1) / Y);
                const V3 f0 = norm(at(L, 0, 0) - at(0, 0, 0));
                b.quad(at(e * L, l, 0), at(e * L, r, 0), at(e ? L - in : in, r1, z), at(e ? L - in : in, l1, z), f0 * (e ? 1.f : -1.f) + up(0), rim);
            }
        };
        // An arrowhead that points along the road
        auto vee = [&](float x, float deep, float thick, float y, float z, uint32_t c) {
            for (float e : {-1.f, 1.f}) lay({x, e * y, 0}, {x + thick, e * y, 0}, {x + deep + thick, 0, 0}, {x + deep, 0, 0}, z, c);
        };
        if (f.kind == FT_DASH) {
            plate(8, rgba(0x2a1048), lit(0xc03a86));
            b.layer = 3;
            for (int j = 0; j < 3; j++) vee(22 + (L - 60) * j / 3, L * .15f, L * .15f, f.w * .8f, 10.5f, lit(j & 1 ? 0xff4fa8 : 0xffd21f));
            b.layer = 0;
        } else if (f.kind == FT_KICK) {  // a springboard, that rises towards the end
            const float W = f.w, H = 58;
            auto T = [&](float q, float y, float z = 0) { return at(L * q, y, 3 + H * q * q + z); };
            for (int i = 0; i < 3; i++) {
                const float a = i / 3.f, c = (i + 1) / 3.f, z0 = 3 + H * a * a, z1 = 3 + H * c * c;
                const Rise rise{s + L * a, z0, s + L * c, z1};
                // On the road it is cut along the road's own triangles, like every other plate
                auto lie = [&](int layer, float over, V3 p, V3 q, V3 r, V3 o, uint32_t col) {
                    auto x = [&](float u) { return L * lerpf(a, c, u); };
                    if (level) {
                        auto V = [&](V3 v) { return V3(x(v.x), v.y, lerpf(z0, z1, v.x) + over); };
                        b.layer = int16_t(layer);
                        b.quad(V(p), V(q), V(r), V(o), {0, 0, 1}, col);
                        b.layer = 0;
                    } else paint({{s + x(p.x), f.lat + p.y}, {s + x(q.x), f.lat + q.y}, {s + x(r.x), f.lat + r.y}, {s + x(o.x), f.lat + o.y}}, col, layer, over, &rise);
                };
                lie(1, 0, {0, -W, 0}, {0, W, 0}, {1, W, 0}, {1, -W, 0}, rgba(i & 1 ? 0x0f4a52 : 0x0b3a44));
                for (float e : {-1.f, 1.f}) {
                    b.quad(at(L * a, e * W, -14), at(L * c, e * W, -14), T(c, e * W, 4), T(a, e * W, 4), norm(at(0, W, 0) - at(0, 0, 0)) * e, rgba(0x08242c));
                    lie(2, 3, {0, e * W, 0}, {0, e * (W - 16), 0}, {1, e * (W - 16), 0}, {1, e * W, 0}, lit(0x5cffe0));
                    lie(2, 3, {.12f, e * W * .72f, 0}, {.45f, e * W * .72f, 0}, {.96f, 0, 0}, {.63f, 0, 0}, lit(i == 2 ? 0xffffff : 0x5cffe0));
                }
            }
            for (float e : {-1.f, 1.f}) b.quad(at(L, 0, -14), at(L, e * W, -14), T(1, e * W, -2), T(1, 0, -2), at(L, 0, 0) - at(0, 0, 0), lit(0x2a9a8a));
        } else if (f.kind == FT_BELT) {  // a moving floor. Its arrows run over it, see render.cpp
            plate(5, rgba(0x120f2a), rgba(0x2a2560));
            for (float x = 80; x < L - 60; x += 160) flat(x, x + 10, 16 - f.w, f.w - 16, 6, lit(0x2a2560));
            for (float e : {-1.f, 1.f}) flat(14, L - 14, fminf(e * (f.w - 34), e * (f.w - 14)), fmaxf(e * (f.w - 34), e * (f.w - 14)), 6.5f, lit(0x4a4a9a));
        } else if (f.kind == FT_CHARGE) {  // a battery let into the road, with a bolt down its middle
            plate(10, rgba(0x0b2a2e), lit(0x3aa87a));
            b.layer = 1;
            for (float e : {-1.f, 1.f})
                for (int j = 0; j < 5; j++) flat(16 + (L - 32) * (j + .12f) / 5, 16 + (L - 32) * (j + 1) / 5, fminf(e * f.w * .42f, e * f.w * .84f), fmaxf(e * f.w * .42f, e * f.w * .84f), 15, lit(0x1c6b58));  // its cells, which the renderer lights one after another
            auto Z = [&](float q, float x) { return at(L * q, f.w * x, 17); };
            b.tri(Z(.92f, .16f), Z(.42f, -.3f), Z(.5f, .08f), up(L / 2), lit(0xe9fff4));
            b.tri(Z(.08f, -.16f), Z(.58f, .3f), Z(.5f, -.08f), up(L / 2), lit(0xe9fff4));
            b.layer = 0;
        } else if (f.kind == FT_SLUDGE) {  // it wells up out of the road
            const int NX = 9, NY = 8;
            auto wide = [&](float x) { return f.w * sqrtf(fmaxf(.02f, (1 - x * x) / (1 - .25f * x * x))); };
            auto lump = [&](int j, int y) { return j == 0 || j == NX || y == 0 || y == NY ? 2.f : 9 + 17 * float((uint32_t(int(s) + j) * 2654435761u ^ y * 40503u * 7u) >> 11 & 255) / 255; };
            for (int j = 0; j < NX; j++) {
                const float x0 = 2.f * j / NX - 1, x1 = 2.f * (j + 1) / NX - 1, w0 = wide(x0), w1 = wide(x1), a = L * j / NX, c = L * (j + 1) / NX;
                for (int y = 0; y < NY; y++) {
                    const float y0 = 2.f * y / NY - 1, y1 = 2.f * (y + 1) / NY - 1;
                    b.quad(at(a, y0 * w0, lump(j, y)), at(a, y1 * w0, lump(j, y + 1)), at(c, y1 * w1, lump(j + 1, y + 1)), at(c, y0 * w1, lump(j + 1, y)), up(a), sludge(int(s) + j, y));
                }
                for (float e : {-1.f, 1.f}) b.quad(at(a, e * w0, 3), at(a, e * (w0 + 15), 2), at(c, e * (w1 + 15), 2), at(c, e * w1, 3), up(a), lit(0xff9a3a));
            }
        } else if (f.kind == FT_CHAMBER) {
            plate(6, rgba(0x160f3c), rgba(0x2a2560));
            for (float e : {-1.f, 1.f}) flat(0, L, fminf(e * f.w * .97f, e * f.w * .9f), fmaxf(e * f.w * .97f, e * f.w * .9f), 7.5f, lit(e < 0 ? 0x55e6ff : 0xff4fa8));
            // The coils float over it, high enough at their ends for a car to slip out underneath
            for (int c = 0; c < Track::COILS; c++) {
                const Sample k = t.on(f.way, f.s + f.len * (c + .5f) / Track::COILS);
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
            const Track::Wedge g = t.ramp(f);
            const float W = f.w, SINK = 30;  // its sides reach into the road, which may bulge between its ends
            auto T = [&](float q, float y, float up) { return lerp(g.foot[0], g.foot[1], .5f + y / (2 * W)) + g.rise * q + k0.u * up - w.origin; };  // on its top
            auto low = [&](V3 p) { return p - k0.u * SINK - w.origin; };
            b.quad(T(0, -W, 0), T(0, W, 0), T(1, W, 0), T(1, -W, 0), k0.u, rgba(0x2358e0));
            b.layer = 1;
            for (int j = 0; j < 3; j++) {
                const float q0 = .1f + j * .25f, q1 = q0 + .11f, tip = q0 + .27f;
                for (float s : {-1.f, 1.f}) b.quad(T(q0, s * W * .5f, 3), T(q1, s * W * .5f, 3), T(tip, 0, 3), T(tip - .11f, 0, 3), k0.u, lit(j == 2 ? 0xffffff : 0x55e6ff));
            }
            for (float s : {-1.f, 1.f}) b.quad(T(0, s * W, 3), T(0, s * (W - 16), 3), T(1, s * (W - 16), 3), T(1, s * W, 3), k0.u, lit(0xffa83d));
            b.layer = 0;
            for (int e = 0; e < 2; e++) b.quad(low(g.foot[e]), low(g.end[e]), g.top[e] - w.origin, g.foot[e] - w.origin, k0.r * (e ? 1.f : -1.f), rgba(0x1b43ae));
            b.quad(low(g.end[0]), low(g.end[1]), T(1, W, 0), T(1, -W, 0), k1.f, rgba(0x1a1642));
            b.layer = 1;
            b.quad(T(1, -W, -26) + k1.f * 2, T(1, W, -26) + k1.f * 2, T(1, W, -4) + k1.f * 2, T(1, -W, -4) + k1.f * 2, k1.f, lit(0xffa83d));
            b.layer = 0;
        }
    }

    void startLine() {
        const Sample k = t.at(0);
        const float W = k.half - Track::KERB;
        for (int r = 0; r < 2; r++)
            for (int c = 0; c < 16; c++) patch(r * 55.f, r * 55.f + 55, -W + 2 * W * c / 16, -W + 2 * W * (c + 1) / 16, (r + c) & 1 ? rgba(C_INK) : rgba(0xe9f2ff, GLOW), 2);
        for (int g = 0; g < MAX_CARS; g++) {  // the boxes on the grid
            const float a = -90 - 420.f * (g / 4) - 85.f * (g % 4), lat = 520 * (g % 4 - 1.5f);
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

    // Another way round. A backdoor is dark plates and green light. A route is a road of light in the track's own colour
    static constexpr float DEEP2 = 40;
    void lengthOfRail(V3 a, V3 z, V3 u, V3 in, uint32_t body, uint32_t light) {  // in: towards the driver
        auto A = [&](float up, float d = 0) { return a + u * up + in * d; };
        auto Z = [&](float up, float d = 0) { return z + u * up + in * d; };
        b.quad(A(0), Z(0), Z(48), A(48), in, rgba(body));
        b.quad(A(48), Z(48), Z(62), A(62), in, lit(light));
        b.quad(A(62), Z(62), Z(62, -8), A(62, -8), u, lit(mix(light, 0xffffff, .3f)));
        b.quad(A(-DEEP2, -8), Z(-DEEP2, -8), Z(62, -8), A(62, -8), -in, rgba(body));
        if (rough) return;
        b.layer = 1;
        b.quad(A(1, 4), Z(1, 4), Z(1, 22), A(1, 22), u, lit(light));
        b.layer = 0;
    }
    uint32_t routeLight() const { return mix(th.accent, 0xffffff, .18f); }
    void lane(const Cut& c, int from, int to) {
        const uint32_t dark = c.route ? mix(th.road2, th.accent, .1f) : mix(th.road, 0x04140a, .6f), light = c.route ? routeLight() : mix(0x5dff6a, dark, .4f);  // a backdoor is to be found rather than seen
        const uint32_t body = mix(dark, light, .14f);
        way = int(&c - t.cuts.data());
        const Joints& cut = piece(way);
        const float step = c.step();
        for (int i = from; i < to; i++) {
            const Sample& k = c.sample[i];
            const float W = k.half;
            if (i == from || cut.begin[i] == i) {
                const Sample& q = c.sample[std::min(to, cut.begin[i] + cut.size[i])];
                const float V = q.half;
                b.quad(P(k, -W, 0), P(k, W, 0), P(q, V, 0), P(q, -V, 0), k.u, rgba(i / STRIPE & 1 ? dark : mix(dark, light, .07f)));
                b.quad(P(k, -W, -DEEP2), P(k, W, -DEEP2), P(q, V, -DEEP2), P(q, -V, -DEEP2), -k.u, rgba(mix(dark, 0, .3f)));
                for (float s : {-1.f, 1.f}) lengthOfRail(P(k, s * W, 0), P(q, s * V, 0), k.u, k.r * -s, body, light);
                b.layer = 1;
                if (c.route) b.quad(P(k, -30, -DEEP2 - 1), P(k, 30, -DEEP2 - 1), P(q, 30, -DEEP2 - 1), P(q, -30, -DEEP2 - 1), -k.u, lit(mix(light, CONCRETE, .4f)));
                b.layer = 0;
            }
            if (!c.route) { for (int j = 0; j < 3; j++) if ((i * 5 + j * 3) % 7 < 3) { const float y = -130.f + j * 110; patch(i * step, (i + .5f) * step, y, y + 34, lit(mix(light, dark, .45f))); } }  // lines of code
            else if (i % STRIPE == 0 && i + STRIPE < to)  // arrows all the way along it, which say that this is a way
                for (float e : {-1.f, 1.f}) paint({{i * step, e * 190}, {i * step + 70, e * 190}, {i * step + 154, 0}, {i * step + 84, 0}}, lit(mix(light, dark, .5f)));
            if (k.flags & TF_MAG && i % 8 == 0) {  // hoops where it grips the car
                const int N = 10;
                const float H = W + 110;
                auto Q = [&](int j, float r) { const float a = float(M_PI) * j / N; return P(k, -cosf(a) * r, sinf(a) * r * .8f - 30); };
                for (int j = 0; j < N; j++) {
                    const V3 out = Q(j, 1) + Q(j + 1, 1) - P(k, 0, -30) * 2, x = k.f * 22;
                    b.quad(Q(j, H), Q(j + 1, H), Q(j + 1, H) + x, Q(j, H) + x, -out, lit(mix(left, right, float(j) / (N - 1))));
                    b.quad(Q(j, H + 26), Q(j + 1, H + 26), Q(j + 1, H + 26) + x, Q(j, H + 26) + x, out, rgba(CONCRETE));
                    for (float e : {0.f, 1.f}) b.quad(Q(j, H) + x * e, Q(j + 1, H) + x * e, Q(j + 1, H + 26) + x * e, Q(j, H + 26) + x * e, k.f * (e ? 1.f : -1.f), rgba(0x241e54));
                }
            }
        }
    }
    void mouths(const Cut& c) {
        const uint32_t dark = c.route ? mix(th.road2, th.accent, .1f) : mix(th.road, 0x04140a, .6f), light = c.route ? routeLight() : mix(0x5dff6a, dark, .4f), body = mix(dark, light, .14f);
        for (const Cut::Mouth& m : c.mouth) {
            const V3 u = c.sample[m.join].u, o = V3() - w.origin;
            const int C = m.cols();
            for (int r = 0; r < Cut::Mouth::ROWS; r++) {
                for (int j = 0; j < C; j++) {
                    const V3 p[4] = {m.at(r, j) + o, m.at(r, j + 1) + o, m.at(r + 1, j + 1) + o, m.at(r + 1, j) + o};
                    b.quad(p[0], p[1], p[2], p[3], u, rgba(r & 1 ? dark : mix(dark, light, .07f)));
                    if (r % 3 || j % 4) continue;  // the underside is rougher
                    const int r1 = r + 3 > Cut::Mouth::ROWS - 1 ? Cut::Mouth::ROWS : r + 3, j1 = std::min(j + 4, C);
                    b.quad(m.at(r, j) + o - u * DEEP2, m.at(r, j1) + o - u * DEEP2, m.at(r1, j1) + o - u * DEEP2, m.at(r1, j) + o - u * DEEP2, -u, rgba(mix(dark, 0, .3f)));
                }
                const V3 across = norm(m.at(r, C) - m.at(r, 0));
                for (int j : {0, C}) {
                    const V3 a = m.at(r, j), z = m.at(r + 1, j), n = norm(cross(u, z - a));
                    lengthOfRail(a + o, z + o, u, dot(n, across) * (j ? -1 : 1) > 0 ? n : -n, body, light);
                }
            }
        }
        // A board where the two ways have parted, between them, turned to whoever comes, with an arrow as big as a car
        const float side = c.side;
        int gore = c.mouth[0].last;
        auto stand = [&](const Sample& e) { return P(e, side * (e.half + (side < 0 ? e.outL : e.outR) + 330), Track::height(e, side * e.half)); };
        for (; gore < c.mouth[0].last + 40; gore++) {
            const V3 at = stand(t.sample[t.wrap(gore)]) + w.origin;
            float room = 1e9f;
            for (const Sample& k : c.sample) room = fminf(room, len(flat(k.pos - at)) - k.half);
            if (room > 400) break;
        }
        const Sample& e = t.sample[t.wrap(gore)];
        const V3 foot = stand(e), z = e.u;
        const float high = 420;
        const V3 in = norm(e.f * -1.f + e.r * (side * -.35f)), x = cross(z, in * -1.f);
        const Frame g{foot, in * -1.f, x, z};
        obox(b, g, {-10, -26, -60}, {10, 26, high + 60}, rgba(0x241e54));
        board(foot + z * high + in * 28.f, x, z, in, 330, 170, light);
        for (int j = 0; j < 2; j++) arrow(foot + z * high + in * 34.f + x * ((j - .5f) * 270 * side), x * side, z, in, 130, j ? 0xffffff : light);
    }

    // Presses hang from a beam on two posts beside the road
    void gantry(const Hazard& z, float high = 1160) {
        const Sample k = t.on(z.way, z.s);
        const Frame f = frame(k);
        const float l = -k.half - k.outL - 70, r = k.half + k.outR + 70;
        for (float s : {-1.f, 1.f}) {
            const float y = s < 0 ? l : r, in = s < 0 ? l + 100 : r - 100;
            obox(b, f, {-50, fminf(y, y - s * 48), -84}, {50, fmaxf(y, y - s * 48), high}, rgba(0x241e54));
            obox(b, f, {-54, y - s * 24 - 5, -40}, {54, y - s * 24 + 5, high - 20}, lit(0xff6a2a));
            obox(b, f, {-46, fminf(y, in), -84}, {46, fmaxf(y, in), -50}, rgba(0x241e54));
        }
        obox(b, f, {-90, l - 30, high - 10}, {90, r + 30, high + 80}, rgba(CONCRETE));
        if (z.kind != HZ_PRESS) { crossing(z); return; }
        // A warning painted on the road
        for (int j = 0; j < 6; j++) {
            const float x0 = -z.len * .5f, x1 = z.len * .5f, y0 = -z.w + 2 * z.w * j / 6, y1 = y0 + z.w / 6;
            paint({{z.s + x0, z.lat + y0}, {z.s + x0, z.lat + y1}, {z.s + x1, z.lat + y1 + 40}, {z.s + x1, z.lat + y0 + 40}}, lit(mix(0xff6a2a, th.road, .45f)), 2);
        }
    }
    // Where something goes across the road, or comes up out of it: a band of chevrons between two lines, painted on the road
    void crossing(const Hazard& z) {
        const bool deck = platform(z.kind);
        const float wide = deck ? DECKS[z.deck()].w + 40 : z.kind == HZ_HAMMER ? 1100 : z.kind == HZ_WIPER ? z.w + 30 : z.w + z.len + 30, x0 = deck ? DECKS[z.deck()].x[0] - 40 : -150, x1 = deck ? DECKS[z.deck()].x[3] + 40 : 150;
        const uint32_t c = lit(mix(z.kind == HZ_FLAP ? 0x55e6ff : z.kind == HZ_TILT ? 0xff4fa8 : z.kind == HZ_LIFT ? 0xffd21f : 0xff6a2a, th.road, .35f));
        auto box = [&](float a, float b, float l, float r) { paint({{z.s + a, z.lat + l}, {z.s + a, z.lat + r}, {z.s + b, z.lat + r}, {z.s + b, z.lat + l}}, c, 2); };
        box(x0 - 14, x0, -wide, wide); box(x1, x1 + 14, -wide, wide);
        if (deck) { box(x0, x1, -wide - 14, -wide); box(x0, x1, wide, wide + 14); return; }
        if (z.kind == HZ_WIPER) { box(-46, -34, -wide, wide); box(34, 46, -wide, wide); return; }
        for (int j = 0; j < 8; j++) { const float y = -wide + (j + .25f) * wide / 4; paint({{z.s - 70, z.lat + y}, {z.s - 70, z.lat + y + 70}, {z.s + 70, z.lat + y + 130}, {z.s + 70, z.lat + y + 60}}, c, 2); }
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
        const float L = BUILDS[look].len / BIG, W = BUILDS[look].w / BIG, H = BUILDS[look].h / BIG, apart = BUILDS[look].apart / BIG;
        auto deck = [](float x) { return DECKS[3].top(x * BIG) / BIG; };
        const Frame f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        // Their paint takes on some of the light of the place
        auto tint = [&](uint32_t c) { return rgba(mix(c, th.cold, .16f)); };
        const uint32_t hull = tint(0x332c6c), pale = tint(0x4b4392), dark = tint(0x1a1640), steel = tint(0x5a549c);
        const uint32_t amber = lit(0xffa81f), lime = lit(0x9dff2e), white = lit(0xf2fcff), red = lit(0xff2a3c), blue = lit(0x2fb4ff), pink = lit(0xff4fa8), glass = lit(mix(0x2fb4ff, 0x0a1030, .55f));
        const Paint body{dark, hull, pale, dark, dark};
        b.out.clear();
        b.begin(1);
        auto face = [&](float x, float y0, float z0, float y1, float z1, uint32_t c) { b.quad({x, y0, z0}, {x, y1, z0}, {x, y1, z1}, {x, y0, z1}, {x < 0 ? -1.f : 1.f, 0, 0}, c); };
        auto pair = [&](float x, float y0, float z0, float y1, float z1, uint32_t c) { b.layer = 1; for (float e : {-1.f, 1.f}) face(x, fminf(e * y0, e * y1), z0, fmaxf(e * y0, e * y1), z1, c); b.layer = 0; };
        auto stripe = [&](const Rib& p, const Rib& q, float u0, float u1, float v0, float v1, uint32_t c) { b.layer = 1; band(b, p, q, u0, u1, v0, v1, c); b.layer = 0; };
        // Two rails of light under it, for whoever sees it fly over
        auto belly = [&](float x0, float x1, float z, uint32_t c) { b.layer = 1; for (float e : {-1.f, 1.f}) b.quad({x0, e * W * .42f - 8, z - 1}, {x1, e * W * .42f - 8, z - 1}, {x1, e * W * .42f + 8, z - 1}, {x0, e * W * .42f + 8, z - 1}, {0, 0, -1}, c); b.layer = 0; };
        if (look == LK_TRAIN && !tow) {  // a bullet with a long nose
            const Rib r[4] = {{-L, 14, W * .8f, 70, W, H - 8, W * .66f}, {L * .15f, 14, W * .8f, 70, W, H, W * .66f}, {L * .62f, 14, W * .78f, 64, W * .92f, H * .74f, W * .5f}, {L, 22, W * .42f, 42, W * .5f, 58, W * .3f}};
            loft(b, {r[0], r[1], r[2], r[3]}, body);
            b.layer = 1;  // the windscreen
            b.quad({L * .18f, -W * .56f, H + .5f}, {L * .18f, W * .56f, H + .5f}, {L * .6f, W * .42f, H * .74f + 4}, {L * .6f, -W * .42f, H * .74f + 4}, {1, 0, 1}, glass);
            b.layer = 0;
            stripe(r[0], r[1], 0, 1, .82f, 1, lime); stripe(r[1], r[2], 0, 1, .82f, 1, lime); stripe(r[2], r[3], 0, .9f, .8f, 1, lime);
            stripe(r[0], r[1], .06f, .98f, 1.35f, 1.7f, amber);
            stripe(r[0], r[1], 0, 1, 0, .16f, blue);
            belly(-L * .9f, L * .55f, 14, blue);
            pair(L + 1.5f, W * .12f, 27, W * .44f, 42, white); pair(-L - 1.5f, W * .3f, 44, W * .84f, 62, red);
        } else if (look == LK_TRAIN) {  // a flat wagon with cells of data on it
            const Rib r[2] = {{-L, 14, W * .8f, 46, W, 58, W * .94f}, {L, 14, W * .8f, 46, W, 58, W * .94f}};
            loft(b, {r[0], r[1]}, {dark, hull, dark, dark, dark});
            for (int j = 0; j < 3; j++) {
                const float x = -L + 10 + j * (2 * L - 8) / 3, q = (2 * L - 8) / 3 - 12, high = j == 1 ? H : 58 + (H - 58) * .8f;
                const Rib c0{x, 58, W * .84f, 80, W * .9f, high, W * .7f}, c1{x + q, 58, W * .84f, 80, W * .9f, high, W * .7f};
                loft(b, {c0, c1}, {dark, j == 1 ? lit(0xff7a1a) : blue, white, dark, dark});
                stripe(c0, c1, .16f, .84f, 1.2f, 1.8f, dark);
            }
            stripe(r[0], r[1], 0, 1, .5f, .9f, lime);
            pair(-L - 1.5f, W * .3f, 32, W * .84f, 46, red);
            b.quad({L, -12, 50}, {apart - L, -12, 50}, {apart - L, 12, 50}, {L, 12, 50}, {0, 0, 1}, steel);
        } else if (look == LK_RIG && !tow) {  // a cab over a long low frame
            const Rib f0{-L, 14, W * .6f, 56, W * .72f, 72, W * .6f}, f1{-L * .06f, 14, W * .6f, 56, W * .72f, 72, W * .6f};
            loft(b, {f0, f1}, body);
            const Rib r[3] = {{-L * .1f, 20, W * .9f, 86, W, H, W * .8f}, {L * .42f, 20, W * .9f, 86, W, H - 6, W * .78f}, {L * .96f, 20, W * .8f, 80, W * .88f, 124, W * .72f}};
            loft(b, {r[0], r[1], r[2]}, body, glass);
            for (float e : {-1.f, 1.f}) obox(b, f, {-L * .32f, e * W * .6f - 10, 72}, {-L * .2f, e * W * .6f + 10, H + 40}, steel, lit(0xff7a1a), false);  // exhausts
            stripe(r[0], r[1], 0, 1, .8f, 1, amber); stripe(r[1], r[2], 0, 1, .8f, 1, amber); stripe(r[0], r[1], .2f, .9f, 1.45f, 1.8f, glass);
            stripe(f0, f1, 0, .9f, 0, .25f, blue);
            belly(-L * .92f, -L * .15f, 14, amber);
            b.layer = 1;
            for (int j = 0; j < 3; j++) face(r[2].x + 1.5f, -W * .5f, 50 + j * 22.f, W * .5f, 61 + j * 22.f, j == 1 ? white : amber);
            b.layer = 0;
            pair(r[2].x + 1.5f, W * .56f, 46, W * .8f, 74, white); pair(-L - 1.5f, W * .3f, 38, W * .66f, 54, red);
        } else if (look == LK_RIG) {  // a tank with something bright in it
            const Rib f0{-L, 14, W * .7f, 40, W * .8f, 54, W * .7f}, f1{L, 14, W * .7f, 40, W * .8f, 54, W * .7f};
            loft(b, {f0, f1}, body);
            const int N = 8;
            const float R = (H - 52) * .5f, c = 52 + R, k = W / R;
            static constexpr float X[4] = {-1, -.66f, .66f, 1}, S[4] = {.58f, 1, 1, .58f};
            auto Q = [&](int i, int j) { const float a = 2 * float(M_PI) * (j + .5f) / N; return V3(X[i] * L, cosf(a) * R * S[i] * k, c + sinf(a) * R * S[i]); };
            for (int j = 0; j < N; j++) {
                const V3 o = V3(0, Q(1, j).y + Q(1, j + 1).y, Q(1, j).z + Q(1, j + 1).z - 2 * c);
                for (int i = 0; i < 3; i++) if (o.z > -R || i != 1) b.quad(Q(i, j), Q(i + 1, j), Q(i + 1, j + 1), Q(i, j + 1), o + V3((i - 1) * R, 0, 0), i == 1 ? hull : steel);
                if (fabsf(o.z) < R) { b.layer = 1; const V3 u = norm(o) * 1.5f; auto at = [&](float x, int q) { return V3(x * L, Q(1, q).y, Q(1, q).z) + u; }; b.quad(at(-.52f, j), at(.52f, j), at(.52f, j + 1), at(-.52f, j + 1), o, lime); b.layer = 0; }  // a window
            }
            for (int i : {0, 3}) for (int j = 0; j < 3; j++) b.quad(Q(i, j), Q(i, j + 1), Q(i, 6 - j), Q(i, 7 - j), {i ? 1.f : -1.f, 0, 0}, pale);
            belly(-L * .9f, L * .9f, 14, amber);
            stripe(f0, f1, 0, 1, .55f, .95f, amber); stripe(f0, f1, 0, 1, 0, .25f, blue);
            pair(-L - 1.5f, W * .3f, 28, W * .7f, 40, red);
            b.layer = 1;
            b.quad({-L - 1.5f, 0, c - 38}, {-L - 1.5f, 38, c}, {-L - 1.5f, 0, c + 38}, {-L - 1.5f, -38, c}, {-1, 0, 0}, amber);
            b.layer = 0;
            b.quad({L, -12, 48}, {apart - L, -12, 48}, {apart - L, 12, 48}, {L, 12, 48}, {0, 0, 1}, steel);
        } else if (look == LK_RAMP) {
            const float X[4] = {DECKS[3].x[0] / BIG, DECKS[3].x[1] / BIG, DECKS[3].x[2] / BIG, DECKS[3].x[3] / BIG};
            // Its underside, with two rails of light along it
            b.quad({X[0], -W * .86f, 1}, {X[1], -W * .86f, 16}, {X[1], W * .86f, 16}, {X[0], W * .86f, 1}, {0, 0, -1}, dark);
            b.quad({X[1], -W * .86f, 16}, {L, -W * .86f, 16}, {L, W * .86f, 16}, {X[1], W * .86f, 16}, {0, 0, -1}, hull);
            b.layer = 1;
            for (float e : {-1.f, 1.f}) b.quad({X[1], e * W * .5f - 9, 15}, {L - 40, e * W * .5f - 9, 15}, {L - 40, e * W * .5f + 9, 15}, {X[1], e * W * .5f + 9, 15}, {0, 0, -1}, blue);
            b.layer = 0;
            for (int j = 0; j < 3; j++) {
                const float x0 = X[j], x1 = X[j + 1], z0 = j ? deck(x0) : 2, z1 = DECKS[3].z[j + 1] / BIG;
                b.quad({x0, -W, z0}, {x1, -W, z1}, {x1, W, z1}, {x0, W, z0}, {0, 0, 1}, j == 1 ? pale : hull);
                for (float e : {-1.f, 1.f}) b.quad({x0, e * W * .86f, j ? 16.f : 1.f}, {x1, e * W * .86f, 16}, {x1, e * W, z1}, {x0, e * W, z0}, {0, e, -.2f}, dark);
                b.layer = 1;
                for (float e : {-1.f, 1.f}) b.quad({x0, e * (W - 16), z0}, {x1, e * (W - 16), z1}, {x1, e * W, z1}, {x0, e * W, z0}, {0, 0, 1}, j ? blue : lime);
                b.layer = 0;
            }
            b.layer = 2;
            for (int j = 0; j < 4; j++) {  // up here
                const float x = X[0] + 50 + j * 100.f;
                auto on = [&](float x, float y) { return V3(x, y, deck(x)); };
                for (float e : {-1.f, 1.f}) b.quad(on(x + 46, 0), on(x + 78, 0), on(x + 26, e * 105), on(x - 6, e * 105), {0, 0, 1}, j & 1 ? white : amber);
            }
            b.layer = 0;
            const float top = DECKS[3].z[2] / BIG, nose = DECKS[3].z[3] / BIG;
            const Rib s0{X[1], 16, W * .86f, top * .55f, W * .94f, top, W}, s1{X[2], 16, W * .86f, top * .55f, W * .94f, top, W};
            stripe(s0, s1, 0, 1, 0, .3f, blue);
            for (int j = 0; j < 4; j++) stripe(s0, s1, .04f + .25f * j, .18f + .25f * j, .75f, 1.4f, j & 1 ? amber : lit(0xff7a1a));
            b.quad({L, -W * .86f, 16}, {L, W * .86f, 16}, {L, W, nose}, {L, -W, nose}, {1, 0, 0}, hull);
            pair(L + 1.5f, W * .4f, 40, W * .82f, 66, white);
            b.layer = 1;
            face(L + 1.5f, -W * .9f, nose - 26, W * .9f, nose - 10, amber);
            b.layer = 0;
        } else if (look == LK_SERVER) {  // a rack as high as a house, that leans into the wind
            const Rib f0{-L, 14, W * .86f, 44, W, 64, W * .94f}, f1{L, 14, W * .8f, 40, W * .9f, 60, W * .8f};
            loft(b, {f0, f1}, body);
            const Rib r[3] = {{-L * .94f, 62, W * .88f, H * .5f, W * .94f, H, W * .66f}, {L * .5f, 62, W * .88f, H * .5f, W * .94f, H, W * .66f}, {L * .93f, 62, W * .74f, H * .42f, W * .74f, H * .66f, W * .5f}};
            loft(b, {r[0], r[1], r[2]}, {hull, pale, dark, dark, dark}, glass);
            for (int j = 0; j < 4; j++)  // rows of lamps
                for (int i = 0; i < 3; i++) {
                    const float u = .05f + .1f * float((j * 5 + i) % 3) + .3f * i, v = (j < 2 ? .22f + .4f * j : 1.12f + .42f * (j - 2));
                    stripe(r[0], r[1], u, u + (i + j) % 3 * .06f + .1f, v, v + .17f, (i + j) % 3 == 0 ? amber : (i + j) % 3 == 1 ? lime : blue);
                }
            belly(-L * .9f, L * .9f, 14, pink);
            stripe(f0, f1, 0, 1, .55f, 1, pink); stripe(f0, f1, 0, 1, 0, .25f, blue);
            b.layer = 1;
            for (int j = 0; j < 3; j++) face(-L * .94f - 1.5f, -W * .6f, 90 + j * 56.f, W * .6f, 110 + j * 56.f, j & 1 ? amber : red);
            b.layer = 0;
            for (float e : {-1.f, 1.f}) b.quad({-L * .7f, e * 2, H}, {-L * .55f, e * 2, H}, {-L * .72f, e * 2, H + 100}, {-L * .76f, e * 2, H + 100}, {0, e, 0}, pink);  // a fin
            pair(L + 1.5f, W * .3f, 24, W * .78f, 42, white); pair(-L - 1.5f, W * .3f, 30, W * .84f, 46, red);
        } else if (look == LK_ROLLER) {  // a tyre as high as a house, about its own middle. It rolls, see render.cpp
            const int N = 14;
            const float R = L;
            auto Q = [&](int j, float r, float y) { const float a = 2 * float(M_PI) * j / N; return V3(cosf(a) * r, y, sinf(a) * r); };
            for (int j = 0; j < N; j++) {
                const V3 am = Q(j, 1, 0) + Q(j + 1, 1, 0);
                b.quad(Q(j, R, -W * .52f), Q(j + 1, R, -W * .52f), Q(j + 1, R, W * .52f), Q(j, R, W * .52f), am, j & 1 ? pale : dark);
                for (float e : {-1.f, 1.f}) {
                    b.quad(Q(j, R, e * W * .52f), Q(j + 1, R, e * W * .52f), Q(j + 1, R * .74f, e * W), Q(j, R * .74f, e * W), am + V3(0, e * 1.6f, 0), j & 1 ? hull : lit(j % 4 ? 0xffa81f : 0xff4fa8));
                    b.tri(Q(j, R * .74f, e * W), Q(j + 1, R * .74f, e * W), {0, e * W * .55f, 0}, {0, e, 0}, j % 7 == 0 ? white : j & 1 ? dark : blue);
                }
            }
        } else if (look == LK_STRIDER) {  // a cabin on two rows of stilts
            const Rib r[4] = {{-L, 206, W * .7f, 236, W * .9f, H - 14, W * .62f}, {-L * .8f, 188, W * .84f, 236, W, H, W * .72f}, {L * .55f, 188, W * .84f, 236, W, H, W * .72f}, {L, 206, W * .6f, 226, W * .7f, 250, W * .5f}};
            loft(b, {r[0], r[1], r[2], r[3]}, body, glass);
            for (float e : {-1.f, 1.f}) {
                for (float x : {-L * .66f, L * .46f}) stack(b, x, e * (W - 40), {{3, 58, 38}, {42, 26, 20}, {210, 24, 30}}, amber, steel, false), b.quad({x - 58, e * (W - 40) - 38, 3}, {x + 58, e * (W - 40) - 38, 3}, {x + 58, e * (W - 40) + 38, 3}, {x - 58, e * (W - 40) + 38, 3}, {0, 0, -1}, dark);
                b.layer = 1;
                b.quad({-L * .78f, e * LEGROOM / BIG, 187}, {L * .5f, e * LEGROOM / BIG, 187}, {L * .5f, e * (LEGROOM / BIG - 18), 187}, {-L * .78f, e * (LEGROOM / BIG - 18), 187}, {0, 0, -1}, lime);  // how wide the way through is
                b.quad({-L - 2, 0, 232}, {-L - 2, 0, 254}, {-L - 2, e * 60, 284}, {-L - 2, e * 60, 262}, {-1, 0, 0}, lime);  // an arrow: under here
                b.layer = 0;
            }
            stripe(r[1], r[2], 0, 1, .74f, 1, lime); stripe(r[2], r[3], 0, 1, .7f, 1, lime);
            for (int j = 0; j < 3; j++) stripe(r[1], r[2], .06f + .32f * j, .28f + .32f * j, 1.3f, 1.78f, j & 1 ? blue : amber);
            pair(-L - 1.5f, W * .3f, 212, W * .74f, 228, red); pair(L + 1.5f, W * .2f, 212, W * .6f, 226, white);
        } else if (look == LK_SWARM) {  // a dart with two fins
            const V3 nose(L, 0, 30), tail(-L, 0, 34), top(-L * .3f, 0, H);
            for (float e : {-1.f, 1.f}) {
                const V3 tip(-L * .7f, e * W, 26);
                b.tri(nose, tip, top, {0, e, 1}, pale); b.tri(top, tip, tail, {-1, e, 1}, hull); b.tri(nose, tip, tail, {0, 0, -1}, dark);
                b.tri(tip, tip + V3(-24, 0, 44), tip + V3(26, 0, 0), {0, e, 0}, amber); b.tri(tip, tip + V3(-24, 0, 44), tip + V3(26, 0, 0), {0, -e, 0}, amber);
                b.layer = 1;
                b.tri(nose, lerp(nose, tip, .55f), lerp(nose, top, .4f), {0, e, 1}, blue);
                b.tri(lerp(top, tail, .3f), lerp(top, lerp(tip, tail, .5f), .9f), tail, {-1, e, 1}, red);
                b.layer = 0;
            }
        } else {  // a small one, with a beam that holds what it brings
            const Rib r[3] = {{-L, 14, W * .8f, 52, W, H - 26, W * .66f}, {L * .1f, 14, W * .8f, 52, W, H, W * .6f}, {L, 14, W * .6f, 44, W * .74f, 60, W * .5f}};
            loft(b, {r[0], r[1], r[2]}, body, glass);
            stripe(r[0], r[1], 0, 1, .74f, 1, amber); stripe(r[1], r[2], 0, 1, .74f, 1, amber); stripe(r[0], r[1], .15f, .95f, 1.35f, 1.8f, pink); stripe(r[0], r[1], 0, 1, 0, .2f, blue);
            pair(L + 1.5f, W * .2f, 26, W * .6f, 42, white); pair(-L - 1.5f, W * .3f, 32, W * .84f, 50, red);
            for (float e : {-1.f, 1.f}) b.quad({-L, e * 26 - 4, 84}, {-L, e * 26 + 4, 84}, {-350, e * 8 + 3, 84}, {-350, e * 8 - 3, 84}, {0, 0, 1}, white);
        }
        return w.pack.add(b, b.end());
    }
    void hazard(const Hazard& z) {
        if (z.kind == HZ_TANKER || z.kind == HZ_SLIDER) { w.hazards.push_back({}); return; }  // see machine()
        const Frame f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        b.begin(1);
        if (z.kind == HZ_ROTOR) {  // a hub, and three arms with a weight at the end of each
            const int N = 8;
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
                    for (int i = 0; i < 3; i++) {  // warning stripes along it
                        const float x0 = R + 20 + (z.w - R - 160) * i / 3, x1 = x0 + (z.w - R - 160) * .18f;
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
            const Sample k = t.on(z.way, z.s);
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
        } else if (z.kind == HZ_CORRUPT) {  // a tray in the road with jammers round it. The broken ground in it flickers, see render.cpp
            const Sample h = t.on(z.way, z.s);
            const V3 o = t.surface(h, z.lat);
            auto at = [&](float x, float y, float up) {
                const Sample k = t.on(z.way, z.s + x);
                const V3 d = t.surface(k, z.lat + y) + k.u * up - o;
                return V3(dot(d, h.f), dot(d, h.r), dot(d, h.u));
            };
            const int NX = std::max(2, int(z.len / 170)), NY = std::max(2, int(z.w / 110));
            for (int x = 0; x < NX; x++) for (int y = 0; y < NY; y++) {
                const float x0 = z.len * x / NX, x1 = z.len * (x + 1) / NX, y0 = lerpf(-z.w, z.w, float(y) / NY), y1 = lerpf(-z.w, z.w, float(y + 1) / NY);
                const float up = 5 + 7 * float((x * 7 + y * 5) % 4) / 3;  // plates that have come loose
                b.quad(at(x0 + 5, y0 + 5, up), at(x0 + 5, y1 - 5, up), at(x1 - 5, y1 - 5, up), at(x1 - 5, y0 + 5, up), {0, 0, 1}, rgba((x + y) & 1 ? 0x0c2417 : 0x07160e));
            }
            for (int x = 0; x < NX; x++) for (float e : {-1.f, 1.f}) {
                const float x0 = z.len * x / NX, x1 = z.len * (x + 1) / NX;
                b.quad(at(x0, e * z.w, 14), at(x1, e * z.w, 14), at(x1, e * (z.w + 16), 0), at(x0, e * (z.w + 16), 0), {0, e, 1}, lit(0x2a8a4a));
            }
            for (float x : {0.f, z.len})
                for (float s : {-1.f, 1.f}) {
                    const Frame g{at(x, s * (z.w + 30), 0), f.f, f.r, f.u};
                    obox(b, g, {-15, -15, -20}, {15, 15, 34}, rgba(0x241e54));
                    obox(b, g, {-10, -10, 34}, {10, 10, 66}, lit(0x5dff6a));
                }
        } else if (z.kind == HZ_TROJAN) {  // drawn like a Mystery Box: only the plate below gives it away
            for (int j = 0; j < 4; j++) {
                const float a = 1.5708f * j, e = a + 1.0f;
                b.quad({cosf(a) * 46, sinf(a) * 46, 5}, {cosf(e) * 46, sinf(e) * 46, 5}, {cosf(e) * 62, sinf(e) * 62, 5}, {cosf(a) * 62, sinf(a) * 62, 5}, {0, 0, 1}, lit(0xff3a4a));
            }
        } else if (z.kind == HZ_RING) {  // three arcs that turn round the whole road, and never touch it
            const Sample k = t.on(z.way, z.s);
            const float R = k.half + 560;
            const int N = 24;
            for (int j = 0; j < N; j++) if (j % 8 < 6) {
                auto Q = [&](int i, float r, float x) { const float a = 2 * float(M_PI) * i / N; return V3(x, cosf(a) * r, sinf(a) * r); };
                const V3 o = Q(j, 1, 0) + Q(j + 1, 1, 0);
                b.quad(Q(j, R, -70), Q(j + 1, R, -70), Q(j + 1, R, 70), Q(j, R, 70), -o, lit(j % 8 == 5 || j % 8 == 0 ? 0xffffff : th.accent));
                b.quad(Q(j, R + 110, -70), Q(j + 1, R + 110, -70), Q(j + 1, R + 110, 70), Q(j, R + 110, 70), o, rgba(0x2a245c));
                for (float e : {-1.f, 1.f}) b.quad(Q(j, R, e * 70), Q(j + 1, R, e * 70), Q(j + 1, R + 110, e * 70), Q(j, R + 110, e * 70), {e, 0, 0}, rgba(j & 1 ? 0x241e54 : 0x3a3278));
                for (int i : {j, j + 1}) if (i == j ? j % 8 == 0 : j % 8 == 5) b.quad(Q(i, R, -70), Q(i, R, 70), Q(i, R + 110, 70), Q(i, R + 110, -70), Q(i, 1, 0) * 0.f + (i == j ? Q(j, 1, 0) - Q(j + 1, 1, 0) : Q(j + 1, 1, 0) - Q(j, 1, 0)), lit(0xff4fa8));
            }
        } else if (platform(z.kind)) {
            const Deck& d = DECKS[z.deck()];
            const float W = d.w, low = fminf(d.z[0], 0) - 14;
            const bool flap = z.kind == HZ_FLAP, lift = z.kind == HZ_LIFT;
            const uint32_t edge = lit(lift ? 0xffd21f : flap ? 0x55e6ff : z.kind == HZ_TILT ? 0xff4fa8 : th.accent), mark = lit(lift ? 0xff7a1a : 0xf2fcff);
            const uint32_t hull = rgba(0x2a245c), pale = rgba(0x3a3278), dark = rgba(0x1a1640);
            for (int j = 0; j < 3; j++) {
                const float x0 = d.x[j], x1 = d.x[j + 1], z0 = d.z[j], z1 = d.z[j + 1];
                b.quad({x0, -W, z0}, {x1, -W, z1}, {x1, W, z1}, {x0, W, z0}, {0, 0, 1}, j & 1 ? pale : hull);
                for (float e : {-1.f, 1.f}) {
                    b.quad({x0, e * W, low}, {x1, e * W, low}, {x1, e * W, z1}, {x0, e * W, z0}, {0, e, 0}, dark);
                    b.layer = 1;
                    b.quad({x0, e * (W - 34), z0}, {x1, e * (W - 34), z1}, {x1, e * W, z1}, {x0, e * W, z0}, {0, 0, 1}, edge);
                    b.quad({x0, e * (W + 1), z0 - 22}, {x1, e * (W + 1), z1 - 22}, {x1, e * (W + 1), z1}, {x0, e * (W + 1), z0}, {0, e, 0}, edge);
                    b.layer = 0;
                }
            }
            b.quad({d.x[3], -W, low}, {d.x[3], W, low}, {d.x[3], W, d.z[3]}, {d.x[3], -W, d.z[3]}, {1, 0, 0}, hull);
            b.quad({d.x[0], -W, low}, {d.x[3], -W, low}, {d.x[3], W, low}, {d.x[0], W, low}, {0, 0, -1}, dark);
            b.layer = 1;
            const float wide = fminf(W * .62f, 330), from = d.x[0] + (z.kind >= HZ_TILT ? 420 : 130), step = (d.x[3] - from - 260) / 3;
            for (int j = 0; j < 4; j++) {  // up here
                const float x = from + j * step;
                auto on = [&](float x, float y) { return V3(x, y, d.top(x)); };
                for (float e : {-1.f, 1.f})
                    if (const V3 tip = on(x + 90, 0), out = on(x, e * wide), n(0, 0, 1); true) b.quad(tip, tip + V3(60, 0, d.top(x + 150) - d.top(x + 90)), out + V3(60, 0, d.top(x + 60) - d.top(x)), out, n, j & 1 ? mark : edge);
            }
            b.quad({d.x[3] + 1.5f, -W + 20, d.z[3] - 50}, {d.x[3] + 1.5f, W - 20, d.z[3] - 50}, {d.x[3] + 1.5f, W - 20, d.z[3] - 16}, {d.x[3] + 1.5f, -W + 20, d.z[3] - 16}, {1, 0, 0}, mark);
            b.layer = 0;
            if (lift) for (float e : {-1.f, 1.f}) obox(b, f, {-60, e * W * .5f - 50, -330}, {60, e * W * .5f + 50, -14}, rgba(0x4a4488), 0, false);  // its pistons
        } else if (z.kind == HZ_HAMMER) {  // about the middle of the weight. The arm goes up to the beam it hangs from
            const int N = 8;
            const float R = z.w, X = z.len;
            for (int j = 0; j < N; j++) {
                const float a0 = 2 * float(M_PI) * (j + .5f) / N, a1 = 2 * float(M_PI) * (j + 1.5f) / N;
                auto Q = [&](float a, float r, float x) { return V3(x, sinf(a) * r, cosf(a) * r); };
                const V3 o = Q((a0 + a1) / 2, 1, 0);
                b.quad(Q(a0, R, -X), Q(a1, R, -X), Q(a1, R, -X * .55f), Q(a0, R, -X * .55f), o, lit(0xff3a4a)); b.quad(Q(a0, R, X), Q(a1, R, X), Q(a1, R, X * .55f), Q(a0, R, X * .55f), o, lit(0xff3a4a));
                b.quad(Q(a0, R * .86f, -X * .55f), Q(a1, R * .86f, -X * .55f), Q(a1, R * .86f, X * .55f), Q(a0, R * .86f, X * .55f), o, rgba(j & 1 ? 0x2a245c : 0x3a3278));
                for (float e : {-1.f, 1.f}) {
                    b.tri({e * X, 0, 0}, Q(a0, R, e * X), Q(a1, R, e * X), {e, 0, 0}, rgba(j & 1 ? 0x241e54 : 0x3a2a6a));
                    b.layer = 1; b.quad(Q(a0, R * .5f, e * (X + 1)), Q(a1, R * .5f, e * (X + 1)), Q(a1, R * .72f, e * (X + 1)), Q(a0, R * .72f, e * (X + 1)), {e, 0, 0}, lit(j & 1 ? 0xffd21f : 0xff7a1a)); b.layer = 0;
                }
            }
            obox(b, f, {-26, -26, R * .8f}, {26, 26, Hazard::SWING}, rgba(0x4a4488), 0, false);
            obox(b, f, {-110, -90, Hazard::SWING - 30}, {110, 90, Hazard::SWING + 96}, rgba(0x3a3278), lit(0xff6a2a));  // the trolley
            for (float e : {-1.f, 1.f}) b.quad({e * 28, -8, R * .8f}, {e * 28, 8, R * .8f}, {e * 28, 8, Hazard::SWING - 40}, {e * 28, -8, Hazard::SWING - 40}, {e, 0, 0}, lit(0xff7a1a));
        } else if (z.kind == HZ_WIPER) {
            for (int j = 0; j < 3; j++) {
                const float a = 2 * float(M_PI) * j / 3, A = Hazard::ARM;
                const Frame g{{0, 0, 0}, {1, 0, 0}, {0, cosf(a), sinf(a)}, {0, -sinf(a), cosf(a)}};
                obox(b, g, {-22, 60, -A * .7f}, {22, z.w - 90, A * .7f}, rgba(0x3a3278));
                obox(b, g, {-36, z.w - 90, -A * 1.2f}, {36, z.w, A * 1.2f}, lit(0x9dff2e));
                b.layer = 1;
                for (float e : {-1.f, 1.f}) for (int i = 0; i < 3; i++) { const float y = 130 + i * (z.w - 230) / 3; b.quad(g.at(e * 23.5f, y, -A * .7f), g.at(e * 23.5f, y + 70, -A * .7f), g.at(e * 23.5f, y + 104, A * .7f), g.at(e * 23.5f, y + 34, A * .7f), {e, 0, 0}, lit(i & 1 ? 0xffd21f : 0x9dff2e)); }
                b.layer = 0;
            }
            const int N = 9;
            for (int j = 0; j < N; j++) {
                auto Q = [&](int i, float r, float x) { const float a = 2 * float(M_PI) * i / N; return V3(x, cosf(a) * r, sinf(a) * r); };
                b.quad(Q(j, 84, -48), Q(j + 1, 84, -48), Q(j + 1, 84, 48), Q(j, 84, 48), Q(j, 1, 0) + Q(j + 1, 1, 0), rgba(j & 1 ? 0x241e54 : 0x3a2a6a));
                for (float e : {-1.f, 1.f}) b.tri({e * 62, 0, 0}, Q(j, 84, e * 48), Q(j + 1, 84, e * 48), {e, 0, 0}, j % 3 ? rgba(0x241e54) : lit(0x9dff2e));
            }
        } else if (z.kind == HZ_DIE) {
            const float S = z.len, p = S * .19f;
            obox(b, f, {-S, -S, -S}, {S, S, S}, rgba(0x3a2a7a));
            static constexpr uint16_t PIPS[6] = {0x010, 0x101, 0x111, 0x145, 0x155, 0x16d};  // on three by three places
            const V3 X[6] = {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {-1, 0, 0}, {0, 0, -1}};
            b.layer = 1;
            for (int j = 0; j < 6; j++) {
                const V3 n = X[j], x = fabsf(n.z) > .5f ? V3(1, 0, 0) : V3(0, 0, 1), y = cross(n, x), o = n * (S + 1);
                const uint32_t c = lit(j % 3 == 0 ? 0xffd21f : j % 3 == 1 ? 0x55e6ff : 0xff4fa8);
                for (float e : {-1.f, 1.f}) { b.quad(o + x * (e * S) - y * S, o + x * (e * S) + y * S, o + x * (e * S * .9f) + y * S, o + x * (e * S * .9f) - y * S, n, c); b.quad(o + y * (e * S) - x * S * .9f, o + y * (e * S) + x * S * .9f, o + y * (e * S * .9f) + x * S * .9f, o + y * (e * S * .9f) - x * S * .9f, n, c); }
                for (int q = 0; q < 9; q++) if (PIPS[j] >> q & 1) { const V3 m = o + x * ((q % 3 - 1) * S * .55f) + y * ((q / 3 - 1) * S * .55f); b.quad(m + x * p, m + y * p, m - x * p, m - y * p, n, lit(0xf2fcff)); }
            }
            b.layer = 0;
        } else if (z.kind == HZ_BALL) {  // a beach ball of light
            const int N = 10, M = 5;
            auto Q = [&](int j, int i) { const float a = 2 * float(M_PI) * j / N, e = float(M_PI) * i / M; return V3(cosf(a) * sinf(e), sinf(a) * sinf(e), cosf(e)) * z.len; };
            for (int j = 0; j < N; j++) for (int i = 0; i < M; i++) {
                const uint32_t c = i == 2 && j % 2 ? lit(0xf2fcff) : j & 1 ? rgba(0x3a2a7a) : lit(j % 4 ? 0xff7a1a : 0x2fb4ff);
                if (i == 0) b.tri(Q(j, 0), Q(j, 1), Q(j + 1, 1), Q(j, 1) + Q(j + 1, 1), c);
                else if (i == M - 1) b.tri(Q(j, M), Q(j, i), Q(j + 1, i), Q(j, i) + Q(j + 1, i), c);
                else b.quad(Q(j, i), Q(j + 1, i), Q(j + 1, i + 1), Q(j, i + 1), Q(j, i) + Q(j + 1, i + 1), c);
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
                for (float z0 : {31.f, 208.f}) b.quad(Q(a0, R + 1, z0), Q(a1, R + 1, z0), Q(a1, R + 1, z0 + 10), Q(a0, R + 1, z0 + 10), o, lit(0xff3a4a));  // a line of light all round both plates
                b.layer = 0;
            }
        }
        w.hazards.push_back(w.pack.add(b, b.end()));
    }

    // ---- Signs ----
    // A dark board in a frame of light, w and h from its middle to its edges
    void board(V3 o, V3 x, V3 z, V3 in, float W, float H, uint32_t light) {
        auto Q = [&](float a, float c, float d) { return o + x * (a * W) + z * (c * H) + in * d; };
        b.quad(Q(-1, -1, 0), Q(1, -1, 0), Q(1, 1, 0), Q(-1, 1, 0), in, rgba(CONCRETE));
        b.quad(Q(-1, -1, -14), Q(1, -1, -14), Q(1, 1, -14), Q(-1, 1, -14), -in, rgba(0x241e54));
        for (float e : {-1.f, 1.f}) {
            b.quad(Q(-1, e, 0), Q(1, e, 0), Q(1, e, -14), Q(-1, e, -14), z * e, lit(light));
            b.quad(Q(e, -1, 0), Q(e, 1, 0), Q(e, 1, -14), Q(e, -1, -14), x * e, lit(light));
        }
        b.layer = 1;
        const float t0 = 12 / W, t1 = 12 / H;
        for (float e : {-1.f, 1.f}) {
            b.quad(Q(-1, e, 2), Q(1, e, 2), Q(1, e * (1 - t1), 2), Q(-1, e * (1 - t1), 2), in, lit(light));
            b.quad(Q(e, -1, 2), Q(e, 1, 2), Q(e * (1 - t0), 1, 2), Q(e * (1 - t0), -1, 2), in, lit(light));
        }
        b.layer = 0;
    }
    // One thick arrowhead that points along x, r high from its middle
    void arrow(V3 o, V3 x, V3 z, V3 in, float r, uint32_t c) {
        b.layer = 2;
        for (float e : {-1.f, 1.f}) b.quad(o + x * (-r * .75f) + z * (e * r), o + x * (r * .1f) + z * (e * r), o + x * (r * .75f), o + x * (-r * .1f), in, lit(c));
        b.layer = 0;
    }
    // Every bend: where it begins and ends, how far round it goes, and to which side
    struct Bend { int from, to; float angle; float side; };
    std::vector<Bend> bends;
    void findBends() {
        const float step = t.length / n;
        for (int i = 0; i < n; i++) {
            const float at = t.sample[i].bend, side = at > 0 ? 1.f : -1.f;
            if (fabsf(at) < 1 / 7500.f || at * t.sample[t.wrap(i - 1)].bend > 0 && fabsf(t.sample[t.wrap(i - 1)].bend) >= 1 / 7500.f && i) continue;
            int j = i; float sum = 0;
            while (j < n && t.sample[j].bend * side >= 1 / 7500.f) sum += fabsf(t.sample[j++].bend) * step;
            if (sum > .4f) bends.push_back({i, j, sum, side});
            i = j;
        }
    }
    // Whether nothing of the track passes low over this place
    bool roof(const Sample& k, float high) const {
        auto over = [&](const Sample& q, float half) { const V3 d = q.pos - k.pos; const float z = dot(d, k.u); return z > 90 && z < high && dot(d, d) - z * z < (half + k.half) * (half + k.half); };
        for (const Sample& q : t.sample) if (over(q, q.half + 200)) return false;
        for (const Cut& c : t.cuts) for (const Sample& q : c.sample) if (over(q, q.half + 200)) return false;
        return true;
    }
    bool walled(const Sample& k, float s) const { return !(k.flags & ((s < 0 ? TF_OPEN_L | TF_DOOR_L : TF_OPEN_R | TF_DOOR_R) | TF_GAP)); }
    void signs(int from, int to) {
        for (const Bend& q : bends) {
            const uint32_t light = q.angle > 1.9f ? 0xff4fa8 : th.accent;  // pink: a long one
            const float s = -q.side;
            // Boards round the outside, taller than any car, all the way round it
            for (int i = q.from - 5, j = 0; i <= q.to; i += 6, j++) {
                const int at = t.wrap(i);
                if (at < from || at >= to) continue;
                const Sample& k = t.sample[at];
                bool free = k.u.z >= .5f;
                for (int e = -5; e <= 5 && free; e++) free = walled(t.sample[t.wrap(i + e)], s);  // and well clear of the way into a route
                if (!free) continue;
                const float lat = s * (k.half + (s < 0 ? k.outL : k.outR) + 90), h = Track::height(k, s * k.half);
                const V3 x = norm(k.f - k.r * (s * .3f)), in = norm(k.r * -s - k.f * .3f), o = P(k, lat, h + 262);
                if (!roof(k, 700)) continue;
                board(o, x, k.u, in, 330, 130, light);
                for (int e = 0; e < 3; e++) arrow(o + x * (e * 200.f - 200) + in * 5.f, x, k.u, in, 100, (e + j) % 3 == 2 ? 0xffffff : light);
                // On two posts behind it, on arms that the wall carries
                for (float e : {-220.f, 220.f}) {
                    const V3 foot = o + x * e - in * 30.f - k.u * 262.f;
                    const Frame g{foot, x, cross(k.u, x), k.u};
                    obox(b, g, {-11, -11, 30}, {11, 11, 330}, rgba(0x241e54), 0, false);
                    const float to = 76 + s * dot(foot - P(k, lat, h), k.r);  // as far as the wall
                    obox(b, {foot - k.r * (s * to * .5f), k.f, k.r, k.u}, {-9, -to * .5f, 40}, {9, to * .5f, 60}, rgba(0x241e54));
                }
            }
            // Arrows on the road that lead over to the outside, from where to turn in
            for (int j = 0; j < 3; j++) {
                const int i = t.wrap(q.from - 13 + j * 4);
                const Sample& k = t.sample[i];
                if (i < from || i >= to || k.flags & TF_GAP) continue;
                const float a = k.s, d = q.side, y = d * (j * 90.f - 90);
                way = -1;
                for (float e : {-1.f, 1.f}) paint({{a + e * 230, y - d * 190}, {a + e * 230, y - d * 60}, {a, y + d * 210}, {a, y + d * 80}}, lit(mix(light, i / 6 & 1 ? th.road2 : th.road, .42f)), 2);
            }
            // And a sign over the whole road before a real one, that shows the way it goes
            const int g = t.wrap(q.from - 17);
            if (q.angle < .95f || g < from || g >= to) continue;
            const Sample& k = t.sample[g];
            if (k.flags & (TF_GAP | TF_MAG) || !walled(k, -1) || !walled(k, 1) || k.u.z < .85f || !roof(k, 1150)) continue;
            bool shut = true;
            for (int e = -8; e <= 8; e++) shut &= walled(t.sample[t.wrap(g + e)], -1) && walled(t.sample[t.wrap(g + e)], 1);  // its posts are not in the way into a route
            if (!shut) continue;
            const Frame f = frame(k);
            const float Y = k.half + fmaxf(k.outL, k.outR) + 90, H = 1000 + fmaxf(0, Track::height(k, k.half));
            for (float e : {-1.f, 1.f}) {
                obox(b, f, {-26, e * Y - 26, -90}, {26, e * Y + 26, H}, rgba(0x241e54));
                obox(b, f, {-29, e * Y - 7, 40}, {29, e * Y + 7, H - 60}, lit(light));
            }
            obox(b, f, {-22, -Y - 40, H - 40}, {22, Y + 40, H}, rgba(CONCRETE));
            const V3 o = f.at(-40, 0, H - 250), x = f.r, z = f.u, in = -f.f;
            board(o, x, z, in, 560, 235, light);
            const float d = q.side;
            b.layer = 2;
            auto bar = [&](float x0, float z0, float x1, float z1) { b.quad(o + x * (d * x0) + z * z0 + in * 5.f, o + x * (d * x1) + z * z0 + in * 5.f, o + x * (d * x1) + z * z1 + in * 5.f, o + x * (d * x0) + z * z1 + in * 5.f, in, lit(0xffffff)); };
            auto head = [&](V3 p, V3 dir, float r) { const V3 n = cross(dir, in); b.tri(p + n * r, p - n * r, p + dir * (r * 1.25f), in, lit(light)); };
            bar(-330, -170, -250, 90); bar(-330, 90, q.angle > 2.2f ? 230 : 190, 170);
            if (q.angle > 2.2f) { bar(150, -40, 230, 90); head(o + x * (d * 190) - z * 40.f + in * 5.f, -z, 120); }  // all the way back
            else head(o + x * (d * 190) + z * 130.f + in * 5.f, x * d, 135);
            b.layer = 0;
        }
        if (from % 96 == 48) for (int i = from; i < to; i += 4) if (arch(i)) break;
        overhead(from, to);
    }
    // A girder from one place to another. `y`: roughly which way its side faces
    void girder(V3 a, V3 c, V3 y, float r, uint32_t col, uint32_t top) {
        const V3 d = norm(c - a), side = norm(cross(d, y));
        const V3 up = cross(d, side), p[4] = {side * -r - up * r, side * r - up * r, side * r + up * r, side * -r + up * r}, out[4] = {-up, side, up, -side};
        for (int i = 0; i < 4; i++) b.quad(a + p[i], a + p[(i + 1) & 3], c + p[(i + 1) & 3], c + p[i], out[i], i == 2 ? top : col);  // its ends are inside of something, or too small to be missed
    }
    // Whether something can stand over the road here
    bool open(int i, float high) const {
        const Sample& k = t.sample[i];
        if (k.flags & (TF_GAP | TF_MAG | TF_TUNNEL) || k.u.z < .85f) return false;
        for (int e = -5; e <= 5; e++) if (!walled(t.sample[t.wrap(i + e)], -1) || !walled(t.sample[t.wrap(i + e)], 1)) return false;
        for (const Bend& q : bends) if (fabsf(remainderf(float(i - (q.from - 17)), float(n))) < 4) return false;
        for (const Hazard& z : t.hazards) if (z.kind != HZ_TANKER && z.way < 0 && fabsf(apart(z.s, k.s)) < 800) return false;
        return roof(k, high);
    }
    // What a city hangs over its roads between those: lamps, banners, little arches, pipes and bridges. None of it can be hit
    void overhead(int from, int to) {
        const int slot = from / 12, turn = slot / 8 + t.id;
        if (slot % 8 == 4) return;  // the big arch
        if (slot & 1) {
            for (int i = from + 2; i < to; i += 6) if (open(i, 1000)) lamps(i);
            return;
        }
        for (int i = from + 2; i < to; i += 3) {
            if (!open(i, 1500)) continue;
            switch (slot % 8) {
            case 0: archlet(i, turn); break;
            case 2: banner(i, turn); break;
            default: bridge(i, turn);
            }
            return;
        }
    }
    // A street lamp on both sides, that leans in over the road
    void lamps(int i) {
        const Sample& k = t.sample[i];
        const Frame f = frame(k);
        const uint32_t steel = rgba(mix(CONCRETE, th.cold, .22f)), dark = rgba(0x241e54);
        for (float s : {-1.f, 1.f}) {
            bool boards = false;  // round the outside of a bend
            for (const Bend& q : bends) boards |= s != q.side && t.wrap(i - q.from + 8) <= q.to - q.from + 10;
            if (boards) continue;
            const float e = s * (k.half + (s < 0 ? k.outL : k.outR)), Y = e + s * 60, z0 = Track::height(k, s * k.half), H = 760 + z0;
            const uint32_t light = mix(s < 0 ? left : right, 0xffffff, .55f);
            if (!rough) obox(b, f, {-14, fminf(e, Y), -66}, {14, fmaxf(e, Y), -40}, rgba(CONCRETE));
            girder(f.at(0, Y, -66), f.at(0, Y + s * 30, H), f.f, 13, steel, steel);
            const V3 tip = f.at(0, Y - s * 330, H + 90);
            girder(f.at(0, Y + s * 30, H), tip, f.f, 10, steel, steel);
            const Frame g{tip, f.f, f.r, f.u};
            obox(b, g, {-38, -120, -20}, {38, 120, 8}, dark);
            b.layer = 1;
            b.quad(g.at(-32, -112, -21), g.at(32, -112, -21), g.at(32, 112, -21), g.at(-32, 112, -21), -f.u, lit(light));
            if (!rough) for (float x : {-1.f, 1.f}) b.quad(g.at(x * 39, -112, -16), g.at(x * 39, 112, -16), g.at(x * 39, 112, 0), g.at(x * 39, -112, 0), f.f * x, lit(light));
            b.layer = 0;
        }
    }
    // A thin arch of light. Its shape goes with the map
    void archlet(int i, int turn) {
        static constexpr float SHAPES[4][7][2] = {  // across and up, of half the arch
            {{1, -.12f}, {1, .42f}, {.82f, .78f}, {.46f, .96f}, {0, 1}},
            {{1, -.12f}, {1.06f, .5f}, {.62f, .84f}, {0, 1.16f}},
            {{1, -.12f}, {1, .82f}, {.84f, 1}, {0, 1}},
            {{1, -.12f}, {1.18f, .46f}, {.58f, 1}, {0, 1}}};
        static constexpr int COUNT[4] = {5, 4, 4, 4};
        const Sample& k = t.sample[i];
        const Frame f = frame(k);
        const int shape = t.id & 3, N = COUNT[shape];
        const float Y = k.half + fmaxf(k.outL, k.outR) + 90, H = 900 + Track::height(k, k.half);
        const uint32_t steel = rgba(mix(CONCRETE, th.cold, .22f)), dark = rgba(0x241e54);
        for (int g = 0; g < 1 + (turn & 1); g++)
            for (float s : {-1.f, 1.f}) for (int j = 0; j + 1 < N; j++) {
                auto Q = [&](int c, float r, float x) { return f.at(x + g * 260, s * SHAPES[shape][c][0] * (Y + r), SHAPES[shape][c][1] * (H + r)); };
                const V3 out = Q(j, 50, 0) + Q(j + 1, 50, 0) - f.at(g * 260, 0, H * .3f) * 2;
                b.quad(Q(j, 0, -26), Q(j + 1, 0, -26), Q(j + 1, 0, 26), Q(j, 0, 26), -out, lit(mix(s < 0 ? left : right, th.accent, float(j) / N)));
                b.quad(Q(j, 46, -26), Q(j + 1, 46, -26), Q(j + 1, 46, 26), Q(j, 46, 26), out, steel);
                for (float x : {-1.f, 1.f}) b.quad(Q(j, 0, x * 26), Q(j + 1, 0, x * 26), Q(j + 1, 46, x * 26), Q(j, 46, x * 26), f.f * x, dark);
            }
    }
    // Two posts, and between them a banner, a row of flags, or a banner down each post
    void banner(int i, int turn) {
        const Sample& k = t.sample[i];
        const Frame f = frame(k);
        const float Y = k.half + fmaxf(k.outL, k.outR) + 90, H = 960 + Track::height(k, k.half);
        const uint32_t steel = rgba(mix(CONCRETE, th.cold, .22f));
        for (float s : {-1.f, 1.f}) girder(f.at(0, s * Y, -90), f.at(0, s * (Y + 40), H + 120), f.f, 18, steel, steel);
        const int kind = turn % 3;
        if (kind == 2) {
            for (float s : {-1.f, 1.f}) {
                const uint32_t c = s < 0 ? left : right;
                girder(f.at(0, s * (Y + 34), H + 100), f.at(0, s * (Y - 330), H + 100), f.f, 10, steel, steel);
                for (float x : {-1.f, 1.f}) {  // it ends in two points
                    auto Q = [&](float y, float z, float d = 0) { return f.at(x * (3 + d), s * (Y - 20 - y), H + 84 - z); };
                    b.quad(Q(0, 0), Q(290, 0), Q(290, 520), Q(0, 520), f.f * x, rgba(mix(0x241e54, c, .45f)));
                    b.tri(Q(0, 520), Q(145, 520), Q(0, 620), f.f * x, rgba(mix(0x241e54, c, .45f)));
                    b.tri(Q(145, 520), Q(290, 520), Q(290, 620), f.f * x, rgba(mix(0x241e54, c, .45f)));
                    b.layer = 1;
                    for (int j = 0; j < 3; j++) { b.quad(Q(30, 90 + j * 130, 1), Q(145, 180 + j * 130, 1), Q(145, 230 + j * 130, 1), Q(30, 140 + j * 130, 1), f.f * x, lit(c)); b.quad(Q(260, 90 + j * 130, 1), Q(145, 180 + j * 130, 1), Q(145, 230 + j * 130, 1), Q(260, 140 + j * 130, 1), f.f * x, lit(c)); }
                    b.layer = 0;
                }
            }
            return;
        }
        const int N = kind ? 6 : 12;
        auto L = [&](float q, float z, float x = 0) { return f.at(x, lerpf(-Y - 30, Y + 30, q), H + 90 - (kind ? 240 : 620) * q * (1 - q) - z); };
        for (int j = 0; j < N; j++) {
            const float q0 = float(j) / N, q1 = float(j + 1) / N, m = (q0 + q1) / 2;
            const uint32_t c = mix(left, right, m);
            for (float x : {-1.f, 1.f}) {
                if (kind) {  // cloth in one piece, with a bright hem and arrows on it
                    b.quad(L(q0, 0, x * 3), L(q1, 0, x * 3), L(q1, 230, x * 3), L(q0, 230, x * 3), f.f * x, rgba(mix(0x241e54, c, .4f)));
                    b.layer = 1;
                    b.quad(L(q0, 0, x * 4), L(q1, 0, x * 4), L(q1, 16, x * 4), L(q0, 16, x * 4), f.f * x, lit(c));
                    b.quad(L(q0, 214, x * 4), L(q1, 214, x * 4), L(q1, 230, x * 4), L(q0, 230, x * 4), f.f * x, lit(c));
                    b.quad(L(m - .02f, 60, x * 4), L(m + .02f, 60, x * 4), L(m + .05f, 115, x * 4), L(m + .01f, 115, x * 4), f.f * x, lit(th.accent));
                    b.quad(L(m + .01f, 115, x * 4), L(m + .05f, 115, x * 4), L(m + .02f, 170, x * 4), L(m - .02f, 170, x * 4), f.f * x, lit(th.accent));
                    b.layer = 0;
                } else {  // little flags on a line
                    b.quad(L(q0, -7, x), L(q1, -7, x), L(q1, 7, x), L(q0, 7, x), f.f * x, steel);
                    b.tri(L(q0 + .012f, 6, x), L(q1 - .012f, 6, x), L(m, 170, x), f.f * x, j % 3 ? lit(mix(c, CONCRETE, .15f)) : rgba(0xe8e4ff));
                }
            }
        }
    }
    // What the city needs: a bundle of pipes on a frame, or a way across for those who walk
    void bridge(int i, int turn) {
        const Sample& k = t.sample[i];
        const Frame f = frame(k);
        const float Y = k.half + fmaxf(k.outL, k.outR) + 150, H = 1080 + Track::height(k, k.half);
        const uint32_t steel = rgba(mix(CONCRETE, th.cold, .22f)), dark = rgba(0x241e54);
        if (turn & 1) {
            for (float s : {-1.f, 1.f}) for (float x : {-110.f, 110.f}) obox(b, f, {x - 20, s * Y - 20, -120}, {x + 20, s * Y + 20, H + 30}, steel, 0, false);
            for (float x : {-110.f, 110.f}) obox(b, f, {x - 14, -Y - 20, H}, {x + 14, Y + 20, H + 30}, dark);
            for (int p = 0; p < 3; p++) obox(b, f, {p * 90.f - 120, -Y - 260, H + 30}, {p * 90.f - 60, Y + 260, H + 90}, rgba(mix(0x3a3278, p == 1 ? th.warm : th.cold, .3f)), p == 1 ? lit(th.accent) : 0);
            b.layer = 1;
            for (int p = 0; p < 5; p++) for (float x : {-1.f, 1.f}) { const float y = (p - 2) * Y * .4f; b.quad(f.at(x * 126, y - 70, H + 4), f.at(x * 126, y + 70, H + 4), f.at(x * 126, y + 70, H + 24), f.at(x * 126, y - 70, H + 24), f.f * x, lit(p & 1 ? th.accent : p < 2 ? left : right)); }
            b.layer = 0;
            return;
        }
        for (float s : {-1.f, 1.f}) obox(b, f, {-90, s * (Y + 90) - 60, -160}, {90, s * (Y + 90) + 60, H}, steel, 0, false);
        obox(b, f, {-120, -Y - 420, H}, {120, Y + 420, H + 40}, dark);
        obox(b, f, {-130, -Y - 420, H + 210}, {130, Y + 420, H + 236}, steel);
        const int N = 8;
        for (int j = 0; j <= N; j++) { const float y = lerpf(-Y - 400, Y + 400, float(j) / N); for (float x : {-1.f, 1.f}) b.quad(f.at(x * 118, y - 12, H + 40), f.at(x * 118, y + 12, H + 40), f.at(x * 118, y + 12, H + 210), f.at(x * 118, y - 12, H + 210), f.f * x, steel); }
        b.quad(f.at(0, -Y - 400, H + 40), f.at(0, Y + 400, H + 40), f.at(0, Y + 400, H + 210), f.at(0, -Y - 400, H + 210), -f.f, rgba(mix(0x241e54, th.warm, .35f)));  // the light inside
        b.quad(f.at(0, -Y - 400, H + 40), f.at(0, Y + 400, H + 40), f.at(0, Y + 400, H + 210), f.at(0, -Y - 400, H + 210), f.f, rgba(mix(0x241e54, th.warm, .35f)));
        b.layer = 1;
        for (float x : {-1.f, 1.f}) b.quad(f.at(x * 121, -Y - 420, H + 10), f.at(x * 121, Y + 420, H + 10), f.at(x * 121, Y + 420, H + 28), f.at(x * 121, -Y - 420, H + 28), f.f * x, lit(x < 0 ? th.accent : left));
        b.layer = 0;
    }
    // What stands over the road belongs to the place: every map has its own
    bool arch(int i) {
        const Sample& k = t.sample[i];
        if (k.flags & (TF_GAP | TF_MAG | TF_TUNNEL) || !walled(k, -1) || !walled(k, 1) || k.u.z < .85f || !roof(k, 1400)) return false;
        for (int e = -11; e <= 11; e++) if (!walled(t.sample[t.wrap(i + e)], -1) || !walled(t.sample[t.wrap(i + e)], 1)) return false;  // its feet stand well clear of the way into a route
        for (const Bend& q : bends) if (fabsf(remainderf(float(i - (q.from - 17)), float(n))) < 9) return false;  // the big signs come first
        for (const Hazard& z : t.hazards) if (z.kind != HZ_TANKER && z.way < 0 && fabsf(apart(z.s, k.s)) < 1300) return false;
        const Frame f = frame(k);
        const float Y = k.half + fmaxf(k.outL, k.outR) + 130, up = Track::height(k, k.half), H = 980 + up;
        const uint32_t steel = rgba(mix(CONCRETE, th.cold, .22f)), dark = rgba(0x241e54);
        auto beam = [&](V3 a, V3 c, float r, uint32_t col, uint32_t top) {  // a girder between two places
            const V3 d = norm(c - a), y = norm(cross(d, f.f));
            const Frame g{a, d, y, cross(d, y)};
            obox(b, g, {0, -r, -r}, {len(c - a), r, r}, col, top);
        };
        switch (t.id) {
        case 0:  // floodlights of a stadium
            for (float e : {-1.f, 1.f}) { beam(f.at(0, e * Y, -100), f.at(0, e * (Y + 160), H * .6f), 34, steel, steel); beam(f.at(0, e * (Y + 160), H * .6f), f.at(0, e * Y * .6f, H + 120), 30, steel, steel); }
            obox(b, f, {-34, -Y * .62f, H + 80}, {34, Y * .62f, H + 170}, dark, lit(left));
            b.layer = 1;
            for (int j = 0; j < 9; j++) { const float y = (j - 4) * Y * .13f; b.quad(f.at(-36, y - 60, H + 90), f.at(-36, y + 60, H + 90), f.at(-36, y + 60, H + 160), f.at(-36, y - 60, H + 160), -f.f, lit(j & 1 ? 0xf2fcff : 0xffe9a0)); }
            b.layer = 0;
            break;
        case 1:  // the masts and sails of a harbour
            for (float e : {-1.f, 1.f}) {
                beam(f.at(0, e * Y, -140), f.at(0, e * (Y + 120), H + 560), 24, steel, steel);
                for (float q : {-1.f, 1.f}) b.tri(f.at(0, e * (Y + 30), 160), f.at(0, e * (Y + 116), H + 520), f.at(520, e * (Y + 330), 260), f.r * q, lit(mix(e < 0 ? left : right, CONCRETE, .55f)));
            }
            for (int j = 0; j < 8; j++) {  // a line of lanterns hung between them
                auto L = [&](float q) { return f.at(0, lerpf(-Y - 80, Y + 80, q), H + 260 - 700 * q * (1 - q)); };
                beam(L(j / 8.f), L((j + 1) / 8.f), 5, lit(mix(th.accent, CONCRETE, .3f)), lit(th.accent));
                if (j) { const V3 p = L(j / 8.f); obox(b, {p, f.f, f.r, f.u}, {-26, -26, -70}, {26, 26, -14}, lit(j & 1 ? 0xffd27a : 0x9fe8ff)); }
            }
            break;
        case 2: {  // an arch of rock
            const int N = 7;
            float r[N + 1];
            for (int j = 0; j <= N; j++) r[j] = 190 + float((i * 31 + j * 97) % 13) * 13;
            auto Q = [&](int j, float o, float x) { const float a = float(M_PI) * j / N; return f.at(x, -cosf(a) * (Y + 60 + o), sinf(a) * (H + o) - 120); };
            for (int j = 0; j < N; j++) {
                const V3 out = Q(j, 100, 0) + Q(j + 1, 100, 0) - f.at(0, 0, -120) * 2;
                const uint32_t c = rgba(mix(mix(CONCRETE, th.warm, .22f), 0, j & 1 ? .15f : 0));
                b.quad(Q(j, 0, -r[j]), Q(j + 1, 0, -r[j + 1]), Q(j + 1, 0, r[j + 1]), Q(j, 0, r[j]), -out, c);
                b.quad(Q(j, r[j], -r[j] * .5f), Q(j + 1, r[j + 1], -r[j + 1] * .5f), Q(j + 1, r[j + 1], r[j + 1] * .5f), Q(j, r[j], r[j] * .5f), out, c);
                for (float e : {-1.f, 1.f}) {
                    b.quad(Q(j, 0, e * r[j]), Q(j + 1, 0, e * r[j + 1]), Q(j + 1, r[j + 1], e * r[j + 1] * .5f), Q(j, r[j], e * r[j] * .5f), f.f * e, rgba(mix(mix(CONCRETE, th.warm, .3f), 0, j & 1 ? .2f : 0)));
                    b.layer = 1;
                    b.quad(Q(j, 6, e * r[j]), Q(j + 1, 6, e * r[j + 1]), Q(j + 1, 24, e * r[j + 1]), Q(j, 24, e * r[j]), f.f * e, lit(mix(th.accent, CONCRETE, .2f)));
                    b.layer = 0;
                }
            }
            break;
        }
        case 3:  // screens
            for (float e : {-1.f, 1.f}) { obox(b, f, {-30, e * Y - 30, -100}, {30, e * Y + 30, H + 380}, steel); obox(b, f, {-33, e * Y - 6, 60}, {33, e * Y + 6, H + 340}, lit(e < 0 ? left : right)); }
            obox(b, f, {-24, -Y, H - 30}, {24, Y, H + 20}, dark);
            for (float e : {-1.f, 1.f}) {
                const V3 o = f.at(e * 26, 0, H + 210), x = f.r * -e, in = f.f * e;
                board(o, x, f.u, in, Y * .8f, 185, th.accent);
                b.layer = 1;
                for (int j = 0; j < 26; j++) {  // the prices of the day
                    const float h = 40 + float((j * 53 + i * 7) % 230), px = -Y * .74f + j * Y * 1.48f / 26, W = Y * 1.0f / 26;
                    b.quad(o + x * px - f.u * 160.f + in * 4.f, o + x * (px + W) - f.u * 160.f + in * 4.f, o + x * (px + W) + f.u * (h - 160) + in * 4.f, o + x * px + f.u * (h - 160) + in * 4.f, in, lit((j * 7 + i) % 5 < 3 ? 0x5dff6a : 0xff4fa8));
                }
                b.layer = 0;
            }
            break;
        case 4:  // pipes, and something hot in them
            for (float e : {-1.f, 1.f}) obox(b, f, {-60, e * Y - 60, -120}, {60, e * Y + 60, H + 60}, steel, lit(0xff6a2a));
            for (int p = 0; p < 3; p++) {
                const int N = 8;
                const float R = p == 1 ? 74 : 44, x0 = (p - 1) * 170.f, z0 = H + (p == 1 ? 40 : 90);
                for (int j = 0; j < N; j++) {
                    const float a = 2 * float(M_PI) * j / N, e = 2 * float(M_PI) * (j + 1) / N;
                    auto Q = [&](float an, float y) { return f.at(x0 + cosf(an) * R, y, z0 + sinf(an) * R); };
                    for (int q = 0; q < 5; q++) b.quad(Q(a, lerpf(-Y - 90, Y + 90, q / 5.f)), Q(e, lerpf(-Y - 90, Y + 90, q / 5.f)), Q(e, lerpf(-Y - 90, Y + 90, (q + 1) / 5.f)), Q(a, lerpf(-Y - 90, Y + 90, (q + 1) / 5.f)), f.f * cosf((a + e) / 2) + f.u * sinf((a + e) / 2), q & 1 && p == 1 ? lit(j & 1 ? 0xff7a1a : 0xffa83d) : rgba(j & 1 ? 0x3a3278 : 0x2a245c));
                }
            }
            break;
        case 5:  // what is left of a gate
            for (float e : {-1.f, 1.f}) {
                const float lean = e * 90 + float(i % 5) * 22;
                beam(f.at(0, e * Y, -140), f.at(lean, e * (Y + 40), H + (e < 0 ? 300 : -60)), 90, steel, lit(mix(left, CONCRETE, .3f)));
                b.layer = 1;
                for (int j = 0; j < 4; j++) { const float z0 = 120 + j * 190.f; b.quad(f.at(-120, e * Y - 60, z0), f.at(-120, e * Y + 60, z0), f.at(-120, e * Y + 60, z0 + 16), f.at(-120, e * Y - 60, z0 + 16), -f.f, lit(mix(th.accent, CONCRETE, .3f))); }
                b.layer = 0;
            }
            for (int j = 0; j < 4; j++) { const float y = lerpf(-Y * .8f, Y * .5f, j / 3.f), z0 = H + 250 - j * 60; obox(b, {f.at(j * 46 - 70, y, z0), norm(f.f + f.r * (.2f * j - .3f)), norm(f.r - f.f * (.2f * j - .3f)), f.u}, {-70, -Y * .17f, -50}, {70, Y * .17f, 50}, steel, lit(mix(th.accent, CONCRETE, .4f))); }  // the grid holds its pieces where they were
            break;
        case 6: {  // rings of the tower
            const int N = 14;
            auto Q = [&](int j, float r, float x) { const float a = 2 * float(M_PI) * j / N; return f.at(x, cosf(a) * (Y + r), 260 + up * .5f + sinf(a) * (H - 100 + r)); };
            for (int j = 0; j < N; j++) {
                const V3 out = Q(j, 10, 0) + Q(j + 1, 10, 0) - f.at(0, 0, 260) * 2;
                b.quad(Q(j, 0, -40), Q(j + 1, 0, -40), Q(j + 1, 0, 40), Q(j, 0, 40), -out, lit(j % 3 ? mix(left, right, float(j) / N) : 0xffffff));
                b.quad(Q(j, 70, -40), Q(j + 1, 70, -40), Q(j + 1, 70, 40), Q(j, 70, 40), out, steel);
                for (float e : {-1.f, 1.f}) b.quad(Q(j, 0, e * 40), Q(j + 1, 0, e * 40), Q(j + 1, 70, e * 40), Q(j, 70, e * 40), f.f * e, dark);
            }
            break;
        }
        case 8: {  // a gate of building blocks
            static constexpr uint32_t C[4] = {0x3ee0ff, 0xffc22e, 0xff5fb0, 0x7dff6a};
            auto block = [&](float x, float y, float z, float r, int c) {
                const Frame g{f.at(x, y, z), norm(f.f + f.r * (.12f * ((c * 7 + i) % 3 - 1))), norm(f.r - f.f * (.12f * ((c * 7 + i) % 3 - 1))), f.u};
                obox(b, g, {-r, -r, -r}, {r, r, r}, rgba(mix(0x241e54, C[c & 3], .34f)), rgba(mix(0x3a3278, C[c & 3], .4f)));
                b.layer = 1;
                for (float e : {-1.f, 1.f}) { b.quad(g.at(e * (r + 2), 0, -r * .6f), g.at(e * (r + 2), r * .6f, 0), g.at(e * (r + 2), 0, r * .6f), g.at(e * (r + 2), -r * .6f, 0), g.f * e, lit(C[c & 3])); }
                b.layer = 0;
            };
            for (float e : {-1.f, 1.f}) for (int j = 0; j < 4; j++) block((j & 1) * 24.f, e * (Y + 60), -40 + j * 300.f, 148, j + (e > 0) + i);
            for (int j = 0; j < 5; j++) block(0, (j - 2) * (Y + 60) * .42f, H + 330 - 40 * (j == 2 ? -1 : 0), 128, j * 3 + i);
            obox(b, f, {-70, -Y - 200, H + 150}, {70, Y + 200, H + 200}, steel, lit(th.accent));
            break;
        }
        case 9:  // columns of basalt that lean together
            for (float e : {-1.f, 1.f}) for (int c = 0; c < 4; c++) {
                const int N = 6;
                const float r = 150 - c * 18.f, h = H * (1.45f - .3f * c), x0 = (c - 1.5f) * 230;
                auto Q = [&](int j, float t, float rr) { const float a = 2 * float(M_PI) * j / N; return f.at(x0 + cosf(a) * rr, e * (Y + 120 - t * t * 330) + sinf(a) * rr, -160 + t * (h + 160)); };
                for (int j = 0; j < N; j++) {
                    const V3 m = Q(j, 0, 1) + Q(j + 1, 0, 1) - Q(0, 0, 0) * 2;
                    b.quad(Q(j, 0, r), Q(j + 1, 0, r), Q(j + 1, 1, r * .8f), Q(j, 1, r * .8f), m, rgba(mix(CONCRETE, th.warm, j & 1 ? .12f : .22f)));
                    b.tri(Q(0, 1, 0), Q(j, 1, r * .8f), Q(j + 1, 1, r * .8f), {0, 0, 1}, lit(mix(th.left, CONCRETE, .3f)));
                    b.layer = 1;
                    if (j % 2 == 0) b.quad(Q(j, .15f, r * .985f), Q(j + 1, .15f, r * .985f), Q(j + 1, .19f, r * .985f), Q(j, .19f, r * .985f), m, lit(mix(th.left, CONCRETE, .2f)));
                    b.layer = 0;
                }
            }
            break;
        case 10:  // bumpers on posts, and a rail between them
            for (float e : {-1.f, 1.f}) {
                const int N = 10;
                obox(b, f, {-46, e * (Y + 40) - 46, -120}, {46, e * (Y + 40) + 46, H + 130}, steel);
                auto Q = [&](int j, float r, float z) { const float a = 2 * float(M_PI) * j / N; return f.at(cosf(a) * r, e * (Y + 40) + sinf(a) * r, z); };
                for (int k = 0; k < 2; k++) for (int j = 0; j < N; j++) {
                    const float z = H - k * 430, r = 270 - k * 60.f;
                    const V3 m = Q(j, 1, 0) + Q(j + 1, 1, 0) - Q(0, 0, 0) * 2;
                    b.quad(Q(j, r, z), Q(j + 1, r, z), Q(j + 1, r, z + 90), Q(j, r, z + 90), m, lit(j & 1 ? 0xffffff : k ? th.accent : e < 0 ? left : right));
                    b.quad(Q(j, r, z + 90), Q(j + 1, r, z + 90), Q(j + 1, r * .5f, z + 170), Q(j, r * .5f, z + 170), m + V3(0, 0, 2), rgba(j & 1 ? 0x3a3278 : 0x2a245c));
                    b.quad(Q(j, r, z), Q(j + 1, r, z), Q(j + 1, r * .4f, z - 60), Q(j, r * .4f, z - 60), m - V3(0, 0, 2), dark);
                }
            }
            obox(b, f, {-24, -Y, H + 70}, {24, Y, H + 120}, dark, lit(th.accent));
            b.layer = 1;
            for (int j = 0; j < 11; j++) for (float x : {-1.f, 1.f}) { const float y = (j - 5) * Y * .17f; b.quad(f.at(x * 26, y, H + 70), f.at(x * 26, y + 34, H + 96), f.at(x * 26, y, H + 122), f.at(x * 26, y - 34, H + 96), f.f * x, lit(j & 1 ? th.left : th.right)); }
            b.layer = 0;
            break;
        case 11:  // the legs of one of them. The rest of it is up there
            for (float e : {-1.f, 1.f}) {
                const float y = e * (Y + 170);
                obox(b, f, {-260, y - 170, -140}, {330, y + 170, 130}, dark, steel);
                obox(b, f, {-100, y - 100, 130}, {100, y + 100, H * .62f}, steel);
                obox(b, f, {-150, y - 140, H * .58f}, {170, y + 140, H * .58f + 230}, rgba(mix(0x3a3278, th.warm, .2f)), dark);
                beam(f.at(0, y, H * .78f), f.at(0, e * Y * .52f, H + 420), 105, steel, dark);
                b.layer = 1;
                b.quad(f.at(-153, y - 90, H * .58f + 70), f.at(-153, y + 90, H * .58f + 70), f.at(-153, y + 90, H * .58f + 130), f.at(-153, y - 90, H * .58f + 130), -f.f, lit(e < 0 ? left : right));
                for (int j = 0; j < 3; j++) b.quad(f.at(-263, y - 130 + j * 95, -20), f.at(-263, y - 70 + j * 95, -20), f.at(-263, y - 70 + j * 95, 90), f.at(-263, y - 130 + j * 95, 90), -f.f, lit(mix(th.accent, CONCRETE, .3f)));
                b.layer = 0;
            }
            obox(b, f, {-190, -Y * .66f, H + 340}, {190, Y * .66f, H + 620}, rgba(0x2a245c), dark);
            b.layer = 1;
            b.quad(f.at(-192, -Y * .3f, H + 420), f.at(-192, Y * .3f, H + 420), f.at(-192, Y * .2f, H + 540), f.at(-192, -Y * .2f, H + 540), -f.f, lit(th.accent));
            b.layer = 0;
            break;
        case 12:  // a rainbow of cubes that nothing holds up
            for (int j = 0; j < 13; j++) {
                const float a = float(M_PI) * (j + .5f) / 13, r = 74 + float((j * 5 + i) % 4) * 14;
                const Frame g{f.at(0, -cosf(a) * (Y + 80), 120 + sinf(a) * (H + 40)), f.f, f.r * sinf(a) + f.u * cosf(a), f.u * sinf(a) - f.r * cosf(a)};
                obox(b, g, {-r, -r, -r}, {r, r, r}, rgba(mix(0x3a3278, mix(th.left, th.right, j / 12.f), .3f)), rgba(mix(0x4a4488, mix(th.left, th.right, j / 12.f), .4f)));
                b.layer = 1;
                b.quad(g.at(-r * .8f, -r * .8f, -r - 2), g.at(r * .8f, -r * .8f, -r - 2), g.at(r * .8f, r * .8f, -r - 2), g.at(-r * .8f, r * .8f, -r - 2), -g.u, lit(mix(th.left, th.right, j / 12.f)));
                b.layer = 0;
            }
            break;
        case 13:  // a cog on each side, and the hands of a clock between them
            for (float e : {-1.f, 1.f}) {
                const int N = 10;
                const float y = e * (Y + 330), R = 420, z = H * .72f;
                obox(b, f, {-30, y - 60, -160}, {90, y + 60, z}, dark);
                auto Q = [&](float a, float r, float x) { return f.at(x, y + cosf(a) * r, z + sinf(a) * r); };
                for (int j = 0; j < N; j++) {
                    const float a0 = 2 * float(M_PI) * (j + (i % 3) * .3f) / N, a1 = a0 + 2 * float(M_PI) / N, am = a0 + .5f * (a1 - a0);
                    for (float x : {-1.f, 1.f}) b.quad(Q(a0, R * .5f, x * 60), Q(a1, R * .5f, x * 60), Q(a1, R, x * 60), Q(a0, R, x * 60), f.f * x, j & 1 ? steel : rgba(mix(0x3a3278, th.left, .2f)));
                    b.quad(Q(a0, R, -60), Q(a1, R, -60), Q(a1, R, 60), Q(a0, R, 60), Q(am, 1, 0) - Q(0, 0, 0), dark);
                    b.quad(Q(a0, R * .5f, -60), Q(a1, R * .5f, -60), Q(a1, R * .5f, 60), Q(a0, R * .5f, 60), Q(0, 0, 0) - Q(am, 1, 0), lit(e < 0 ? left : right));
                    for (float x : {-1.f, 1.f}) b.quad(Q(a0, R, x * 60), Q(am, R, x * 60), Q(am, R * 1.18f, x * 60), Q(a0, R * 1.18f, x * 60), f.f * x, steel);
                }
            }
            beam(f.at(0, -Y - 200, H + 90), f.at(0, Y + 200, H + 90), 34, steel, lit(th.accent));
            beam(f.at(0, 0, H + 90), f.at(0, 190 * (i % 2 ? 1 : -1), H + 400), 20, lit(th.right), lit(th.right));
            beam(f.at(0, 0, H + 90), f.at(0, 330 * (i % 2 ? -1 : 1), H + 200), 16, lit(th.accent), lit(th.accent));
            break;
        case 14:  // two trees that have grown together over the road, drawn with a ruler
            for (float e : {-1.f, 1.f}) {
                const V3 p[4] = {f.at(0, e * (Y + 60), -160), f.at(40, e * (Y + 130), H * .5f), f.at(0, e * (Y - 60), H + 60), f.at(-30, e * Y * .12f, H + 420)};
                for (int j = 0; j < 3; j++) beam(p[j], p[j + 1], 46 - j * 12.f, steel, lit(mix(e < 0 ? left : right, CONCRETE, .25f)));
                for (int j = 0; j < 4; j++) { const V3 o = lerp(p[1 + j / 2], p[2 + j / 2], j & 1 ? .75f : .25f), t = o + f.r * (e * (j & 1 ? -120.f : 330.f)) + f.u * (330.f + 60 * j) + f.f * (j & 1 ? 160.f : -160.f); beam(o, t, 11, lit(mix(th.accent, CONCRETE, .35f)), lit(th.accent)); }
            }
            break;
        case 15:  // gates within gates, and something that looks back at you
            for (int g = 0; g < 3; g++) {
                const float q = g * 170.f, s = 1 + g * .16f, x = g * 210.f - 210;
                const V3 p[6] = {f.at(x, -(Y + 40) * s, -160), f.at(x, -(Y + 200) * s, H * .5f), f.at(x, -(Y + 200) * .45f * s, H + 160 + q), f.at(x, (Y + 200) * .45f * s, H + 160 + q), f.at(x, (Y + 200) * s, H * .5f), f.at(x, (Y + 40) * s, -160)};
                for (int j = 0; j < 5; j++) beam(p[j], p[j + 1], 58 - g * 10.f, g & 1 ? dark : steel, lit(mix(g == 1 ? th.right : th.left, CONCRETE, .2f)));
            }
            b.layer = 1;
            for (float e : {-1.f, 1.f}) b.quad(f.at(-272, e * 60, H + 120), f.at(-272, e * 330, H + 210), f.at(-272, e * 290, H + 300), f.at(-272, e * 70, H + 200), -f.f, lit(0xff2a3c));
            b.layer = 0;
            break;
        default:  // horns that reach for the black sun
            for (float e : {-1.f, 1.f}) {
                V3 p = f.at(0, e * Y, -160);
                float r = 110;
                for (int j = 1; j <= 5; j++) {
                    const float a = j * .36f;
                    const V3 q = f.at(j * j * 14.f, e * (Y + 190 * sinf(a * 1.3f) - 24.f * j * j), -160 + j * (H + 420) / 5);
                    const float s1 = 110 * (1 - j / 5.2f);
                    for (int c = 0; c < 4; c++) {
                        const float a0 = c * float(M_PI) / 2, a1 = a0 + float(M_PI) / 2;
                        auto O = [&](V3 o, float an, float z) { return o + f.f * (cosf(an) * z) + f.r * (sinf(an) * z); };
                        b.quad(O(p, a0, r), O(p, a1, r), O(q, a1, s1), O(q, a0, s1), f.f * cosf(a0 + .785f) + f.r * sinf(a0 + .785f), rgba(c & 1 ? 0x1a1030 : 0x2a1a44));
                        b.layer = 1;
                        if (c < 2) b.quad(O(p, a0, r + 3), O(q, a0, s1 + 3), O(lerp(p, q, .92f), a0 + .16f, s1 + 4), O(lerp(p, q, .1f), a0 + .16f, r + 4), f.f * cosf(a0) + f.r * sinf(a0), lit(mix(th.accent, 0xffd27a, .4f)));
                        b.layer = 0;
                    }
                    p = q; r = s1;
                }
            }
        }
        return true;
    }
    float apart(float a, float c) const { float d = c - a; if (d > t.length / 2) d -= t.length; if (d < -t.length / 2) d += t.length; return d; }

    // ---- What moves in the background: machines in the air, and robots, gears and cranes beside the track ----
    std::vector<V3> stands;  // where the ones on the ground are
    void prop(PropKind kind) {
        const Frame f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        const uint32_t hull = rgba(mix(0x2a245c, th.cold, .15f)), pale = rgba(0x4a4488), dark = rgba(0x1a1640), a = lit(left), c = lit(right), e0 = lit(th.accent), white = lit(0xf2fcff);
        b.out.clear();
        b.begin(1);
        auto stack = [&](float x, float y, std::initializer_list<Slab> q, uint32_t side, uint32_t top) { ::stack(b, x, y, q, side, top); };
        switch (kind) {
        case PR_DRONE:  // four rotors round one eye
            loft(b, {{-96, -24, 40, 4, 62, 26, 34}, {10, -34, 66, 0, 92, 40, 50}, {112, -20, 34, -2, 48, 16, 26}}, {dark, hull, pale, dark, dark}, e0);
            b.layer = 1; b.quad({113.5f, -26, -14}, {113.5f, 26, -14}, {113.5f, 26, 6}, {113.5f, -26, 6}, {1, 0, 0}, lit(0xff3a4a)); b.layer = 0;
            for (float x : {-1.f, 1.f}) for (float y : {-1.f, 1.f}) {
                const V3 o(x * 170, y * 170, 14), w = norm(V3(-y, x, 0)) * 13, d = norm(V3(x, y, 0)) * 74, root(x * 30, y * 50, 8);
                for (float s : {-1.f, 1.f}) {
                    b.quad(root - w, root + w, o - d + w, o - d - w, {0, 0, s}, pale);
                    for (int j = 0; j < 6; j++) {
                        auto Q = [&](int i, float r) { const float an = 1.0472f * float(i); return o + V3(cosf(an) * r, sinf(an) * r, 0); };
                        b.quad(Q(j, 58), Q(j + 1, 58), Q(j + 1, 88), Q(j, 88), {0, 0, s}, x > 0 ? a : c);
                    }
                }
            }
            break;
        case PR_HAULER: {  // a freighter: a long spine with containers under it, and a bridge at the bow
            const uint32_t cargo = rgba(mix(0x3a3278, th.accent, .25f));
            loft(b, {{-1040, 20, 130, 80, 230, 170, 110}, {-820, 40, 90, 90, 150, 190, 90}, {640, 40, 90, 90, 150, 190, 90}}, {dark, hull, pale, dark, dark});
            const Rib r[3] = {{600, -60, 170, 70, 240, 240, 150}, {800, -70, 170, 60, 240, 230, 150}, {1060, -10, 60, 30, 90, 70, 50}};
            loft(b, {r[0], r[1], r[2]}, {dark, hull, pale, dark, dark}, white);
            b.layer = 1;
            band(b, r[0], r[1], 0, 1, .7f, 1, e0); band(b, r[1], r[2], 0, 1, .7f, 1, e0);
            for (float s : {-1.f, 1.f}) b.quad({-1041.5f, s * 130 - 60, 60}, {-1041.5f, s * 130 + 60, 60}, {-1041.5f, s * 110 + 50, 120}, {-1041.5f, s * 110 - 50, 120}, {-1, 0, 0}, lit(0x9fe8ff));
            b.layer = 0;
            for (int j = 0; j < 4; j++) {
                const float x = -790 + j * 340.f;
                const Rib p{x, -120, 230, -60, 280, 60, 280}, q{x + 300, -120, 230, -60, 280, 60, 280};
                loft(b, {p, q}, {dark, j % 3 ? hull : cargo, pale, dark, dark});
                b.layer = 1;
                band(b, p, q, .06f, .94f, 1.4f, 1.6f, j & 1 ? c : a);
                b.quad({x + 30, -180, -121}, {x + 270, -180, -121}, {x + 270, 180, -121}, {x + 30, 180, -121}, {0, 0, -1}, lit(mix(th.accent, CONCRETE, j & 1 ? .3f : .6f)));
                b.layer = 0;
            }
            break;
        }
        case PR_RAY: {  // a glider that beats its wings: its height is drawn in and out
            const V3 nose(420, 0, 30), tail(-330, 0, 10), top(0, 0, 90), low(0, 0, -50);
            for (float s : {-1.f, 1.f}) {
                const V3 tip(-140, s * 620, 170), back(-250, s * 170, 20);
                b.tri(nose, tip, top, {0, 0, 1}, hull); b.tri(top, tip, back, {0, 0, 1}, pale); b.tri(top, back, tail, {0, 0, 1}, hull);
                b.tri(nose, tip, low, {0, 0, -1}, dark); b.tri(low, tip, back, {0, 0, -1}, lit(mix(s < 0 ? left : right, CONCRETE, .55f))); b.tri(low, back, tail, {0, 0, -1}, dark);
                b.layer = 1;
                b.tri(nose, tip, lerp(nose, tip, .96f) - V3(60, 0, 0), {0, 0, 1}, s < 0 ? a : c); b.tri(nose, tip, lerp(nose, tip, .96f) - V3(60, 0, 0), {0, 0, -1}, s < 0 ? a : c);
                b.layer = 0;
            }
            b.tri(tail, {-900, 0, 60}, tail + V3(0, 14, 0), {0, 0, 1}, e0); b.tri(tail, {-900, 0, 60}, tail + V3(0, 14, 0), {0, 0, -1}, e0);
            break;
        }
        case PR_SHARD:  // a cube that has come apart, and turns
            for (int j = 1; j < 7; j++) {
                const V3 d(j & 1 ? 1 : -1, j & 2 ? 1 : -1, j & 4 ? 1 : -1);
                const float gap = 130 + 40.f * (j * 5 % 3), s = 84 + 14.f * (j * 3 % 4);
                obox(b, {d * gap, f.f, f.r, f.u}, {-s, -s, -s}, {s, s, s}, j % 3 ? hull : dark, j % 3 == 0 ? e0 : pale);
            }
            obox(b, f, {-70, -70, -70}, {70, 70, 70}, e0);
            break;
        case PR_ROBOT:  // a giant of the works. It stands with its feet at 0
            for (float s : {-1.f, 1.f}) {
                stack(30, s * 210, {{0, 190, 116}, {60, 180, 106}, {120, 70, 62}}, dark, pale);
                stack(0, s * 206, {{110, 62, 56}, {400, 84, 74}, {500, 96, 84}, {560, 66, 66}, {860, 86, 82}}, hull, pale);
                b.layer = 1; b.quad({93, s * 206 - 50, 412}, {93, s * 206 + 50, 412}, {98, s * 206 + 56, 492}, {98, s * 206 - 56, 492}, {1, 0, 0}, s < 0 ? a : c); b.layer = 0;
            }
            stack(0, 0, {{830, 120, 270}, {940, 140, 310}, {1010, 90, 160}, {1090, 100, 180}}, dark, pale);
            stack(0, 0, {{1070, 120, 210}, {1380, 200, 400}, {1500, 180, 390}, {1580, 100, 200}}, hull, pale);
            stack(20, 0, {{1580, 80, 80}, {1660, 130, 140}, {1740, 125, 132}, {1810, 80, 90}}, pale, hull);
            b.layer = 1;
            b.quad({152, -118, 1668}, {152, 118, 1668}, {147, 112, 1728}, {147, -112, 1728}, {1, 0, 0}, white);
            for (float s : {-1.f, 1.f}) {  // light down its sides, and a ring of it on the chest
                for (float q : {-1.f, 1.f}) b.quad({q * 136, s * 150, 1100}, {q * 136, s * 190, 1100}, {q * 201, s * 350, 1380}, {q * 201, s * 300, 1380}, {q, 0, -.2f}, s < 0 ? a : c);
                b.quad({202, s * 90, 1390}, {202, s * 120, 1390}, {184, s * 90, 1490}, {184, s * 64, 1490}, {1, 0, .2f}, e0);
            }
            b.quad({202, -120, 1384}, {202, 120, 1384}, {198, 116, 1408}, {198, -116, 1408}, {1, 0, .2f}, e0);
            b.tri({-10, 96, 1800}, {14, 112, 1800}, {0, 128, 1990}, {0, 1, 0}, lit(0xff3a4a)); b.tri({-10, 96, 1800}, {14, 112, 1800}, {0, 128, 1990}, {0, -1, 0}, lit(0xff3a4a));
            b.layer = 0;
            break;
        case PR_ARMS:  // its arms, about the axis through both shoulders
                        for (float s : {-1.f, 1.f}) {
                stack(0, s * 480, {{-130, 60, 60}, {-20, 116, 100}, {110, 84, 76}}, pale, s < 0 ? a : c);
                stack(0, s * 490, {{-480, 50, 50}, {-100, 66, 66}}, hull, hull);
                obox(b, f, {-70, s * 490 - 70, -560}, {400, s * 490 + 70, -440}, pale, hull);
                obox(b, f, {400, s * 490 - 30, -600}, {560, s * 490 + 30, -400}, s < 0 ? a : c);  // a baton of light in each hand
            }
            break;
        case PR_GEAR: {  // it turns about x
            const int N = 12;
            const V3 X(1, 0, 0);
            auto Q = [&](float an, float r, float x) { return V3(x, cosf(an) * r, sinf(an) * r); };
            const float step = 2 * float(M_PI) / N;
            for (int j = 0; j < N; j++) {
                const float a0 = step * j, a1 = a0 + step, u0 = a0 + step * .2f, u1 = a1 - step * .2f, v0 = a0 + step * .32f, v1 = a1 - step * .32f;
                const V3 out = Q(a0 + step * .5f, 1, 0);
                const uint32_t body = j & 1 ? pale : hull;
                for (float s : {-1.f, 1.f}) {
                    b.quad(Q(a0, 540, s * 90), Q(a1, 540, s * 90), Q(a1, 800, s * 90), Q(a0, 800, s * 90), X * s, hull);
                    b.quad(Q(u0, 770, s * 90), Q(u1, 770, s * 90), Q(v1, 965, s * 70), Q(v0, 965, s * 70), X * s, body);
                    if (j % 2 == (s > 0)) { b.layer = 1; b.quad(Q(a0 + .06f, 600, s * 92), Q(a1 - .06f, 600, s * 92), Q(a1 - .06f, 690, s * 92), Q(a0 + .06f, 690, s * 92), X * s, j & 2 ? a : c); b.layer = 0; }
                }
                b.quad(Q(a0, 800, -90), Q(a1, 800, -90), Q(a1, 800, 90), Q(a0, 800, 90), out, dark);
                b.quad(Q(a0, 540, -90), Q(a1, 540, -90), Q(a1, 540, 90), Q(a0, 540, 90), -out, dark);
                b.quad(Q(v0, 965, -70), Q(v1, 965, -70), Q(v1, 965, 70), Q(v0, 965, 70), out, body);
                b.quad(Q(u0, 780, -90), Q(v0, 965, -70), Q(v0, 965, 70), Q(u0, 780, 90), Q(a0 - .6f, 1, 0), dark);
                b.quad(Q(u1, 780, -90), Q(v1, 965, -70), Q(v1, 965, 70), Q(u1, 780, 90), Q(a1 + .6f, 1, 0), dark);
            }
            for (int j = 0; j < 6; j++) {
                const float a0 = 1.0472f * float(j), a1 = a0 + 1.0472f;
                for (float s : {-1.f, 1.f}) b.tri({s * 150, 0, 0}, Q(a0, 190, s * 110), Q(a1, 190, s * 110), X * s, j & 1 ? pale : e0);
                b.quad(Q(a0, 190, -110), Q(a1, 190, -110), Q(a1, 190, 110), Q(a0, 190, 110), Q(a0 + .52f, 1, 0), dark);
                if (j & 1) continue;
                const V3 w = Q(a0 + 1.5708f, 56, 0);
                for (float s : {-1.f, 1.f}) {  // a spoke
                    b.quad(Q(a0, 160, s * 60) - w, Q(a0, 160, s * 60) + w, Q(a0, 570, s * 60) + w, Q(a0, 570, s * 60) - w, X * s, pale);
                    b.quad(Q(a0, 160, -60) + w * s, Q(a0, 160, 60) + w * s, Q(a0, 570, 60) + w * s, Q(a0, 570, -60) + w * s, w * s, hull);
                }
            }
            break;
        }
        case PR_BLOCKS: {  // four cubes that belong together. It is looking for its gap
            static constexpr int8_t AT[4][2] = {{-1, 0}, {0, 0}, {1, 0}, {1, 1}};
            for (int j = 0; j < 4; j++) {
                const V3 o(0, AT[j][0] * 170.f - 40, AT[j][1] * 170.f - 60);
                obox(b, {o, f.f, f.r, f.u}, {-82, -82, -82}, {82, 82, 82}, hull, pale);
                b.layer = 1;
                for (float s : {-1.f, 1.f}) b.quad(o + V3(s * 83, -56, -56), o + V3(s * 83, 56, -56), o + V3(s * 83, 56, 56), o + V3(s * 83, -56, 56), {s, 0, 0}, j == 3 ? e0 : a);
                b.quad(o + V3(-56, -56, -83), o + V3(56, -56, -83), o + V3(56, 56, -83), o + V3(-56, 56, -83), {0, 0, -1}, j & 1 ? c : a);
                b.layer = 0;
            }
            break;
        }
        case PR_CRITTER: {  // somebody's first game character, ten pixels wide: ears, eyes and four feet
            static const char* const ROW[8] = {"#........#", "##......##", "##########", "##.####.##", "##########", ".###..###.", "..######..", ".#.#..#.#."};
            const float p = 62;
            for (int j = 0; j < 8; j++) for (int k = 0; k < 10; k++) if (ROW[j][k] == '#') {
                int e = k; while (e < 10 && ROW[j][e] == '#') e++;
                const float y0 = (k - 5) * p, y1 = (e - 5) * p, z = (4 - j) * p;
                for (float s : {-1.f, 1.f}) b.quad({s * 40, y0, z - p}, {s * 40, y1, z - p}, {s * 40, y1, z}, {s * 40, y0, z}, {s, 0, 0}, j < 3 ? c : a);
                b.quad({-40, y0, z - p}, {40, y0, z - p}, {40, y1, z - p}, {-40, y1, z - p}, {0, 0, -1}, hull);
                k = e;
            }
            break;
        }
        case PR_TOP: {  // a spinning top, on its point
            const int N = 10;
            static constexpr float R[6] = {0, 330, 520, 420, 90, 70}, Z[6] = {-650, -120, 60, 250, 380, 640};
            for (int k = 0; k < 5; k++) for (int j = 0; j < N; j++) {
                auto Q = [&](int i, int l) { const float an = 2 * float(M_PI) * i / N; return V3(cosf(an) * R[l], sinf(an) * R[l], Z[l]); };
                const V3 out = Q(j, 2) + Q(j + 1, 2) + V3(0, 0, k < 1 ? -900.f : k > 1 ? 900.f : 0);
                const uint32_t col = k == 1 ? (j & 1 ? a : c) : k == 3 ? (j & 1 ? hull : e0) : j & 1 ? hull : pale;
                if (!k) b.tri(Q(j, 0), Q(j, 1), Q(j + 1, 1), out, col); else b.quad(Q(j, k), Q(j + 1, k), Q(j + 1, k + 1), Q(j, k + 1), out, col);
            }
            break;
        }
        default:  // PR_CRANE: a boom that swings round on its mast, with something on the hook
            obox(b, f, {-160, -160, -120}, {160, 160, 160}, pale, hull);
            obox(b, f, {-700, -70, 160}, {1500, 70, 270}, hull, pale);
            obox(b, f, {-760, -150, 60}, {-520, 150, 300}, dark, e0);
            obox(b, f, {-40, -40, 270}, {40, 40, 640}, dark, lit(0xff3a4a));
            for (float x : {-640.f, 1380.f}) for (float s : {-1.f, 1.f}) b.quad({0, s * 8, 636}, {0, s * 8 + 14, 636}, {x, s * 8 + 14, 262}, {x, s * 8, 262}, {0, 0, s}, lit(mix(th.accent, CONCRETE, .3f)));
            obox(b, f, {1210, -8, -420}, {1226, 8, 160}, white, 0, false);
            obox(b, f, {1080, -140, -640}, {1356, 140, -420}, rgba(mix(0x3a3278, th.accent, .3f)), e0);
            b.layer = 1;
            for (float s : {-1.f, 1.f}) for (int j = 0; j < 8; j++) b.quad({-560 + j * 250.f, s * 71, 190}, {-440 + j * 250.f, s * 71, 190}, {-390 + j * 250.f, s * 71, 240}, {-510 + j * 250.f, s * 71, 240}, {0, s, 0}, j & 1 ? a : c);
            b.layer = 0;
        }
        w.prop[kind] = w.pack.add(b, b.end());
    }
    void movers() {
        // A road through the air: over the track, clear of everything that crosses above it
        const int N = World::AIR;
        std::vector<float> high(N);
        w.air.resize(N);
        for (int j = 0; j < N; j++) {
            const V3 o = t.at(t.length * j / N).pos;
            float top = o.z;
            for (int i = 0; i < n; i += 3) { const V3 d = ::flat(t.sample[i].pos - o); if (dot(d, d) < 3600.f * 3600.f) top = fmaxf(top, t.sample[i].pos.z); }
            for (const Cut& c : t.cuts) for (size_t i = 0; i < c.sample.size(); i += 4) { const V3 d = ::flat(c.sample[i].pos - o); if (dot(d, d) < 3600.f * 3600.f) top = fmaxf(top, c.sample[i].pos.z); }
            w.air[j] = ::flat(o); high[j] = top + 1750;
        }
        for (int j = 0; j < N; j++) {
            float top = 0; V3 p;
            for (int q = -3; q <= 3; q++) top = fmaxf(top, high[(j + q + N) % N]);
            w.air[j].z = top;
        }
        for (int pass = 0; pass < 4; pass++) { const std::vector<V3> was = w.air; for (int j = 0; j < N; j++) w.air[j] = (was[(j + N - 1) % N] + was[j] * 2.f + was[(j + 1) % N]) * .25f; }
        static constexpr PropKind FLY[NUM_TRACKS][3] = {{PR_DRONE, PR_HAULER, PR_DRONE}, {PR_RAY, PR_RAY, PR_HAULER}, {PR_DRONE, PR_RAY, PR_DRONE}, {PR_HAULER, PR_DRONE, PR_HAULER}, {PR_DRONE, PR_DRONE, PR_HAULER}, {PR_SHARD, PR_DRONE, PR_SHARD}, {PR_HAULER, PR_RAY, PR_DRONE}, {PR_SHARD, PR_RAY, PR_SHARD},
            {PR_BLOCKS, PR_CRITTER, PR_DRONE}, {PR_RAY, PR_SHARD, PR_RAY}, {PR_CRITTER, PR_BLOCKS, PR_CRITTER}, {PR_DRONE, PR_HAULER, PR_DRONE}, {PR_RAY, PR_BLOCKS, PR_RAY}, {PR_DRONE, PR_BLOCKS, PR_HAULER}, {PR_BLOCKS, PR_RAY, PR_SHARD}, {PR_CRITTER, PR_HAULER, PR_SHARD}};
        static constexpr PropKind STAND[NUM_TRACKS][3] = {{PR_ROBOT, PR_ROBOT, PR_CRANE}, {PR_CRANE, PR_ROBOT, PR_CRANE}, {PR_ROBOT, PR_CRANE, PR_GEAR}, {PR_ROBOT, PR_CRANE, PR_ROBOT}, {PR_GEAR, PR_CRANE, PR_GEAR}, {PR_ROBOT, PR_SHARD, PR_GEAR}, {PR_GEAR, PR_ROBOT, PR_GEAR}, {PR_GEAR, PR_ROBOT, PR_SHARD},
            {PR_TOP, PR_ROBOT, PR_TOP}, {PR_SHARD, PR_ROBOT, PR_SHARD}, {PR_TOP, PR_GEAR, PR_TOP}, {PR_ROBOT, PR_ROBOT, PR_ROBOT}, {PR_SHARD, PR_TOP, PR_SHARD}, {PR_GEAR, PR_GEAR, PR_CRANE}, {PR_SHARD, PR_ROBOT, PR_SHARD}, {PR_ROBOT, PR_GEAR, PR_TOP}};
        Rnd rnd{uint32_t(t.id * 7919 + 31)};
        const int flyers = t.id == 3 ? 20 : 15;
        for (int j = 0; j < flyers; j++) {
            Mover m{};
            m.kind = FLY[t.id][j % 3]; m.flies = true;
            m.phase = (j + .5f * rnd()) / flyers;
            m.speed = (j & 1 ? -1.f : 1.f) * (620 + 700 * rnd()) / t.length;
            m.lat = (j & 1 ? -1.f : 1.f) * (500 + 1100 * rnd()); m.height = 520 * rnd() + (m.kind == PR_HAULER ? 300 : 0);
            m.size = m.kind == PR_HAULER ? 1 + .4f * rnd() : m.kind == PR_DRONE ? 1.5f + 1.1f * rnd() : 1.1f + .7f * rnd();
            w.movers.push_back(m);
        }
        for (int j = 0, tries = 0; j < 8 && tries < 400; tries++) {
            const int i = int((j + rnd()) / 8 * n) % n;
            const Sample& k = t.sample[i];
            if (k.u.z < .9f) continue;
            const float side = rnd() < .5f ? -1.f : 1.f;
            const V3 p = k.pos + norm(::flat(k.r)) * (side * (k.half + 1500 + 900 * rnd()));
            float near = 1e18f;
            for (int q = 0; q < n; q += 2) { const V3 d = ::flat(t.sample[q].pos - p); near = fminf(near, dot(d, d)); }
            for (const Cut& c : t.cuts) for (const Sample& q : c.sample) { const V3 d = ::flat(q.pos - p); near = fminf(near, dot(d, d)); }
            const V3 o = p - w.origin;
            if (near < 2700.f * 2700.f || fmaxf(fabsf(o.x), fabsf(o.y)) > 30500) { if (tries % 40 == 39) j++; continue; }
            Mover m{};
            m.kind = STAND[t.id][j % 3];
            m.at = p; m.phase = rnd(); m.speed = (.8f + .5f * rnd()) * (rnd() < .5f ? -1 : 1);
            const V3 to = ::flat(k.pos - p);
            m.yaw = atan2f(to.y, to.x);
            m.size = m.kind == PR_ROBOT ? .9f + .4f * rnd() : m.kind == PR_CRANE ? 1 : .8f + .3f * rnd();
            const float top = o.z + (m.kind == PR_ROBOT ? -500.f : m.kind == PR_CRANE ? 1900.f : -650.f);
            m.at.z = top + w.origin.z + (m.kind == PR_ROBOT ? 0 : m.kind == PR_CRANE ? 120 : m.kind == PR_TOP ? 660 * m.size : 1020 * m.size);
            w.movers.push_back(m);
            stands.push_back({o.x, o.y, 0});
            // What it stands on
            b.out.clear(); b.begin(1);
            const float a = m.kind == PR_ROBOT ? 460 : m.kind == PR_CRANE ? 90 : 300;
            const Frame f{{o.x, o.y, 0}, {cosf(m.yaw), sinf(m.yaw), 0}, {-sinf(m.yaw), cosf(m.yaw), 0}, {0, 0, 1}};
            const uint32_t dark = rgba(mix(CONCRETE, th.cold, .2f));
            obox(b, f, {-a, -a * 1.2f, ground}, {a, a * 1.2f, top}, dark, rgba(0x241e54), false);
            b.layer = 1;
            for (float e : {-1.f, 1.f}) { b.quad(f.at(e * (a + 2), -a * .9f, top - 60), f.at(e * (a + 2), a * .9f, top - 60), f.at(e * (a + 2), a * .9f, top - 24), f.at(e * (a + 2), -a * .9f, top - 24), f.f * e, lit(th.accent)); b.quad(f.at(e * (a + 2), -14, ground), f.at(e * (a + 2), 14, ground), f.at(e * (a + 2), 14, top - 80), f.at(e * (a + 2), -14, top - 80), f.f * e, lit(mix(e < 0 ? left : right, CONCRETE, .3f))); }
            b.layer = 0;
            if (m.kind == PR_GEAR) for (float e : {-1.f, 1.f}) obox(b, f, {e * 210 - 50, -90, top}, {e * 210 + 50, 90, top + 1020 * m.size + 90}, dark, lit(th.accent), false);
            w.city.push_back(Chunk{V3(o.x, o.y, (ground + top) / 2) + w.origin, (top - ground) * .5f + 1500, w.pack.add(b, b.end(), true)});
            j++;
        }
        bool used[NUM_PROPS] = {};
        for (const Mover& m : w.movers) used[m.kind] = true;
        used[PR_ARMS] = used[PR_ROBOT];
        for (int k = 0; k < NUM_PROPS; k++) if (used[k]) prop(PropKind(k));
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
        } else if (kind == 6) {  // blocks, piled up by somebody very large
            float z = base, r = s * 1.05f;
            const int N = 3 + int(rnd() * 2);
            for (int i = 0; i < N; i++) {
                const float to = i == N - 1 ? high : lerpf(base, high, i == 0 ? .6f : .6f + .4f * i / (N - 1)), yaw = i ? (rnd() - .5f) * .7f : 0;
                const Frame g{f.at((rnd() - .5f) * s * .2f, (rnd() - .5f) * s * .2f, 0), f.f * cosf(yaw) + f.r * sinf(yaw), f.r * cosf(yaw) - f.f * sinf(yaw), f.u};
                const uint32_t bright = i & 1 ? left : right, own = mix(dark, bright, .22f);
                tower(b, g, {-r, -r, z}, {r, r, to}, rgba(own), rgba(mix(own, 0xffffff, .1f)));
                b.layer = 1;
                for (float q : {-1.f, 1.f}) {
                    b.quad(g.at(q * (r + 3), -r, to - 60), g.at(q * (r + 3), r, to - 60), g.at(q * (r + 3), r, to), g.at(q * (r + 3), -r, to), g.f * q, lit(mix(bright, dark, .3f)));
                    b.quad(g.at(-r, q * (r + 3), to - 60), g.at(r, q * (r + 3), to - 60), g.at(r, q * (r + 3), to), g.at(-r, q * (r + 3), to), g.r * q, lit(mix(bright, dark, .3f)));
                    const float m = fmaxf(z + 100, to - r * 1.5f), h = r * .42f;  // a sign on each face: a diamond
                    const uint32_t c = lit(mix(i & 1 ? th.accent : bright, dark, .35f));
                    if (to - z > h * 2 + 160) { b.quad(g.at(q * (r + 3), 0, m - h), g.at(q * (r + 3), h, m), g.at(q * (r + 3), 0, m + h), g.at(q * (r + 3), -h, m), g.f * q, c); b.quad(g.at(0, q * (r + 3), m - h), g.at(h, q * (r + 3), m), g.at(0, q * (r + 3), m + h), g.at(-h, q * (r + 3), m), g.r * q, c); }
                }
                b.layer = 0;
                z = to; r *= .72f;
            }
            if (rnd() < .5f) for (int i = 0; i < 4; i++) { const V3 c[4] = {f.at(r, r, z), f.at(-r, r, z), f.at(-r, -r, z), f.at(r, -r, z)}; b.tri(c[i], c[(i + 1) & 3], f.at(0, 0, z + r * 2.2f), (c[i] + c[(i + 1) & 3]) * .5f - f.at(0, 0, z), i & 1 ? lit(mix(th.accent, dark, .3f)) : rgba(mix(dark, th.accent, .4f))); }  // and a roof
        } else if (kind == 7) {  // basalt, with the heat showing between its columns
            const int N = 6;
            for (int c = 0; c < 4; c++) {
                const float an = c * 1.57f + rnd(), r = s * (c ? .52f : .7f), top = high - (c ? (300 + 900 * rnd()) : 0);
                const V3 o = c ? f.at(cosf(an) * s * .85f, sinf(an) * s * .85f, 0) : f.o;
                auto Q = [&](int i, float rr, float z) { const float t = 6.2832f * i / N; return o + f.f * (cosf(t) * rr) + f.r * (sinf(t) * rr) + V3(0, 0, z); };
                for (int i = 0; i < N; i++) {
                    const V3 m = Q(i, 1, 0) + Q(i + 1, 1, 0) - o * 2;
                    b.quad(Q(i, r, base), Q(i + 1, r, base), Q(i + 1, r, top), Q(i, r, top), m, rgba(mix(dark, th.warm, .06f + .1f * (i % 3 == 0))));
                    b.tri(o + V3(0, 0, top), Q(i, r, top), Q(i + 1, r, top), {0, 0, 1}, rgba(pale));
                    b.layer = 1;
                    if (!c || i % 2) b.quad(Q(i, r + 3, top - 26), Q(i + 1, r + 3, top - 26), Q(i + 1, r + 3, top), Q(i, r + 3, top), m, lit(mix(neon, dark, .3f)));
                    if (i % 2 == 0) { const V3 x = norm(Q(i + 1, 1, 0) - Q(i, 1, 0)) * 16; const V3 g = lerp(Q(i, r + 4, 0), Q(i + 1, r + 4, 0), .3f + .3f * rnd()) - V3(0, 0, 0); const V3 lo(0, 0, fmaxf(base, top - 3600)), hi(0, 0, top - 200 - 500 * rnd()); b.quad(g - x + lo, g + x + lo, g + x * .2f + hi, g - x * .2f + hi, m, lit(mix(th.left, dark, .25f))); }
                    b.layer = 0;
                }
            }
        } else if (kind == 8) {  // islands: they hang in the air, and nothing holds them
            const int N = 7;
            const float r[4] = {s * 1.5f, s * 1.35f, s * .7f, s * .08f}, z[4] = {high, high - 150, high - s * 1.1f, high - s * 2.4f};
            float j[N];
            for (float& x : j) x = .75f + .5f * rnd();
            auto Q = [&](int c, int l) { const float an = 6.2832f * c / N; return f.at(cosf(an) * r[l] * j[c % N], sinf(an) * r[l] * j[c % N], z[l]); };
            for (int i = 0; i < N; i++) {
                b.tri(f.at(0, 0, high), Q(i, 0), Q(i + 1, 0), {0, 0, 1}, rgba(mix(pale, th.left, .12f)));
                for (int k = 0; k < 3; k++) {
                    const V3 m = (Q(i, k) + Q(i + 1, k)) * .5f - f.at(0, 0, z[k]) - V3(0, 0, k ? s : 0);
                    b.quad(Q(i, k), Q(i + 1, k), Q(i + 1, k + 1), Q(i, k + 1), m, k ? rgba(mix(dark, k == 1 ? th.warm : 0, .15f + .1f * (i & 1))) : lit(mix(neon, dark, .35f)));
                }
            }
            for (int i = 0; i < 3; i++) { const float x = (rnd() - .5f) * s, y = (rnd() - .5f) * s, w = s * (.12f + .14f * rnd()), h = high + s * (.5f + 1.3f * rnd()); tower(b, f, {x - w, y - w, high}, {x + w, y + w, h}, rgba(dark), lit(mix(i ? th.accent : neon, dark, .3f))); }
        } else if (kind == 9) {  // a clock tower without a clock: drums and cogs on one axle
            const int N = 8;
            const float R = s * .5f;
            auto drum = [&](float r, float z0, float z1, uint32_t c0, uint32_t c1, uint32_t top) {
                for (int i = 0; i < N; i++) {
                    auto Q = [&](int c, float z) { const float an = 6.2832f * c / N; return f.at(cosf(an) * r, sinf(an) * r, z); };
                    const V3 m = Q(i, 0) + Q(i + 1, 0) - f.o * 2;
                    b.quad(Q(i, z0), Q(i + 1, z0), Q(i + 1, z1), Q(i, z1), m, i & 1 ? c0 : c1);
                    if (top) { b.tri(f.at(0, 0, z1), Q(i, z1), Q(i + 1, z1), {0, 0, 1}, top); b.tri(f.at(0, 0, z0), Q(i, z0), Q(i + 1, z0), {0, 0, -1}, rgba(dark)); }
                }
            };
            drum(R, base, high, rgba(dark), rgba(mix(dark, pale, .5f)), 0);
            for (int k = 0; k < 2; k++) {
                const float z = high - 260 - k * 1100.f * (.8f + .5f * rnd()), r = s * (.75f + .5f * rnd());
                drum(r, z, z + 190, rgba(mix(dark, th.warm, .25f)), lit(mix(neon, dark, .35f)), rgba(pale));
                for (int i = 0; i < 4; i++) { const float an = 1.5708f * i + k; const Frame g{f.at(0, 0, 0), f.f * cosf(an) + f.r * sinf(an), f.r * cosf(an) - f.f * sinf(an), f.u}; tower(b, g, {r * .94f, -r * .16f, z + 20}, {r * 1.22f, r * .16f, z + 170}, rgba(mix(dark, th.warm, .25f)), rgba(pale)); }
            }
            drum(R * .4f, high, high + 500, rgba(dark), rgba(dark), lit(th.accent));
        } else if (kind == 10) {  // trees that are still only their own outlines
            const float h = high + 500;
            const uint32_t line = lit(mix(neon, dark, .25f)), leaf = rgba(mix(dark, th.left, .10f));
            tower(b, f, {-s * .1f, -s * .1f, base}, {s * .1f, s * .1f, h - s}, rgba(dark));
            for (int k = 0; k < 3; k++) {
                const float z0 = h - s * (3.4f - k * 1.05f), z1 = z0 + s * 1.5f, r = s * (1.15f - k * .27f);
                const V3 top = f.at(0, 0, z1);
                for (int i = 0; i < 5; i++) {
                    const float a0 = 1.2566f * i + k * .6f, a1 = a0 + 1.2566f;
                    const V3 p = f.at(cosf(a0) * r, sinf(a0) * r, z0), q = f.at(cosf(a1) * r, sinf(a1) * r, z0), m = (p + q) * .5f - f.at(0, 0, z0) + V3(0, 0, r * .5f), e = norm(m) * 5;
                    b.tri(p, q, top, m, leaf);
                    b.layer = 1;
                    b.quad(p + e, q + e, lerp(q, top, .05f) + e, lerp(p, top, .05f) + e, m, line);
                    b.tri(p + e, lerp(p, q, .06f) + e, top + e, m, line);
                    b.layer = 0;
                }
            }
        } else if (kind == 11) {  // the watch: a pylon with shoulders, and a visor that never closes
            const float d = s * .62f, neck = high - s * .9f;
            for (int i = 0; i < 4; i++) {
                static constexpr float X[4] = {1, 1, -1, -1}, Y[4] = {-1, 1, 1, -1};
                const int j = (i + 1) & 3;
                auto Q = [&](int c, float w, float z) { return f.at(X[c] * w, Y[c] * w * .8f, z); };
                const V3 m = Q(i, 1, 0) + Q(j, 1, 0) - f.o * 2;
                b.quad(Q(i, d * .7f, base), Q(j, d * .7f, base), Q(j, d, neck), Q(i, d, neck), m, rgba(i & 1 ? dark : mix(dark, th.cold, .15f)));
                b.quad(Q(i, d, neck), Q(j, d, neck), Q(j, d * .55f, neck + s * .3f), Q(i, d * .55f, neck + s * .3f), m + V3(0, 0, 1), rgba(pale));
            }
            for (float q : {-1.f, 1.f}) tower(b, f, {-d * .7f, q * d * 1.05f - d * .35f, neck - s * 1.2f}, {d * .7f, q * d * 1.05f + d * .35f, neck + s * .12f}, rgba(mix(dark, th.warm, .2f)), lit(mix(neon, dark, .3f)));
            tower(b, f, {-d * .5f, -d * .42f, neck + s * .3f}, {d * .5f, d * .42f, high}, rgba(mix(dark, 0xffffff, .08f)), rgba(dark));
            b.layer = 1;
            for (float q : {-1.f, 1.f}) {
                b.quad(f.at(q * (d * .5f + 3), -d * .34f, high - s * .3f), f.at(q * (d * .5f + 3), d * .34f, high - s * .3f), f.at(q * (d * .5f + 3), d * .34f, high - s * .16f), f.at(q * (d * .5f + 3), -d * .34f, high - s * .16f), f.f * q, lit(th.accent));
                for (float e : {-1.f, 1.f}) b.quad(f.at(q * (d * .92f), e * d * .3f - 12, neck - s * 3), f.at(q * (d * .92f), e * d * .3f + 12, neck - s * 3), f.at(q * (d + 6), e * d * .3f + 12, neck - 40), f.at(q * (d + 6), e * d * .3f - 12, neck - 40), f.f * q, lit(mix(neon, dark, .3f)));
            }
            b.layer = 0;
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
        static const uint8_t KIND[NUM_TRACKS] = {0, 1, 2, 0, 3, 4, 0, 5, 6, 7, 6, 11, 8, 9, 10, 11};
        const float M = 9000, CELL = 7000;
        struct Lot { V3 p; float size, high; int cell; };
        std::vector<Lot> lots;
        for (const V3& p : stands) lots.push_back({p, 700, 0, -1});  // the moving ones have been given their places already
        const float WIDE = KIND[t.id] == 2 ? 2.2f : 1.4f;  // mesas spread out at the foot
        const int want = (56 + th.city * 26) * (KIND[t.id] == 9 ? 3 : 4) / 4;  // a tower of cogs costs more than others
        for (int tries = 0; tries < want * 6 && int(lots.size()) < want; tries++) {
            V3 p(lerpf(t.lo.x - M, t.hi.x + M, rnd()), lerpf(t.lo.y - M, t.hi.y + M, rnd()), 0);
            const float size = 420 + 620 * rnd();
            if (fmaxf(fabsf(p.x - w.origin.x), fabsf(p.y - w.origin.y)) + size * 2.4f > 32000) continue;  // as far as a point can be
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
            w.city.push_back(Chunk{(lo + hi) * .5f + w.origin, len(hi - lo) * .5f, {{w.pack.add(b, b.end(), true)}}});
        }
        // Far below: the grid
        b.out.clear();
        b.begin(1);
        const uint32_t far = mix(0x02030a, th.cold, .13f), line = mix(th.cold, th.left, .35f);
        const float G = 30000, STEP = 2500;
        for (float x = -G; x <= G; x += STEP)
            for (int j = 0; j < 4; j++) {
                const float y0 = -G + 2 * G * j / 4, y1 = y0 + 2 * G / 4;
                auto fadeAt = [&](float y) { return mix(line, far, clampf(sqrtf(x * x + y * y) / 24000, .1f, 1)); };
                const float W = 26;
                b.fade({x - W, y0, ground}, {x + W, y0, ground}, {x + W, y1, ground}, {x - W, y1, ground}, {0, 0, 1}, fadeAt(y0), fadeAt(y1));
                b.layer = 1;
                b.fade({y0, x - W, ground}, {y0, x + W, ground}, {y1, x + W, ground}, {y1, x - W, ground}, {0, 0, 1}, fadeAt(y0), fadeAt(y1));
                b.layer = 0;
            }
        w.ground = w.pack.add(b, b.end(), true);
    }
};
// Moves a stretch of the model in. Its thinnest triangles go to the end, see Chunk
void grade(World& w, MeshBuilder& b, const Mesh& m, Chunk::Version& out) {
    std::vector<SV> in(b.out.begin() + m.first, b.out.begin() + m.first + m.count);
    std::vector<uint8_t> grade(m.count / 3);  // how many of the limits it is thinner than
    for (size_t i = 0; i < grade.size(); i++) {
        auto P = [&](int k) { const SV& p = in[i * 3 + k]; return V3(p.x, p.y, p.z); };
        const V3 a = P(0), e = P(1), f = P(2);
        const float wide = len(cross(e - a, f - a)) / fmaxf(1, fmaxf(len(e - a), fmaxf(len(f - e), len(a - f))));
        for (float limit : Chunk::THIN) grade[i] += wide < limit;
    }
    size_t to = m.first;
    for (int g = 0; g <= Chunk::FINE; g++) {  // THIN grows, so what is thinner than the first limit has all of them, and comes last
        for (size_t i = 0; i < grade.size(); i++) if (grade[i] == g) for (int k = 0; k < 3; k++) b.out[to++] = in[i * 3 + k];
        if (g < Chunk::FINE) out.upTo[Chunk::FINE - 1 - g] = int(to) - m.first;
    }
    out.mesh = w.pack.add(b, m, true);
}
}  // namespace

void buildWorld(const Track& t, World& w) {
    w = World();
    w.origin = {(t.lo.x + t.hi.x) / 2, (t.lo.y + t.hi.y) / 2, t.lo.z};
    Builder k(t, w);
    MeshBuilder& b = k.b;
    // Builds something for close by, and once more for far away
    auto chunk = [&](auto fill, auto light) {
        Chunk c;
        for (k.rough = 0; k.rough < 2; k.rough++) {
            b.out.clear(); b.begin(1);
            fill();
            const Mesh m = b.end();
            if (!m.count) return;
            if (!k.rough) {
                V3 lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
                for (const SV& p : b.out) { lo = {fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z)}; hi = {fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z)}; }
                c.centre = (lo + hi) * .5f + w.origin;
                for (const SV& p : b.out) c.radius = fmaxf(c.radius, len(V3(p.x, p.y, p.z) + w.origin - c.centre));
            }
            grade(w, b, m, c.version[k.rough]);
        }
        b.out.clear(); b.begin(1);
        light();
        const Mesh m = b.end();
        if (m.count) c.light = w.pack.add(b, m, true);
        w.road.push_back(c);
    };
    auto stands = [&](int way, int from, int to) {  // what belongs to a stretch of a way
        const float step = way < 0 ? t.length / t.n() : t.cuts[way].step();
        auto here = [&](int on, float s) { const int i = int(s / step); return on == way && i >= from && i < to; };
        for (const Feature& f : t.features) if (here(f.way, f.s) && !k.loose(f)) k.furniture(f);
        k.way = way;
        for (const Hazard& z : t.hazards) if (here(z.way, z.s)) { if (z.kind == HZ_PRESS) k.gantry(z); if (z.kind == HZ_ROTOR) k.dial(z); if (z.kind == HZ_HAMMER) k.gantry(z, Hazard::PIVOT); else if (z.kind >= HZ_LIFT) k.crossing(z); }
        k.way = -1;
    };
    constexpr int LONG = Builder::LONG, LONG2 = Builder::LONG2;
    for (int from = 0; from < t.n(); from += LONG)
        chunk([&] {
            const int to = std::min(from + LONG, t.n());
            for (int i = from; i < to; i++) k.segment(i);
            stands(-1, from, to);
            k.signs(from, to);
            if (from == 0) k.startLine();
        }, [&] {
            const int to = std::min(from + LONG, t.n());
            const float step = t.length / t.n();
            for (int i = from; i < to; i += 3) k.glass(i);
            k.shine(-1, from * step, to * step);
        });
    for (size_t c = 0; c < t.cuts.size(); c++) {
        const Cut& q = t.cuts[c];
        chunk([&] { k.mouths(q); }, [] {});
        for (int from = q.mouth[0].join, to; from < q.mouth[1].join; from = to) {
            to = std::min((from / LONG2 + 1) * LONG2, q.mouth[1].join);
            chunk([&] { k.lane(q, from, to); stands(int(c), from, to); }, [&] { k.shine(int(c), from * q.step(), to * q.step()); });
        }
    }
    k.rough = 0;
    for (const Feature& f : t.features) {  // the pads that move, each round its own beginning
        w.features.push_back({});
        if (!k.loose(f)) continue;
        b.out.clear(); b.begin(1);
        k.furniture(f, true);
        w.features.back() = w.pack.add(b, b.end());
    }
    for (const Hazard& z : t.hazards) { b.out.clear(); k.hazard(z); }
    for (const Feature& f : t.features) w.featureAt.push_back(t.on(f.way, f.s + f.len / 2).pos);
    for (const Hazard& z : t.hazards) w.hazardAt.push_back(t.on(z.way, z.s).pos);
    bool used[NUM_LOOKS] = {};
    for (const Hazard& z : t.hazards) used[platform(z.kind) ? LK_RAMP : z.look] |= z.rides();
    for (int look = 0; look < NUM_LOOKS; look++) if (used[look]) for (int tow = 0; tow < 2; tow++) if (!tow || BUILDS[look].parts > 1) w.traffic[look][tow] = k.machine(Look(look), tow);
    k.movers();
    k.surroundings();
    b.begin(4);
    buildSky(b, THEMES[t.id]);
    w.sky = w.pack.add(b, b.endReversed());
    std::vector<uint16_t> all(w.pack.index.begin() + w.sky.first, w.pack.index.begin() + w.sky.first + w.sky.count);
    for (int k = 0; k < World::WAYS; k++) {
        const float way = k * 2 * float(M_PI) / World::WAYS;
        Mesh& m = w.skyWay[k];
        m = w.sky;
        m.first = int(w.pack.index.size());
        for (size_t i = 0; i < all.size(); i += 3) {
            // One end inside, or ends on both sides of what can be seen. What lies near the poles is seen from everywhere
            bool in = false, left = false, right = false;
            for (int j = 0; j < 3; j++) {
                const SV& p = w.pack.points[w.sky.base + all[i + j]];
                const float x = p.x, y = p.y, flat = sqrtf(x * x + y * y);
                if (flat < fabsf(float(p.z)) * .3f) { in = true; break; }
                const float a = remainderf(atan2f(y, x) - way, 2 * float(M_PI));
                in |= fabsf(a) < World::WIDE;
                (a < 0 ? left : right) |= fabsf(a) < float(M_PI) / 2;
            }
            if (in || (left && right)) for (int j = 0; j < 3; j++) w.pack.index.push_back(all[i + j]);
        }
        m.count = int(w.pack.index.size()) - m.first;
    }
}
