// Steers into every backdoor from all over the road beside it and at all angles, the way somebody does who notices it
// late. Whoever aims for the opening gets in.
#include "../src/physics.cpp"  // it places cars as only the physics can
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
    static Track t;
    const int only = argc > 1 ? atoi(argv[1]) : -1;
    const bool verbose = argc > 2;
    bool ok = true;
    for (int id = 0; id < NUM_TRACKS; id++) for (int mirror = 0; mirror < 2; mirror++) {
        if (only >= 0 && id != only) continue;
        t.build(id, mirror);
        physics::load(t);
        int runs[8] = {}, in[8] = {}, lost = 0, hard = 0, all = 0, made = 0;
        for (const Cut& c : t.cuts) {
            const Cut::Mouth& o = c.mouth[0];
            Turnover p0; while (!c.open(p0)) p0.lap++;  // in a lap in which it is open
            physics::now(0, p0);
            for (float speed : {500.f, 1000.f, 1500.f}) for (int before = -4; before <= o.cols() / 2; before += 2) for (float off : {200.f, 500.f, 900.f}) for (int turnBy = 0; turnBy < 8; turnBy++) {
                const Sample& a = t.sample[t.wrap(o.first + before)];
                const float edge = a.half + (c.side < 0 ? a.outL : a.outR), lat = c.side * (edge - off);
                const V3 p = t.surface(a, lat) + a.u * 18, u = t.normal(a, lat);
                // Heading: from along the road to straight at the wall
                const float angle = turnBy * .18f;
                V3 f = a.f * cosf(angle) + a.r * (c.side * sinf(angle));
                f = norm(f - u * dot(f, u));
                // Only where it points at the opening, or before it, with room to turn: the arc of the tightest turn has to fit
                const float reach = off / tanf(fmaxf(angle, .1f)), passes = len(o.at(0, 0) - o.at(0, o.cols()));
                const float from = -before * Track::STEP;  // from here to where the opening begins
                if (reach < from + 60 || reach > from + passes * .8f) continue;
                bool under = false;  // of a ramp
                for (const Feature& f : t.features) under |= f.kind == FT_RAMP && f.way < 0 && a.s > f.s - 80 && a.s < f.s + f.len + 80 && fabsf(lat - f.lat) < f.w + 60;
                if (under) continue;
                uint8_t body = 0, slot = 0;
                physics::grid(t, 1, &body, &slot, 1);
                physics::hold(false);
                const V3 r = norm(cross(u, f)), vel = f * speed;
                rs::CarState s;
                s.pos = {p.x, p.y, p.z}; s.vel = {vel.x, vel.y, vel.z};
                s.rotMat = rs::RotMat(rs::Vec(f.x, f.y, f.z), rs::Vec(r.x, r.y, r.z), rs::Vec(u.x, u.y, u.z));
                cars[0]->SetState(s);
                Kart& k = karts[0];
                read(0);
                k.at = t.locate(p, t.wrap(o.first + before));
                k.down = a.flags & TF_MAG ? -a.u : V3(0, 0, -1);
                KartEvents ev;
                bool done = false, away = false;
                float worst = 0, spent = 0;
                for (int n = 0; n < 660 && !done; n++) {
                    // It holds its heading to the opening, then follows the way
                    KartInput i;
                    i.throttle = speed < 800 && len(k.vel) > 900 ? 0 : 1;
                    V3 to;
                    if (k.at.cut >= 0) to = t.road(k.at, 380).pos;
                    else {
                        const V3 q = o.at(2, int(o.cols() * .5f)), w = c.sample[o.join].pos;
                        to = dot(q - k.pos, c.sample[o.join].f) > 150 ? q : w;
                    }
                    const V3 d = to - k.pos;
                    i.steer = clampf(atan2f(dot(d, k.rot.r), dot(d, k.rot.f)) * 3, -1, 1);
                    const V3 was = k.vel;
                    ev = KartEvents();
                    physics::tick(&i, ev);
                    const V3 e = t.road(k.at).r * float(c.side);
                    if (k.at.cut < 0) worst = fmaxf(worst, -dot(k.vel - was, e) - fmaxf(0, 0));
                    if (ev.fell & 1) { away = true; break; }
                    done = k.at.cut >= 0 && k.at.j > o.join + 3;
                    if (argc > 3 && n % 12 == 0) printf("    n %d s %.0f lat %.0f cut %d j %d (first %.0f last %.0f join %d) v %.0f fdir %.2f steer %.2f gnd %d flags %d to %.0f\n", n, k.at.s, k.at.lat, k.at.cut, k.at.j, t.sample[t.wrap(o.first)].s, t.sample[t.wrap(o.last)].s, o.join, len(k.vel), dot(k.rot.f, t.road(k.at).r), i.steer, k.onGround, t.road(k.at).flags, dot(d, t.road(k.at).r));
                    spent = n * TICK_DT;
                }
                all++; made += done; runs[turnBy]++; in[turnBy] += done; lost += away; hard += worst > 130;
                if (verbose && !done) printf("  %s speed %.0f, %.0f from it, begins in %.0f, angle %.0f: %s lat %.0f of %.0f, up %.0f s %.0f v %.0f shove %.0f\n", mirror ? "mirrored" : "", speed, off, from, angle * 57.3f, away ? "lost" : "missed", k.at.lat, t.road(k.at).half, k.at.up, k.at.s - c.from, len(k.vel), worst);
            }
        }
        const bool good = made >= all * .97f;
        ok &= good;
        printf("%s %-20s%s %d of %d got in (%d shoved back, %d lost), by angle:", good ? "ok  " : "FAIL", TRACKS[id].name, mirror ? " mirrored" : "", made, all, hard, lost);
        for (int i = 0; i < 8; i++) if (runs[i]) printf("  %.0f: %d/%d", i * .18f * 57.3f, in[i], runs[i]);
        printf("\n");
    }
    return ok ? 0 : 1;
}
