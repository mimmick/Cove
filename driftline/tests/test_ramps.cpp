// Drives one car at every kicker, ramp and moving deck of a track: straight, boosting, drifting, and both at once. It
// has to be thrown up or carried, and never to end up inside. Then an invincible car runs into the city's traffic, which
// has to fly. Usage: ramps TRACK
#include "../src/race.h"
#include <cstdio>
#include <cstdlib>
#include <memory>

namespace {
Race race;
KartInput in[MAX_CARS];
constexpr const char* HOW[4] = {"straight", "boosting", "drifting", "both"};

void begin(int body, int cls) {
    const uint8_t b = uint8_t(body % NUM_BODIES), slot = 0;
    const bool human = true;
    race.start(1, &b, &slot, &human, cls, 1, false, 1 + body);
    race.clock = -.01f;
}
void tick(RaceEvents& ev) { ev = RaceEvents(); race.tick(in, ev); }
void drop(V3 at, const Basis& r, float s, V3 vel) {
    Kart& k = physics::kart(0);
    k.at = race.track.locate(at, int(s / race.track.length * race.track.n()));
    physics::put(0, at, r, vel);
    k.boost = 100; k.dry = false; k.drift = 0; k.spin = 0; k.safe = 99;
}
// Towards a line lat along the road, in one of the four ways
void drive(int how, int n, float lat, int side) {
    Kart& k = physics::kart(0);
    const V3 to = race.track.surface(race.track.at(k.at.s + 250), lat) - k.pos, way = norm(k.vel);
    in[0] = KartInput();
    in[0].throttle = 1;
    in[0].steer = clampf(atan2f(dot(to, norm(cross(k.rot.u, k.vel))), dot(to, way)) * 4, -1, 1);
    in[0].boost = how & 1;
    if (how > 1) { in[0].hop = n > 0; if (n == 1) in[0].steer = float(side); }
    k.boost = fmaxf(k.boost, 50);
}
}

