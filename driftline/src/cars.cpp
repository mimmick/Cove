// The garage. The first six bodies are Boostline's, line for line. The four light cycles are in cycles.h.
#include "cars.h"

namespace {
// Pulse: a tall hatch with a roof blade and a full-width light bar
void buildPulse(MeshBuilder& b) {
    const Ring tub[] = {{-42, -8, 2, 8, 25, 28, 28}, {68, -8, 2, 8, 25, 28, 26}};
    loft(b, tub, 2, dark);
    const Ring sill[] = {{-16, -10, 4, 9, 36, 40, 38}, {34, -10, 4, 9, 36, 40, 38}};
    loft(b, sill, 2, shell);
    const Ring body[] = {{-46, 4, 16, 22, 34, 37, 32}, {-38, 6, 19, 25, 37, 40, 34}, {26, 5, 18, 23, 38, 40, 35},
                         {50, 7, 15, 20, 36, 39, 33}, {66, 5, 11, 15, 33, 36, 29}, {72, 3, 8, 11, 29, 32, 26}};
    loft(b, body, 6, shell);
    const Ring cab[] = {{-43, 22, 24, 26, 33, 33, 31}, {-34, 22, 31, 40, 34, 33, 26}, {12, 21, 30, 39, 34, 33, 25}, {33, 20, 22, 23, 32, 32, 29}};
    loft(b, cab, 4, [](int i, Part p) { return p == TOP ? (i == 1 ? BODY : GLASS) : p == SHOULDER && i != 1 ? BODY2 : GLASS; });
    arch(b, 51.25f, -4.5f, 12.5f, 26, 45, 5.5f);
    arch(b, -33.75f, -2, 15, 26, 45, 5.5f);
    b.box({71, -27, -7}, {75, 27, 1}, TRIM);
    b.box({4, -23, 39}, {10, 23, 43}, TRIM);
    slab(b, -52, -38, 43, 40.5f, -29, 29, 2.4f, PAINT, PAINT3);
    b.box({-48, -30, -4}, {-44, 30, 3}, TRIM);
    tube(b, {-53, 0, 9.5f}, 9, 8, 9.5f);
    b.lights();
    panel(b, 36, 50, 22.2f, 20.4f, 20, 16, PAINT);
    panel(b, 50, 66, 20.4f, 15.4f, 16, 11, PAINT);
    panel(b, 66, 72, 15.4f, 11.4f, 11, 9, PAINT);
    panel(b, -34, 4, 40.4f, 39.6f, 6, 14, PAINT2);
    rail(b, body, 1, 5, UNDER, 1.9f);
    rail(b, cab, 0, 3, OVER, 2.2f);
    line(b, {-15, 40.5f, -1}, {33, 40.5f, -1}, {0, 0, 2.6f}, {0, 1, 0});
    line(b, {-6, 34.2f, 23}, {-10, 33.6f, 31}, {-3, 0, 0}, {0, 1, 0});       // door pillar
    across(b, 72.6f, 28, 4.6f, 7.8f, 1, LAMP);                              // light bar
    line(b, {75.4f, 26, -5}, {75.4f, 20, -.6f}, {0, -4, 0}, {1, 0, 0});     // chin lights
    across(b, 10.4f, 21, 39.8f, 42.2f, 1, LAMP);                            // roof blade
    across(b, -52.4f, 27, 41, 42.7f, -1, TAIL);
    across(b, -46.6f, 33, 14, 17, -1, TAIL);
    line(b, {-46.6f, 33, 4}, {-46.6f, 33, 14}, {0, -3.4f, 0}, {-1, 0, 0}, TAIL);
    for (int i = 0; i < 2; i++) {                                           // slats across the rear window
        const float x = -41 + i * 3.4f, z = 29.6f + i * 5.2f, y = 27.5f - i * 1.6f;
        b.quad({x, -y, z}, {x, y, z}, {x + .9f, y - .4f, z + 1.4f}, {x + .9f, -y + .4f, z + 1.4f}, {-1, 0, .6f}, SLAT);
    }
}

// Mainframe: a long-bonnet muscle car with an intake and a slatted fastback
void buildMainframe(MeshBuilder& b) {
    const Ring tub[] = {{-52, -9, 0, 5, 25, 28, 28}, {69, -9, 0, 5, 25, 28, 26}};
    loft(b, tub, 2, dark);
    const Ring sill[] = {{-18, -11, 2, 7, 36, 40, 38}, {35, -11, 2, 7, 36, 40, 38}};
    loft(b, sill, 2, shell);
    const Ring body[] = {{-56, 1, 15, 20, 34, 37, 34}, {-48, 3, 17, 22, 37, 41, 36}, {-20, 2, 15, 20, 38, 40, 36},
                         {48, 4, 14, 18, 37, 40, 35}, {68, 2, 11, 15, 35, 38, 32}, {74, 0, 9, 12, 32, 36, 30}};
    loft(b, body, 6, shell);
    const Ring cab[] = {{-50, 19, 20, 21.5f, 33, 33, 31}, {-23, 18, 25, 32.5f, 33, 32, 24}, {4, 17, 24, 31.5f, 33, 32, 24}, {24, 16, 18, 19, 32, 32, 30}};
    loft(b, cab, 4, [](int i, Part p) { return p == TOP ? (i == 1 ? BODY : GLASS) : p == SHOULDER && i == 2 ? BODY2 : i == 0 ? BODY2 : GLASS; });
    arch(b, 50.3f, -5, 12, 26, 45, 5);
    arch(b, -34.75f, -3.5f, 13.5f, 26, 46, 6.5f);
    b.box({28, -10, 17}, {45, 10, 25}, TRIM);
    slab(b, 66, 78, -7, -8, -35, 35, 2.4f, BODY3, TRIM);
    slab(b, -62, -50, 27, 22.6f, -36, 36, 2.6f, PAINT, PAINT3);
    b.box({-58.5f, -32, -6}, {-52, 32, 1}, TRIM);
    tube(b, {-63, 0, 5}, 10, 7.5f, 9);
    b.lights();
    for (float q : {-1.f, 1.f}) {                                           // twin stripes, nose to roof
        const float y0 = q * 12, y1 = q * 19;
        b.quad({26, y0, 19.1f}, {26, y1, 19.1f}, {48, y1, 18.4f}, {48, y0, 18.4f}, {0, 0, 1}, PAINT);
        b.quad({48, y0, 18.4f}, {48, y1, 18.4f}, {68, y1, 15.4f}, {68, y0, 15.4f}, {0, 0, 1}, PAINT);
        b.quad({68, y0, 15.4f}, {68, y1, 15.4f}, {74, y1, 12.4f}, {74, y0, 12.4f}, {0, 0, 1}, PAINT);
        b.quad({-23, y0 * .7f, 33}, {-23, y1 * .8f, 33}, {4, y1 * .8f, 32}, {4, y0 * .7f, 32}, {0, 0, 1}, PAINT2);
    }
    rail(b, body, 1, 5, UNDER, 1.9f);
    rail(b, cab, 0, 3, OVER, 2.2f);
    line(b, {-17, 40.5f, -3}, {34, 40.5f, -3}, {0, 0, 2.6f}, {0, 1, 0});
    line(b, {28, 10.2f, 24.9f}, {45, 10.2f, 24.9f}, {0, 0, -1.8f}, {0, 1, 0});
    across(b, 45.4f, 9, 20, 22, 1, LAMP);                                   // intake
    line(b, {74.6f, 35, 5}, {74.6f, 13, 4}, {0, 0, 3}, {1, 0, 0}, LAMP);    // split lamps
    line(b, {74.6f, 11, 4}, {74.6f, 3, 4}, {0, 0, 3}, {1, 0, 0});
    across(b, 78.4f, 34, -9.6f, -8.2f, 1, STRIP);
    across(b, -56.6f, 35, 9.4f, 12.6f, -1, TAIL);
    across(b, -62.4f, 35, 25, 26.5f, -1, TAIL);
    for (int i = 0; i < 4; i++) {                                           // slats down the fastback
        const float x = -45 + i * 5.6f, z = 24.2f + i * 2.3f, y = 27 - i * 1.6f;
        b.quad({x, -y, z}, {x, y, z}, {x + 2, y - .5f, z + .8f}, {x + 2, -y + .5f, z + .8f}, {-.4f, 0, 1}, SLAT);
    }
}

// Vertex: a low cab-forward racer with a canopy, side pods, fin and big wing
void buildVertex(MeshBuilder& b) {
    const Ring tub[] = {{-50, -10, -2, 3, 23, 26, 25}, {66, -11, -6, -3, 22, 25, 23}};
    loft(b, tub, 2, dark);
    const Ring pods[] = {{-14, -12, 2, 9, 37, 41, 36}, {16, -12, 0, 6, 37, 41, 35}, {33, -12, -4, 0, 36, 39, 33}};
    loft(b, pods, 3, shell);
    const Ring body[] = {{-57, 0, 12, 17, 32, 36, 31}, {-46, 4, 16, 21, 35, 40, 32}, {-18, 0, 13, 20, 34, 37, 28}, {10, -4, 8, 15, 32, 34, 25},
                         {46, -7, 1, 7, 26, 28, 19}, {68, -11, -5, -1, 22, 24, 16}, {76, -12, -9, -7, 17, 19, 13}};
    loft(b, body, 7, shell);
    const Ring cab[] = {{-34, 17, 18, 19.5f, 20, 20, 16}, {-13, 16, 21, 28, 22, 21, 13}, {4, 13, 19, 27, 22, 21, 13}, {36, 6, 8, 10.5f, 18, 18, 13}};
    loft(b, cab, 4, [](int i, Part p) { return i == 0 ? BODY2 : i == 2 && p == SHOULDER ? VISOR : GLASS; });
    arch(b, 49.97f, -4.5f, 12.5f, 25, 45, 4);
    arch(b, -35.43f, 0, 17, 25, 46, 4.5f);
    slab(b, 58, 81, -10, -12, -36, 36, 2.2f, BODY3, TRIM);
    pair(b, {-52, 17, 24}, {3, 1.2f, 9}, TRIM);
    slab(b, -64, -45, 36, 32.5f, -40, 40, 2.4f, PAINT, PAINT3);
    pair(b, {-55, 40.5f, 32}, {10.5f, 1, 6}, BODY2);
    b.box({-58, -30, -8}, {-50, 30, 0}, TRIM);
    tube(b, {-64, 0, 4}, 11, 7, 9);
    for (float q : {-1.f, 1.f}) b.tri({-52, q * .4f, 18}, {-14, q * .4f, 27}, {-52, q * .4f, 33}, {0, q, 0}, PAINT2);  // spine fin
    b.lights();
    panel(b, 37, 68, 11, -.4f, 9, 6, PAINT);
    panel(b, 68, 76, -.4f, -6.4f, 6, 5, PAINT);
    rail(b, body, 1, 6, UNDER, 1.9f);
    rail(b, cab, 0, 3, OVER, 2);
    line(b, {-13, 41.5f, -4}, {15, 41.5f, -5}, {0, 0, 2.6f}, {0, 1, 0});
    line(b, {-13, 36, 9.4f}, {16, 35, 6.4f}, {0, -2, 0}, {0, 0, 1});
    line(b, {-65, 41.8f, 37.6f}, {-45, 41.8f, 37.6f}, {0, 0, -2}, {0, 1, 0});  // end plates
    line(b, {64, 21.6f, -3.4f}, {50, 24.4f, 4}, {2, -3.6f, 4}, {.4f, 1, 1}, LAMP);
    across(b, 81.4f, 35, -13.6f, -12.2f, 1, STRIP);
    across(b, -57.6f, 35, 9, 12, -1, TAIL);
    across(b, -64.4f, 39, 34, 35.6f, -1, TAIL);
}

// Cycle: a light cycle on four wheels. One arched spine of glass runs between hooded wheels
void buildCycle(MeshBuilder& b) {
    const Ring tub[] = {{-44, -9, 0, 5, 20, 24, 20}, {68, -9, -1, 3, 18, 22, 18}};
    loft(b, tub, 2, dark);
    const Ring sill[] = {{-10, -11, -3, 2, 31, 37, 33}, {28, -11, -3, 2, 31, 37, 33}};
    loft(b, sill, 2, shell);
    const Ring spine[] = {{-52, 3, 12, 16, 14, 18, 9}, {-40, 4, 19, 27, 17, 22, 11}, {-16, 3, 23, 37, 19, 23, 10}, {10, 2, 22, 37, 19, 23, 10},
                          {36, 1, 17, 27, 18, 22, 10}, {58, 0, 11, 17, 16, 20, 10}, {76, -5, 2, 5, 11, 14, 8}};
    loft(b, spine, 7, [](int i, Part p) { return p == TOP ? (i == 2 || i == 3 ? GLASS : BODY) : p == SHOULDER ? (i == 3 ? VISOR : i == 2 ? GLASS : BODY2) : p == SIDE ? BODY2 : TRIM; });
    cowl(b, 51.25f, -4.5f, 12.5f, 24, 43, false);
    cowl(b, -34, -2, 15, 24, 43, false);
    for (float q : {-1.f, 1.f}) b.tri({-54, q * .5f, 17}, {-14, q * .5f, 37}, {-50, q * .5f, 39}, {0, q, 0}, PAINT);  // tail fin
    tube(b, {-57, 0, 6}, 8, 7.5f, 9);
    b.lights();
    cowl(b, 51.25f, -4.5f, 12.5f, 24, 43, true);
    cowl(b, -34, -2, 15, 24, 43, true);
    rail(b, spine, 0, 6, UNDER, 1.9f);
    rail(b, spine, 0, 6, OVER, 1.8f);
    for (int i = 3; i < 6; i++) {                                           // a painted line from the canopy to the nose
        const Ring &p = spine[i], &q = spine[i + 1];
        b.quad({p.x, -4.5f, p.z1 + .5f}, {p.x, 4.5f, p.z1 + .5f}, {q.x, 4.5f, q.z1 + .5f}, {q.x, -4.5f, q.z1 + .5f}, {0, 0, 1}, i == 3 ? STRIP : PAINT);
    }
    line(b, {-12, 37.6f, -4}, {30, 37.6f, -4}, {0, 0, 2.8f}, {0, 1, 0});
    line(b, {30, 37.4f, -4}, {40, 37.4f, 8}, {-3.4f, 0, 0}, {0, 1, 0});
    line(b, {76.6f, 12, -2}, {76.6f, 2, -4}, {0, 0, 3.4f}, {1, 0, 0}, LAMP);
    line(b, {-52.6f, 18, 10}, {-52.6f, 11, 3}, {0, -3, 0}, {-1, 0, 0}, TAIL);
    line(b, {-54.4f, .9f, 17.6f}, {-50.4f, .9f, 39}, {2.4f, 0, 0}, {0, 1, 0}, TAIL);
}

// Sentry: two towers and a bridge, after the great gates that patrol the city
void buildSentry(MeshBuilder& b) {
    b.box({-42, -24, -7}, {62, 24, 4}, TRIM);
    const Ring block[] = {{-38, 4, 14, 18, 25, 25, 23}, {52, 4, 12, 15, 25, 25, 21}};
    loft(b, block, 2, dark);
    for (float q : {-1.f, 1.f}) {                                           // the towers, stepped at both ends
        auto B = [&](float x0, float x1, float y0, float y1, float z0, float z1, uint32_t c) { b.box({x0, fminf(q * y0, q * y1), z0}, {x1, fmaxf(q * y0, q * y1), z1}, c); };
        B(-50, 71, 22, 40, 12, 21, BODY2);
        B(-14, 34, 24, 40, -11, 12, BODY3);
        B(-44, 58, 24, 38, 21, 27, BODY);
        B(64, 73, 22, 40, -8, 12, BODY3);
        B(-53, -50, 22, 40, -6, 18, BODY3);
        B(-34, -8, 25, 39, 27, 31, PAINT);
        B(28, 52, 25, 39, 27, 29.5f, PAINT);
    }
    const Ring head[] = {{-36, 24, 34, 41, 24, 31, 27}, {-26, 24, 36, 44, 24, 34, 30}, {14, 24, 36, 44, 24, 34, 30}, {34, 22, 28, 31, 22, 31, 27}};
    loft(b, head, 4, [](int i, Part p) { return p == TOP ? (i == 2 ? GLASS : BODY) : p == SHOULDER ? BODY2 : p == SIDE ? BODY3 : TRIM; });
    b.box({-24, -9, 44}, {2, 9, 47}, PAINT);
    b.box({52, -22, 4}, {66, 22, 9}, TRIM);
    tube(b, {-55, 0, 9}, 15, 8.5f, 10.5f);
    b.lights();
    rail(b, head, 0, 3, UNDER, 2.2f);
    rail(b, head, 1, 3, OVER, 2.2f);
    line(b, {-50, 40.5f, 15.4f}, {71, 40.5f, 15.4f}, {0, 0, 2.6f}, {0, 1, 0});
    line(b, {-10, 40.5f, -9}, {-10, 40.5f, 15.4f}, {2.6f, 0, 0}, {0, 1, 0});  // uprights, like the slots in a gate's legs
    line(b, {5, 40.5f, -9}, {5, 40.5f, 9}, {10, 0, 0}, {0, 1, 0}, PAINT);
    line(b, {27.4f, 40.5f, -9}, {27.4f, 40.5f, 15.4f}, {2.6f, 0, 0}, {0, 1, 0});
    line(b, {73.4f, 37, -5}, {73.4f, 37, 10}, {0, -3.4f, 0}, {1, 0, 0}, LAMP);  // upright lamps
    line(b, {73.4f, 30, -5}, {73.4f, 30, 10}, {0, -2, 0}, {1, 0, 0});
    line(b, {71.4f, 38, 16}, {71.4f, 24, 16}, {0, 0, 2.4f}, {1, 0, 0});
    b.quad({18, -27, 42.2f}, {18, 27, 42.2f}, {21.5f, 26.6f, 39.9f}, {21.5f, -26.6f, 39.9f}, {1, 0, 1}, LAMP);  // the eye slit
    across(b, 66.4f, 20, 5.4f, 7.6f, 1, STRIP);
    line(b, {-53.6f, 37, -4}, {-53.6f, 37, 16}, {0, -3.4f, 0}, {-1, 0, 0}, TAIL);
    line(b, {-53.6f, 30, -4}, {-53.6f, 30, 16}, {0, -2, 0}, {-1, 0, 0}, TAIL);
    across(b, -36.6f, 25, 27, 29.6f, -1, SLAT);
    across(b, -36.6f, 27, 32, 34.6f, -1, SLAT);
}

// Halo: a split-nosed blade that carries a disc of light on its back
void buildHalo(MeshBuilder& b) {
    const Ring tub[] = {{-50, -10, -4, 1, 24, 27, 25}, {58, -12, -8, -4, 22, 25, 22}};
    loft(b, tub, 2, dark);
    const Ring pods[] = {{-18, -12, -2, 5, 36, 40, 34}, {30, -13, -7, -3, 36, 39, 34}};
    loft(b, pods, 2, shell);
    const Ring body[] = {{-54, -2, 9, 13, 32, 36, 30}, {-40, 0, 13, 17, 34, 38, 30}, {-6, -3, 9, 15, 32, 36, 25}, {24, -7, 3, 9, 27, 31, 20}, {52, -11, -4, 1, 22, 25, 16}};
    loft(b, body, 5, shell);
    for (float q : {-1.f, 1.f}) {                                           // the two prongs of the nose
        auto Q = [&](V3 v) { return V3(v.x, v.y * q, v.z); };
        const V3 a = Q({48, 9, -12}), c = Q({48, 25, -12}), d = Q({48, 24, -2}), e = Q({48, 9, 1}), t0 = Q({80, 17, -13}), t1 = Q({80, 23, -13}), t2 = Q({80, 23, -10}), t3 = Q({80, 17, -10});
        b.quad(e, d, t2, t3, {0, 0, 1}, PAINT);
        b.quad(d, c, t1, t2, {0, q, 0}, BODY2);
        b.quad(a, e, t3, t0, {0, -q, 0}, BODY3);
        b.quad(a, c, t1, t0, {0, 0, -1}, TRIM);
        b.quad(t0, t1, t2, t3, {1, 0, 0}, TRIM);
        slab(b, -58, -34, 29, 19, q > 0 ? 33.f : -36.f, q > 0 ? 36.f : -33.f, 13, PAINT, BODY2);  // tail fins
    }
    const Ring cab[] = {{-10, 12, 16, 20, 21, 21, 13}, {4, 11, 18, 25, 21, 20, 12}, {16, 9, 15, 22, 20, 19, 11}, {44, 1, 2.5f, 4, 14, 14, 9}};
    loft(b, cab, 4, [](int i, Part p) { return i == 0 ? BODY2 : i == 2 && p == SHOULDER ? VISOR : GLASS; });
    arch(b, 51.5f, -3.5f, 13.5f, 26, 43, 3.6f);
    arch(b, -35.75f, -2, 15, 26, 43, 4);
    // The disc stands on the rear deck, tilted towards the camera
    const V3 at(-32, 0, 23);
    const float up = .3f;
    const int N = 14;
    for (int i = 0; i < N; i++) {
        const float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float z) { return at + V3(cosf(t) * 25, sinf(t) * 25, cosf(t) * 25 * up + z); };
        b.quad(P(t0, 0), P(t1, 0), P(t1, -3), P(t0, -3), P((t0 + t1) / 2, 0) - at, PAINT);
    }
    ringPlate(b, at, up, 0, 25, N, BODY3);
    b.box({-40, -5, 12}, {-24, 5, 21}, TRIM);
    tube(b, {-60, 0, 4}, 9, 6.5f, 8.5f);
    b.lights();
    ringPlate(b, at + V3(0, 0, .5f), up, 19.5f, 24, N, STRIP);
    ringPlate(b, at + V3(0, 0, .5f), up, 12, 14, N, LAMP);
    ringPlate(b, at + V3(0, 0, .5f), up, 0, 7, 7, PAINT);
    rail(b, body, 0, 4, UNDER, 1.9f);
    rail(b, cab, 0, 3, OVER, 1.8f);
    line(b, {-16, 40.4f, -4}, {29, 39.4f, -8.4f}, {0, 0, 2.6f}, {0, 1, 0});
    line(b, {49, 11, 1.2f}, {80.2f, 18, -9.6f}, {0, 2.4f, 0}, {0, 0, 1});
    line(b, {80.4f, 22.6f, -12.4f}, {80.4f, 17.4f, -12.4f}, {0, 0, 2}, {1, 0, 0}, LAMP);
    line(b, {51, 8.6f, -8}, {79, 16.4f, -12}, {0, 0, 2.2f}, {0, -1, 0});    // light inside the fork
    across(b, 52.6f, 8, -9, -5, 1, LAMP);
    across(b, -54.6f, 34, 5, 8, -1, TAIL);
    line(b, {-58, 36.5f, 28}, {-34, 36.5f, 18}, {0, 0, -2.4f}, {0, 1, 0});
    line(b, {-58.5f, 36, 28}, {-58.5f, 36, 17}, {0, -3, 0}, {-1, 0, 0}, TAIL);
}

