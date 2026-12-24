#include "race.h"

void Bot::think(const Race& r, int me) {
    const Track& t = r.track;
    const Kart& k = physics::kart(me);
    const Racer& self = r.racer[me];
    const float speed = len(k.vel);
    constexpr float DT = TICK_DT * 8;
    if ((laneFor -= DT) < 0) { laneFor = 2 + frand() * 4; lane = (frand() * 2 - 1) * 260; }
    itemWait -= DT;

    const float reach = 380 + speed * .33f;
    const Sample road = t.at(k.at.s + reach);
    float aim = road.line + lane * (1 - clampf(fabsf(road.bend) * 1500, 0, .8f));
    bool open = false;
    for (float d = 0; d < 2200; d += 220) open |= (t.at(k.at.s + d).flags & (TF_OPEN_L | TF_OPEN_R)) != 0;
    if (open) aim = road.line * .7f;
    if (road.flags & TF_SPLIT || t.at(k.at.s + reach + 700).flags & TF_SPLIT) aim = road.half * .5f * (road.flags & TF_SPLIT ? (k.at.lat > 0 ? 1.f : -1.f) : (me & 1 ? 1.f : -1.f));

    // A box, or a dash panel, if it is not far off the way
    constexpr float FAR = 2400;
    float nearest = FAR;
    if (!(road.flags & TF_SPLIT)) {
        for (const Feature& f : t.features) {
            const float d = Race::distance(t, k.at.s, f.s);
            if (f.kind == FT_RAMP || (f.kind == FT_CHARGE && k.boost > 60) || d < (f.kind == FT_DASH ? 150 : -f.len) || d > (f.kind == FT_DASH ? fminf(nearest, 1500) : nearest) || fabsf(f.lat - k.at.lat) > fmaxf(d, 60) * .42f) continue;
            nearest = d;
            aim = clampf(aim, f.lat - f.w * .6f, f.lat + f.w * .6f);
        }
        if (self.item == IT_NONE && self.roll <= 0) {
            float best = 1e9f;
            for (size_t c = 0; c < t.cubes.size(); c++) {
                const float d = Race::distance(t, k.at.s, t.cubes[c].s);
                if (d < 120 || d > 1500 || r.cubeWait[c] > d / fmaxf(speed, 400)) continue;
                const float off = fabsf(t.cubes[c].lat - k.at.lat - (me % 3 - 1) * 90);
                if (off < best && off < d * .4f) { best = off; aim = t.cubes[c].lat; }
            }
            if (best < 1e9f) nearest = 0;
        }
        // Then modules, while there is room for more
        if (!open && nearest >= FAR && k.data < FULL_DATA && r.skill > 0) {
            float best = 1100;
            for (size_t c = 0; c < t.data.size(); c++) {
                const float d = Race::distance(t, k.at.s, t.data[c].s);
                if (d < 160 || d > best || r.dataWait[c] > d / fmaxf(speed, 400)) continue;
                if (fabsf(t.data[c].lat - k.at.lat) > d * .25f || fabsf(t.data[c].lat - aim) > 420) continue;
                best = d;
                aim = t.data[c].lat;
            }
        }
    }
    // Things in the way
    const float care = r.skill == 0 ? .6f : r.skill == 1 ? .85f : 1;
    auto avoid = [&](float s, float lat, float wide, float ahead) {
        const float d = Race::distance(t, k.at.s, s);
        if (d < 40 || d > ahead * care) return;
        if (fabsf(aim - lat) > wide) return;
        const bool right = fabsf(k.at.lat - lat) > 40 ? k.at.lat > lat : lat < 0;
        aim = lat + (right ? wide : -wide);
        if (fabsf(aim) > road.half - 110) aim = lat - (right ? wide : -wide);
    };
    for (const Shot& q : r.shots) if (q.kind == IT_GLITCH) avoid(q.s, q.lat, 210, 1100);
    for (const Hazard& z : t.hazards) {
        const float d = Race::distance(t, k.at.s, z.s);
        if (z.kind != HZ_TANKER && (d < 0 || d > 1700)) continue;
        const float eta = z.kind == HZ_TANKER ? 0 : d / fmaxf(speed, 500);
        const Race::Danger o = r.danger(z, r.clock + eta);
        if (z.kind == HZ_PRESS && o.h > .75f && r.danger(z, r.clock + eta + .25f).h > .75f) continue;
        avoid(o.s, o.lat, z.kind == HZ_SWEEPER ? z.len + 190 : z.w + 170, 1700);
    }
    for (int i = 0; i < r.cars; i++) {   // and other cars, when closing in on them
        if (i == me) continue;
        const Kart& o = physics::kart(i);
        const float d = Race::distance(t, k.at.s, o.at.s);
        if (d > 60 && d < 650 && fabsf(o.at.lat - aim) < 150 && speed > len(o.vel) + 60) aim = o.at.lat + (k.at.lat >= o.at.lat ? 190 : -190);
        // Light walls: stay on this side of them
        const LightWall& w = r.walls[i];
        for (int n = LightWall::N - 2; n > 10; n -= 3) {
            const LightWall::Post& q = w.post[(w.head + n) % LightWall::N];
            if (!q.kind || q.until < r.clock) continue;
            const V3 v = q.p - k.pos;
            const float a = dot(v, k.rot.f);
            if (a < 60 || a > 1000 * care) continue;
            const Track::Place at = t.locate(q.p, t.wrap(k.at.i + int(a / Track::STEP)));
            const bool right = k.at.lat > at.lat;
            if (right ? aim < at.lat + 110 : aim > at.lat - 110) aim = at.lat + (right ? 110 : -110);
        }
    }
    const float rim = road.half - (road.flags & (TF_OPEN_L | TF_OPEN_R) ? 330 : 120);
    to = clampf(aim, -rim, rim);

    // Whether the road ahead wants a drift
    float bend = 0;
    for (float d : {250.f, 550.f, 850.f, 1150.f}) bend += t.at(k.at.s + d).bend * .25f;
    const float now = t.at(k.at.s + 200).bend;
    if (open) drifting = false;
    else if (!drifting) drifting = k.onGround && speed > 900 && fabsf(bend) > 1 / 4200.f && now * bend > 0 && !(road.flags & TF_GAP) && k.spin <= 0;
    else if (fabsf(bend) < 1 / 6500.f || (k.drift && bend * k.drift < 0) || k.spin > 0) drifting = false;
    // And whether there is room for boost
    const float use = r.skill == 0 ? 55 : r.skill == 1 ? 35 : 22;
    const bool gap = t.at(k.at.s + 700).flags & TF_GAP || t.at(k.at.s).flags & TF_GAP;
    if (!boosting) boosting = (k.boost > use && (!open || fabsf(bend) < 1 / 8000.f) && fabsf(bend) < 1 / 3500.f && k.onGround && k.free <= 0) || (gap && k.boost > 5);
    else if (k.boost <= 1 || (fabsf(bend) > 1 / 2000.f && !gap)) boosting = false;
}

