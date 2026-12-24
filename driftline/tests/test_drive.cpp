// Drives every track with a plain pursuit driver and measures the handling.
#include "../src/physics.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
    static Track t;
    constexpr int N = MAX_CARS;
    const int only = argc > 1 ? atoi(argv[1]) : -1;
    const bool verbose = argc > 2;
    for (int id = 0; id < NUM_TRACKS; id++) for (int cls = 0; cls < 3; cls++) {
        if (only >= 0 && id != only) continue;
        t.build(id, cls == 1);
        auto a = std::chrono::steady_clock::now();
        physics::load(t);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
        uint8_t body[N], slot[N];
        for (int i = 0; i < N; i++) body[i] = i % NUM_BODIES, slot[i] = i;
        physics::grid(t, N, body, slot, cls);
        physics::hold(false);
        KartInput in[MAX_CARS]; KartEvents ev;
        int falls = 0, scr = 0; float lap[N] = {}; double sum = 0; int ticks = 0; float maxup = 0;
        for (int n = 0; n < 120 * 130; n++) {
            for (int i = 0; i < N; i++) {
                Kart& k = physics::kart(i);
                const Sample s = t.at(k.at.s + 420 + len(k.vel) * .28f);
                float to = s.line; if (s.flags & TF_SPLIT) to = s.half * .5f * (i & 1 ? 1 : -1);
                const V3 d = t.surface(s, to) - k.pos;
                in[i].throttle = 1; in[i].steer = clampf(atan2f(dot(d, k.rot.r), dot(d, k.rot.f)) * 4, -1, 1);
            }
            ev = KartEvents();
            auto b = std::chrono::steady_clock::now();
            physics::tick(in, ev);
            sum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - b).count(); ticks++;
            for (int i = 0; i < N; i++) {
                Kart& k = physics::kart(i);
                if (ev.fell >> i & 1) { falls++; if (verbose) printf("  t %.1f car %d fell at s %.0f lat %.0f up %.0f flags %d knotfrac %.2f\n", n / 120., i, k.at.s, k.at.lat, k.at.up, t.sample[k.at.i].flags, k.at.s / t.length); }
                if (ev.scraped >> i & 1) scr++;
                if (!lap[i] && k.progress > t.length) lap[i] = n * REAL_DT;
            }
            if (verbose && n % 60 == 0) { Kart& k = physics::kart(0); printf("%.1f s %.0f lat %.0f up %.0f v %.0f gnd %d\n", n / 120., k.at.s, k.at.lat, k.at.up, len(k.vel), k.onGround); }
            if (n > 120 * 20) { bool all = true; for (float l : lap) all &= l > 0; if (all) break; }
        }
        printf("%-20s class %d load %.0f ms, tick %.3f ms, falls %d scrapes %d laps", TRACKS[id].name, cls, ms, sum / ticks, falls, scr);
        for (float l : lap) printf(" %.1f", l);
        printf("\n");
    }
}
