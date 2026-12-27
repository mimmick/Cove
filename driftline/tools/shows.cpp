// Looks at every vehicle from all round and writes down which of its triangles can be seen: src/vehicles_show.h
#include "../src/cars.h"
#include <cstdio>

int main(int argc, char** argv) {
    constexpr int VIEWS = 220, SIZE = 420;  // two pixels to a unit
    static float depth[SIZE * SIZE];
    static int who[SIZE * SIZE];
    printf("// Made by tools/shows.sh from vehicles.h\n#pragma once\nstruct Shows { int triangles; uint32_t bits[34]; };\nconstexpr Shows SHOWS[3][16] = {\n");
    for (int level = 0; level < VEHICLE_LEVELS; level++) for (int body = 0; body < 16; body++) {
        MeshBuilder b;
        b.begin(1 / CAR_SCALE);
        vehicleLevel = level;
        VEHICLES[body].build(b);
        const int n = int(b.out.size()) / 3;
        std::vector<int> seen(n), most(n);
        for (int v = 0; v < VIEWS; v++) {
            const float z = 1 - 2 * (v + .5f) / VIEWS, a = v * 2.399963f, r = sqrtf(1 - z * z);
            const V3 f(cosf(a) * r, sinf(a) * r, z), x = norm(cross(f, fabsf(f.z) < .9f ? V3(0, 0, 1) : V3(1, 0, 0))), y = cross(f, x);
            std::fill(depth, depth + SIZE * SIZE, -1e9f);
            std::fill(who, who + SIZE * SIZE, -1);
            for (int t = 0; t < n; t++) {
                const SV* s = &b.out[t * 3];
                if (dot(V3(s->nx, s->ny, s->nz), f) <= 0) continue;
                V3 p[3];
                for (int k = 0; k < 3; k++) { const V3 w = V3(s[k].x, s[k].y, s[k].z) * CAR_SCALE; p[k] = V3(dot(w, x) * 2 + SIZE / 2, dot(w, y) * 2 + SIZE / 2, dot(w, f)); }
                const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[1].y - p[0].y) * (p[2].x - p[0].x);
                if (fabsf(area) < 1e-4f) continue;
                const int x0 = std::max(0, int(fminf(p[0].x, fminf(p[1].x, p[2].x)))), x1 = std::min(SIZE - 1, int(fmaxf(p[0].x, fmaxf(p[1].x, p[2].x))) + 1);
                const int y0 = std::max(0, int(fminf(p[0].y, fminf(p[1].y, p[2].y)))), y1 = std::min(SIZE - 1, int(fmaxf(p[0].y, fmaxf(p[1].y, p[2].y))) + 1);
                for (int j = y0; j <= y1; j++) for (int i = x0; i <= x1; i++) {
                    const float u = ((i - p[0].x) * (p[2].y - p[0].y) - (j - p[0].y) * (p[2].x - p[0].x)) / area, w = ((p[1].x - p[0].x) * (j - p[0].y) - (p[1].y - p[0].y) * (i - p[0].x)) / area;
                    if (u < 0 || w < 0 || u + w > 1) continue;
                    const float d = p[0].z * (1 - u - w) + p[1].z * u + p[2].z * w;
                    if (d > depth[j * SIZE + i]) depth[j * SIZE + i] = d, who[j * SIZE + i] = t;
                }
            }
            std::vector<int> now(n);
            for (int t : who) if (t >= 0) now[t]++;
            for (int t = 0; t < n; t++) seen[t] += now[t], most[t] = std::max(most[t], now[t]);
        }
        printf("    %s{%d, {", !body ? "{" : "", n);
        int kept = 0;
        auto least = [&](int t) { const bool light = b.out[t * 3].nw == 127; return level == 0 ? 5 : level == 1 ? (light ? 90 : 280) : light ? 330 : 520; };  // pixels it has to fill in the best view. Light is seen from further away
        for (int w = 0; w * 32 < n; w++) {
            uint32_t bits = 0;
            for (int k = 0; k < 32 && w * 32 + k < n; k++) if (most[w * 32 + k] >= least(w * 32 + k)) bits |= 1u << k, kept++;
            printf("%s0x%x", w ? ", " : "", bits);
        }
        printf("}}%s  // %s: %d stay\n", body == 15 ? "}," : ",", VEHICLES[body].name, kept);
        if (n > 34 * 32) fprintf(stderr, "too many triangles\n");
    }
    printf("};\n");
}
