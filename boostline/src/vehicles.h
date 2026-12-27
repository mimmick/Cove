// All sixteen vehicles, for both games: six on four wheels, four light cycles on two, then six oddities. Include it after the mesh helpers
// (mesh.h here, the top of render.cpp in Boostline). Lengths are in uu from the centre of mass, X forward, Y right, Z up,
// the ground at -17. Each car keeps to its hitbox and has its wheels where they always were.
// Built by buildVehicle() at the end of this file, which leaves out what cannot be seen and lets corners be shared. There are
// three versions of each: for close by, for further off (beyond about 1500), and for far away (beyond about 3500).
// They drive themselves. Nothing here is made for a driver or a rider: no windows, no seat, no bars and no foot rests.
#pragma once

constexpr int VEHICLE_LEVELS = 3;
inline int vehicleLevel = 0;  // which version is being built: rounded parts have fewer sides in the rougher ones

// Where a cycle's wheels stand and what they are: both on the centre line, wider than a car's
struct CycleWheels { float frontX, frontRad, backX, backRad, frontWide, backWide; bool hoop; V3 nozzle; };
constexpr CycleWheels CYCLES[4] = {{50, 24, -34, 24, 1.05f, 1.35f, true, {-66, 0, 24}},     // Glowdillo
                                   {55, 20, -35, 21, 1.15f, 1.7f, false, {-60, 0, 10}},     // Third Key
                                   {45, 23, -37, 23, 1.5f, 1.5f, false, {-66, 0, 7}},       // Insert Coin
                                   {55, 18, -29, 26, 1, 2.3f, true, {-62, 0, 27}}};         // Glitchzilla

// The booster: a tapered pipe along X with a lit mouth
inline void pipe(MeshBuilder& b, V3 c, float len, float r0, float r1) {
    const int N = vehicleLevel ? 4 : 6;
    auto P = [&](int i, float r, float x) { const float t = 2 * float(M_PI) * i / N; return c + V3(x, cosf(t) * r, sinf(t) * r); };
    const V3 back(-1, 0, 0);
    for (int i = 0; i < N; i++) {
        b.quad(P(i, r1, 0), P(i + 1, r1, 0), P(i + 1, r0, len), P(i, r0, len), P(i, 1, 0) + P(i + 1, 1, 0) - c * 2, BODY3);
        b.quad(P(i, r1, 0), P(i + 1, r1, 0), P(i + 1, r1 * .7f, 0), P(i, r1 * .7f, 0), back, STRIP);
        if (i > 1) b.tri(P(0, r1 * .7f, 0), P(i - 1, r1 * .7f, 0), P(i, r1 * .7f, 0), back, TRIM);
    }
}
// Everything that goes round a wheel is written for the wheel that the physics roll on, and grows with the one that is drawn: from
// the ground up, by WHEEL
inline float grown(float z) { return (z + 17) * WHEEL - 17; }
// A half cowl over a wheel: dark, with a lit rim and a second, thinner arc inside it, like a light cycle's hub
inline void hood(MeshBuilder& b, float x, float z, float r, float in, float out, bool lit) {
    const int N = vehicleLevel ? 3 : 6;
    z = grown(z);
    r *= WHEEL;
    out += 1.2f;
    for (float q : {-1.f, 1.f})
        for (int i = 0; i < N; i++) {
            const float t0 = lerpf(-.1f, float(M_PI) + .1f, float(i) / N), t1 = lerpf(-.1f, float(M_PI) + .1f, float(i + 1) / N);
            auto P = [&](float t, float rad, float y) { return V3(x + cosf(t) * rad, q * y, z + sinf(t) * rad); };
            auto arc = [&](float r0, float r1, float y, uint32_t col) { b.quad(P(t0, r1, y), P(t1, r1, y), P(t1, r0, y), P(t0, r0, y), {0, q, 0}, col); };
            if (lit) {
                arc(r + 6, r + 8.4f, out + .4f, STRIP);
                if (!vehicleLevel) arc(r + 1.6f, r + 2.8f, out + .4f, STRIP);
            } else {
                b.quad(P(t0, r + 9, in), P(t1, r + 9, in), P(t1, r + 9, out), P(t0, r + 9, out), V3(cosf((t0 + t1) / 2), 0, sinf((t0 + t1) / 2)), i & 1 ? BODY : PAINT);
                arc(r + 1, r + 9, out, BODY3);
            }
        }
}
// A flat ring or, with r0 = 0, a plate, tilted back by `up` per unit of length
inline void plate(MeshBuilder& b, V3 c, float up, float r0, float r1, int N, uint32_t col) {
    auto P = [&](int i, float r) { const float t = 2 * float(M_PI) * i / N; return c + V3(cosf(t) * r, sinf(t) * r, cosf(t) * r * up); };
    for (int i = 0; i < N; i++)
        if (r0 > 0) b.quad(P(i, r1), P(i + 1, r1), P(i + 1, r0), P(i, r0), {0, 0, 1}, col);
        else if (i > 1) b.tri(P(0, r1), P(i - 1, r1), P(i, r1), {0, 0, 1}, col);
}
// A beam with a square section from p to q
inline void strut(MeshBuilder& b, V3 p, V3 q, float wide, float high, uint32_t col) {
    const V3 f = norm(q - p), r = norm(cross(V3(0, 0, 1), f)) * wide, u = cross(f, norm(r)) * high;
    const V3 a[4] = {p - r - u, p + r - u, p + r + u, p - r + u}, c[4] = {q - r - u, q + r - u, q + r + u, q - r + u};
    for (int i = 0; i < 4; i++) { const int k = (i + 1) & 3; b.quad(a[i], a[k], c[k], c[i], (a[i] + a[k]) * .5f - p, col); }
    b.quad(a[0], a[1], a[2], a[3], -f, col);
    b.quad(c[0], c[1], c[2], c[3], f, col);
}
inline void struts(MeshBuilder& b, V3 p, V3 q, float wide, float high, uint32_t col) {  // on both sides
    for (float s : {1.f, -1.f}) strut(b, {p.x, p.y * s, p.z}, {q.x, q.y * s, q.z}, wide, high, col);
}
// An arc from angle a0 to a1 (0 is forwards, 90 is up), lit along both edges
inline void arch(MeshBuilder& b, float x, float z, float r, float thick, float half, float a0, float a1, uint32_t col, bool lit, int N = 6) {
    if (vehicleLevel) N = N / 2;
    const float D = float(M_PI) / 180;
    for (int i = 0; i < N; i++) {
        const float t0 = lerpf(a0, a1, float(i) / N) * D, t1 = lerpf(a0, a1, float(i + 1) / N) * D;
        auto P = [&](float t, float rad, float y) { return V3(x + cosf(t) * rad, y, z + sinf(t) * rad); };
        const V3 o(cosf((t0 + t1) / 2), 0, sinf((t0 + t1) / 2));
        for (float q : {-1.f, 1.f}) {
            if (lit) b.quad(P(t0, r + thick, q * (half + .3f)), P(t1, r + thick, q * (half + .3f)), P(t1, r + thick - 2.2f, q * (half + .3f)), P(t0, r + thick - 2.2f, q * (half + .3f)), {0, q, 0}, STRIP);
            else b.quad(P(t0, r + thick, q * half), P(t1, r + thick, q * half), P(t1, r, q * half), P(t0, r, q * half), {0, q, 0}, BODY2);
        }
        if (lit) continue;
        b.quad(P(t0, r + thick, -half), P(t1, r + thick, -half), P(t1, r + thick, half), P(t0, r + thick, half), o, col);
        b.quad(P(t0, r, -half), P(t1, r, -half), P(t1, r, half), P(t0, r, half), -o, TRIM);
        if (i == 0) b.quad(P(t0, r, -half), P(t0, r + thick, -half), P(t0, r + thick, half), P(t0, r, half), V3(sinf(t0), 0, -cosf(t0)), TRIM);
        if (i == N - 1) b.quad(P(t1, r, -half), P(t1, r + thick, -half), P(t1, r + thick, half), P(t1, r, half), V3(-sinf(t1), 0, cosf(t1)), TRIM);
    }
}
inline void fender(MeshBuilder& b, float x, float z, float r, float thick, float half, float a0, float a1, uint32_t col, bool lit, int N = 6) {  // over a wheel
    arch(b, x, grown(z), r * WHEEL, thick, half * WHEEL, a0, a1, col, lit, N);
}

