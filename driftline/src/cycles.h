// Four light cycles on two wheels, for both games. Include it after the mesh helpers (mesh.h here, the top of
// render.cpp in Boostline). Lengths are in uu from the centre of mass, X forward, Y right, Z up, the ground at -17.
#pragma once

// Where a cycle's wheels stand and what they are: both on the centre line, wider than a car's
struct CycleWheels { float frontX, frontRad, backX, backRad, frontWide, backWide; bool hoop; V3 nozzle; };
constexpr CycleWheels CYCLES[4] = {{50, 24, -34, 24, 1.05f, 1.35f, true, {-66, 0, 24}},     // Lance
                                   {55, 20, -35, 21, 1.15f, 1.7f, false, {-60, 0, 10}},     // Ronin
                                   {45, 23, -37, 23, 1.5f, 1.5f, false, {-66, 0, 7}},       // Arcade
                                   {55, 18, -29, 26, 1, 2.3f, true, {-62, 0, 27}}};         // Wraith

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
// A fender: an arc over a wheel from angle a0 to a1 (0 is forwards, 90 is up), lit along both edges
inline void fender(MeshBuilder& b, float x, float z, float r, float thick, float half, float a0, float a1, uint32_t col, bool lit) {
    const int N = 9;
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

// Lance: two hoops of light and one long spine that flows over both of them
inline void buildLance(MeshBuilder& b) {
    const Ring block[] = {{-9, -9, 8, 20, 9, 14, 9}, {8, -12, 6, 20, 11, 17, 10}, {25, -9, 4, 16, 9, 13, 8}};
    loft(b, block, 3, dark);
    const Ring spine[] = {{-68, 17, 21, 24, 4, 7, 3}, {-52, 25, 29, 32, 7, 11, 6}, {-34, 32, 36, 39, 8, 13, 7}, {-14, 22, 32, 40, 9, 16, 8}, {8, 18, 30, 41, 9, 17, 8},
                          {30, 25, 33, 40, 8, 15, 7}, {50, 32, 35, 38, 7, 12, 6}, {68, 21, 25, 28, 5, 9, 4}, {80, 3, 8, 11, 3, 5, 2}};
    loft(b, spine, 9, [](int i, Part p) { return p == TOP ? (i == 3 || i == 4 ? GLASS : i == 7 ? PAINT : BODY) : p == SHOULDER ? (i == 4 ? VISOR : i == 3 ? GLASS : BODY2) : p == SIDE ? BODY2 : TRIM; });
    fender(b, 50, 7, 26, 4.5f, 9, 96, 176, PAINT, false);
    fender(b, -34, 7, 26, 4.5f, 11, 4, 84, PAINT, false);
    for (float q : {-1.f, 1.f}) {
        slab(b, -26, 40, -8, -9, q > 0 ? 15.f : -31.f, q > 0 ? 31.f : -15.f, 2.6f, BODY, TRIM);       // running boards
        b.box({-4, fminf(q * 9, q * 17), -9}, {16, fmaxf(q * 9, q * 17), -3}, TRIM);
        strut(b, {-14, q * 11, 20}, {-34, q * 11, 7}, 1.8f, 3, BODY3);                                    // arms to the hubs
        strut(b, {28, q * 9.5f, 22}, {50, q * 9.5f, 7}, 1.8f, 3, BODY3);
        b.box({-39, fminf(q * 9, q * 13), 2}, {-29, fmaxf(q * 9, q * 13), 12}, TRIM);
        b.box({45, fminf(q * 7.5f, q * 11), 2}, {55, fmaxf(q * 7.5f, q * 11), 12}, TRIM);
    }
    b.lights();
    fender(b, 50, 7, 26, 4.5f, 9, 96, 176, 0, true);
    fender(b, -34, 7, 26, 4.5f, 11, 4, 84, 0, true);
    rail(b, spine, 0, 8, UNDER, 2.1f);
    rail(b, spine, 0, 8, OVER, 1.5f);
    line(b, {-26, 31.4f, -9.6f}, {40, 31.4f, -10.6f}, {0, 0, 2}, {0, 1, 0});
    line(b, {-24, 27, -7.6f}, {38, 27, -8.6f}, {0, -3, 0}, {0, 0, 1}, PAINT);
    line(b, {-7, 14.6f, 7}, {23, 14.6f, 5}, {0, 0, 2.6f}, {0, 1, 0});
    line(b, {-36, 13.4f, 5}, {-32, 13.4f, 5}, {0, 0, 4}, {0, 1, 0}, LAMP);
    line(b, {48, 11.4f, 5}, {52, 11.4f, 5}, {0, 0, 4}, {0, 1, 0}, LAMP);
    line(b, {80.6f, 5, 7}, {80.6f, .5f, 3.6f}, {0, 0, 3.4f}, {1, 0, 0}, LAMP);
    across(b, -68.6f, 7, 19, 22, -1, TAIL);
}

// Ronin: a raked fork, a tall screen and a fat back wheel. Sits low between them
inline void buildRonin(MeshBuilder& b) {
    const Ring belly[] = {{-22, -8, 4, 12, 11, 16, 12}, {4, -11, 3, 14, 12, 20, 14}, {30, -8, 8, 18, 9, 15, 10}};
    loft(b, belly, 3, dark);
    const Ring body[] = {{-64, 25, 29, 31, 6, 9, 5}, {-44, 20, 26, 30, 9, 15, 9}, {-24, 8, 16, 21, 12, 19, 13}, {-6, 8, 19, 24, 12, 19, 12}, {12, 11, 27, 34, 12, 20, 11},
                         {30, 15, 28, 34, 11, 19, 10}, {48, 21, 27, 31, 8, 14, 7}, {66, 20, 22, 24, 4, 7, 3}};
    loft(b, body, 8, [](int i, Part p) { return p == TOP ? (i == 2 || i == 3 ? BODY3 : i > 3 || i == 0 ? PAINT : BODY) : p == SHOULDER ? (i > 3 ? PAINT2 : BODY2) : p == SIDE ? BODY2 : TRIM; });
    b.quad({14, -12, 34}, {14, 12, 34}, {33, 8, 33}, {33, -8, 33}, {0, 0, 1}, GLASS);                         // the screen, leaning back
    for (float q : {-1.f, 1.f}) {
        b.tri({2, q * 9, 46}, {14, q * 13, 33}, {36, q * 7, 33}, {0, q, .4f}, GLASS);
        strut(b, {30, q * 9.5f, 29}, {55, q * 9.5f, 3}, 2, 3.2f, BODY3);                                  // the fork
        b.box({50, fminf(q * 7, q * 12), -2}, {60, fmaxf(q * 7, q * 12), 8}, TRIM);
        strut(b, {-14, q * 14, 4}, {-35, q * 14, 4}, 2, 3.6f, BODY3);                                     // the swing arm
        slab(b, -40, -4, 5, -3, q > 0 ? 17.f : -28.f, q > 0 ? 28.f : -17.f, 9, BODY, TRIM);               // engine pods with an exhaust each
        slab(b, 18, 42, 24, 19, q > 0 ? 18.f : -30.f, q > 0 ? 30.f : -18.f, 2, PAINT, PAINT3);            // winglets
        tube(b, {-48, q * 22.5f, -1}, 10, 3.6f, 5);
    }
    b.quad({2, -9, 46}, {2, 9, 46}, {36, 7, 33}, {36, -7, 33}, {.4f, 0, 1}, VISOR);
    b.quad({2, -9, 46}, {2, 9, 46}, {14, 13, 33}, {14, -13, 33}, {-1, 0, 0}, TRIM);
    fender(b, -35, 4, 23, 4, 13, 38, 150, BODY, false);
    tube(b, {-54, 0, 10}, 8, 5, 6.5f);
    b.lights();
    fender(b, -35, 4, 23, 4, 13, 38, 150, 0, true);
    rail(b, body, 0, 7, UNDER, 2);
    line(b, {-22, 16.6f, 1}, {30, 15.6f, 5}, {0, 0, 2.4f}, {0, 1, 0});
    line(b, {-40, 28.4f, 2.6f}, {-4, 28.4f, -5.4f}, {0, 0, -2.4f}, {0, 1, 0});
    line(b, {18, 30.3f, 23.6f}, {42, 30.3f, 18.6f}, {0, 0, -1.6f}, {0, 1, 0});
    line(b, {33, 12, 27}, {53, 12, 6}, {2, 0, 2}, {0, 1, 0});                                                // light down the fork
    line(b, {2.4f, 9, 46.4f}, {36, 7, 33.4f}, {0, -1.6f, 0}, {.4f, 0, 1});
    line(b, {66.6f, 7, 21}, {66.6f, .8f, 20.4f}, {0, 0, 2.8f}, {1, 0, 0}, LAMP);
    line(b, {49, 14.4f, 26.6f}, {62, 8, 22.6f}, {0, -.6f, 2.4f}, {.4f, 1, .3f}, LAMP);
    across(b, -64.6f, 8, 26.4f, 29.4f, -1, TAIL);
    line(b, {-45, 14.6f, 22}, {-62, 8.4f, 26}, {0, 0, 1.8f}, {-.3f, 1, 0}, TAIL);
}

// Arcade: straight out of a cabinet. A closed shell in steps, as if it were drawn with big pixels
inline void buildArcade(MeshBuilder& b) {
    b.box({-20, -14, -10}, {28, 14, 8}, TRIM);
    struct Step { float x0, x1, z0, z1, y; uint32_t col; };
    static const Step STEPS[] = {{-64, -52, 8, 22, 15, BODY2}, {-52, -40, 20, 32, 17, BODY}, {-40, -28, 25, 38, 17, PAINT}, {-28, -16, 6, 42, 17, BODY}, {28, 40, 14, 36, 17, BODY},
                                 {40, 52, 28, 34, 17, PAINT}, {52, 64, 18, 32, 17, BODY}, {64, 76, 2, 24, 15, BODY2}};
    for (const Step& s : STEPS) b.box({s.x0, -s.y, s.z0}, {s.x1, s.y, s.z1}, s.col);
    b.box({-16, -17, 6}, {28, 17, 26}, BODY);
    const Ring dome[] = {{-16, 26, 34, 42, 17, 17, 14}, {-8, 26, 38, 47, 17, 17, 12}, {10, 26, 38, 46, 17, 17, 12}, {28, 26, 32, 36, 17, 17, 14}};
    loft(b, dome, 4, [](int i, Part p) { return p == BELLY || p == SILL ? TRIM : i == 2 && (p == TOP || p == SHOULDER) ? VISOR : GLASS; });
    for (float q : {-1.f, 1.f}) {
        auto B = [&](float x0, float x1, float y0, float y1, float z0, float z1, uint32_t c) { b.box({x0, fminf(q * y0, q * y1), z0}, {x1, fmaxf(q * y0, q * y1), z1}, c); };
        B(-14, 22, 17, 24, -10, 4, BODY3);                                                                // side blocks, stepped too
        B(-8, 16, 24, 31, -10, -2, PAINT);
        B(-42, -32, 11, 17, 1, 11, TRIM);
        B(40, 50, 11, 17, 1, 11, TRIM);
        B(-37, -16, 13, 17, 4, 9, BODY3);
        B(28, 45, 13, 17, 4, 9, BODY3);
    }
    tube(b, {-68, 0, 13}, 8, 5.5f, 7);
    b.lights();
    static const float EDGE[][4] = {{-64, 22, -52, 22}, {-52, 22, -52, 32}, {-52, 32, -40, 32}, {-40, 32, -40, 38}, {-40, 38, -28, 38}, {-28, 38, -28, 42}, {-28, 42, -16, 42},
                                    {28, 36, 40, 36}, {40, 34, 40, 36}, {40, 34, 52, 34}, {52, 32, 52, 34}, {52, 32, 64, 32}, {64, 24, 64, 32}, {64, 24, 76, 24}};
    for (auto& e : EDGE) {                                                                                 // the staircase, traced in light
        const float y = e[0] < -52 || e[2] > 64 ? 15.4f : 17.4f;
        if (e[0] == e[2]) line(b, {e[0] - .9f, y, e[1] - 1.8f}, {e[0] - .9f, y, e[3]}, {1.8f, 0, 0}, {0, 1, 0});
        else line(b, {e[0], y, e[1]}, {e[2], y, e[3]}, {0, 0, -1.8f}, {0, 1, 0});
    }
    line(b, {-16, 17.4f, 26}, {28, 17.4f, 26}, {0, 0, -2.2f}, {0, 1, 0});
    line(b, {-14, 24.4f, 3.6f}, {22, 24.4f, 3.6f}, {0, 0, -2}, {0, 1, 0});
    line(b, {-8, 31.4f, -7.6f}, {16, 31.4f, -7.6f}, {0, 0, 2.4f}, {0, 1, 0});
    for (int i = 0; i < 3; i++) line(b, {-10 + i * 12.f, 17.4f, 11}, {-4 + i * 12.f, 17.4f, 11}, {0, 0, 6}, {0, 1, 0}, i == 1 ? LAMP : PAINT);  // lit pixels
    line(b, {76.6f, 13, 6}, {76.6f, 7, 6}, {0, 0, 6}, {1, 0, 0}, LAMP);
    across(b, 76.6f, 4, 14, 18, 1, STRIP);
    line(b, {-64.6f, 13, 14}, {-64.6f, 8, 14}, {0, 0, 5}, {-1, 0, 0}, TAIL);
    line(b, {-52.6f, 15, 26}, {-52.6f, 4, 26}, {0, 0, 3}, {-1, 0, 0}, TAIL);
}

// Wraith: a big drum behind, a small hoop in front, and blades everywhere else
inline void buildWraith(MeshBuilder& b) {
    const Ring block[] = {{0, -7, 6, 16, 9, 13, 8}, {16, -10, 2, 14, 10, 15, 9}, {33, -6, 4, 12, 7, 10, 6}};
    loft(b, block, 3, dark);
    const Ring body[] = {{-60, 32, 36, 39, 5, 9, 4}, {-42, 37, 41, 44, 8, 16, 8}, {-22, 36, 41, 46, 10, 18, 9}, {-4, 20, 32, 42, 11, 18, 9}, {16, 13, 24, 34, 11, 17, 8}, {36, 17, 23, 28, 8, 13, 6}, {52, 20, 22, 25, 5, 9, 4}, {84, 4, 6, 8, 2, 3, 1}};
    loft(b, body, 8, [](int i, Part p) { return p == TOP ? (i == 3 || i == 4 ? GLASS : BODY) : p == SHOULDER ? (i == 4 ? VISOR : i == 3 ? GLASS : BODY2) : p == SIDE ? BODY3 : TRIM; });
    for (float q : {-1.f, 1.f}) {
        const V3 o(0, q, .3f);
        auto Q = [&](float x, float y, float z) { return V3(x, y * q, z); };
        // Scythes, from the shoulder forwards round the front wheel
        b.quad(Q(18, 17, 22), Q(44, 27, 10), Q(84, 15, -8), Q(40, 19, 0), o, PAINT);
        b.quad(Q(18, 15, 20), Q(44, 25, 8), Q(84, 14, -9), Q(40, 17, -2), -o, TRIM);
        // Tail blades, up and out
        b.quad(Q(-28, 15, 42), Q(-52, 14, 39), Q(-74, 32, 58), Q(-56, 30, 57), o, PAINT);
        b.quad(Q(-28, 13, 42), Q(-52, 12, 39), Q(-74, 30.6f, 58), Q(-56, 28.6f, 57), -o, BODY2);
        slab(b, -22, 22, -6, -10, q > 0 ? 17.f : -36.f, q > 0 ? 36.f : -17.f, 2.4f, BODY, TRIM);
        b.box({-6, fminf(q * 10, q * 20), -9}, {12, fmaxf(q * 10, q * 20), -3}, TRIM);
        strut(b, {2, q * 14, 14}, {-29, q * 16.5f, 9}, 2, 4, BODY3);
        strut(b, {36, q * 9, 20}, {55, q * 9, 1}, 1.8f, 2.8f, BODY3);
        b.box({-35, fminf(q * 14, q * 19), 3}, {-23, fmaxf(q * 14, q * 19), 15}, TRIM);
        tube(b, {-52, q * 13, 31}, 12, 4, 5.4f);
    }
    fender(b, -29, 9, 27, 3.6f, 15, 10, 78, PAINT, false);
    tube(b, {-56, 0, 27}, 12, 4.6f, 6);
    b.lights();
    fender(b, -29, 9, 27, 3.6f, 15, 10, 78, 0, true);
    rail(b, body, 0, 7, UNDER, 2);
    line(b, {18, 17.3f, 22.6f}, {44, 27.3f, 10.6f}, {0, -.5f, -2.2f}, {0, 1, .3f});
    line(b, {44, 27.3f, 10.6f}, {84, 15.3f, -7.4f}, {0, -.5f, -2.2f}, {0, 1, .3f});
    line(b, {-52, 14.6f, 39.4f}, {-74, 32.6f, 58.4f}, {2.4f, 0, 0}, {0, 1, .3f}, SLAT);
    line(b, {-22, 36.4f, -6.4f}, {22, 36.4f, -10.4f}, {0, 0, -2}, {0, 1, 0});
    line(b, {-20, 32, -5.6f}, {20, 32, -9.4f}, {0, -2.6f, 0}, {0, 0, 1}, PAINT);
    line(b, {-31, 19.4f, 7}, {-27, 19.4f, 7}, {0, 0, 4}, {0, 1, 0}, LAMP);
    line(b, {54, 9.4f, 21.6f}, {82, 3.4f, 6}, {0, -.4f, 1.8f}, {.3f, 1, 0}, LAMP);
    across(b, -60.6f, 8, 33.4f, 37, -1, TAIL);
    for (int i = 0; i < 3; i++) {                                                                          // slats down its back
        const float x = -38 + i * 7.f, z = 45 + i * .7f;
        b.quad({x, -7, z}, {x, 7, z}, {x + 3, 7, z + .3f}, {x + 3, -7, z + .3f}, {0, 0, 1}, SLAT);
    }
}

// A wheel without a hub: a dark tyre round a hoop of light. Radius 15, axle along Y
inline void buildHoop(MeshBuilder& b, int N) {
    const uint32_t tyre = rgba(0x15122f), tread = rgba(0x241e54);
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