void Bot::act(const Race& r, int me, KartInput& out) {
    const Track& t = r.track;
    const Kart& k = physics::kart(me);
    const Racer& self = r.racer[me];
    const float speed = len(k.vel), reach = 330 + speed * .27f;
    const Sample road = t.at(k.at.s + reach);
    const V3 d = t.surface(road, to) - k.pos, way = speed > 300 ? k.vel : k.rot.f;
    const float x = dot(d, k.rot.f), y = dot(d, k.rot.r);
    out.throttle = 1;
    out.steer = clampf(atan2f(y, x) * 4, -1, 1);
    if (k.at.lat != k.at.lat) return;
    // Pointing the wrong way after a spin
    if (dot(k.rot.f, road.f) < -.2f && speed < 500) out.steer = y > 0 ? 1 : -1;
    if (drifting) {
        if (k.drift) {
            // The arc that passes through the point ahead
            const V3 u = k.rot.u, f = norm(way - u * dot(way, u)), side = cross(u, f);
            const float need = 2 * dot(d, side) / dot(d, d) * k.drift;
            const float in01 = (need - 1 / 3600.f) / (1 / 830.f - 1 / 3600.f);
            out.steer = clampf(in01 * 2 - 1, -1, 1) * k.drift;
            out.hop = true;
            if (need < -1 / 2500.f) { out.hop = false; drifting = false; }
        } else {
            out.hop = true;
            const float bend = t.at(k.at.s + 500).bend;
            out.steer = bend > 0 ? 1.f : -1.f;
            hopAt += TICK_DT;
            if (hopAt > 1) { drifting = out.hop = false; hopAt = 0; }
        }
    } else hopAt = 0;
    // A trick off a lip
    if (!k.onGround && k.air > .04f && k.air < .1f && k.trick <= 0 && r.skill > 0 && (me + int(k.at.s / 900)) % 3) out.hop = true;
    hopHeld = out.hop;
    out.boost = boosting && k.free <= 0;
    if (!r.running) return;

    if (self.item == IT_NONE || self.roll > 0 || itemWait > 0 || !k.onGround) return;
    float ahead = 1e9f, behind = 1e9f;
    for (int i = 0; i < r.cars; i++) {
        if (i == me) continue;
        const float g = Race::distance(t, k.at.s, physics::kart(i).at.s);
        if (g > 0) ahead = fminf(ahead, g + fabsf(physics::kart(i).at.lat - k.at.lat) * 3); else behind = fminf(behind, -g);
    }
    const bool straight = fabsf(road.bend) < 1 / 4000.f;
    switch (self.item) {
    case IT_DISC:
        if (ahead < 2600 || itemWait < -8) out.item = true;
        else if (behind < 900) out.item = out.back = true;
        break;
    case IT_GLITCH: case IT_WALL: out.item = behind < 1600 || itemWait < -6; break;
    case IT_SURGE: case IT_SURGE3: out.item = straight && k.free <= 0; break;
    case IT_SHIELD: out.item = self.warn > .2f || itemWait < -3; break;
    default: out.item = straight || itemWait < -4; break;
    }
    if (out.item) itemWait = .5f + frand();
}