// Where the outline of a loft lies at x, for whatever goes round it
inline Ring ringAt(const Ring* s, int n, float x) {
    int i = 0;
    while (i < n - 2 && s[i + 1].x < x) i++;
    const Ring &p = s[i], &q = s[i + 1];
    const float t = (x - p.x) / (q.x - p.x);
    return {x, lerpf(p.z0, q.z0, t), lerpf(p.zs, q.zs, t), lerpf(p.z1, q.z1, t), lerpf(p.wb, q.wb, t), lerpf(p.ws, q.ws, t), lerpf(p.wt, q.wt, t)};
}
// A band of light round a loft, from the belly over the top to the other side, `sweep` further back at the bottom
inline void band(MeshBuilder& b, const Ring* s, int n, float x, float w, float sweep, uint32_t col = STRIP) {
    const Ring p = ringAt(s, n, x), q = ringAt(s, n, x + w), u = ringAt(s, n, x - sweep), v = ringAt(s, n, x - sweep + w), m = ringAt(s, n, x - sweep * .5f), o = ringAt(s, n, x - sweep * .5f + w);
    const float e = 1.5f;
    b.quad({x, -p.wt, p.z1 + e}, {x, p.wt, p.z1 + e}, {x + w, q.wt, q.z1 + e}, {x + w, -q.wt, q.z1 + e}, {0, 0, 1}, col);
    for (float y : {1.f, -1.f}) {
        const V3 a0(x, y * (p.wt + e), p.z1 + e), a1(x + w, y * (q.wt + e), q.z1 + e), c0(x - sweep * .5f, y * (m.ws + e), m.zs), c1(x - sweep * .5f + w, y * (o.ws + e), o.zs);
        b.quad(a0, a1, c1, c0, {0, y, 1}, col);
        b.quad(c0, c1, {x - sweep + w, y * (v.ws + e), lerpf(v.z0, v.zs, .4f)}, {x - sweep, y * (u.ws + e), lerpf(u.z0, u.zs, .4f)}, {0, y, 0}, col);
    }
}
// What drives them: a cut gem of light
inline void core(MeshBuilder& b, V3 c, float r, float wide) {
    const int N = vehicleLevel ? 4 : 6;
    for (int i = 0; i < N; i++) {
        const float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        const V3 p = c + V3(cosf(t0) * r, 0, sinf(t0) * r), q = c + V3(cosf(t1) * r, 0, sinf(t1) * r);
        for (float y : {1.f, -1.f}) b.tri(p, q, c + V3(0, y * wide, 0), (p + q) * .5f - c + V3(0, y * wide, 0), i % 3 == 0 ? LAMP : i % 3 == 1 ? STRIP : rgba(0xbfd8ff, TUBE));
    }
}

// A guard over a pair of wheels: three flat plates, lit along their edge
inline void guard(MeshBuilder& b, float x, float z, float r, float in, float out, uint32_t top, bool lit) {
    z = grown(z);
    r *= WHEEL;
    out += 1.2f;
    const V3 p[4] = {{x - r - 6, 0, z - 3}, {x - r * .5f - 3, 0, z + r + 5}, {x + r * .5f + 3, 0, z + r + 5}, {x + r + 6, 0, z - 3}};
    const V3 mid(x, 0, z);
    for (float q : {-1.f, 1.f}) for (int i = 0; i < 3; i++) {
        auto P = [&](const V3& v, float in, float y) { const V3 d = v - mid; return mid + d * (1 - in / len(d)) + V3(0, q * y, 0); };
        const V3 o = (p[i] + p[i + 1]) * .5f - mid;
        if (lit) b.quad(P(p[i], 0, out + .4f), P(p[i + 1], 0, out + .4f), P(p[i + 1], 2, out + .4f), P(p[i], 2, out + .4f), {0, q, 0}, STRIP);
        else {
            b.quad(P(p[i], 0, in), P(p[i + 1], 0, in), P(p[i + 1], 0, out), P(p[i], 0, out), o, i == 1 ? top : BODY);
            b.quad(P(p[i], 0, out), P(p[i + 1], 0, out), P(p[i + 1], 4.5f, out), P(p[i], 4.5f, out), {0, q, 0}, BODY3);
        }
    }
}

// Extra Life: a games console on the move, with its cartridge in and its buttons on the bonnet
inline void buildExtraLife(MeshBuilder& b) {
    const Ring tub[] = {{-42, -8, 2, 8, 25, 28, 28}, {68, -8, 2, 8, 25, 28, 26}};
    loft(b, tub, 2, dark);
    const Ring body[] = {{-49, 2, 12, 21, 32, 38, 34}, {-41, 2, 17, 26, 35, 40, 36}, {16, 2, 16, 25, 35, 40, 36}, {50, 2, 11, 18, 33, 38, 31}, {74, -2, 4, 9, 28, 33, 26}};
    loft(b, body, 5, shell);
    b.box({-16, -40, -9}, {33, 40, 4}, BODY3);
    guard(b, 51.25f, -4.5f, 12.5f, 26, 45, PAINT, false);
    guard(b, -33.75f, -2, 15, 26, 45, PAINT, false);
    b.box({-34, -25, 24}, {8, 25, 29}, TRIM);                              // the slot
    b.box({-29, -20, 28}, {3, 20, 43}, PAINT);                             // the cartridge
    b.box({-31, -14, 38}, {5, 14, 41}, PAINT3);
    pipe(b, {-53, 0, 9.5f}, 9, 8, 9.5f);
    b.lights();
    guard(b, 51.25f, -4.5f, 12.5f, 26, 45, 0, true);
    guard(b, -33.75f, -2, 15, 26, 45, 0, true);
    rail(b, body, 0, 4, UNDER, 2);
    rail(b, body, 0, 3, OVER, 1.6f);
    line(b, {-25, 20.5f, 31}, {-1, 20.5f, 31}, {0, 0, 6}, {0, 1, 0});       // its label
    across(b, -31.6f, 11, 38.8f, 40.2f, -1, STRIP);
    across(b, -29.6f, 16, 30, 36, -1, LAMP);
    for (int i = 0; i < 3; i++) b.quad({-23.f + i * 8, -20, 43.5f}, {-23.f + i * 8, 20, 43.5f}, {-20.f + i * 8, 20, 43.5f}, {-20.f + i * 8, -20, 43.5f}, {0, 0, 1}, BODY);
    auto Z = [](float x) { return 25.6f - (x - 16) * 7 / 34; };             // the bonnet slopes
    b.quad({23, -20, Z(23)}, {23, -14, Z(23)}, {43, -14, Z(43)}, {43, -20, Z(43)}, {0, 0, 1}, STRIP);  // a cross to steer with
    b.quad({30, -27, Z(30)}, {30, -7, Z(30)}, {36, -7, Z(36)}, {36, -27, Z(36)}, {0, 0, 1}, STRIP);
    plate(b, {29, 11, Z(29)}, -7 / 34.f, 0, 5.5f, 7, SLAT);             // and two buttons
    plate(b, {38, 23, Z(38)}, -7 / 34.f, 0, 5.5f, 7, LAMP);
    line(b, {74.6f, 28, 0}, {74.6f, 15, 0}, {0, 0, 4}, {1, 0, 0}, LAMP);
    across(b, 74.6f, 10, .5f, 2.5f, 1, STRIP);
    across(b, -49.6f, 35, 13, 16, -1, TAIL);
    line(b, {-49.6f, 34, 4}, {-49.6f, 34, 13}, {0, -3.4f, 0}, {-1, 0, 0}, TAIL);
}

// Final Boss: one long wedge with a stack of armour down its back, light burning between the plates
inline void buildFinalBoss(MeshBuilder& b) {
    const Ring tub[] = {{-52, -9, 0, 5, 25, 28, 28}, {69, -9, 0, 5, 25, 28, 26}};
    loft(b, tub, 2, dark);
    const Ring hull[] = {{-58, 0, 12, 17, 34, 39, 28}, {-10, -8, 13, 30, 36, 40, 15}, {34, -8, 11, 18, 36, 40, 17}, {77, -9, -3, 0, 32, 36, 27}};
    loft(b, hull, 4, [](int i, Part p) { return p == TOP ? (i == 1 ? PAINT : BODY) : p == SHOULDER ? (i == 1 ? PAINT2 : BODY2) : p == SIDE ? BODY3 : TRIM; });
    guard(b, 50.3f, -5, 12, 26, 45, BODY, false);
    guard(b, -34.75f, -3.5f, 13.5f, 26, 46, BODY, false);
    for (int i = 0; i < 4; i++) {                                           // the plates, each higher than the last
        const float x = -58 + i * 12.f, z = 21.5f + i * 3.4f, y = 30 - i * 3.4f;
        slab(b, x - 3, x + 9, z + 4, z, -y, y, 2.6f, PAINT, PAINT3);
    }
    for (float q : {-1.f, 1.f}) b.tri({-4, q * 15.5f, 29}, {-30, q * 28, 40}, {-26, q * 25, 24}, {0, q, .4f}, PAINT);  // horns
    for (float q : {-1.f, 1.f}) b.tri({-4, q * 14.5f, 29}, {-30, q * 27.4f, 40}, {-26, q * 23, 24}, {0, -q, .4f}, BODY2);
    pipe(b, {-63, 0, 5}, 10, 7.5f, 9);
    b.lights();
    guard(b, 50.3f, -5, 12, 26, 45, 0, true);
    guard(b, -34.75f, -3.5f, 13.5f, 26, 46, 0, true);
    rail(b, hull, 0, 3, UNDER, 2.2f);
    rail(b, hull, 1, 3, OVER, 2);
    for (int i = 0; i < 4; i++) across(b, -61.4f + i * 12.f, 28.6f - i * 3.4f, 23.4f + i * 3.4f, 25 + i * 3.4f, -1, i & 1 ? STRIP : SLAT);
    for (int i = 0; i < 5; i++) line(b, {-12 + i * 9.f, 40.4f, -2}, {-7 + i * 9.f, 40.4f, -2}, {0, 0, 4}, {0, 1, 0}, i == 2 ? LAMP : i & 1 ? PAINT : STRIP);
    line(b, {38, 5, 17.2f}, {54, 20, 10.5f}, {6, 0, -2.5f}, {0, 0, 1}, LAMP);   // eyes that frown
    across(b, 77.6f, 33, -6, -3.6f, 1, STRIP);
    across(b, -58.6f, 36, 8, 11, -1, TAIL);
}

