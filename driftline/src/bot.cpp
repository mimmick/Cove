#include "race.h"

void Bot::deal(int temper, int difficulty) {
    static const Nature T[TEMPERS] = {
        //greed thrift spite draft nerve slide early  hug  dare
        {.70f, 1.0f, .8f, .2f, 1.05f, 1.0f, 0, 1.0f, 0},       // the purist: the line, the whole line
        {1.0f, .55f, .9f, .1f, 1.10f, 1.45f, 180, .85f, .28f},    // the drifter: early in, long slides, and burns what they earn
        {1.8f, 1.3f, .7f, .1f, .95f, 1.0f, 0, .75f, .12f},        // the collector: every module, box and pad
        {1.0f, 1.0f, 1.8f, .4f, 1.05f, .9f, -120, .90f, .18f},    // the hunter: goes for other cars
        {.80f, .40f, 1.0f, .1f, 1.25f, 1.1f, -200, .95f, .75f},   // the daredevil: late in, all tricks, never saves boost
        {1.1f, 1.9f, .6f, .5f, .90f, .8f, 100, .70f, .15f},       // the strategist: keeps boost and shields for when they count
        {.90f, 1.1f, 1.0f, 1.0f, 1.0f, 1.0f, 0, .90f, .15f},      // the shadow: lives in slipstreams
        {1.3f, .9f, 1.2f, .3f, 1.10f, 1.2f, 260, .60f, .70f}};    // the wildcard: takes the road nobody else takes
    nature = T[temper % TEMPERS];
    for (float* f : {&nature.greed, &nature.thrift, &nature.spite, &nature.draft, &nature.slide}) *f *= around(1, .18f);
    nature.nerve *= around(1, .06f);
    nature.early = around(nature.early, 110);
    nature.hug = around(nature.hug, .1f);
    skill = grade == G_BEGINNER ? 0 : grade == G_ACE ? 2 : grade == G_FAIR ? (difficulty > 0) : difficulty;
    form = around(0, .022f);
    if (grade == G_BEGINNER) {  // wide of the line, short timid slides, boost forgotten in the tank, late to see trouble
        nature.hug *= .45f; nature.slide *= .45f; nature.thrift = fmaxf(nature.thrift, 1) * 1.5f; nature.dare = 0; nature.nerve = 1.25f; nature.greed *= .7f; nature.spite *= .6f;
    } else if (grade == G_FAIR) {
        nature.hug *= .85f; nature.slide *= .8f; nature.thrift *= 1.25f; nature.dare *= .7f;
    } else if (grade == G_ACE) {  // knows every corner, spends what it earns and sees things coming
        nature.hug = fmaxf(nature.hug, .95f); nature.slide = fmaxf(nature.slide, 1.2f); nature.thrift = fminf(nature.thrift, .7f); nature.nerve = clampf(nature.nerve, 1, 1.05f); nature.greed = fmaxf(nature.greed, 1.1f);
    }
}

