// How races one after another go for somebody who drives badly, well or very well, with and without the bots' bit of fudge.
#include "../src/race.h"
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {  // track, races for each kind of driver, 0 or 1 for only without or only with the fudge (or -1), and the difficulty
    static Race r;
    const int id = argc > 1 ? atoi(argv[1]) : 0;
    const int RUNS = argc > 2 ? atoi(argv[2]) : 3, only = argc > 3 ? atoi(argv[3]) : -1, skill = argc > 4 ? atoi(argv[4]) : 1;
    constexpr int N = MAX_CARS;
    r.load(id, false);
    static const struct { const char* who; Grade g; float form; } P[] = {{"slow", G_FAIR, -.05f}, {"fair", G_FAIR, 0}, {"good", G_RIVAL, .01f}, {"great", G_ACE, .01f}, {"superb", G_ACE, .05f}};
    for (const auto& p : P) for (int fudge = 0; fudge < 2; fudge++) {
        if (only >= 0 && fudge != only) continue;
        r.level = 0;
        float place = 0, behind = 0, near = 0, ahead = 0; int seen = 0;
        for (int run = 0; run < RUNS; run++) {
            uint8_t body[N], slot[N];
            for (int i = 0; i < N; i++) body[i] = i % NUM_BODIES, slot[i] = i ? i - 1 : N - 1;
            bool human[N] = {true};
            r.fudge = fudge;
            r.start(N, body, slot, human, 1, skill, false, 101 + run * 37 + id);
            r.clock = -1;
            KartInput in[N];
            Bot me = r.bots[0];
            me.grade = p.g; me.deal(run, 2); me.form = p.form; me.skill = 2; me.dare = false;
            for (int n = 0; n < TICK_HZ * 500 && !r.racer[0].done; n++) {
                RaceEvents ev;
                if (n % 8 == 0) me.think(r, 0);
                in[0] = KartInput();
                me.act(r, 0, in[0]);
                physics::kart(0).pace = .98f * me.pace();
                r.tick(in, ev);
                if (r.clock > 15 && n % 60 == 0) {
                    const float at = physics::kart(0).progress;
                    int close = 0; float lead = -1e9f;
                    for (int i = 1; i < N; i++) { const float g = physics::kart(i).progress - at; close += fabsf(g) < 3000; lead = fmaxf(lead, g); }
                    near += close; ahead += fmaxf(lead, 0); behind += fmaxf(-lead, 0); seen++;
                }
            }
            place += r.racer[0].place + 1;
            r.finish();
            printf(" %d", r.racer[0].place + 1);
            r.level = r.learn();  // the next race knows how this one went
        }
        printf("  %d %-19s %-6s %s place %4.1f  leader %5.0f ahead, second %5.0f behind, %.1f rivals within 3000, level %+.2f\n", skill, TRACKS[id].name, p.who, fudge ? "fudged" : "plain ", place / RUNS, ahead / seen, behind / seen, near / seen, r.level);
    }
}