// Egg Hunter: a ship out of an old vector game, a few flat faces with every edge drawn in light
inline void buildEggHunter(MeshBuilder& b) {
    const Ring tub[] = {{-50, -10, -2, 3, 23, 26, 25}, {50, -11, -6, -3, 20, 23, 21}};
    loft(b, tub, 2, dark);
    const Ring hull[] = {{-60, -3, 5, 11, 24, 32, 20}, {-34, -4, 8, 25, 24, 34, 5}, {28, -9, 1, 12, 20, 29, 4}, {82, -13, -11, -9, 3, 5, 2}};
    loft(b, hull, 4, [](int i, Part p) { return p == TOP ? PAINT : p == SHOULDER ? (i == 1 ? BODY : i == 0 ? BODY3 : BODY2) : p == SIDE ? BODY3 : TRIM; });
    guard(b, 49.97f, -4.5f, 12.5f, 25, 45, BODY, false);
    guard(b, -35.43f, 0, 17, 25, 46, BODY, false);
    for (float q : {-1.f, 1.f}) {
        auto Q = [&](float x, float y, float z) { return V3(x, y * q, z); };
        b.quad(Q(-14, 30, 4), Q(33, 28, -3), Q(30, 44, -9), Q(-14, 46, -5), {0, 0, 1}, PAINT2);              // wings between the wheels
        b.quad(Q(-14, 30, 1), Q(33, 28, -6), Q(30, 44, -10), Q(-14, 46, -6), {0, 0, -1}, TRIM);
        for (float e : {0.f, 1.2f}) b.tri(Q(-26, 25 - e, 18), Q(-62, 38 - e, 38), Q(-58, 25 - e, 12), {0, e ? -q : q, .3f}, e ? BODY2 : PAINT);  // fins, leaning out
    }
    pipe(b, {-64, 0, 4}, 11, 7, 9);
    b.lights();
    guard(b, 49.97f, -4.5f, 12.5f, 25, 45, 0, true);
    guard(b, -35.43f, 0, 17, 25, 46, 0, true);
    rail(b, hull, 0, 3, UNDER, 2);
    rail(b, hull, 0, 3, OVER, 1.4f);
    band(b, hull, 4, -34, 1.8f, 0);
    band(b, hull, 4, 27, 1.8f, 0);
    line(b, {-14, 45.8f, -4.4f}, {30, 43.8f, -8.4f}, {0, -2, .3f}, {0, 0, 1});
    line(b, {-26, 25.4f, 18.4f}, {-62, 38.4f, 38.4f}, {0, -.3f, -2.4f}, {0, 1, .3f});
    line(b, {-62, 38.6f, 38}, {-58, 25.6f, 12}, {2.4f, 0, 0}, {0, 1, .3f}, SLAT);
    line(b, {60, 13, -3.6f}, {76, 7.4f, -9}, {0, -3, .8f}, {.3f, .5f, 1}, LAMP);
    across(b, -60.6f, 30, 2.6f, 5, -1, TAIL);
}

// Level Six: a beetle of light. A round shell in bands over four hooded wheels, with feelers in front
inline void buildLevelSix(MeshBuilder& b) {
    const Ring tub[] = {{-44, -9, 0, 5, 20, 24, 20}, {68, -9, -1, 3, 18, 22, 18}};
    loft(b, tub, 2, dark);
    const Ring shell[] = {{-56, 3, 9, 13, 14, 19, 9}, {-42, 1, 17, 27, 19, 26, 14}, {-18, -8, 19, 38, 23, 31, 15}, {12, -9, 17, 37, 23, 31, 15}, {36, -6, 13, 26, 20, 27, 13}, {54, 0, 9, 16, 15, 20, 10}, {74, -4, 3, 7, 11, 15, 8}};
    loft(b, shell, 7, [](int i, Part p) { return p == TOP || p == SHOULDER ? (i > 0 && i < 4 ? PAINT : BODY) : p == SIDE ? BODY2 : TRIM; });
    hood(b, 51.25f, -4.5f, 12.5f, 24, 43, false);
    hood(b, -34, -2, 15, 24, 43, false);
    struts(b, {60, 9, 13}, {80, 17, 23}, 1, 1, BODY3);
    pipe(b, {-57, 0, 6}, 8, 7.5f, 9);
    b.lights();
    hood(b, 51.25f, -4.5f, 12.5f, 24, 43, true);
    hood(b, -34, -2, 15, 24, 43, true);
    rail(b, shell, 0, 6, UNDER, 1.9f);
    for (float x : {-41.f, -24.f, -4.f, 16.f, 35.f}) band(b, shell, 7, x, 2.4f, 0);
    panel(b, -40, -18, 28, 38.6f, 1.2f, 1.2f, BODY3);                       // where the wings would part
    panel(b, -18, 12, 38.6f, 37.6f, 1.2f, 1.2f, BODY3);
    line(b, {78, 15.6f, 22}, {82, 17.4f, 24}, {0, 0, 3.4f}, {.4f, 1, 0}, LAMP);
    line(b, {78, 19, 22}, {82, 15.6f, 24}, {0, 0, 3.4f}, {1, 0, 0}, LAMP);
    line(b, {58, 19.4f, 9}, {70, 16, 5}, {0, -.8f, 3.4f}, {.4f, 1, .3f}, LAMP);
    line(b, {-56.6f, 18, 9}, {-56.6f, 11, 4}, {0, -3, 0}, {-1, 0, 0}, TAIL);
}

// Gatecrasher: two towers and a bridge, with a gem between them that watches the road
inline void buildGatecrasher(MeshBuilder& b) {
    b.box({-42, -24, -7}, {62, 24, 4}, TRIM);
    b.box({-38, -25, 4}, {30, 25, 14}, TRIM);
    for (float q : {-1.f, 1.f}) {                                           // the towers, stepped at both ends
        auto B = [&](float x0, float x1, float y0, float y1, float z0, float z1, uint32_t c) { b.box({x0, fminf(q * y0, q * y1), z0}, {x1, fmaxf(q * y0, q * y1), z1}, c); };
        B(-50, 71, 22, 40, 12, 21, BODY2);
        B(-14, 34, 24, 40, -11, 12, BODY3);
        B(-44, 58, 24, 38, 21, 27, BODY);
        B(64, 73, 22, 40, -8, 12, BODY3);
        B(-53, -50, 22, 40, -6, 18, BODY3);
        B(-34, -8, 25, 39, 27, 33, PAINT);
        B(6, 34, 25, 39, 27, 33, PAINT);
    }
    const Ring bridge[] = {{-32, 31, 38, 43, 26, 34, 30}, {-22, 29, 38, 46, 27, 37, 32}, {16, 29, 38, 46, 27, 37, 32}, {30, 31, 36, 40, 26, 34, 30}};
    loft(b, bridge, 4, [](int i, Part p) { return p == TOP ? (i == 1 ? BODY : PAINT) : p == SHOULDER ? BODY2 : p == SIDE ? BODY3 : TRIM; });
    b.box({52, -22, 4}, {66, 22, 9}, TRIM);
    pipe(b, {-55, 0, 9}, 15, 8.5f, 10.5f);
    b.lights();
    core(b, {43, 0, 21}, 10, 9);
    rail(b, bridge, 0, 3, UNDER, 2.2f);
    rail(b, bridge, 0, 3, OVER, 2);
    line(b, {-50, 40.5f, 15.4f}, {71, 40.5f, 15.4f}, {0, 0, 2.6f}, {0, 1, 0});
    line(b, {-10, 40.5f, -9}, {-10, 40.5f, 15.4f}, {2.6f, 0, 0}, {0, 1, 0});  // uprights, like the slots in a gate's legs
    line(b, {5, 40.5f, -9}, {5, 40.5f, 9}, {10, 0, 0}, {0, 1, 0}, PAINT);
    line(b, {27.4f, 40.5f, -9}, {27.4f, 40.5f, 15.4f}, {2.6f, 0, 0}, {0, 1, 0});
    line(b, {73.4f, 37, -5}, {73.4f, 37, 10}, {0, -3.4f, 0}, {1, 0, 0}, LAMP);  // upright lamps
    line(b, {73.4f, 30, -5}, {73.4f, 30, 10}, {0, -2, 0}, {1, 0, 0});
    line(b, {71.4f, 38, 16}, {71.4f, 24, 16}, {0, 0, 2.4f}, {1, 0, 0});
    across(b, 30.6f, 27, 32.4f, 34.6f, 1, LAMP);
    across(b, 66.4f, 20, 5.4f, 7.6f, 1, STRIP);
    line(b, {-53.6f, 37, -4}, {-53.6f, 37, 16}, {0, -3.4f, 0}, {-1, 0, 0}, TAIL);
    line(b, {-53.6f, 30, -4}, {-53.6f, 30, 16}, {0, -2, 0}, {-1, 0, 0}, TAIL);
    across(b, -32.6f, 28, 33, 36, -1, SLAT);
}