// Radius 15, axle along Y: a dark disc inside a ring of light, with three lit slots to show it turning
void buildWheel(MeshBuilder& b, Garage& g) {
    const uint32_t tyre = rgba(0x15122f), tread = rgba(0x241e54);
    auto wheel = [&](int N, int slot) {
        b.begin(1 / CAR_SCALE);
        for (int i = 0; i < N; i++) {
            const float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
            auto P = [&](float t, float r, float y) { return V3(cosf(t) * r, y, sinf(t) * r); };
            b.quad(P(t0, 15, -5.4f), P(t1, 15, -5.4f), P(t1, 15, 5.4f), P(t0, 15, 5.4f), P((t0 + t1) / 2, 1, 0), tread);
            for (float q : {-1.f, 1.f}) {
                const V3 n(0, q, 0);
                b.quad(P(t0, 15, 5.4f * q), P(t1, 15, 5.4f * q), P(t1, 12.6f, 6.7f * q), P(t0, 12.6f, 6.7f * q), n, tyre);
                b.quad(P(t0, 12.6f, 6.7f * q), P(t1, 12.6f, 6.7f * q), P(t1, 9.8f, 6.7f * q), P(t0, 9.8f, 6.7f * q), n, STRIP);
                b.tri({0, 5.2f * q, 0}, P(t0, 9.8f, 6.7f * q), P(t1, 9.8f, 6.7f * q), n, i % slot ? tyre : PAINT);
            }
        }
        return b.end();
    };
    g.wheel = wheel(12, 4);
    g.wheelFar = wheel(6, 2);  // for cars a long way off
}
// Boost flame: a white-hot core inside a cone of team colour and magenta, pointing back from the origin
void buildFlame(MeshBuilder& b, Garage& g) {
    b.begin(1 / CAR_SCALE);
    const int N = 8;
    for (int i = 0; i < N; i++) {
        float t0 = 2 * float(M_PI) * i / N, t1 = 2 * float(M_PI) * (i + 1) / N;
        auto P = [&](float t, float r, float x) { return V3(x, cosf(t) * r, sinf(t) * r); };
        V3 o = P((t0 + t1) / 2, 1, 0);
        for (int k = 0; k < 2; k++) {
            float r = k ? 4.6f : 7.6f, w = k ? 5.2f : 8.8f, mid = k ? -9.f : -12.f, tip = k ? -26.f : -44.f;
            // The core sits just behind the outer cone's mouth, seen from the rear
            uint32_t c = k ? rgba(0xfffbe6, GLOW) : i & 1 ? rgba(0xff4fa8, GLOW) : STRIP;
            float lift = k ? -14.f : 0;
            b.quad(P(t0, r, lift), P(t1, r, lift), P(t1, w, mid + lift), P(t0, w, mid + lift), o, c);
            b.tri(P(t0, w, mid + lift), P(t1, w, mid + lift), {tip + lift * (k ? 1.6f : 1), 0, 0}, o - V3(.3f, 0, 0), c);
        }
    }
    g.flame = b.end();
}
}  // namespace