void Bot::think(const Race& r, int me) {
    const Track& t = r.track;
    const Kart& k = physics::kart(me);
    const Racer& self = r.racer[me];
    const float speed = len(k.vel);
    constexpr float DT = TICK_DT * 8;
    if ((laneFor -= DT) < 0) { laneFor = 2 + frand() * 4; lane = (frand() * 2 - 1) * 260; }
    if (lapSeen != self.lap) {  // a new lap, and another way round it
        lapSeen = self.lap;
        dare = frand() < nature.dare * (skill == 0 ? .4f : 1);
        side = around(((me * 5 + self.lap * 3) % 8 - 3.5f) * .19f, .1f);  // its own strip of the road, from edge to edge, as a share of the width
        sway = 90 + frand() * 200;
        waves = 3 + int(frand() * 5);
        phase = frand() * 6.28f;
    }
    itemWait -= DT;

    door = -1;
    // A route is as good as the road, so everybody takes one now and then. A backdoor is for those who dare
    if (k.at.cut < 0)
        for (size_t c = 0; c < t.cuts.size(); c++) { if (!t.cuts[c].open(r.phase)) continue; const float d = Race::distance(t, k.at.s, t.cuts[c].from); if (d > -350 && d < 3200 && (t.cuts[c].route ? (me * 7 + self.lap * 5 + int(c) * 3) % 10 < 4 : dare)) door = int(c); }
    const bool back = k.at.cut >= 0, wide = back && t.cuts[k.at.cut].route;
    auto way = [&](float d) { return t.road(k.at, d, door); };
    const float reach = 380 + speed * .33f;
    const Sample road = way(reach);
    // Its own version of the line. In a bend it keeps closer to it, since there the line is worth the most
    const float loose = 1 - clampf(fabsf(road.bend) * 900, 0, .45f), own = side * road.half;
    float aim = way(reach + nature.early).line * nature.hug * (1 - .45f * loose) + (lane + own + sway * sinf(phase + waves * 2 * float(M_PI) * k.at.s / t.length)) * loose;
    bool open = false;
    for (float d = 0; d < 2200; d += 220) open |= (way(d).flags & (TF_OPEN_L | TF_OPEN_R)) != 0;
    if (open) aim = road.line * .6f + (lane + own) * .4f;

    // A box, or a dash panel, if it is not far off the way
    constexpr float FAR = 2400;
    auto along = [&](const Cube& c) { return Race::distance(t, k.at.s, c.s) + k.at.d; };  // near enough on a way of its own
    float nearest = FAR;
    if ((!back || wide) && door < 0) {
        for (const Feature& f : t.features) {
            const float d = t.ahead(k.at, f.way, f.s), at = f.here(r.clock + fmaxf(d, 0) / fmaxf(speed, 500) / TEMPO, r.phase);
            if (f.kind == FT_KICK ? d < 150 || d > 1100 || (me + int(f.s)) % 3 : f.kind == FT_RAMP || f.kind == FT_SLUDGE || f.there(r.phase) < .9f || (f.kind == FT_BELT && f.run(r.phase) < 0) || (f.kind == FT_CHARGE && k.boost > 45 + 20 * nature.greed) || d < (f.kind == FT_DASH ? 150 : -f.len) || d > (f.kind == FT_DASH ? fminf(nearest, 1500) : nearest) || fabsf(at - k.at.lat) > fmaxf(d, 60) * .36f * fminf(1, .55f + .4f * nature.greed)) continue;
            nearest = d;
            aim = clampf(aim, at - f.w * .7f, at + f.w * .7f);
        }
        if (self.spare == IT_NONE && self.roll <= 0) {
            float best = 1e9f;
            for (size_t c = 0; c < t.cubes.size(); c++) {
                const float d = t.ahead(k.at, t.cubes[c].way, t.cubes[c].way >= 0 ? along(t.cubes[c]) : t.cubes[c].s);
                if (d < 120 || d > 1500 || r.cubeWait[c] * TEMPO > d / fmaxf(speed, 400)) continue;
                const float off = fabsf(t.cubes[c].lat - k.at.lat - own * .5f);
                if (off < best && off < d * .4f * fminf(1, .5f + .5f * nature.greed)) { best = off; aim = t.cubes[c].lat; }
            }
            if (best < 1e9f) nearest = 0;
        }
        // Then modules, while there is room for more
        if (!open && nearest >= FAR && k.data < FULL_DATA * fminf(1, .45f + .5f * nature.greed) && skill > 0) {
            float best = 700 + 420 * nature.greed;
            for (size_t c = 0; c < t.data.size(); c++) {
                const float d = t.ahead(k.at, t.data[c].way, t.data[c].way >= 0 ? along(t.data[c]) : t.data[c].s);
                if (d < 160 || d > best || r.dataWait[c] * TEMPO > d / fmaxf(speed, 400)) continue;
                if (fabsf(t.data[c].lat - k.at.lat) > d * .25f || fabsf(t.data[c].lat - aim) > 160 + 260 * nature.greed) continue;
                best = d;
                aim = t.data[c].lat;
            }
        }
    }
    // The car ahead: into its slipstream, then out of it to pass. And whoever is beside it may get a shove
    if (!open && !back && door < 0)
        for (int i = 0; i < r.cars; i++) {
            if (i == me) continue;
            const Kart& o = physics::kart(i);
            const float d = Race::distance(t, k.at.s, o.at.s), off = o.at.lat - k.at.lat;
            if (o.gone > 0 || r.racer[i].done) continue;
            if (d > 420 && d < 1500 && fabsf(off) < 420 && nature.draft > .25f && self.draft < 1.2f) aim = lerpf(aim, o.at.lat, fminf(1, nature.draft));
            else if (fabsf(d) < 130 && fabsf(off) > 90 && fabsf(off) < 330 && nature.spite > 1.3f && o.safe <= 0 && k.data >= o.data) aim = o.at.lat;
            else if (fabsf(d) < 260 && fabsf(o.at.lat - aim) < 170) aim += off > 0 ? -120.f : 120.f;  // room for two
        }
    // Sludge: round it, unless there is boost to burn. With enough of that a wide inside is a way to cut the corner
    const bool carried = k.charge > .6f || k.free > .7f || k.boost > (nature.nerve > 1.03f ? 42 : 68);
    if (cutting && k.boost < 4 && !k.charge) cutting = false;
    const Sample in = way(reach + 250);
    if (back || door >= 0 || fmaxf(in.outL, in.outR) < 450) cutting = false;
    else if (!cutting && !k.rough) {  // is there enough to get all the way through?
        float l = 0;
        while (l < 12000 && fmaxf(way(reach + l + 250).outL, way(reach + l + 250).outR) > 100) l += 400;
        cutting = k.charge * 2300 > l || (k.free * .8f + k.boost / 34) * 2200 * nature.nerve > l + 1200;
    }
    if (cutting) aim = in.outR > in.outL ? in.half + in.outR * .4f : -in.half - in.outL * .4f;
    // Things in the way
    const float care = (skill == 0 ? .6f : skill == 1 ? .85f : 1) / nature.nerve;
    auto avoid = [&](float s, float lat, float wide, float ahead) {
        const float d = Race::distance(t, k.at.s, s);
        if (d < 40 || d > ahead * care) return;
        if (fabsf(aim - lat) > wide) return;
        const bool right = fabsf(k.at.lat - lat) > 40 ? k.at.lat > lat : lat < 0;
        aim = lat + (right ? wide : -wide);
        if (fabsf(aim) > road.half - 110) aim = lat - (right ? wide : -wide);
    };
    if (!carried && !back) for (const Feature& f : t.features) if (f.kind == FT_SLUDGE && f.way < 0 && f.there(r.phase) > .5f) avoid(f.s + f.len * .5f, f.lat, f.w + 90, 1700 + f.len * .5f);
    for (const Shot& q : r.shots) if (q.kind == IT_GLITCH && q.way == k.at.cut) avoid(q.way < 0 ? q.s : k.at.s + q.s - k.at.d, q.lat, 210, 1100);
    auto dodge = [&] {
        if (!back) for (size_t n = 0; n < t.hazards.size(); n++) {
            const Hazard& z = t.hazards[n];
            if (z.kind != HZ_TANKER && z.kind != HZ_ROTOR && z.kind != HZ_SLIDER) continue;
            if (z.way >= 0) continue;
            const float d = Race::distance(t, k.at.s, z.s);
            if (z.kind == HZ_TANKER || z.kind == HZ_SLIDER) {  // the traffic: pass it on the side with more room, or up the ramp if that is straight ahead
                if (r.first.size() <= n || fabsf(Race::distance(t, k.at.s, r.traffic[r.first[n]].s)) > 5000) continue;
                const float moves = z.kind == HZ_SLIDER ? 0 : z.period, go = dot(k.vel, t.sample[k.at.i].f) - moves, half = z.kind == HZ_SLIDER ? BUILDS[LK_RAMP].w : z.w;
                const bool ramp = z.kind == HZ_SLIDER || z.look == LK_RAMP;
                for (int part = 0; part < z.parts(); part++) {
                    Race::Danger o = r.traffic[r.first[n] + part];
                    if (z.kind == HZ_SLIDER) o = r.danger(z, r.clock + fmaxf(d, 0) / fmaxf(speed, 500) / TEMPO);
                    else if (dot(o.pos - t.surface(t.at(o.s), o.lat), t.at(o.s).u) > 150) continue;  // it flies over whatever is there
                    const float far = Race::distance(t, k.at.s, o.s);
                    if (o.h <= 0 || far < -z.len - 60 || far > z.len + clampf(go * 1.5f * (.6f + .4f * care), 500, 3600) || fabsf(aim - o.lat) > half + 165) continue;
                    if (ramp && (k.at.up > 40 || fabsf(k.at.lat - o.lat) < (far < z.len + 250 ? 150.f : 110.f)) && speed > moves + 150) { aim = clampf(aim, o.lat - 90, o.lat + 90); continue; }
                    const bool right = fabsf(k.at.lat - o.lat) > 60 ? k.at.lat > o.lat : o.lat < 0;
                    aim = o.lat + (right ? 1.f : -1.f) * (half + 175);
                    if (fabsf(aim) > road.half - 90) aim = o.lat - (right ? 1.f : -1.f) * (half + 175);
                }
                continue;
            }
            if (z.kind == HZ_ROTOR) {  // the way through that needs the least steering, by where the arms will be
                if (d < -z.w * .6f || d > (900 + z.w) * (care + .4f) || skill == 0 && (me + self.lap + int(n)) % 3 == 0) continue;
                const float rate = 2 * float(M_PI) / z.period, on = fmaxf(speed, 700) * TEMPO;
                auto clear = [&](float lat) {
                    for (float x = fmaxf(-z.w, -d); x <= z.w; x += 80) {
                        const float y = lat - z.lat, far = sqrtf(x * x + y * y);
                        if (far > z.w + 60) continue;
                        if (far < z.len + 90) return false;
                        const float a = rate * (r.clock + (d + x) / on), c = cosf(a), s = sinf(a);  // measured from an arm
                        if (Hazard::arm(x * c + y * s, y * c - x * s) < Hazard::ARM + 85) return false;
                    }
                    return true;
                };
                float best = 1e9f, to = aim;
                for (float l = -road.half + 130; l <= road.half - 130; l += 110) if (fabsf(l - k.at.lat) < fmaxf(d + z.w, 200) * .8f && fabsf(l - aim) * .5f + fabsf(l - k.at.lat) < best && clear(l)) { best = fabsf(l - aim) * .5f + fabsf(l - k.at.lat); to = l; }
                aim = to;
                continue;
            }
        }
    };
    dodge();
    for (size_t n = 0; n < t.hazards.size(); n++) {
        const Hazard& z = t.hazards[n];
        if (z.kind == HZ_TANKER || z.kind == HZ_ROTOR || z.kind == HZ_SLIDER || z.kind == HZ_RING || z.way != k.at.cut || r.there(z) < .4f) continue;  // see dodge
        const float d = t.ahead(k.at, z.way, z.s);
        if (d < (z.kind == HZ_CORRUPT ? -z.len : 0) || d > 1700) continue;
        const float eta = fmaxf(d, 0) / fmaxf(speed, 500) / TEMPO;  // on the race clock
        const Race::Danger o = r.danger(z, r.clock + eta);
        switch (z.kind) {
        case HZ_PRESS: if (o.h > .75f && r.danger(z, r.clock + eta + .25f).h > .75f) break;             avoid(o.s, o.lat, z.w + 170, 1700); break;
        case HZ_SWEEPER: avoid(o.s, o.lat, z.len + 190, 1700); break;
        case HZ_FIREWALL: if (d < 1700 * care) aim = clampf(aim, o.lat - Hazard::GATE + 130, o.lat + Hazard::GATE - 130); break;
        case HZ_CORRUPT: if (o.h > 0) avoid(z.s + z.len / 2, z.lat, z.w + 90, 1700); break;
        case HZ_TROJAN: if (skill > 0 && r.lure[n % 64] <= 0) avoid(z.s, z.lat, 190, skill > 1 ? 1500 : 700); break;  // the easy ones fall for it
        case HZ_WORM: {  // round the end where there is more room
            float lo = 1e9f, hi = -1e9f;
            for (int j = 0; j < Hazard::CELLS; j++) { const float l = r.danger(z, r.clock + eta, j).lat; lo = fminf(lo, l); hi = fmaxf(hi, l); }
            if (d > 40 && d < 1700 * care && aim > lo - 170 && aim < hi + 170) aim = lo + road.half > road.half - hi ? lo - 170 : hi + 170;
            break;
        }
        case HZ_POPUP: {  // the nearest lane that will be free
            float best = 1e9f, to = aim;
            for (int j = 0; j < Hazard::WINDOWS; j++) {
                const Race::Danger w = r.danger(z, r.clock + eta, j);
                if (w.h > 0 || r.danger(z, r.clock + eta + .2f, j).h > 0) continue;
                const float x = clampf(aim, w.lat - 170, w.lat + 170);
                if (fabsf(x - aim) < best) { best = fabsf(x - aim); to = x; }
            }
            if (d < 1700 * care) aim = to;
            break;
        }
        default: break;
        }
    }
    for (int i = 0; i < r.cars; i++) {   // and other cars, when closing in on them
        if (i == me) continue;
        const Kart& o = physics::kart(i);
        const float d = Race::distance(t, k.at.s, o.at.s);
        if (d > 60 && d < 650 && fabsf(o.at.lat - aim) < 150 && speed > len(o.vel) + 60) aim = o.at.lat + (k.at.lat >= o.at.lat ? 190 : -190);
        // Light walls: stay on this side of them
        const LightWall& w = r.walls[i];
        if (w.lit < r.clock) continue;
        for (int n = LightWall::N - 2; n > 10; n -= 3) {
            const LightWall::Post& q = w.post[(w.head + n) % LightWall::N];
            if (!q.kind || q.until < r.clock) continue;
            const V3 v = q.p - k.pos;
            const float a = dot(v, k.rot.f);
            if (a < 60 || a > 1000 * care) continue;
            if (back) continue;
            const Track::Place at = t.locate(q.p, t.wrap(k.at.i + int(a / Track::STEP)));
            const bool right = k.at.lat > at.lat;
            if (right ? aim < at.lat + 110 : aim > at.lat - 110) aim = at.lat + (right ? 110 : -110);
        }
    }
    dodge();  // whoever made room for others has another look
    if (back || door >= 0) {  // to the door in the wall, and then down the middle
        const Cut& c = t.cuts[back ? k.at.cut : door];
        if (wide) { if (!nearest || nearest >= FAR) aim = clampf(nearest ? own * .7f + lane * .3f : aim, 170 - road.half, road.half - 170); }
        else if (back || road.half <= c.half + 1) aim = 0;
        else if (Race::distance(t, k.at.s, c.from) < (c.route ? 2600 : 1700) && Race::distance(t, k.at.s, c.from) > 0) aim = c.side * (road.half - c.half - 100);
    }
    const float rim = road.half - (road.flags & (TF_OPEN_L | TF_OPEN_R) ? (back ? 170 : 330) : 120);
    // A slide runs wide of its line, so it keeps well clear of sludge on the inside
    to = cutting ? aim : clampf(aim, in.outL > 100 && !back ? -road.half * .3f : -rim, in.outR > 100 && !back ? road.half * .3f : rim);

    // Whether the road ahead wants a drift
    float bend = 0;
    for (float d : {250.f, 550.f, 850.f, 1150.f}) bend += way(d).bend * .25f;
    const float now = way(200).bend;
    if (open || cutting) drifting = false;
    else if (!drifting) drifting = k.onGround && speed > 900 && fabsf(bend) > 1 / (4200.f * nature.slide) && now * bend > 0 && !(road.flags & TF_GAP) && k.spin <= 0;
    else if (fabsf(bend) < 1 / (6500.f * nature.slide) || (k.drift && bend * k.drift < 0) || k.spin > 0) drifting = false;
    // And whether there is room for boost
    // The last lap is no time to save
    const float use = (skill == 0 ? 55 : skill == 1 ? 35 : 22) * (self.lap >= LAPS ? fminf(1, nature.thrift) : nature.thrift);
    const bool gap = way(700).flags & TF_GAP || way(0).flags & TF_GAP;
    if (cutting || (k.rough && k.boost > 3)) { boosting = k.boost > 1; return; }
    if (!boosting) boosting = (k.boost > use && (!open || fabsf(bend) < 1 / 8000.f) && fabsf(bend) < 1 / 3500.f && k.onGround && k.free <= 0) || (gap && k.boost > 5);
    else if (k.boost <= 1 || (fabsf(bend) > 1 / 2000.f && !gap)) boosting = false;
}