// Disc Jockey: a split-nosed blade under one big disc of light, which it wears like a record on its deck
inline void buildDiscJockey(MeshBuilder& b) {
    const Ring tub[] = {{-50, -10, -4, 1, 24, 27, 25}, {58, -12, -8, -4, 22, 25, 22}};
    loft(b, tub, 2, dark);
    const Ring body[] = {{-54, -2, 8, 11, 30, 35, 28}, {-40, -2, 11, 15, 33, 37, 30}, {-6, -9, 8, 14, 34, 39, 27}, {26, -10, 3, 9, 29, 34, 21}, {52, -11, -4, 1, 22, 25, 16}};
    loft(b, body, 5, shell);
    for (float q : {-1.f, 1.f}) {                                           // the two prongs of the nose
        auto Q = [&](V3 v) { return V3(v.x, v.y * q, v.z); };
        const V3 a = Q({48, 9, -12}), c = Q({48, 25, -12}), d = Q({48, 24, -2}), e = Q({48, 9, 1}), t0 = Q({80, 17, -13}), t1 = Q({80, 23, -13}), t2 = Q({80, 23, -10}), t3 = Q({80, 17, -10});
        b.quad(e, d, t2, t3, {0, 0, 1}, PAINT);
        b.quad(d, c, t1, t2, {0, q, 0}, BODY2);
        b.quad(a, e, t3, t0, {0, -q, 0}, BODY3);
        b.quad(a, c, t1, t0, {0, 0, -1}, TRIM);
        b.quad(t0, t1, t2, t3, {1, 0, 0}, TRIM);
    }
    guard(b, 51.5f, -3.5f, 13.5f, 26, 43, PAINT, false);
    guard(b, -35.75f, -2, 15, 26, 43, PAINT, false);
    const V3 at(-11, 0, 25);                                                // it leans towards whoever is behind
    const float up = .2f;
    const int N = vehicleLevel ? 6 : 10;
    for (int i = 0; i < N; i++) {
        const float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float z) { return at + V3(cosf(t) * 35, sinf(t) * 35, cosf(t) * 35 * up + z); };
        b.quad(P(t0, 0), P(t1, 0), P(t1, -4), P(t0, -4), P((t0 + t1) / 2, 0) - at, PAINT);
        if (i && i < N - 1) b.tri(P(0, -4), P(t0, -4), P(t1, -4), {0, 0, -1}, TRIM);
    }
    plate(b, at, up, 0, 35, N, BODY3);
    b.box({-20, -7, 11}, {-2, 7, 23}, TRIM);
    strut(b, {-44, 27, 14}, {-44, 27, 29}, 2, 2, BODY3);                    // the arm that plays it
    strut(b, {-44, 27, 29}, {-22, 11, 30}, 1.4f, 1.4f, PAINT);
    pipe(b, {-60, 0, 4}, 9, 6.5f, 8.5f);
    b.lights();
    plate(b, at + V3(0, 0, .5f), up, 29, 33.6f, N, STRIP);
    plate(b, at + V3(0, 0, .5f), up, 21, 22.6f, N, STRIP);
    plate(b, at + V3(0, 0, .5f), up, 8, 12, N / 2, LAMP);
    plate(b, at + V3(0, 0, .5f), up, 0, 8, 7, PAINT);
    guard(b, 51.5f, -3.5f, 13.5f, 26, 43, 0, true);
    guard(b, -35.75f, -2, 15, 26, 43, 0, true);
    rail(b, body, 0, 4, UNDER, 1.9f);
    line(b, {49, 11, 1.2f}, {80.2f, 18, -9.6f}, {0, 2.4f, 0}, {0, 0, 1});
    line(b, {80.4f, 22.6f, -12.4f}, {80.4f, 17.4f, -12.4f}, {0, 0, 2}, {1, 0, 0}, LAMP);
    line(b, {51, 8.6f, -8}, {79, 16.4f, -12}, {0, 0, 2.2f}, {0, -1, 0});    // light inside the fork
    across(b, 52.6f, 8, -9, -5, 1, LAMP);
    across(b, -54.6f, 33, 4, 7, -1, TAIL);
}

// Glowdillo: two hoops of light and one closed shell, drawn over both of them like a bow. Bands of light run round it
inline void buildGlowdillo(MeshBuilder& b) {
    const Ring shell[] = {{-72, 19, 23, 26, 3, 5, 2}, {-55, 27, 33, 38, 7, 12, 5}, {-36, 33, 41, 48, 9, 16, 6}, {-14, 8, 34, 54, 9, 19, 6}, {10, -3, 31, 54, 9, 20, 6},
                          {30, 20, 34, 48, 9, 17, 6}, {50, 32, 36, 41, 7, 12, 5}, {68, 20, 25, 30, 5, 9, 4}, {83, 0, 6, 10, 3, 5, 2}};
    loft(b, shell, 9, [](int i, Part p) { return p == TOP ? (i == 0 || i == 7 ? PAINT : BODY) : p == SHOULDER ? (i > 1 && i < 6 ? PAINT : BODY) : p == SIDE ? (i == 3 || i == 2 ? BODY3 : BODY2) : TRIM; });
    fender(b, 50, 7, 26, 4.5f, 9, 90, 170, BODY, false);
    fender(b, -34, 7, 26, 4.5f, 11, 10, 90, BODY, false);
    for (float q : {-1.f, 1.f}) {
        strut(b, {-12, q * 14, 16}, {-34, q * 11, 7}, 1.8f, 3.4f, BODY3);                                 // arms to the hubs
        strut(b, {24, q * 13, 16}, {50, q * 9.5f, 7}, 1.8f, 3.4f, BODY3);
        b.box({-39, fminf(q * 9, q * 13), 2}, {-29, fmaxf(q * 9, q * 13), 12}, TRIM);
        b.box({45, fminf(q * 7.5f, q * 11), 2}, {55, fmaxf(q * 7.5f, q * 11), 12}, TRIM);
    }
    b.lights();
    fender(b, 50, 7, 26, 4.5f, 9, 90, 170, 0, true);
    fender(b, -34, 7, 26, 4.5f, 11, 10, 90, 0, true);
    rail(b, shell, 0, 8, UNDER, 2.2f);
    for (int i = 0; i < 5; i++) band(b, shell, 9, -31 + i * 13.f, 2.4f, 9);
    line(b, {-36, 13.4f, 5}, {-32, 13.4f, 5}, {0, 0, 4}, {0, 1, 0}, LAMP);
    line(b, {48, 11.4f, 5}, {52, 11.4f, 5}, {0, 0, 4}, {0, 1, 0}, LAMP);
    line(b, {83.6f, 5, 5}, {83.6f, .5f, 1.6f}, {0, 0, 3.4f}, {1, 0, 0}, LAMP);
    across(b, -72.6f, 4.6f, 20, 24.6f, -1, TAIL);
}

