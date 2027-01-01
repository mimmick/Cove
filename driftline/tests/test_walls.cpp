// Throws cars at the walls that keep them on the road, visible and invisible, from the road and out of the air. They
// may touch one, but must not drive on it, lean over to it, or stay there.
#include "../src/physics.cpp"  // it places cars as only the physics can
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
    static Track t;
    const int only = argc > 1 ? atoi(argv[1]) : -1;
    bool ok = true;
    for (int id = 0; id < NUM_TRACKS; id++) {
        if (only >= 0 && id != only) continue;
        t.build(id, false);
        physics::load(t);
        int runs = 0, gripped = 0, leaned = 0, stayed = 0, fell = 0;
        float slowest = 0, kept = 0;
        for (int kind = 0; kind < 3; kind++)  // from the road, out of a jump, and high up against what cannot be seen
            for (int at = 6; at < t.n(); at += 9) for (int side = -1; side <= 1; side += 2) {
                const Sample& a = t.sample[at];
                bool fits = true;  // a stretch with this wall all along, and nothing else going on
                for (int i = -2; i < 26; i++) fits &= !(t.sample[t.wrap(at + i)].flags & ((side < 0 ? TF_OPEN_L | TF_DOOR_L : TF_OPEN_R | TF_DOOR_R) | TF_GAP));
                for (const Feature& f : t.features) { float d = f.s - a.s; if (d < -t.length / 2) d += t.length; if (d > -600 && d < 4600) fits &= f.way >= 0 || (f.kind != FT_RAMP && f.kind != FT_KICK && f.kind != FT_CHAMBER); }
                if (!fits) continue;
                uint8_t body = uint8_t(at % NUM_BODIES), slot = 0;
                physics::grid(t, 1, &body, &slot, 1);
                physics::hold(false);
                const float lat = side * (a.half - 260), up = kind == 0 ? 18 : kind == 1 ? 160 : 420;
                const V3 u = kind ? a.u : t.normal(a, lat), out0 = norm(cross(u, a.f)) * float(side);  // the way out, along the ground
                const V3 f = kind ? a.f : norm(a.f + out0 * .8f), r = norm(cross(u, f));
                const V3 p = t.surface(a, lat) + u * up, vel = a.f * 1300 + out0 * (kind ? 800.f : 1000.f);
                rs::CarState s;
                s.pos = {p.x, p.y, p.z}; s.vel = {vel.x, vel.y, vel.z};
                s.rotMat = rs::RotMat(rs::Vec(f.x, f.y, f.z), rs::Vec(r.x, r.y, r.z), rs::Vec(u.x, u.y, u.z));
                cars[0]->SetState(s);
                Kart& k = karts[0];
                read(0);
                k.at = t.locate(p, at);
                k.down = a.flags & TF_MAG ? -a.u : V3(0, 0, -1);
                KartInput in; in.throttle = 1;
                KartEvents ev;
                float wheels = 0, lean = 0, back = 0;  // seconds of each
                bool out = false;
                for (float t = 0; t < 2; t += TICK_DT) {
                    in.steer = t < .5f ? float(side) : 0;  // held into the wall, then let go
                    ev = KartEvents();
                    physics::tick(&in, ev);
                    if (ev.fell & 1) { out = true; break; }
                    const Sample road = track->road(k.at);
                    const V3 n0 = track->normal(road, clampf(k.at.lat, -road.half, road.half));
                    if (k.onGround && dot(k.rot.u, n0) < .7f) wheels += TICK_DT;
                    if (dot(k.rot.u, n0) < .5f) lean += TICK_DT;
                    if (k.at.up - Track::height(road, clampf(k.at.lat, -road.half, road.half)) > 90 && fabsf(k.at.lat) > road.half + (k.at.lat < 0 ? road.outL : road.outR) - 130) back += TICK_DT;  // hanging about beside it, off the road
                }
                if (argc > 2 && (back > .8f || out || lean > .1f)) printf("kind %d at %d (%.0f) side %d back %.2f out %d lean %.2f | s %.0f lat %.0f up %.0f half %.0f out %.0f %.0f flags %d v %.0f gnd %d ezz %.2f\n", kind, at, a.s, side, back, out, lean, k.at.s, k.at.lat, k.at.up, t.road(k.at).half, t.road(k.at).outL, t.road(k.at).outR, t.road(k.at).flags, len(k.vel), k.onGround, a.u.z);
                runs++;
                gripped += wheels > .05f; leaned += lean > .1f; stayed += back > .8f; fell += out;
                slowest = fmaxf(slowest, back);
                kept += len(k.vel);
            }
        const bool good = !gripped && !fell && leaned <= runs / 50 && stayed <= runs / 50;
        ok &= good;
        printf("%s %-20s %d throws: %d drove on the wall, %d leaned over to it, %d stayed longer than 0.8 s (longest %.1f), %d fell, %.0f left of the speed\n", good ? "ok  " : "FAIL", TRACKS[id].name, runs, gripped, leaned, stayed, slowest, fell, kept / fmaxf(1, runs));
    }
    return ok ? 0 : 1;
}