int main(int argc, char** argv) {
    const int id = argc > 1 ? atoi(argv[1]) : 0;
    race.load(id, false);
    const Track& t = race.track;
    RaceEvents ev;
    int tries[4] = {}, missed[4] = {}, inside[4] = {}, hits = 0, thrown = 0, hurt = 0;
    for (const Feature& f : t.features) {
        if ((f.kind != FT_KICK && f.kind != FT_RAMP) || f.way >= 0 || f.moves() || !(f.laps & 1)) continue;
        for (int how = 0; how < 4; how++) for (int q = 0; q < 3; q++) {
            begin(q * 5, q);
            for (int n = 0; n < 20; n++) { in[0] = KartInput(); tick(ev); }
            const float lat = f.lat + (q - 1) * f.w * .5f;
            const Sample a = t.at(f.s - (how > 1 ? 700 : 500));
            drop(t.surface(a, lat) + a.u * 20, {a.f, a.r, a.u}, a.s, a.f * (1300.f + 220 * q));
            bool on = false, air = false;
            float high = 0;
            int in = 0;
            for (int n = 0; n < 260; n++) {
                drive(how, n, lat, q & 1 ? -1 : 1);
                tick(ev);
                const Kart& k = physics::kart(0);
                const float x = -t.ahead(k.at, -1, f.s);
                if (k.spin > 0 || k.gone > 0 || x > f.len + 500) break;
                if (x < -20 && !k.onGround) air = x > -120;  // it was in the air already as it came
                if (x > 0 && x < f.len && fabsf(k.at.lat - f.lat) < f.w - 10) { on = true; in += f.kind == FT_RAMP && f.h * x / f.len - k.at.up > 40; }
                if (x > f.len * .5f) high = fmaxf(high, k.at.up);
            }
            if (!on || air) continue;
            tries[how]++;
            missed[how] += high < (f.kind == FT_KICK ? 120 : f.h * .8f);
            inside[how] += in > 4; if (in > 4 && argc > 2) printf("in %d x at s %.0f lat %.0f %s q%d kind %d w %.0f len %.0f h %.0f\n", in, f.s, lat, HOW[how], q, f.kind, f.w, f.len, f.h);
        }
    }
    for (const Hazard& z : t.hazards) {
        const size_t h = &z - t.hazards.data();
        if (z.way >= 0) continue;
        if (z.carries() && z.period > 0)
            for (int how = 0; how < 4; how++) for (int q = 0; q < 6; q++) {
                begin(q * 2, q % 3);
                for (int n = 0; n < 20 + q * 130; n++) { in[0] = KartInput(); tick(ev); }
                Race::Danger d = race.traffic[race.first[h]];
                const Sample a = t.at(d.s - 1700);
                drop(t.surface(a, d.lat) + a.u * 20, {a.f, a.r, a.u}, a.s, a.f * (1300.f + 220 * (q % 3)));
                bool on = false;
                int in = 0;
                for (int n = 0; n < 600; n++) {
                    drive(how, n, race.traffic[race.first[h]].lat, q & 1 ? -1 : 1);
                    tick(ev);
                    d = race.traffic[race.first[h]];
                    const Kart& k = physics::kart(0);
                    const V3 p = k.pos - d.pos;
                    const Deck& e = DECKS[z.deck()];
                    const float x = dot(p, d.rot.f), up = dot(p, d.rot.u);
                    if (k.spin > 0 || k.gone > 0 || race.there(z) < Hazard::THERE || x > e.x[3] + 300) break;
                    if (x > e.x[0] && x < e.x[3] && fabsf(dot(p, d.rot.r)) < e.w - 60 && up > -60) { on = true; in += e.top(x) - up > 35; }
                }
                tries[how] += on;
                inside[how] += in > 6; if (in > 6 && argc > 2) printf("in %d deck %zu %s q%d\n", in, h, HOW[how], q);
            }
        if (z.kind == HZ_TANKER) {
            begin(int(h), 1);
            for (int n = 0; n < 200; n++) { in[0] = KartInput(); tick(ev); }
            const Race::Danger d = race.traffic[race.first[h]];
            if (d.air > 5) continue;
            const float side = z.look == LK_STRIDER ? LEGROOM + 60 : 0, back = z.look == LK_RAMP ? -1300 : 1000;
            const V3 way = t.at(d.s).f * (back < 0 ? -1.f : 1.f);
            drop(d.pos + d.rot.r * side - way * fabsf(back) + d.rot.u * 25, {way, cross(d.rot.u, way), d.rot.u}, d.s - back, way * 1900);
            bool up = false;
            for (int n = 0; n < 400 && !up; n++) {
                Kart& k = physics::kart(0);
                const Race::Danger now = race.traffic[race.first[h]];
                k.charge = 5; k.safe = 0;
                const V3 to = now.pos + now.rot.r * side - k.pos;
                physics::put(0, k.pos, k.rot, norm(to - k.rot.u * dot(to, k.rot.u)) * 1900);
                in[0] = KartInput();
                tick(ev);
                for (int j = 0; j < ev.n; j++) { up |= ev.fx[j].kind == FX_TOSS; hurt += ev.fx[j].kind == FX_HIT; }
            }
            hits++;
            thrown += up;
        }
    }
    int all = 0, bad = hurt, in = 0;
    for (int how = 0; how < 4; how++) { all += tries[how]; in += inside[how]; }
    // A few kickers stand where something else throws a car over them. Drifting and boosting must not make it worse
    for (int how = 0; how < 4; how++) { const float part = missed[how] / fmaxf(tries[how], 1); if (part > .06f) { bad++; printf("     %s: %d of %d not thrown\n", HOW[how], missed[how], tries[how]); } }
    printf("%s %-19s %4d drives at ramps, %d inside one, not thrown %d %d %d %d | %d of %d machines thrown by an invincible car\n", bad || in || hits - thrown > 2 ? "FAIL" : "ok  ", TRACKS[id].name, all, in, missed[0], missed[1], missed[2], missed[3], thrown, hits);
    return 0;
}