// Third Key: an open frame like a drawn bow, and in the middle of it, held by a ring, the gem that drives it
inline void buildThirdKey(MeshBuilder& b) {
    const Ring keel[] = {{-26, -4, 2, 7, 9, 14, 9}, {4, -12, -7, -3, 10, 17, 10}, {34, -5, 3, 9, 8, 13, 8}};
    loft(b, keel, 3, [](int, Part p) { return p == TOP ? BODY3 : p == SHOULDER ? PAINT2 : TRIM; });
    const Ring spine[] = {{-66, 25, 28, 30, 4, 7, 3}, {-46, 28, 33, 37, 8, 13, 6}, {-22, 34, 41, 47, 8, 14, 5}, {6, 40, 47, 53, 7, 13, 4}, {32, 32, 39, 45, 8, 14, 5}, {54, 23, 29, 33, 7, 12, 5}, {74, 11, 14, 17, 3, 6, 2}};
    loft(b, spine, 7, [](int i, Part p) { return p == TOP ? (i == 2 || i == 3 ? PAINT : BODY) : p == SHOULDER ? (i == 0 || i > 3 ? PAINT : BODY) : p == SIDE ? BODY2 : TRIM; });
    for (int h = 0; h < 2; h++) arch(b, 5, 19, 14.5f, 4, 8, h * 180.f, h * 180.f + 180, BODY3, false, 6);     // the ring
    for (float q : {-1.f, 1.f}) {
        strut(b, {-24, q * 10, 4}, {-17, q * 10, 38}, 2, 4, BODY3);                                       // from the keel to the spine
        strut(b, {33, q * 9, 6}, {27, q * 10, 38}, 2, 4, BODY3);
        strut(b, {40, q * 10, 32}, {55, q * 9.5f, 3}, 2, 3.4f, BODY3);                                    // to the hubs
        strut(b, {-20, q * 14, 2}, {-35, q * 14, 4}, 2, 3.6f, BODY3);
        b.box({50, fminf(q * 7, q * 12), -2}, {60, fmaxf(q * 7, q * 12), 8}, TRIM);
        b.box({-40, fminf(q * 13, q * 17), -1}, {-30, fmaxf(q * 13, q * 17), 9}, TRIM);
        slab(b, -48, -14, 6, 0, q > 0 ? 17.f : -28.f, q > 0 ? 28.f : -17.f, 9, BODY, TRIM);               // a drive on each side, with its own exhaust
        slab(b, 38, 60, 27, 20, q > 0 ? 12.f : -29.f, q > 0 ? 29.f : -12.f, 2, PAINT, PAINT3);            // winglets
        pipe(b, {-52, q * 22.5f, -1}, 6, 3.6f, 5);
    }
    fender(b, -35, 4, 23, 4, 13, 38, 140, BODY, false);
    pipe(b, {-54, 0, 10}, 8, 5, 6.5f);
    b.lights();
    core(b, {5, 0, 19}, 11.5f, 10);
    for (int h = 0; h < 2; h++) arch(b, 5, 19, 14.5f, 4, 8, h * 180.f, h * 180.f + 180, 0, true, 6);
    fender(b, -35, 4, 23, 4, 13, 38, 140, 0, true);
    rail(b, spine, 0, 6, UNDER, 2.2f);
    rail(b, spine, 1, 5, OVER, 1.6f);
    rail(b, keel, 0, 2, UNDER, 2);
    line(b, {-48, 28.4f, 3.6f}, {-14, 28.4f, -2.4f}, {0, 0, -2.4f}, {0, 1, 0});
    line(b, {38, 29.3f, 26.6f}, {60, 29.3f, 19.6f}, {0, 0, -1.6f}, {0, 1, 0});
    line(b, {43, 12.4f, 28}, {54, 12, 7}, {2, 0, 2}, {0, 1, 0});
    line(b, {74.6f, 5.6f, 11.6f}, {74.6f, .6f, 11}, {0, 0, 3}, {1, 0, 0}, LAMP);
    line(b, {58, 11.6f, 27}, {70, 7.4f, 18}, {0, -.6f, 2.2f}, {.4f, 1, .3f}, LAMP);
    across(b, -66.6f, 6, 25.6f, 29, -1, TAIL);
    line(b, {-46, 13.4f, 32}, {-64, 7.8f, 27}, {0, 0, 1.8f}, {-.3f, 1, 0}, TAIL);
}

// Insert Coin: a cabinet that has grown wheels. Its steps are big pixels, and the face on its screens is its own
inline void buildInsertCoin(MeshBuilder& b) {
    struct Step { float x0, x1, z0, z1, y; uint32_t col; };
    static const Step STEPS[] = {{-64, -52, 8, 22, 14, BODY2}, {-52, -40, 21, 32, 16, BODY}, {-40, -28, 26, 41, 17, PAINT}, {28, 40, 26, 41, 17, PAINT}, {40, 52, 27, 34, 16, BODY},
                                 {52, 64, 18, 28, 16, BODY}, {64, 76, 2, 20, 14, BODY2}};
    for (const Step& s : STEPS) b.box({s.x0, -s.y, s.z0}, {s.x1, s.y, s.z1}, s.col);
    b.box({-28, -18, -8}, {28, 18, 47}, BODY);                                                             // the cabinet
    b.box({-22, -15, -12}, {22, 15, -8}, TRIM);
    b.box({-24, -20.5f, 47}, {24, 20.5f, 56}, PAINT);                                                      // its sign
    for (float q : {-1.f, 1.f}) {
        auto B = [&](float x0, float x1, float y0, float y1, float z0, float z1, uint32_t c) { b.box({x0, fminf(q * y0, q * y1), z0}, {x1, fmaxf(q * y0, q * y1), z1}, c); };
        B(-23, 23, 18, 19.6f, 9, 43, TRIM);                                                               // the screen
        B(-26, 26, 18, 23, -8, 4, BODY3);
        B(-16, 16, 23, 27, -8, -1, PAINT);
        B(-42, -32, 11, 17, 1, 11, TRIM);
        B(40, 50, 11, 17, 1, 11, TRIM);
        B(-37, -28, 13, 17, 4, 9, BODY3);
        B(28, 45, 13, 17, 4, 9, BODY3);
    }
    pipe(b, {-68, 0, 13}, 8, 5.5f, 7);
    b.lights();
    static const float EDGE[][4] = {{-64, 22, -52, 22}, {-52, 22, -52, 32}, {-52, 32, -40, 32}, {-40, 32, -40, 41}, {-40, 41, -28, 41},
                                    {28, 41, 40, 41}, {40, 34, 40, 41}, {40, 34, 52, 34}, {52, 28, 52, 34}, {52, 28, 64, 28}, {64, 20, 64, 28}, {64, 20, 76, 20}};
    for (auto& e : EDGE) {                                                                                 // the staircase, traced in light
        const float y = fminf(e[0], e[2]) < -52 || fmaxf(e[0], e[2]) > 64 ? 14.4f : fabsf(e[0] + e[2]) < 80 ? 17.4f : 16.4f;
        if (e[0] == e[2]) line(b, {e[0] - .9f, y, e[1] - 1.8f}, {e[0] - .9f, y, e[3]}, {1.8f, 0, 0}, {0, 1, 0});
        else line(b, {e[0], y, e[1]}, {e[2], y, e[3]}, {0, 0, -1.8f}, {0, 1, 0});
    }
    static const char* const FACE[7] = {".##...##.", ".##...##.", ".........", "#.......#", "##.....##", ".#######.", "..#####.."};
    for (int r = 0; r < 7; r++) for (int c = 0; c < 9; c++) if (FACE[r][c] == '#') {                        // runs of pixels, one strip each
        int e = c;
        while (e < 9 && FACE[r][e] == '#') e++;
        const float z = 38.5f - r * 4.f;
        line(b, {-18 + c * 4.f, 20, z - 3.6f}, {-18.4f + e * 4.f, 20, z - 3.6f}, {0, 0, 3.6f}, {0, 1, 0}, r < 2 ? LAMP : STRIP);
        c = e;
    }
    line(b, {-22, 20.9f, 49.6f}, {22, 20.9f, 49.6f}, {0, 0, 3.8f}, {0, 1, 0});
    line(b, {-26, 23.4f, 3.6f}, {26, 23.4f, 3.6f}, {0, 0, -2}, {0, 1, 0});
    for (int i = 0; i < 3; i++) line(b, {-12 + i * 9.f, 27.4f, -6.5f}, {-6 + i * 9.f, 27.4f, -6.5f}, {0, 0, 4}, {0, 1, 0}, i == 1 ? LAMP : SLAT);
    across(b, 24.6f, 17, 49.6f, 53.4f, 1, LAMP);
    across(b, -24.6f, 17, 49.6f, 53.4f, -1, STRIP);
    line(b, {76.6f, 12, 5}, {76.6f, 6, 5}, {0, 0, 6}, {1, 0, 0}, LAMP);
    across(b, 76.6f, 4, 12, 16, 1, STRIP);
    line(b, {-64.6f, 12.6f, 14}, {-64.6f, 8, 14}, {0, 0, 5}, {-1, 0, 0}, TAIL);
    line(b, {-52.6f, 14, 25}, {-52.6f, 4, 25}, {0, 0, 3.4f}, {-1, 0, 0}, TAIL);
}