const V3 NOZZLE[NUM_BODIES] = {{-52, 0, 9.5f}, {-62, 0, 5}, {-63, 0, 4}, {-56, 0, 6}, {-54, 0, 9}, {-59, 0, 4}, CYCLES[0].nozzle, CYCLES[1].nozzle, CYCLES[2].nozzle, CYCLES[3].nozzle};
const char* const BODY_NAMES[NUM_BODIES] = {"Pulse", "Mainframe", "Vertex", "Cycle", "Sentry", "Halo", "Lance", "Ronin", "Arcade", "Wraith"};

void buildGarage(MeshBuilder& b, Garage& g) {
    static void (*const build[NUM_BODIES])(MeshBuilder&) = {buildPulse, buildMainframe, buildVertex, buildCycle, buildSentry, buildHalo, buildLance, buildRonin, buildArcade, buildWraith};
    buildWheel(b, g);
    buildFlame(b, g);
    for (Mesh* m : {&g.hoop, &g.hoopFar}) {
        b.begin(1 / CAR_SCALE);
        buildHoop(b, m == &g.hoop ? 18 : 9);
        *m = b.end();
    }
    for (int i = 0; i < NUM_BODIES; i++) {
        b.begin(1 / CAR_SCALE);
        build[i](b);
        g.body[i] = b.endOutlined();
    }
}
