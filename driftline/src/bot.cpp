#include "race.h"

static constexpr Craft PLAIN;
static constexpr Craft LEARNED{497, .36f, 3.98f, 402, .42f, 7350, 14832, 277, .44f, .74f, 4.98f, 17.99f, 3714, 3221, 128};

Craft Bot::craft() const {
    Craft c;
    constexpr int N = sizeof(Craft) / 4;
    const float w = pure ? 1 : wit();
    for (int i = 0; i < N; i++) ((float*)&c)[i] = lerpf(((const float*)&PLAIN)[i], ((const float*)&LEARNED)[i], w);
    return c;
}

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
    const float DT = TICK_DT * THINK;
    const Craft C = craft();
    if ((laneFor -= DT) < 0) { laneFor = 2 + frand() * 4; lane = (frand() * 2 - 1) * 260; }
    if (lapSeen != self.lap) {  // a new lap, and another way round it
        lapSeen = self.lap;
        dare = frand() < nature.dare * (skill == 0 ? .4f : 1);
        side = around(((me * 5 + self.lap * 3) % 8 - 3.5f) * .19f, .1f);  // its own strip of the road, from edge to edge, as a share of the width
        sway = 90 + frand() * 200;
        waves = 3 + int(frand() * 5);
        phase = frand() * 6.28f;
    }
    if (pure) lane = side = sway = 0;
    itemWait -= DT;
    if ((grudge -= DT) <= 0) foe = -1;
    // Somebody who has a player in the mirror for long gets nervous, unless they are good, and leaves the door open
    bool chased = false;
    for (int i = 0; i < r.cars; i++) if (r.racer[i].human && i != me) { const float d = Race::distance(t, physics::kart(i).at.s, k.at.s); chased |= d > 0 && d < 900; }
    pressed = chased ? pressed + DT : 0;
    spell = sinf(r.clock * 2 * float(M_PI) / (41 + 5 * (me % 4)) + me * 2.4f);
    if (pressed > (spell < -.5f ? 1.5f : 2.5f) && grade < G_ACE) {
        pressed = grade == G_RIVAL ? -4 : 0;
        if (frand() < (grade == G_RIVAL ? .35f : .6f)) { laneFor = 1.6f; lane = (k.at.lat > 0 ? 1.f : -1.f) * around(430, 80); }
    }
    // The player it keeps company: how far ahead they are, and whether the two are side by side
    const Kart* pal = mate >= 0 && mate < r.cars && mate != me && !r.racer[mate].done && physics::kart(mate).gone <= 0 && physics::kart(mate).at.cut == k.at.cut ? &physics::kart(mate) : nullptr;
    const float ahead = pal ? Race::distance(t, k.at.s, pal->at.s) : 1e9f;
    arm(r, me, fabsf(t.road(k.at, 700, door).bend) < 1 / 4000.f);

    door = -1;
    // A route is as good as the road, so everybody takes one now and then. A backdoor is for those who dare
    if (k.at.cut < 0)
        for (size_t c = 0; c < t.cuts.size(); c++) { if (!t.cuts[c].open(r.phase) || (only > -2 && only != int(c))) continue; const float d = Race::distance(t, k.at.s, t.cuts[c].from); if (d > -350 && d < 3200 && (only == int(c) || (t.cuts[c].route ? ((r.packs ? pack * 3 + self.lap * 5 : me * 7 + self.lap * 5) + int(c) * 3 + r.odd) % 10 < 5 : r.packs ? skill > 0 && (pack * 7 + self.lap * 3 + int(c) + r.odd) % 10 < (pack ? 3 : 4) : dare))) door = int(c); }
    const bool back = k.at.cut >= 0, wide = back && t.cuts[k.at.cut].route;
    auto way = [&](float d) { return t.road(k.at, d, door); };
    const float reach = C.aimed + speed * C.aimedBy;
    const Sample road = way(reach);
    // Its own version of the line. In a bend it keeps closer to it, since there the line is worth the most
    const float loose = (1 - clampf(fabsf(road.bend) * 900, 0, .45f)) * lerpf(1, .5f, wit()), own = side * road.half;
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
            const float d = t.ahead(k.at, f.way, f.s), at = f.here(r.clock + fmaxf(d, 0) / fmaxf(speed, 500) / tempo, r.phase);
            if (f.kind == FT_KICK ? d < 150 || d > 1100 || (me + int(f.s)) % 3 : f.kind == FT_RAMP || f.kind == FT_SLUDGE || f.there(r.phase) < .9f || (f.kind == FT_BELT && f.run(r.phase) < 0) || (f.kind == FT_CHARGE && k.boost > 45 + 20 * nature.greed) || d < (f.kind == FT_DASH ? 150 : -f.len) || d > (f.kind == FT_DASH ? fminf(nearest, 1500) : nearest) || fabsf(at - k.at.lat) > fmaxf(d, 60) * .36f * fminf(1, .55f + .4f * nature.greed)) continue;
            nearest = d;
            aim = clampf(aim, at - f.w * .7f, at + f.w * .7f);
        }
        if (self.spare == IT_NONE && self.roll <= 0) {
            float best = 1e9f;
            for (size_t c = 0; c < t.cubes.size(); c++) {
                const float d = t.ahead(k.at, t.cubes[c].way, t.cubes[c].way >= 0 ? along(t.cubes[c]) : t.cubes[c].s);
                if (d < 120 || d > 1500 || r.cubeWait[c] * tempo > d / fmaxf(speed, 400)) continue;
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
                if (d < 160 || d > best || r.dataWait[c] * tempo > d / fmaxf(speed, 400)) continue;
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
            else if (fabsf(d) < 130 && fabsf(off) > 90 && fabsf(off) < 330 && (nature.spite > 1.3f || i == foe) && o.safe <= 0 && k.data >= o.data && r.calm[i] <= 0) aim = o.at.lat;
        }
    // A duel. Behind them it sits in their slipstream, then pulls out to whichever side the next bend makes the short one. Just
    // passed, it cuts back underneath at once. Side by side it leaves them room
    if (pal && !open && !back && door < 0 && k.spin <= 0) {
        const float gap = pal->at.lat - k.at.lat;
        if (fabsf(ahead) < 260) { if (fabsf(aim - pal->at.lat) < 230 && mate != foe) aim = pal->at.lat + (gap > 0 ? -230.f : 230.f); }
        else if (ahead > 0 && ahead < (chase > 0 ? 1100.f : 620.f)) {
            const float next = way(900 + speed * .5f).bend, in = fabsf(next) > 1 / 9000.f ? copysignf(1, next) : gap > 0 ? -1.f : 1.f;
            const float go = pal->at.lat + in * 300;
            if (fabsf(go) < road.half - 120) aim = lerpf(aim, go, chase > 0 ? .9f : .6f);
        } else if (ahead > 0 && ahead < 1900 && fabsf(gap) < 500 && self.draft < 1.2f) aim = lerpf(aim, pal->at.lat, .7f);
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
    const float care = (skill == 0 ? .6f : skill == 1 ? .85f : 1.3f) / nature.nerve;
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
            if ((!z.rides() && z.kind != HZ_ROTOR) || z.kind == HZ_FLAP || z.way >= 0) continue;  // the last one is as good as road
            const float d = Race::distance(t, k.at.s, z.s);
            if (z.rides()) {  // the traffic: pass it on the side with more room, or up the ramp if that is straight ahead
                if (r.first.size() <= n || fabsf(Race::distance(t, k.at.s, r.traffic[r.first[n]].s)) > 5000) continue;
                const float moves = platform(z.kind) ? 0 : z.period, go = dot(k.vel, t.sample[k.at.i].f) - moves, half = platform(z.kind) ? DECKS[z.deck()].w : z.w;
                const bool ramp = z.carries() || z.look == LK_STRIDER;
                for (int part = 0; part < z.parts(); part++) {
                    Race::Danger o = r.traffic[r.first[n] + part];
                    if (platform(z.kind)) o = r.danger(z, r.clock + fmaxf(d, 0) / fmaxf(speed, 500) / tempo);
                    else if (dot(o.pos - t.surface(t.at(o.s), o.lat), t.at(o.s).u) > 150) continue;  // it flies over whatever is there
                    const float far = Race::distance(t, k.at.s, o.s);
                    if (o.h <= .05f || far < -z.len - 60 || far > z.len + clampf(go * 1.5f * (.6f + .4f * care), 500, 3600) || fabsf(aim - o.lat) > half + 165) continue;
                    if (ramp && (k.at.up > 40 || fabsf(k.at.lat - o.lat) < (far < z.len + 250 ? 150.f : 110.f)) && speed > moves + 150) { aim = clampf(aim, o.lat - 90, o.lat + 90); continue; }
                    const bool right = fabsf(k.at.lat - o.lat) > 60 ? k.at.lat > o.lat : o.lat < 0;
                    aim = o.lat + (right ? 1.f : -1.f) * (half + 215);
                    if (fabsf(aim) > road.half - 90) aim = o.lat - (right ? 1.f : -1.f) * (half + 175);
                }
                continue;
            }
            if (z.kind == HZ_ROTOR) {  // the way through that needs the least steering, by where the arms will be
                if (d < -z.w * .6f || d > (900 + z.w) * (care + .4f) || skill == 0 && (me + self.lap + int(n)) % 3 == 0) continue;
                const float rate = 2 * float(M_PI) / z.period, on = fmaxf(speed, 700) * tempo;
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
    if (!cutting && door < 0) { to = aim; weave(r, me, road.half - (open ? 330 : C.clear)); aim = to; }
    for (size_t n = 0; n < t.hazards.size(); n++) {
        const Hazard& z = t.hazards[n];
        if (z.rides() || z.kind == HZ_ROTOR || z.kind == HZ_RING || z.way != k.at.cut || r.there(z) < .4f) continue;  // see dodge
        const float d = t.ahead(k.at, z.way, z.s);
        if (d < (z.kind == HZ_CORRUPT ? -z.len : 0) || d > 1700) continue;
        const float eta = fmaxf(d, 0) / fmaxf(speed, 500) / tempo;  // on the race clock
        const Race::Danger o = r.danger(z, r.clock + eta);
        switch (z.kind) {
        case HZ_PRESS: if (o.h > .75f && r.danger(z, r.clock + eta + .25f).h > .75f) break;             avoid(o.s, o.lat, z.w + 170, 1700); break;
        case HZ_HAMMER: if (o.h < 330) avoid(o.s, o.lat, 350, 1500); break;
        case HZ_DIE: avoid(o.s, o.lat, z.len + 200, 1700); break;
        case HZ_BALL: if (o.h < z.len + 170) avoid(o.s, o.lat, z.len + 180, 1500); break;
        case HZ_WIPER: {  // where the arms will be up
            const float turns = (r.clock + eta + z.phase) * 2 * float(M_PI) / z.period, c = cosf(turns), s = sinf(turns);
            float best = 1e9f, to = aim;
            for (float l = -road.half + 130; l <= road.half - 130; l += 110) {
                const float y = l - z.lat, x = 40;  // across, and up
                if (y * y < (z.w + 60) * (z.w + 60) && Hazard::arm(y * c - x * s, x * c + y * s) < Hazard::ARM + 90) continue;
                if (fabsf(l - aim) < best) { best = fabsf(l - aim); to = l; }
            }
            if (d > 40 && d < 1500 * care) aim = to;
            break;
        }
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
    for (int i = 0; i < r.cars; i++) {
        if (i == me) continue;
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
    // The wall is missing where another way begins or ends, and the corner between the two is no place to be
    if (!back && door < 0)
        for (float d = 0; d < 1500; d += 300) {
            const uint8_t f = way(d).flags;
            if (f & TF_DOOR_L) aim = fmaxf(aim, 420 - road.half);
            if (f & TF_DOOR_R) aim = fminf(aim, road.half - 420);
        }
    const float rim = road.half - (road.flags & (TF_OPEN_L | TF_OPEN_R) ? (back ? 170 : 330) : C.clear);
    // A slide runs wide of its line, so it keeps well clear of sludge on the inside
    planned = road.line;
    to = cutting ? aim : clampf(aim, in.outL > 100 && !back ? -road.half * .3f : -rim, in.outR > 100 && !back ? road.half * .3f : rim);

    // Whether the road ahead wants a drift
    float bend = 0;
    for (float d : {250.f, 550.f, 850.f, 1150.f}) bend += way(d).bend * .25f;
    const float held_ = k.driftTime / tempo;
    if (open || cutting || k.spin > 0 || speed < 700) drifting = false;
    else if (!k.drift) {
        if (!drifting && k.onGround && speed > 900 && !(road.flags & TF_GAP) && fabsf(bend) > 1 / (C.into * nature.slide)) {
            const float most = (DRIFT_PAYS + C.sure) * tempo;
            drifting = slide(r, me, bend > 0 ? 1 : -1, most) >= most;
            slideTo = bend > 0 ? 1 : -1;
        }
    } else {
        const bool pays = held_ >= DRIFT_PAYS;
        const float left = slide(r, me, k.drift, .9f * tempo) / tempo;
        drifting = left > C.quit && !(pays && (held_ > C.chain || bend * k.drift < 1 / (C.outOf * nature.slide)));
    }
    // And whether there is room for boost
    // The last lap is no time to save
    const float use = (skill == 0 ? 55 : skill == 1 ? 35 : C.spend) * (self.lap >= LAPS ? fminf(1, nature.thrift) : nature.thrift) * (chase > 0 ? .4f : spell > .7f ? .7f : 1);
    const bool gap = way(700).flags & TF_GAP || way(0).flags & TF_GAP;
    if (cutting || (k.rough && k.boost > 3)) { boosting = k.boost > 1; return; }
    if (held < -.05f && !gap) { boosting = false; return; }  // it waits for the others
    if (!boosting) boosting = (k.boost > use && (!open || fabsf(bend) < 1 / 8000.f) && fabsf(bend) < 1 / C.straight && k.onGround && k.free <= 0) || (gap && k.boost > 5);
    else if (k.boost <= 1 || (fabsf(bend) > 1 / C.tight && !gap)) boosting = false;
}

// Drives a drift ahead of time, on paper: from here on, or from its beginning, by the same rules as the real one. For how
// many seconds of the engine's clock, up to `most`, it stays on the road
float Bot::slide(const Race& r, int me, int side, float most) const {
    constexpr float STEP = .12f;
    const Track& t = r.track;
    const Kart& k = physics::kart(me);
    const Craft C = craft();
    Sample here = t.road(k.at, 0, door);
    const float v = fmaxf(len(k.vel), 900), grip = STATS[k.body].grip, reach = C.reach + v * C.reachBy;
    float lat = k.at.lat, turned = asinf(clampf(dot(k.vel, here.r) / v, -1, 1)), arc = k.drift ? k.arc : 0, time = k.drift ? k.driftTime : 0, d = 0;
    for (float s = 0; s < most; s += STEP) {
        const Sample to = t.road(k.at, d + reach, door);
        // The same steering as in act: the arc through the place it wants to be at
        const float x = dot(to.pos - here.pos, here.f), y = dot(to.pos - here.pos, here.r) + dot(to.r, here.r) * clampf(to.line + (this->to - planned) * .5f, C.spare - to.half, to.half - C.spare) - lat;
        const float c = cosf(turned), n = sinf(turned), need = 2 * (y * c - x * n) / fmaxf(x * x + y * y, 1) * side;
        const float bite = driftBite(time);
        arc += (driftArc(driftStick(need / bite)) * bite * grip - arc) * fminf(1, STEP * 7 * bite);
        time += STEP;
        turned += arc * side * v * STEP;
        d += v * cosf(turned) * STEP;
        lat += v * sinf(turned) * STEP;
        const Sample next = t.road(k.at, d, door);
        turned -= asinf(clampf(dot(cross(here.f, next.f), here.u), -1, 1));
        here = next;
        const float edge = C.spare + (next.flags & (lat < 0 ? TF_OPEN_L : TF_OPEN_R) ? 180 : 0);
        if (next.flags & TF_GAP || (fabsf(lat) > next.half - edge && lat * sinf(turned) > 0) || fabsf(turned) > .9f) return s;
    }
    return most;
}

void Bot::act(const Race& r, int me, KartInput& out) {
    const Track& t = r.track;
    const Kart& k = physics::kart(me);
    const Racer& self = r.racer[me];
    const Craft C = craft();
    const float speed = len(k.vel), reach = C.reach + speed * C.reachBy;
    auto way = [&](float d) { return t.road(k.at, d, door); };
    const Sample road = way(reach);
    const V3 d = t.surface(road, to) - k.pos, go = speed > 300 ? k.vel : k.rot.f;
    const float x = dot(d, k.rot.f), y = dot(d, k.rot.r);
    out.throttle = 1;
    out.steer = clampf(atan2f(y, x) * C.turn, -1, 1);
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
        } else {
            out.hop = true;
            out.steer = slideTo;
            hopAt += TICK_DT;
            if (hopAt > 1) { drifting = out.hop = false; hopAt = 0; }
        }
    } else hopAt = 0;
    if (k.onGround && !k.drift && !out.hop) out.steer *= calm(speed);
    // Nose against a corner: back out of it, and turn away
    if (r.running && k.onGround && k.spin <= 0 && k.slow <= 0 && speed < 250) stuck += TICK_DT; else if (speed > 500) { stuck = 0; if (speed > 900) tries = 0; }
    if (stuck > 1.2f) { stuck = 0; backing = .8f; tries++; }
    if (backing > 0) { backing -= TICK_DT; out.throttle = -1; out.steer = -out.steer; out.hop = false; drifting = boosting = false; }
    // A trick off a lip
    if (!k.onGround && k.air > .04f && k.air < .1f && k.trick <= 0 && skill > 0 && (me * 7 + int(k.at.s / 900) + self.lap) % 10 < lerpf(5.5f, 8.5f, wit()) * nature.nerve) out.hop = true;
    // And another one out of that, if there is time
    if (!k.onGround) {
        const int mood = me * 5 + k.moves * 3 + self.lap;
        if (k.air < .15f || k.trick > RECAST * 1.2f) out.pitch = float(mood % 3 - 1);
        if (k.trick > RECAST * 1.2f && k.land > ROOM + .15f && k.casts < 1 + mood % 3 && skill > 0) out.hop = !hopHeld;
    }
    hopHeld = out.hop;
    out.boost = boosting && k.free <= 0;
    out.item = fire && r.running;
    out.aim = fireAim;
    fire = false;
}

// Past whoever is ahead, and out of the way of what comes flying. Every strip of the road has a price: how far it is from
// where the car wants to be, and how much stands in it by the time it gets there. The cheapest one wins
void Bot::weave(const Race& r, int me, float half) {
    const Track& t = r.track;
    const Kart& k = physics::kart(me);
    const V3 along = t.sample[k.at.i].f, across = t.sample[k.at.i].r;
    const float go = dot(k.vel, along), sees = skill == 0 ? .8f : skill == 1 ? 1.2f : 1.6f;  // seconds
    struct { float lat, wide, price; } in[MAX_CARS + MAX_SHOTS + 24];
    int n = 0;
    for (int i = 0; i < r.cars; i++) {
        const Kart& o = physics::kart(i);
        if (i == me || o.gone > 0 || o.ride > 0 || o.at.cut != k.at.cut) continue;
        const float d = t.ahead(k.at, k.at.cut, k.at.cut < 0 ? o.at.s : o.at.d);
        if (d < -160 || d > 2400) continue;
        const float closing = go - dot(o.vel, along), when = d < 220 ? 0 : closing > 30 ? (d - 160) / closing : 9;
        if (when > sees) continue;
        const float at = o.at.lat + clampf(dot(o.vel, across) * fminf(when, .5f), -200, 200);
        in[n++] = {at, d < 130 ? 165.f : 190.f, 4 - 2 * when / sees};
    }
    if (skill > 0) for (const Shot& q : r.shots) {
        if ((q.kind != IT_DISC && !(q.kind == IT_SEEKER && q.vs < 0)) || q.owner == me || q.way != k.at.cut) continue;
        if ((q.owner * 5 + me * 3 + int(fabsf(q.vlat))) % 10 >= 2 + 3 * skill) continue;  // not everybody looks in the mirror
        const float d = -r.gap(q, k), closing = go - q.vs, when = closing * d > 0 ? d / closing : 9;
        if (when > .9f) continue;
        float at = q.lat + q.vlat * when;
        const float wall = half + 60;
        if (at > wall) at = 2 * wall - at; else if (at < -wall) at = -2 * wall - at;  // off the wall and back
        in[n++] = {at, 190, 3};
    }
    // The city's machines count too, so that nobody passes a car straight into a lorry
    if (wit() > .4f && k.at.cut < 0) for (size_t h = 0; h < t.hazards.size(); h++) {
        const Hazard& z = t.hazards[h];
        if (z.kind != HZ_TANKER || r.first.size() <= h || z.look == LK_STRIDER) continue;
        for (int part = 0; part < z.parts() && n < MAX_CARS + MAX_SHOTS + 24; part++) {
            const Race::Danger& o = r.traffic[r.first[h] + part];
            const float d = Race::distance(t, k.at.s, o.s), closing = go - z.period;
            if (d < -z.len - 80 || d > 5200 || o.air > 150) continue;
            const float when = d < z.len + 200 ? 0 : closing > 30 ? (d - z.len - 160) / closing : 9;
            if (when > sees * 1.2f || (z.carries() && fabsf(k.at.lat - o.lat) < 150)) continue;
            in[n++] = {o.lat, z.w + 240, when < .5f ? 4.f : 3.f};
        }
    }
    // Whoever is about to come past finds the door shut. One move each time, only on a straight, and never into somebody beside it
    if ((guarding -= TICK_DT * THINK) <= 0 && guarding < -5 && grade >= G_RIVAL && fabsf(t.road(k.at, 900, door).bend) < 1 / 5000.f)
        for (int i = 0; i < r.cars; i++) {
            const Kart& o = physics::kart(i);
            const float d = Race::distance(t, o.at.s, k.at.s);
            if (i == me || o.at.cut != k.at.cut || d < 260 || d > 900 || dot(o.vel, along) < go + 60) continue;
            if (int(frand() * 100) < (spell > .5f ? 75 : 50) * nature.spite) { guarding = 1.3f; guardAt = clampf(o.at.lat, k.at.lat - 260, k.at.lat + 260); } else guarding = 0;
            break;
        }
    if (guarding > 0) {
        bool beside = false;
        for (int i = 0; i < r.cars; i++) beside |= i != me && fabsf(Race::distance(t, physics::kart(i).at.s, k.at.s)) < 230 && fabsf(physics::kart(i).at.lat - k.at.lat) < 420;
        if (beside) guarding = 0; else to = clampf(guardAt, -half, half);
    }
    if (!n) { passing = false; return; }
    const float want = to;
    float best = 1e9f;
    // Inside the next bend is where a pass comes off
    const float turnsTo = wit() * clampf(t.road(k.at, 500 + go * .5f, door).bend * 700, -.25f, .25f);
    for (int j = -9; j <= 9; j++) {
        const float l = clampf(want + j * 100.f, -half, half);
        float price = -l * turnsTo + fabsf(l - want) * .4f + fabsf(l - k.at.lat) * .5f - (passing && fabsf(l - past) < 90 ? 60 : 0);
        for (int i = 0; i < n; i++) {
            price += fmaxf(0, in[i].wide - fabsf(l - in[i].lat)) * in[i].price;
            // Nor through somebody to get there
            if (in[i].price > 3.4f && (l - in[i].lat) * (k.at.lat - in[i].lat) < 0) price += 150;
        }
        if (price < best) { best = price; to = l; }
    }
    passing = fabsf(to - want) > 60;
    past = to;
}

// When to use what it holds
void Bot::arm(const Race& r, int me, bool straight) {
    const Track& t = r.track;
    const Kart& k = physics::kart(me);
    const Racer& self = r.racer[me];
    fire = false;
    fireAim = 0;
    if (!r.running || self.item == IT_NONE || !k.onGround || k.spin > 0) return;
    // Something is on its way here. Whatever lies behind the car stops it, and so does a shield
    if (skill > 0 && self.warn > (skill > 1 ? .5f : .7f) && (self.item == IT_SHIELD || self.item == IT_GLITCH || self.item == IT_DISC || self.item == IT_SEEKER || self.item == IT_CLOCK)) {
        for (const Shot& q : r.shots) {
            if (q.target != me || q.kind == IT_NONE || (q.kind == IT_PURGE && self.item != IT_SHIELD && self.item != IT_CLOCK)) continue;
            const float d = r.gap(q, k);
            if (d < 250 || d > 1100) continue;
            fire = true;
            fireAim = -1;
        }
        if (fire) { itemWait = .5f + frand(); return; }
    }
    if (itemWait > 0) return;
    float ahead = 1e9f, behind = 1e9f;
    int who = -1;
    for (int i = 0; i < r.cars; i++) {
        if (i == me) continue;
        const Kart& o = physics::kart(i);
        const float g = Race::distance(t, k.at.s, o.at.s);
        // Whoever has a debt to pay looks nearer
        if (g > 0) { const float x = (g + fabsf(o.at.lat - k.at.lat) * 3) * (i == foe ? .6f : 1); if (x < ahead) ahead = x, who = i; } else behind = fminf(behind, -g * (i == foe ? .6f : 1));
    }
    const float hate = nature.spite * (foe >= 0 ? 1.3f : 1);
    const bool sharp = skill > 0 && grade > G_BEGINNER;  // looks before it throws
    // Whether a disc that leaves now, one way or the other, would meet somebody. It is followed along the road, off the walls and all
    const Sample here = t.road(k.at);
    auto meets = [&](bool back) {
        const float go = fmaxf(0, dot(k.vel, here.f)), slant = go > 100 ? dot(k.rot.f, here.r) : 0, vs = back ? -2600 : fmaxf(3300, go + 1300), wall = fmaxf(120, here.half - 60);
        for (int i = 0; i < r.cars; i++) {
            const Kart& o = physics::kart(i);
            const Racer& q = r.racer[i];
            if (i == me || q.done || o.at.cut != k.at.cut || o.gone > 0 || o.ride > 0 || o.safe > .3f || o.charge > 0 || q.shield > 0 || r.calm[i] > 0) continue;
            const float d = t.ahead(k.at, k.at.cut, k.at.cut < 0 ? o.at.s : o.at.d), closing = vs - dot(o.vel, t.sample[o.at.i].f), when = d / closing;
            if (d * vs < 0 || when < .06f || when > (grade == G_ACE ? 1.7f : 1.1f)) continue;
            float lat = k.at.lat + slant * vs * when;  // folded back at every wall
            for (int n = 0; n < 4 && fabsf(lat) > wall; n++) lat = (lat > 0 ? 2 : -2) * wall - lat;
            if (fabsf(lat - o.at.lat - clampf(dot(o.vel, t.sample[o.at.i].r) * fminf(when, .5f), -200, 200)) < 85) return true;
        }
        return false;
    };
    // Somebody close behind, and about to come the same way
    bool tail = false;
    for (int i = 0; i < r.cars; i++) if (i != me && !r.racer[i].done && r.calm[i] <= 0) {
        const Kart& o = physics::kart(i);
        const float d = Race::distance(t, o.at.s, k.at.s);
        tail |= d > 200 && d < 1500 && fabsf(o.at.lat - k.at.lat) < 190 && o.at.cut == k.at.cut && o.charge <= 0;
    }
    // A player who was hit a moment ago is left alone for a while
    const bool spare = who >= 0 && r.calm[who] > 0;
    // The good ones in front keep something in hand for whatever comes after them
    const bool guard = sharp && skill > 1 && self.place < 4 && self.spare == IT_NONE && itemWait > -14;
    const bool full = self.spare != IT_NONE;  // it could not take another one
    if (sharp) switch (self.item) {
    case IT_DISC:
        if (meets(false)) fire = true;
        else if (meets(true)) { fire = true; fireAim = -1; }
        else fire = full && itemWait < -9;
        break;
    case IT_SEEKER: {
        const int prey = self.place > 0 ? r.order[self.place - 1] : -1;
        const Kart* o = prey >= 0 ? &physics::kart(prey) : nullptr;
        const float d = o ? Race::distance(t, k.at.s, o->at.s) : 0;
        if (o && r.calm[prey] <= 0 && r.racer[prey].shield <= 0 && o->safe <= .5f && o->charge <= 0 && o->ride <= 0 && o->gone <= 0 && d > 250 && d < 5000 && !(guard && d > 2500)) fire = true;
        else if (!o && tail && !guard) { fire = true; fireAim = -1; }
        else fire = full && itemWait < -9 && o;
        break;
    }
    // Something in the way of whoever follows, and not of nobody
    case IT_GLITCH: fire = guard ? behind < 700 && tail : tail || itemWait < (full ? -5 : -14); break;
    case IT_WALL: fire = (tail && behind < 1100) || itemWait < (full ? -5 : -14); break;
    case IT_SURGE: fire = k.free <= 0 && !k.drift && (len(k.vel) < 900 || (chase > 0 && straight) || (straight && (k.boost < 45 || full || itemWait < -4))); break;
    // It lasts twelve seconds, so it is worth the most when something is already on its way
    case IT_SHIELD: fire = self.warn > .15f || (full && behind < 2500 && itemWait < -3) || itemWait < -16; break;
    case IT_EMP: fire = self.place * 3 >= r.cars || (self.place > 0 && ahead > 4000) || itemWait < -8; break;
    case IT_PURGE: fire = self.place > 0 && ((r.calm[r.order[0]] <= 0 && r.racer[r.order[0]].shield <= 0) || itemWait < -12) && Race::distance(t, k.at.s, physics::kart(r.order[0]).at.s) > 700; break;
    case IT_CLOCK: fire = self.warn > .3f || k.virus > 0 || k.slow > 0 || straight || itemWait < -4; break;  // nothing can hurt it for a while
    default: fire = straight || itemWait < -4; break;
    }
    else switch (self.item) {
    case IT_DISC:
        if (!spare && (ahead < 2600 * hate || itemWait < -8) && !(guard && ahead > 1200)) fire = true;
        else if (behind < 900 * hate) { fire = true; fireAim = -1; }
        break;
    case IT_SEEKER:
        if (self.place > 0 && r.calm[r.order[self.place - 1]] <= 0 && (ahead < 5000 || itemWait < -5)) fire = true;
        else if (self.place == 0 && !guard && behind < 1000 * hate) { fire = true; fireAim = -1; }
        break;
    case IT_GLITCH:
        if (!guard && (behind < 1600 * hate || itemWait < -6)) fire = true;
        else if (guard && behind < 600) fire = true;
        else if (!spare && ahead > 900 && ahead < 1900 && hate > 1.1f) { fire = true; fireAim = 1; }
        break;
    case IT_WALL: fire = behind < 1600 * hate || itemWait < -6; break;
    // Best when it is slow, or on a straight
    case IT_SURGE: fire = k.free <= 0 && (len(k.vel) < 900 || (straight && (nature.thrift < 1.2f || k.boost < 40 || itemWait < -5))); break;
    case IT_SHIELD: fire = self.warn > .2f || itemWait < -3 * nature.thrift; break;
    // These are for whoever has somebody to catch
    case IT_EMP: fire = self.place * 3 >= r.cars || itemWait < -5; break;
    case IT_PURGE: fire = self.place > 0 && (r.calm[r.order[0]] <= 0 || itemWait < -12) && Race::distance(t, k.at.s, physics::kart(r.order[0]).at.s) > 700; break;
    default: fire = straight || itemWait < -4; break;
    }
    if (fire) itemWait = (.5f + frand()) / nature.spite;
}