// Glitchzilla: a big drum behind, a small hoop in front, and between them something that swims rather than rides, with fins down its back
inline void buildGlitchzilla(MeshBuilder& b) {
    const Ring hull[] = {{-62, 32, 36, 39, 4, 8, 3}, {-42, 37, 42, 47, 8, 16, 5}, {-22, 34, 42, 51, 10, 19, 5}, {-2, 4, 32, 48, 11, 21, 5}, {18, -6, 24, 39, 10, 19, 5}, {38, 6, 20, 29, 8, 14, 4}, {56, 19, 22, 25, 5, 9, 3}, {86, 3, 5, 7, 2, 3, 1}};
    loft(b, hull, 8, [](int i, Part p) { return p == TOP ? BODY3 : p == SHOULDER ? (i == 2 || i == 3 ? PAINT : BODY) : p == SIDE ? (i == 3 || i == 4 ? BODY2 : BODY3) : TRIM; });
    static const float FIN[5][3] = {{-44, 14, 17}, {-26, 19, 21}, {-7, 17, 21}, {11, 13, 19}, {28, 9, 15}};  // where, how high and how long
    for (auto& f : FIN) {
        const Ring p = ringAt(hull, 8, f[0]), q = ringAt(hull, 8, f[0] + f[2]);
        const V3 tip(f[0] - 13, 0, p.z1 + f[1]), front(f[0] + f[2], 0, q.z1 - 1), back(f[0], 0, p.z1 - 1);
        for (float y : {1.f, -1.f}) b.quad(tip, front, V3(f[0] + 5, y * 2.6f, p.z1 - 1), back, {0, y, .1f}, PAINT);
    }
    for (float q : {-1.f, 1.f}) {
        const V3 o(0, q, .3f);
        auto Q = [&](float x, float y, float z) { return V3(x, y * q, z); };
        // Scythes, from the shoulder forwards round the front wheel
        b.quad(Q(14, 19, 20), Q(44, 28, 10), Q(88, 15, -8), Q(40, 20, 0), o, PAINT);
        b.quad(Q(14, 17, 18), Q(44, 26, 8), Q(88, 14, -9), Q(40, 18, -2), -o, TRIM);
        // Tail blades, up and out
        b.quad(Q(-28, 16, 42), Q(-52, 14, 38), Q(-76, 34, 56), Q(-56, 31, 55), o, PAINT);
        b.quad(Q(-28, 14, 42), Q(-52, 12, 38), Q(-76, 32.6f, 56), Q(-56, 29.6f, 55), -o, BODY2);
        strut(b, {2, q * 17, 14}, {-29, q * 16.5f, 9}, 2, 4.4f, BODY3);
        strut(b, {38, q * 10, 18}, {55, q * 9, 1}, 1.8f, 2.8f, BODY3);
        b.box({-35, fminf(q * 14, q * 19), 3}, {-23, fmaxf(q * 14, q * 19), 15}, TRIM);
        pipe(b, {-52, q * 13, 31}, 12, 4, 5.4f);
    }
    fender(b, -29, 9, 27, 3.6f, 15, 10, 78, PAINT, false);
    pipe(b, {-56, 0, 27}, 12, 4.6f, 6);
    b.lights();
    fender(b, -29, 9, 27, 3.6f, 15, 10, 78, 0, true);
    rail(b, hull, 0, 7, UNDER, 2);
    for (auto& f : FIN) {                                                                                  // the back edge of every fin
        const Ring p = ringAt(hull, 8, f[0]);
        for (float y : {.7f, -.7f}) b.quad({f[0] - 13, y, p.z1 + f[1]}, {f[0], y, p.z1}, {f[0] + 3.4f, y, p.z1}, {f[0] - 10.4f, y, p.z1 + f[1] - 2.6f}, {0, y, 0}, STRIP);
        b.quad({f[0] - 13.4f, -1.2f, p.z1 + f[1]}, {f[0] - 13.4f, 1.2f, p.z1 + f[1]}, {f[0] - .4f, 1.2f, p.z1}, {f[0] - .4f, -1.2f, p.z1}, {-1, 0, 0}, SLAT);
    }
    for (int i = 0; i < 3; i++) line(b, {-4 + i * 9.f, 21.4f - i * .5f, 24 - i * 4.f}, {-12 + i * 9.f, 21.f - i * .5f, 10 - i * 3.f}, {2.4f, 0, 0}, {0, 1, 0});  // gills
    line(b, {14, 19.3f, 20.6f}, {44, 28.3f, 10.6f}, {0, -.5f, -2.2f}, {0, 1, .3f});
    line(b, {44, 28.3f, 10.6f}, {88, 15.3f, -7.4f}, {0, -.5f, -2.2f}, {0, 1, .3f});
    line(b, {-52, 14.6f, 38.4f}, {-76, 34.6f, 56.4f}, {2.4f, 0, 0}, {0, 1, .3f}, SLAT);
    line(b, {-31, 19.4f, 7}, {-27, 19.4f, 7}, {0, 0, 4}, {0, 1, 0}, LAMP);
    line(b, {58, 9, 21}, {80, 4, 7}, {0, -.4f, 2}, {.3f, 1, 0}, LAMP);
    across(b, -62.6f, 7, 33, 36.6f, -1, TAIL);
}

// A wheel without a hub: a dark tyre round a hoop of light. Radius 15, axle along Y
inline void buildHoop(MeshBuilder& b, int N) {
    const uint32_t tyre = rgba(0x15122f, GLOW), tread = tyre;  // always lit alike, which lets them share corners
    for (int i = 0; i < N; i++) {
        const float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float r, float y) { return V3(cosf(t) * r, y, sinf(t) * r); };
        const V3 o = P((t0 + t1) / 2, 1, 0);
        b.quad(P(t0, 15, -5.4f), P(t1, 15, -5.4f), P(t1, 15, 5.4f), P(t0, 15, 5.4f), o, tread);
        b.quad(P(t0, 10.6f, -5.4f), P(t1, 10.6f, -5.4f), P(t1, 10.6f, 5.4f), P(t0, 10.6f, 5.4f), -o, i % 3 ? tyre : PAINT);
        for (float q : {-1.f, 1.f}) {
            const V3 n(0, q, 0);
            b.quad(P(t0, 15, 5.4f * q), P(t1, 15, 5.4f * q), P(t1, 13.2f, 6.6f * q), P(t0, 13.2f, 6.6f * q), n, tyre);
            b.quad(P(t0, 13.2f, 6.6f * q), P(t1, 13.2f, 6.6f * q), P(t1, 11.6f, 6.6f * q), P(t0, 11.6f, 6.6f * q), n, STRIP);
            b.quad(P(t0, 11.6f, 6.6f * q), P(t1, 11.6f, 6.6f * q), P(t1, 10.6f, 5.4f * q), P(t0, 10.6f, 5.4f * q), n, i % 3 ? tyre : LAMP);
        }
    }
}

// The last six are the odd ones out. Their wheels are where nobody would put them, so each has a list of its own
struct OddWheel { float x, y, rad, wide; bool hoop, front; };
constexpr OddWheel ODD[6][4] = {{{0, 0, 39, 1.7f, true, false}},                                                                          // Solo Queue: only one
                                {{44, -13, 23, 1.3f, true, true}, {-36, -13, 23, 1.8f, true, false}, {-6, 32, 15, 1, false, false}},        // Side Quest
                                {{70, -13, 9, .7f, false, true}, {70, 13, 9, .7f, false, true}, {-38, -31, 28, 2, false, false}, {-38, 31, 28, 2, false, false}},  // Lag Spike
                                {{42, 0, 25, 5.4f, false, true}, {-40, -30, 17, 1.3f, false, false}, {-40, 30, 17, 1.3f, false, false}},     // Steam Punk'd
                                {{40, -30, 16, 1.1f, false, true}, {-38, -30, 16, 1.1f, false, false}, {24, 30, 11, .9f, false, true}, {-34, 30, 25, 1.7f, true, false}},  // Beta Build
                                {{40, -31, 27, 2.5f, false, true}, {40, 31, 27, 2.5f, false, true}, {-37, -31, 27, 2.5f, false, false}, {-37, 31, 27, 2.5f, false, false}}};  // Rage Quit

// Builds something, then moves it to where it belongs
template <class F> inline void moved(MeshBuilder& b, V3 by, F f) {
    const size_t at = b.out.size();
    f();
    for (size_t i = at; i < b.out.size(); i++) { auto& p = b.out[i]; p.x += int16_t(lrintf(by.x * b.scale)); p.y += int16_t(lrintf(by.y * b.scale)); p.z += int16_t(lrintf(by.z * b.scale)); }
}