void Bot::act(const Race& r, int me, KartInput& out) {
    const Track& t = r.track;
    const Kart& k = physics::kart(me);
    const Racer& self = r.racer[me];
    const float speed = len(k.vel), reach = 330 + speed * .27f;
    auto way = [&](float d) { return t.road(k.at, d, door); };
    const Sample road = way(reach);
    const V3 d = t.surface(road, to) - k.pos, go = speed > 300 ? k.vel : k.rot.f;
    const float x = dot(d, k.rot.f), y = dot(d, k.rot.r);
    out.throttle = 1;
    out.steer = clampf(atan2f(y, x) * 3, -1, 1);
    if (k.at.lat != k.at.lat) return;
    // Pointing the wrong way after a spin
    if (dot(k.rot.f, road.f) < -.2f && speed < 500) out.steer = y > 0 ? 1 : -1;
    if (drifting) {
        if (k.drift) {
            // The arc that passes through the point ahead
            const V3 u = k.rot.u, f = norm(go - u * dot(go, u)), side = cross(u, f);
            const float need = 2 * dot(d, side) / dot(d, d) * k.drift;
            out.steer = driftStick(need / driftBite(k.driftTime)) * k.drift;
            out.hop = true;
            if (need < -1 / 2500.f) { out.hop = false; drifting = false; }
        } else {
            out.hop = true;
            const float bend = way(500).bend;
            out.steer = bend > 0 ? 1.f : -1.f;
            hopAt += TICK_DT;
            if (hopAt > 1) { drifting = out.hop = false; hopAt = 0; }
        }
    } else hopAt = 0;
    // A trick off a lip
    if (!k.onGround && k.air > .04f && k.air < .1f && k.trick <= 0 && skill > 0 && (me * 7 + int(k.at.s / 900) + self.lap) % 10 < 6.5f * nature.nerve) out.hop = true;
    // And another one out of that, if there is time
    if (!k.onGround) {
        const int mood = me * 5 + k.moves * 3 + self.lap;
        if (k.air < .15f || k.trick > RECAST * 1.6f) out.pitch = float(mood % 3 - 1);
        if (k.trick > RECAST * 1.6f && k.land > ROOM + .15f && k.casts < 1 + mood % 3 && skill > 0) out.hop = !hopHeld;
    }
    hopHeld = out.hop;
    out.boost = boosting && k.free <= 0;
    if (!r.running) return;

    if (self.item == IT_NONE || itemWait > 0 || !k.onGround) return;
    float ahead = 1e9f, behind = 1e9f;
    for (int i = 0; i < r.cars; i++) {
        if (i == me) continue;
        const float g = Race::distance(t, k.at.s, physics::kart(i).at.s);
        if (g > 0) ahead = fminf(ahead, g + fabsf(physics::kart(i).at.lat - k.at.lat) * 3); else behind = fminf(behind, -g);
    }
    const bool straight = fabsf(road.bend) < 1 / 4000.f;
    switch (self.item) {
    case IT_DISC:
        if (ahead < 2600 * nature.spite || itemWait < -8) out.item = true;
        else if (behind < 900 * nature.spite) { out.item = true; out.aim = -1; }
        break;
    case IT_SEEKER:
        if (ahead < 5000 || itemWait < -5) out.item = true;
        else if (self.place == 0 && behind < 1000 * nature.spite) { out.item = true; out.aim = -1; }
        break;
    case IT_GLITCH:
        if (behind < 1600 * nature.spite || itemWait < -6) out.item = true;
        else if (ahead > 900 && ahead < 1900 && nature.spite > 1.1f) { out.item = true; out.aim = 1; }
        break;
    case IT_WALL: out.item = behind < 1600 * nature.spite || itemWait < -6; break;
    case IT_SURGE: out.item = straight && k.free <= 0 && (nature.thrift < 1.2f || k.boost < 40 || itemWait < -5); break;
    case IT_SHIELD: out.item = self.warn > .2f || itemWait < -3 * nature.thrift; break;
    default: out.item = straight || itemWait < -4; break;
    }
    if (out.item) itemWait = (.5f + frand()) / nature.spite;
}
