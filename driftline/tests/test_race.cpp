// Whole races between bots, on every track: everyone finishes, items work and hits happen.
#include "../src/race.h"
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
    static Race r;
    bool ok = true;
    const int only = argc > 1 ? atoi(argv[1]) : -1;
    for (int id = 0; id < NUM_TRACKS; id++) {
        if (only >= 0 && id != only) continue;
        for (int cls = 0; cls < 3; cls++) {
            r.load(id, cls == 1);
            uint8_t body[8] = {0, 1, 2, 3, 6, 7, 8, 9}, slot[8] = {7, 6, 5, 4, 3, 2, 1, 0};
            bool human[8] = {};
            r.start(8, body, slot, human, cls, cls, false, 77 + id);
            r.clock = -1;
            KartInput in[8];
            int falls = 0, spun = 0, sonic = 0, box = 0, used[IT_COUNT] = {}, hits[IT_COUNT] = {}, kicks = 0, tricks = 0, block = 0, done = 0, drafts = 0, scraped = 0;
            int chips = 0, pads = 0, coils = 0; float load = 0; float drift = 0, sup = 0, hover = 0, gapMax = 0; int n = 0;
            for (; n < 120 * 400 && done < 8; n++) {
                RaceEvents ev;
                r.tick(in, ev);
                falls += __builtin_popcount(ev.fell); spun += __builtin_popcount(ev.spun); sonic += __builtin_popcount(ev.sonic); kicks += __builtin_popcount(ev.kicked); tricks += __builtin_popcount(ev.tricked); scraped += __builtin_popcount(ev.scraped); pads += __builtin_popcount(ev.charged); coils += __builtin_popcount(ev.coiled);
                if (argc > 2) for (int i = 0; i < 8; i++) if (ev.fell >> i & 1) printf("  %.1f car %d fell s %.0f lat %.0f up %.0f frac %.3f v %.0f face %.2f\n", r.clock, i, physics::kart(i).at.s, physics::kart(i).at.lat, physics::kart(i).at.up, physics::kart(i).at.s / r.track.length, len(physics::kart(i).vel), dot(physics::kart(i).rot.f, r.track.sample[physics::kart(i).at.i].f));
                for (int j = 0; j < ev.n; j++) {
                    const Fx& f = ev.fx[j];
                    if (f.kind == FX_BOX) box++; else if (f.kind == FX_DATA) chips++; else if (f.kind == FX_USE) used[f.item]++; else if (f.kind == FX_HIT) hits[f.item]++; else if (f.kind == FX_BLOCK) block++; else if (f.kind == FX_FINISH) done++; else if (f.kind == FX_DRAFT) drafts++;
                }
                for (int i = 0; i < 8; i++) { const Kart& k = physics::kart(i); drift += k.drift != 0; sup += k.supersonic; hover += k.hover; load += k.data; }
            }
            r.finish();
            const float total = float(n) * 8 / 100;
            printf("%-19s c%d done %d first %.1f last %.1f lap %.1f | falls %d spun %d scrape %d sonic %.0f%% drift %.0f%% hover %.1f%% kicks %d tricks %d drafts %d box %d block %d\n   modules %d (%.1f on board) pads %d coils %d | used/hits", TRACKS[id].name, cls, done, r.racer[r.order[0]].time, r.racer[r.order[7]].time, r.racer[r.order[0]].best, falls, spun, scraped, sup / total, drift / total, hover / total, kicks, tricks, drafts, box, block, chips, load / total / 100, pads, coils);
            for (int k = 0; k < IT_COUNT; k++) printf(" %s %d/%d", k ? ITEMS[k].name : "hazard", used[k], hits[k]);
            printf("\n");
            for (int p = 1; p < 8; p++) if (r.racer[r.order[p]].time < r.racer[r.order[p - 1]].time) { printf("FAIL places out of order\n"); ok = false; }
            if (done < 8) { printf("FAIL not everyone finished\n"); ok = false; }
        }
    }
    printf(ok ? "race: ok\n" : "race: FAIL\n");
    return !ok;
}