// Solo Queue: one enormous wheel with nothing in it but its engine, which hangs on two arms and pushes from both sides
constexpr float SOLO_UP = 39 * (WHEEL - 1);  // it hangs in the middle of a wheel that has grown
inline void soloEngine(MeshBuilder& b) {
    b.box({-16, -9, 8}, {18, 9, 34}, BODY);                                  // the block in the middle of the wheel
    for (float q : {-1.f, 1.f}) {
        strut(b, {0, q * 9, 21}, {0, q * 22, 21}, 5, 5, BODY3);
        const Ring pod[] = {{-34, 13, 21, 27, 4, 6, 4}, {-6, 11, 21, 31, 5, 7, 5}, {40, 18, 21, 23, 1, 2, 1}};
        moved(b, {0, q * 27, 0}, [&] { loft(b, pod, 3, [](int i, Part p) { return p == TOP || p == SHOULDER ? (i ? PAINT : BODY) : p == SIDE ? BODY2 : TRIM; }); });
        moved(b, {-38, q * 27, 20}, [&] { pipe(b, {0, 0, 0}, 6, 4.5f, 5.6f); });
        b.tri({-30, q * 29, 27}, {-8, q * 29, 30}, {-36, q * 34, 48}, {0, q, 0}, PAINT); b.tri({-30, q * 28, 27}, {-8, q * 28, 30}, {-36, q * 33, 48}, {0, -q, 0}, BODY2);  // fins
    }
    b.lights();
    core(b, {1, 0, 21}, 9, 14);
    line(b, {-32, 33.4f, 21}, {-6, 34.4f, 21}, {0, 0, -2}, {0, 1, 0});
    line(b, {-6, 34.4f, 21}, {38, 29.4f, 21}, {0, 0, -2}, {0, 1, 0});
    line(b, {36, 26, 24}, {28, 26, 27}, {0, 3, 0}, {.4f, 0, 1}, LAMP);
    line(b, {-32, 29.6f, 30}, {-37, 34.6f, 47}, {3, 0, 0}, {0, 1, 0}, TAIL);
}

inline void buildSoloQueue(MeshBuilder& b) { moved(b, {0, 0, SOLO_UP}, [&] { soloEngine(b); }); }

// Side Quest: a long cycle that has brought a friend, on its right and nowhere else
inline void buildSideQuest(MeshBuilder& b) {
    const Ring spine[] = {{-62, 20, 26, 31, 5, 7, 4}, {-20, 14, 26, 37, 7, 10, 6}, {20, 14, 24, 33, 7, 10, 6}, {66, 14, 18, 21, 2, 4, 2}};
    moved(b, {0, -13, 0}, [&] {
        loft(b, spine, 4, [](int i, Part p) { return p == TOP ? (i == 1 ? PAINT : BODY) : p == SHOULDER ? (i == 1 ? PAINT2 : BODY2) : p == SIDE ? BODY3 : TRIM; });
        b.box({-18, -9, -6}, {16, 9, 15}, BODY3);
        for (float q : {-1.f, 1.f}) { strut(b, {28, q * 11, 22}, {44, q * 11, 6}, 1.8f, 3, BODY3); strut(b, {-22, q * 14, 18}, {-36, q * 14, 6}, 1.8f, 3, BODY3); }
        pipe(b, {-64, 0, 25}, 7, 5, 6.4f);
    });
    const Ring pod[] = {{-32, -4, 4, 10, 8, 12, 9}, {-8, -9, 4, 20, 11, 15, 10}, {30, -7, 1, 7, 7, 11, 7}, {48, -3, 0, 2, 2, 4, 2}};
    moved(b, {0, 28, 0}, [&] { loft(b, pod, 4, [](int i, Part p) { return p == TOP || (p == SHOULDER && i < 3) ? PAINT : p == SIDE ? BODY2 : TRIM; }); });
    strut(b, {10, -4, 4}, {10, 18, 1}, 3, 2.6f, BODY3); strut(b, {-14, -4, 4}, {-14, 18, 1}, 3, 2.6f, BODY3);
    strut(b, {-6, 40, 14}, {-22, 40, 52}, .8f, .8f, BODY3);                      // a mast with a flag of light
    b.lights();
    moved(b, {0, -13, 0}, [&] { rail(b, spine, 0, 3, UNDER, 2); core(b, {-1, 0, 4}, 7, 12); across(b, -62.6f, 5, 27.4f, 30, -1, TAIL); line(b, {64, 4, 19}, {50, 7, 22}, {0, 0, 2.4f}, {.5f, 1, 0}, LAMP); });
    moved(b, {0, 28, 0}, [&] { rail(b, pod, 0, 3, UNDER, 2); core(b, {10, 0, 12}, 7, 8); across(b, -32.6f, 8, 5, 8, -1, TAIL); });
    for (float q : {-1.f, 1.f}) b.quad({-14, 40 + q * .6f, 36}, {-20, 40 + q * .6f, 50}, {-44, 40 + q * .6f, 46}, {-38, 40 + q * .6f, 34}, {0, q, 0}, SLAT);
}

// Lag Spike: a needle with an engine far too large at the wrong end of it
inline void buildLagSpike(MeshBuilder& b) {
    const Ring needle[] = {{-46, -4, 8, 22, 12, 16, 11}, {-16, -7, 5, 18, 10, 13, 8}, {36, -9, -3, 4, 5, 7, 4}, {84, -11, -9, -7, 2, 3, 2}};
    loft(b, needle, 4, [](int i, Part p) { return p == TOP ? (i == 1 ? PAINT : BODY) : p == SHOULDER ? PAINT2 : p == SIDE ? BODY2 : TRIM; });
    b.box({-44, -13, 20}, {-12, 13, 31}, BODY3);
    for (float x : {-38.f, -26.f}) for (float q : {-1.f, 1.f}) strut(b, {x, q * 10, 27}, {x - 9, q * 21, 44}, 2, 2.6f, BODY3);  // its pipes
    struts(b, {-38, 13, 10}, {-38, 24, 10}, 3, 4, BODY3);
    struts(b, {64, 2, -9}, {70, 9, -8}, 1.4f, 1.4f, BODY3);
    strut(b, {-52, -24, 46}, {-52, 24, 46}, 7, 1.4f, PAINT);                      // and a wing over it all
    struts(b, {-44, 9, 28}, {-52, 14, 45}, 1.4f, 2, BODY3);
    pipe(b, {-56, 0, 10}, 11, 8, 10);
    b.lights();
    rail(b, needle, 0, 3, UNDER, 2);
    rail(b, needle, 1, 3, OVER, 1.4f);
    core(b, {-28, 0, 32}, 8, 10);
    across(b, -59.4f, 24, 45, 47.4f, -1, TAIL);
    line(b, {-47.4f, 19.6f, 42.6f}, {-35.4f, 19.6f, 42.6f}, {0, 2.6f, 2.8f}, {0, 0, 1}, SLAT);
    line(b, {80, 3.2f, -9}, {60, 5, -6}, {0, 0, 2}, {0, 1, .4f}, LAMP);
}

// Steam Punk'd: a road roller that has been told it is a race car. Its front wheel is as wide as the rest of it
inline void buildSteamPunkd(MeshBuilder& b) {
    const Ring boiler[] = {{-54, 0, 14, 26, 14, 18, 12}, {-30, -6, 14, 34, 18, 22, 14}, {4, -2, 14, 30, 14, 18, 11}, {14, 6, 14, 24, 9, 11, 7}};
    loft(b, boiler, 4, [](int i, Part p) { return p == TOP ? (i == 1 ? PAINT : BODY) : p == SHOULDER ? (i == 1 ? PAINT2 : BODY2) : p == SIDE ? BODY3 : TRIM; });
    for (float q : {-1.f, 1.f}) {                                                // the fork that holds the roller
        strut(b, {0, q * 14, 24}, {18, q * 34, 27}, 3, 4, BODY); strut(b, {18, q * 34, 27}, {42, q * 34, 8}, 2.6f, 4.5f, PAINT);
        b.box({-46, fminf(q * 18, q * 24), -4}, {-34, fmaxf(q * 18, q * 24), 4}, TRIM);
    }
    fender(b, 42, 8, 28, 3, 25, 60, 128, PAINT, false, 3);
    strut(b, {-18, 0, 30}, {-22, 0, 52}, 6, 6, BODY3); strut(b, {-21, 0, 50}, {-23, 0, 58}, 9, 9, BODY2);   // the stack
    pipe(b, {-60, 0, 13}, 9, 8, 10);
    b.lights();
    rail(b, boiler, 0, 3, UNDER, 2.2f);
    band(b, boiler, 4, -32, 3, 0); band(b, boiler, 4, -4, 3, 0);
    for (int i = 0; i < 2; i++) across(b, -29.6f - i * 1.7f, 5, 34 + i * 9.f, 38 + i * 9.f, -1, TAIL);
    core(b, {-22.8f, 0, 60}, 6.4f, 6.4f);
    line(b, {19, 37, 26}, {41, 37, 9}, {1.6f, 0, 2.4f}, {0, 1, 0});
    line(b, {66, 25.4f, 17}, {60, 25.4f, 26}, {-2.4f, 0, -1.6f}, {0, 1, 0}, LAMP);
    across(b, -54.6f, 13, 18, 21, -1, TAIL);
}

