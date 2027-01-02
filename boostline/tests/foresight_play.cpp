// Lets the bots play each other and writes down what src/foresight.cpp sees of each moment, then who scored next and when.
// tests/train_foresight.py learns from it. In order: a seed, the number of matches and the file to write.
#include "../src/foresight.h"
#include "player_proxy.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace field;
void testLeagueSeed(uint32_t seed);
int main(int argc, char** v) {
    if(argc<4) return 2;
    physics::init();
    const int sd = atoi(v[1]), M = atoi(v[2]), seconds=argc>4?atoi(v[4]):300;
    const bool largeMixed=argc>5 && atoi(v[5]);
    const int only=argc>6?atoi(v[6]):0;  // that many a side: 1 to 5, or 9 for 2 to 5, with the bots as they ship
    FILE* f = fopen(v[3], "wb");
    uint32_t rng = sd * 7919 + 1;
    auto rnd = [&] {
        rng = rng * 1664525 + 1013904223;
        return (rng >> 16) / 65536.f;
    };
    constexpr int NI = foresight::INPUTS;
    struct Rec {
        float in[2][NI];
        float t;
        int own;
        int kind;
    };
    for (int m = 0; m < M; m++) {
        const int n = only==9 ? 2+(sd+m)%4 : only ? only : largeMixed ? 4+(sd+m)%2 : 1+(sd+m)%5;
        uint8_t body[10];
        for (int i = 0; i < 10; i++)
            body[i] = (i * 5 + m * 3 + sd) % 16;
        testLeagueSeed(uint32_t(sd)*7919u+uint32_t(m)*67u+17u);
        physics::newMatch(n, n, body, .5f, 0);
        float lv[MAX_CARS];
        for(int i=0;i<2*n;i++)lv[i]=largeMixed?1.f+3*rnd():2.f+2*rnd();
        Snapshot s;
        TickEvents ev;
        CarInput in[MAX_CARS] = {};
        Bot b[MAX_CARS];
        for (int i = 0; i < 2 * n; i++) {
            b[i].rng = 77 * (i + 1) + 1000 * sd + 91 * m;
            const int profiles[5]={16,22,21,19,19};
            b[i].profile=uint8_t((m%5)==0 ? 10+(sd+m)%15 : profiles[n-1]);
            if(only) b[i].profile=(i+m)%4 ? 255 : 10+(sd+m)%15;
            if(largeMixed) {
                constexpr int peers[]={12,16,19,21,22,25,30,31};
                b[i].profile=uint8_t(peers[(i+sd+m)%8]);
                b[i].learned=(i+sd+m)%3==0;
                b[i].human=(m%3==0 && i%n==n-1)||(m%5==0 && i%n==2);
            }
        }
        BallPath p;
        physics::read(s);
        std::vector<Rec> hold;
        int lt = 0;
        for (int t = 0; t < 120 * seconds; t++) {
            const bool hit = ev.lastTouch >= 0 && ev.ballHit > 150 && t - lt > 20;
            if (t % 4 == 0 || (ev.lastTouch >= 0 && ev.ballHit > 100)) {
                predictBall(s, p);
                timeCars(s, p, 2.5f);
                sharePlans(s, p, b);
                for (int i = 0; i < 2 * n; i++)
                    if(!b[i].human)b[i].think(s, p, i, lv[i], b);
            }
            if (hit || t % 48 == 0) {
                if (hit) {
                    lt = t;
                    // now and then the ball goes somewhere else, so that it learns about more than what the bots do
                    if (rnd() < .35f) {
                        const float a = (rnd() - .5f) * 1.6f, z = (rnd() - .5f) * 900;
                        V3 w = s.ballVel;
                        s.ballVel = V3(w.x * cosf(a) - w.y * sinf(a), w.x * sinf(a) + w.y * cosf(a), w.z + z);
                        physics::turnBall(s.ballVel);
                        predictBall(s, p);
                        timeCars(s, p, 2.5f);
                    } else {
                        predictBall(s, p);
                        timeCars(s, p, 2.5f);
                    }
                }
                if (s.holder < 0 && len(flat(s.ballPos)) > 5) {
                    Rec r;
                    for (int k : {0, 1})
                        foresight::look(s, p, k, r.in[k]);
                    r.t = t;
                    r.own = -1;
                    r.kind = hit;
                    hold.push_back(r);
                }
            }
            for (int i = 0; i < 2 * n; i++) {
                if(b[i].human)in[i]=playerProxy(s,i,t,sd+m);
                else {b[i].act(s,i);in[i]=b[i].out;}
            }
            physics::tick(in, s, ev);
            for (int i = 0; i < 2 * n; i++)
                if (ev.reset >> i & 1 && !b[i].human)
                    b[i].fresh(s, i);
            if (ev.lastTouch >= 0 && !b[ev.lastTouch].human)
                b[ev.lastTouch].finish(s, ev, lv[ev.lastTouch]);
            if (ev.goalFor >= 0) {
                for (Rec& r : hold) {
                    r.own = ev.goalFor;
                    r.t = (t - r.t) / 120.f;
                    fwrite(&r, sizeof r, 1, f);
                }
                hold.clear();
                physics::kickoff();
                physics::read(s);
                for (int i = 0; i < 2 * n; i++) {
                    const uint32_t rng=b[i].rng; const uint8_t profile=b[i].profile;const bool human=b[i].human;const uint8_t learned=b[i].learned;
                    b[i]=Bot();b[i].rng=rng;b[i].profile=profile;b[i].human=human;b[i].learned=learned;
                }
                p=BallPath();ev=TickEvents();
            }
        }
        // the rest of a match without a goal: only what is long over counts, as nobody scoring
        for (Rec& r : hold)
            if ((120 * seconds - r.t) / 120.f > 12) {
                r.t = 99;
                r.own = 0;
                fwrite(&r, sizeof r, 1, f);
            }
    }
    fclose(f);
}
