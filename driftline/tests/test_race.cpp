// Whole races between bots, on every track: everyone finishes, items work and hits happen.
#include "../src/race.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
static const char* const GRADE[4] = {"beginner", "fair", "rival", "ace"};
int main(int argc, char** argv) {
    static Race r;
    bool ok = true;
    constexpr int N = MAX_CARS;
    const int only = argc > 1 ? atoi(argv[1]) : -1;
    for (int id = 0; id < NUM_TRACKS; id++) {
        if (only >= 0 && id != only) continue;
        for (int cls = 0; cls < 3; cls++) {
            r.load(id, cls == 1);
            uint8_t body[N], slot[N];
            for (int i = 0; i < N; i++) body[i] = i % NUM_BODIES, slot[i] = N - 1 - i;
            bool human[N] = {};
            r.start(N, body, slot, human, cls, cls, false, 77 + id);
            r.clock = -1;
            KartInput in[N];
            // How far apart the lines are: where each car crosses every 300 uu of the road
            constexpr int CUT = 300;
            struct Cut { float n = 0, sum = 0, sq = 0; };
            std::vector<Cut> cut(size_t(r.track.length / CUT) + 1);
            int before[N]; for (int& b : before) b = -1;
            int falls = 0, spun = 0, sonic = 0, box = 0, used[IT_COUNT] = {}, hits[IT_COUNT] = {}, kicks = 0, tricks = 0, block = 0, done = 0, drafts = 0, scraped = 0;
            int from[9][2] = {}, doors = 0; bool inside[N] = {};
            int chips = 0, pads = 0, coils = 0; float load = 0; float drift = 0, sup = 0, hover = 0, gapMax = 0; int n = 0;
            for (; n < 120 * 400 && done < N; n++) {
                RaceEvents ev;
                r.tick(in, ev);
                falls += __builtin_popcount(ev.fell); spun += __builtin_popcount(ev.spun); sonic += __builtin_popcount(ev.sonic); kicks += __builtin_popcount(ev.kicked); tricks += __builtin_popcount(ev.tricked); scraped += __builtin_popcount(ev.scraped); pads += __builtin_popcount(ev.charged); coils += __builtin_popcount(ev.coiled);
                if (argc > 2) for (int i = 0; i < N; i++) if (ev.fell >> i & 1) printf("  %.1f car %d fell s %.0f lat %.0f up %.0f frac %.3f v %.0f face %.2f\n", r.clock, i, physics::kart(i).at.s, physics::kart(i).at.lat, physics::kart(i).at.up, physics::kart(i).at.s / r.track.length, len(physics::kart(i).vel), dot(physics::kart(i).rot.f, r.track.sample[physics::kart(i).at.i].f));
                for (int j = 0; j < ev.n; j++) {
                    const Fx& f = ev.fx[j];
                    if (f.kind == FX_BOX) box++; else if (f.kind == FX_DATA) chips++; else if (f.kind == FX_USE) used[f.item]++; else if (f.kind == FX_HIT) { hits[f.item]++; if (f.by <= -2) from[-2 - f.by][f.by == -2 && physics::kart(f.car).at.lat < 0]++; } else if (f.kind == FX_BLOCK) block++; else if (f.kind == FX_FINISH) done++; else if (f.kind == FX_DRAFT) drafts++;
                }
                for (int i = 0; i < N; i++) { const Kart& k = physics::kart(i); drift += k.drift != 0; const int c = int(k.at.s / CUT); if (r.clock > 8 && c != before[i] && k.gone <= 0 && !r.racer[i].done) { Cut& q = cut[c]; q.n++; q.sum += k.at.lat; q.sq += k.at.lat * k.at.lat; } before[i] = c; sup += k.supersonic; hover += k.hover; load += k.data; doors += k.at.cut >= 0 && !inside[i]; inside[i] = k.at.cut >= 0; }
            }
            r.finish();
            const float total = float(n) * N / 100;
            float apart = 0; for (const Cut& q : cut) if (q.n > 1) apart += sqrtf(fmaxf(0, q.sq / q.n - q.sum / q.n * q.sum / q.n)) / cut.size();
            printf("%-19s c%d done %d first %.1f last %.1f lap %.1f | lines %.0f uu apart | falls %d spun %d scrape %d sonic %.0f%% drift %.0f%% hover %.1f%% kicks %d tricks %d drafts %d box %d block %d\n   modules %d (%.1f on board) pads %d coils %d | used/hits", TRACKS[id].name, cls, done, r.racer[r.order[0]].time, r.racer[r.order[N - 1]].time, r.racer[r.order[0]].best, apart, falls, spun, scraped, sup / total, drift / total, hover / total, kicks, tricks, drafts, box, block, chips, load / total / 100, pads, coils);
            for (int k = 0; k < IT_COUNT; k++) printf(" %s %d/%d", k ? ITEMS[k].name : "hazard", used[k], hits[k]);
            printf("\n   hit by: traffic %d ahead %d oncoming", from[0][0], from[0][1]);
            { static const char* const K[9] = {"", "press", "bomb", "firewall", "worm", "corrupt", "popup", "trojan", "rotor"}; for (int k = 1; k < 9; k++) if (from[k][0] + from[k][1]) printf(", %s %d", K[k], from[k][0] + from[k][1]); }
            printf(" | backdoors in %d%% of laps", doors * 100 / (N * LAPS));
            printf("\n   places by grade:");
            for (int g = 0; g < 4; g++) { printf("  %s", GRADE[g]); for (int p = 0; p < N; p++) if (r.bots[r.order[p]].grade == g) printf(" %d (%.1f)", p + 1, r.racer[r.order[p]].time); }
            printf("\n");
            for (int p = 1; p < N; p++) if (r.racer[r.order[p]].time < r.racer[r.order[p - 1]].time) { printf("FAIL places out of order\n"); ok = false; }
            if (done < N) { printf("FAIL not everyone finished\n"); ok = false; }
        }
    }
    printf(ok ? "race: ok\n" : "race: FAIL\n");
    return !ok;
}