// Beta Build: nobody has merged its two halves. A long hull on the left, half a one on the right, and scaffolding between them
inline void buildBetaBuild(MeshBuilder& b) {
    const Ring left[] = {{-56, 2, 10, 17, 7, 10, 6}, {-10, -4, 10, 27, 8, 11, 7}, {40, -2, 9, 20, 7, 10, 6}, {72, 0, 3, 6, 3, 5, 3}};
    moved(b, {0, -30, 6}, [&] { loft(b, left, 4, [](int i, Part p) { return p == TOP || (p == SHOULDER && i == 1) ? PAINT : p == SHOULDER ? BODY : p == SIDE ? BODY2 : TRIM; }); });
    moved(b, {0, 30, 0}, [&] {
        b.box({-8, -9, -4}, {30, 9, 14}, BODY);                                   // the unfinished half: a crate, and an engine on it
        b.box({-4, -7, 14}, {12, 7, 24}, BODY3);
        strut(b, {-8, -11, 6}, {-34, -13, 8}, 2, 3, BODY3); strut(b, {-8, 11, 6}, {-34, 13, 8}, 2, 3, BODY3);
    });
    strut(b, {30, -22, 10}, {4, 22, 8}, 2.4f, 2.4f, BODY3); strut(b, {-6, -22, 14}, {24, 22, 8}, 2.4f, 2.4f, BODY3); strut(b, {-40, -22, 14}, {-6, 22, 8}, 2.4f, 2.4f, BODY3);
    strut(b, {-34, 0, 14}, {-34, 0, 40}, 1.6f, 1.6f, BODY3);
    moved(b, {-34, 0, 42}, [&] { plate(b, {0, 0, 0}, -.5f, 0, 14, 6, BODY2); });   // a dish that points at nothing
    pipe(b, {-62, -30, 17}, 8, 6, 7.6f);
    b.lights();
    moved(b, {0, -30, 6}, [&] { rail(b, left, 0, 3, UNDER, 2); rail(b, left, 0, 2, OVER, 1.5f); line(b, {71, 5, 2}, {60, 7, 6}, {0, 0, 2.4f}, {.4f, 1, 0}, LAMP); across(b, -56.6f, 6, 12, 15, -1, TAIL); });
    moved(b, {0, 30, 0}, [&] {
        for (float q : {-1.f, 1.f}) for (int i = 0; i < 3; i++) b.quad({-6.f + i * 12, q * 9.4f, 0}, {0.f + i * 12, q * 9.4f, 0}, {4.f + i * 12, q * 9.4f, 10}, {-2.f + i * 12, q * 9.4f, 10}, {0, q, 0}, i & 1 ? SLAT : LAMP);  // still in its warning tape
        across(b, 30.6f, 7, 3, 7, 1, LAMP); core(b, {21, 0, 20}, 7, 6); across(b, -4.6f, 6, 17, 21, -1, TAIL);
    });
    moved(b, {-34, 0, 42.6f}, [&] { plate(b, {0, 0, 0}, -.5f, 9, 13, 6, STRIP); });
}

// Rage Quit: a very small car on very large wheels, and it has had enough
inline void buildRageQuit(MeshBuilder& b) {
    b.box({-40, -10, 6}, {43, 10, 15}, BODY3);
    for (float x : {40.f, -37.f}) strut(b, {x, -20, 10}, {x, 20, 10}, 3.4f, 3.4f, TRIM);
    const Ring shellRing[] = {{-40, 24, 32, 42, 14, 18, 14}, {-14, 22, 34, 56, 16, 20, 12}, {12, 22, 33, 45, 16, 20, 13}, {48, 24, 29, 34, 13, 16, 11}};
    loft(b, shellRing, 4, [](int i, Part p) { return p == TOP ? (i < 2 ? PAINT : BODY) : p == SHOULDER ? (i == 2 ? PAINT : PAINT2) : p == SIDE ? BODY2 : TRIM; });
    for (float x : {28.f, -26.f}) struts(b, {x, 8, 14}, {x * .8f, 11, 25}, 2, 2, BODY3);
    for (float q : {-1.f, 1.f}) b.tri({12, q * 13, 45}, {-8, q * 14, 54}, {4, q * 22, 66}, {.3f, q, 0}, PAINT), b.tri({12, q * 12, 45}, {-8, q * 13, 54}, {4, q * 21, 66}, {-.3f, -q, 0}, BODY2);  // ears, laid back
    pipe(b, {-46, 0, 32}, 8, 7, 9);
    b.lights();
    rail(b, shellRing, 0, 3, UNDER, 2.4f);
    for (float q : {-1.f, 1.f}) b.quad({48.6f, q * 14, 33}, {48.6f, q * 3, 28}, {48.6f, q * 3, 31.4f}, {48.6f, q * 14, 36.6f}, {1, 0, 0}, LAMP);   // it scowls
    across(b, 48.6f, 9, 24.6f, 26.4f, 1, SLAT);
    across(b, -40.6f, 14, 37, 40, -1, TAIL);
    core(b, {1, 0, 13}, 8, 13);
}

// In the order in which settings store them. The flame of each comes out at its nozzle
struct Vehicle { const char* name; void (*build)(MeshBuilder&); V3 nozzle; };
constexpr Vehicle VEHICLES[16] = {{"Extra Life", buildExtraLife, {-52, 0, 9.5f}}, {"Final Boss", buildFinalBoss, {-62, 0, 5}}, {"Egg Hunter", buildEggHunter, {-63, 0, 4}},
                                  {"Level Six", buildLevelSix, {-56, 0, 6}}, {"Gatecrasher", buildGatecrasher, {-54, 0, 9}}, {"Disc Jockey", buildDiscJockey, {-59, 0, 4}},
                                  {"Glowdillo", buildGlowdillo, CYCLES[0].nozzle}, {"Third Key", buildThirdKey, CYCLES[1].nozzle}, {"Insert Coin", buildInsertCoin, CYCLES[2].nozzle}, {"Glitchzilla", buildGlitchzilla, CYCLES[3].nozzle},
                                  {"Solo Queue", buildSoloQueue, {-38, 27, 20 + SOLO_UP}}, {"Side Quest", buildSideQuest, {-64, -13, 25}}, {"Lag Spike", buildLagSpike, {-56, 0, 10}},
                                  {"Steam Punk'd", buildSteamPunkd, {-60, 0, 13}}, {"Beta Build", buildBetaBuild, {-62, -30, 17}}, {"Rage Quit", buildRageQuit, {-46, 0, 32}}};

// Which of a vehicle's triangles anyone can ever see, a bit for each. tools/shows.sh works them out: run it after a change here
#include "vehicles_show.h"

// Builds one into b, between b.begin() and b.end()'s place, and gives back its mesh. What nobody can see is left out, and
// faces that look almost the same way are lit alike, so that they can share their corners
inline Mesh buildVehicle(MeshBuilder& b, int body, int level) {
    vehicleLevel = level;
    VEHICLES[body].build(b);
    vehicleLevel = 0;
    const Shows& show = SHOWS[level][body];
    const size_t start = b.start;
    size_t to = start;
    int ink = 0;
    const bool known = b.out.size() - start == size_t(show.triangles) * 3;  // else they have changed since, and all of them stay
    for (size_t i = start, t = 0; i < b.out.size(); i += 3, t++) {
        if (known && !(show.bits[t / 32] >> (t % 32) & 1)) continue;
        for (int k = 0; k < 3; k++) b.out[to++] = b.out[i + k];
        if (int(i - start) < b.ink) ink = int(to - start);
    }
    b.out.resize(to);
    b.ink = ink;
    if (level) for (size_t i = start; i < to; i++) {  // on a grid of three or five units, and with fewer shades
        auto& p = b.out[i];
        if (p.nw == 127) { p.x += int16_t(p.nx * b.scale / 80); p.y += int16_t(p.ny * b.scale / 80); p.z += int16_t(p.nz * b.scale / 80); continue; }  // light stays clear of it
        const float grid = (level == 1 ? 3 : 5) * b.scale;
        p.x = int16_t(lrintf(p.x / grid) * grid); p.y = int16_t(lrintf(p.y / grid) * grid); p.z = int16_t(lrintf(p.z / grid) * grid);
        if (p.c == BODY2) p.c = BODY; else if (p.c == BODY3) p.c = TRIM; else if (p.c == PAINT2 || p.c == PAINT3) p.c = PAINT;
    }
    const Mesh m = b.endOutlined();
    std::vector<V3> ways;
    const float alike = level == 0 ? .9f : level == 1 ? .6f : .3f;
    for (size_t i = start; i < to; i++) {
        auto& p = b.out[i];
        if (int(i - start) >= b.ink) p.ox = p.oy = p.oz = 0;
        if (p.nw == 127) { p.nx = p.ny = p.nz = 0; continue; }  // always fully lit
        const V3 n = norm(V3(p.nx, p.ny, p.nz));
        size_t best = 0;
        for (size_t k = 0; k < ways.size(); k++) if (dot(ways[k], n) > dot(ways[best], n)) best = k;
        if (ways.empty() || dot(ways[best], n) < alike) { best = ways.size(); ways.push_back(n); }
        p.nx = int8_t(ways[best].x * 127); p.ny = int8_t(ways[best].y * 127); p.nz = int8_t(ways[best].z * 127);
    }
    return m;
}
