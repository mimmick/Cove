#include "race.h"
#include <algorithm>

const ItemInfo ITEMS[IT_COUNT] = {
    {"", "", 0xffffff},
    {"Data Disc", "Flies ahead and ricochets off the walls", 0x2fb4ff},
    {"Tracer", "Locks on to the car in front and runs it down", 0xff5a1f},
    {"Malware", "Drops a bug on the road. Whoever hits it crashes", 0xff2fd0},
    {"Light Wall", "Leaves a wall of light behind you for a while", 0xffa81f},
    {"Cipher Shield", "Encrypts you against the next hit", 0x9dff2e},
    {"Packet Surge", "A burst of speed that costs no boost", 0xffd21f},
    {"DDoS", "Floods everyone else: slow, and no items or boost", 0xb79bff},
    {"Zero Day", "Hunts down whoever is in the lead", 0xb45aff},
    {"Overclock", "Top speed, and nothing can hurt you", 0xe9fbff},
    {"Uplink", "Rides a stream of light past the others", 0x22e6c8}};

namespace {
constexpr float CAR = 95;
const float& DT = TICK_DT;
constexpr float EVEN[3] = {.82f, .94f, .995f};  // how fast bots are, by difficulty
struct Odds { ItemKind kind; uint8_t count, at[5]; };  // for the first, then the next quarter, the middle, the back and the very last. Most of all it is speed
constexpr Odds ODDS[] = {{IT_DISC, 1, {72, 60, 39, 15, 0}},
                         {IT_DISC, 3, {9, 36, 42, 24, 6}},
                         {IT_SEEKER, 1, {0, 48, 48, 27, 6}},
                         {IT_SEEKER, 3, {0, 9, 30, 42, 30}},
                         {IT_GLITCH, 1, {90, 45, 24, 6, 0}},
                         {IT_GLITCH, 3, {24, 33, 27, 15, 0}},
                         {IT_WALL, 1, {36, 33, 24, 12, 0}},
                         {IT_SHIELD, 1, {69, 36, 24, 9, 0}},
                         {IT_SURGE, 1, {110, 90, 75, 60, 40}},
                         {IT_SURGE, 3, {20, 40, 55, 85, 110}},
                         {IT_EMP, 1, {0, 0, 1, 5, 6}},
                         {IT_PURGE, 1, {0, 0, 9, 18, 18}},
                         {IT_CLOCK, 1, {0, 0, 12, 45, 72}},
                         {IT_UPLINK, 1, {0, 0, 0, 9, 39}}};
}  // namespace

float Race::distance(const Track& t, float from, float to) {
    float d = to - from;
    if (d > t.length / 2) d -= t.length;
    if (d < -t.length / 2) d += t.length;
    return d;
}

void Race::start(int n, const uint8_t* bodies, const uint8_t* slots, const bool* human, int cls, int botSkill, bool timeTrial, uint32_t seed, bool same) {
    cars = n; speedClass = cls; skill = botSkill; trial = timeTrial;
    running = false;
    clock = -9;
    traffic.clear(); away.clear();
    phase = Turnover();
    ticks = 0;
    rng = seed | 1;
    mood = 0;
    for (int i = 0; i < MAX_CARS; i++) racer[i].human = i < n && human[i];
    if (!same) field();
    for (int i = 0; i < MAX_CARS; i++) {
        const int points = racer[i].points;
        racer[i] = Racer();
        racer[i].points = points;
        racer[i].human = i < n && human[i];
        racer[i].place = uint8_t(i < n ? slots[i] : i);
        walls[i] = LightWall();
        const Grade grade = bots[i].grade;
        bots[i] = Bot();
        bots[i].grade = grade;
        bots[i].rng = seed * 31 + i * 7919 + 1;
        bots[i].deal((i * 3 + seed / 7) % Bot::TEMPERS, botSkill);  // 3 and 8 share no factor: neighbours differ
        itemHeld[i] = false;
        asked[i] = 0;
        revs[i] = stall[i] = 0;
        nudge[i] = 5;
        calm[i] = honked[i] = 0;
        order[racer[i].place] = i;
        if (trial && i < n) { racer[i].item = IT_SURGE; racer[i].count = 3; }
    }
    split();
    meet(!same);
    for (Shot& s : shots) s = Shot();
    for (float& w : cubeWait) w = 0;
    for (float& w : dataWait) w = 0;
    for (float& w : lure) w = 0;
    toss.assign(track.hazards.size(), Toss());
    for (Drop& d : drops) d = Drop();
    physics::grid(track, n, bodies, slots, cls);
    physics::hold(true);
}

// Two of the bots are beginners and two are aces. The rest are half and half: a match for a good driver, and not quite.
// They are dealt out anew for every race, or for every cup, so that a name never tells how good somebody is.
void Race::field() {
    int who[MAX_CARS], n = 0;
    for (int i = 0; i < cars; i++) if (!racer[i].human) who[n++] = i;
    for (int i = n - 1; i > 0; i--) std::swap(who[i], who[rnd() % uint32_t(i + 1)]);
    const int ends = std::min(2, n / 4), rest = n - 2 * ends;
    for (int i = 0; i < n; i++) {
        Bot& b = bots[who[i]];
        b.grade = i < ends ? G_BEGINNER : i < 2 * ends ? G_ACE : i < 2 * ends + (rest + 1) / 2 ? G_RIVAL : G_FAIR;
    }
    // On Normal nobody is a beginner, and on Hard everybody is a rival at least and about half of them are aces
    if (skill > 0) for (int i = 0; i < n; i++) { Grade& g = bots[who[i]].grade; if (g == G_BEGINNER) g = G_FAIR; else if (skill > 1) g = g == G_FAIR ? G_RIVAL : i & 1 ? G_ACE : g; if (skill > 1 && g == G_FAIR) g = G_RIVAL; }
    // One or two of them are better, or worse, for a player who is
    const auto change = [&](Grade a, Grade b) { for (int i = 0; i < n; i++) if (bots[who[i]].grade == a) { bots[who[i]].grade = b; return; } };
    if (n > 4 && fit() > .4f) change(G_FAIR, G_RIVAL);
    if (n > 4 && fit() > .8f) change(G_RIVAL, G_ACE);
    if (n > 4 && fit() < -.4f) change(G_RIVAL, G_FAIR);
    if (n > 4 && fit() < -.8f) change(G_ACE, G_RIVAL);
}

void Race::split() {
    int who[MAX_CARS], n = 0;
    float good[MAX_CARS];
    for (int i = 0; i < cars; i++) if (!racer[i].human) { who[n++] = i; good[i] = bots[i].grade + float(rnd() % 100) * .013f; }
    std::sort(who, who + n, [&](int a, int b) { return good[a] > good[b]; });
    odd = int(rnd() % 10);
    packs = n < 5 || trial ? 0 : n > 8 && rnd() % 10 < 7 ? 3 : 2;
    for (Pack& p : pack) p = Pack();
    if (!packs) return;
    pack[0].size = packs == 3 ? 2 + int(rnd() % 3) : std::min(n / 2 - 1, 3 + int(rnd() % 3));
    pack[1].size = packs == 3 ? (n - pack[0].size) / 2 : n - pack[0].size;
    pack[2].size = n - pack[0].size - pack[1].size;
    for (int j = 1; j < packs; j++) pack[j].gap = 4 + float(rnd() % 100) * .025f;
    for (int i = 0; i < n; i++) bots[who[i]].pack = uint8_t(i < pack[0].size ? 0 : i < pack[0].size + pack[1].size ? 1 : 2);
}

void Race::herd() {
    float at[PACKS][MAX_CARS];
    int n[PACKS] = {};
    // Whoever keeps a player company is no measure for where their pack is, unless nobody else is left in it
    for (int p = 0; p < packs; p++)
        for (int with = 0; with < 2 && !n[p]; with++)
            for (int i = 0; i < cars; i++) if (!racer[i].human && !racer[i].done && bots[i].pack == p && (with || bots[i].mate < 0)) at[p][n[p]++] = physics::kart(i).progress;
    for (int p = 0; p < packs; p++) if (n[p]) { std::nth_element(at[p], at[p] + n[p] / 2, at[p] + n[p]); pack[p].at = at[p][n[p] / 2]; }
    for (int p = packs - 1; p >= 0; p--)  // one that players have taken over is taken to be where it belongs
        if (pack[p].size <= 0) pack[p].at = p + 1 < packs ? pack[p + 1].at + (pack[p + 1].gap + 2.1f) * CLASS_BASE[speedClass] * 1.12f * tempo : pack[p - 1].at;
    // Whoever has lost their own pack for good joins the one they are closest to, as long as the first stays the smallest
    if (clock < 25 || ticks % 24) return;
    for (int i = 0; i < cars; i++) {
        Bot& b = bots[i];
        if (racer[i].human || racer[i].done || b.away > 0) continue;
        const float x = physics::kart(i).progress;
        for (int to : {b.pack - 1, b.pack + 1})
            if (to >= 0 && to < packs && fabsf(x - pack[to].at) < fabsf(x - pack[b.pack].at) * .8f && pack[b.pack].size > 2 && (to > 0 || (pack[0].size < 5 && pack[0].size + 1 < pack[1].size))) {
                pack[b.pack].size--; pack[to].size++; b.pack = uint8_t(to); b.away = 6;
                break;
            }
    }
}

void Race::meet(bool anew) {
    bool anybody = false, kept = !anew;
    for (int i = 0; i < cars; i++) anybody |= racer[i].human;
    for (int8_t r : rival) kept &= r >= 0 && r < cars && !racer[r].human;
    if (!anybody || trial || cars < 4) { rival[0] = rival[1] = -1; return; }
    if (kept) return;
    // About as good as the player: on Easy not quite, on Hard the best there are
    const int want = clampf(float(G_FAIR + skill) + fit(), G_FAIR, G_ACE);
    rival[0] = rival[1] = -1;
    const int from = int(rnd() % uint32_t(cars));
    for (int8_t& r : rival)
        for (int off = 0; off < 4 && r < 0; off++)
            for (int k = 0; k < cars && r < 0; k++) {
                const int i = (from + k) % cars;
                if (!racer[i].human && !isRival(i) && abs(int(bots[i].grade) - want) == off) r = int8_t(i);
            }
}

void Race::company() {
    for (int i = 0; i < cars; i++) bots[i].mate = -1;
    if (!fudge || trial || cars < 4) return;
    int who[MAX_CARS], n = 0, bot = 0;
    for (int i = 0; i < cars; i++) { if (!racer[i].human) bot++; else if (!racer[i].done) who[n++] = i; }
    if (!n) return;
    auto closest = [&](int to) {
        int best = -1; float near = 1e9f;
        for (int i = 0; i < cars; i++) {
            if (racer[i].human || racer[i].done || bots[i].mate >= 0 || isRival(i)) continue;
            const float d = fabsf(physics::kart(i).progress - physics::kart(to).progress);
            if (d < near) { near = d; best = i; }
        }
        return best;
    };
    // The rivals go to one player each, or both to the only one
    for (int k = 0; k < RIVALS; k++) if (rival[k] >= 0 && !racer[rival[k]].human) { bots[rival[k]].mate = int8_t(who[k % n]); bots[rival[k]].seat = uint8_t(k); }
    for (int k = 0; k < std::max(1, n - 1) && bot > 5; k++) { const int j = closest(who[n - 1 - k % n]); if (j >= 0) { bots[j].mate = int8_t(who[n - 1 - k % n]); bots[j].seat = 2; } }
}

void Race::honk(int i, int to, ItemKind about, RaceEvents& ev) {
    if (!isRival(i) || !racer[to].human || honked[i] > 0 || racer[i].done || racer[to].done) return;
    honked[i] = 9;
    ev.add(FX_HONK, i, physics::kart(i).pos, about, to);
}

float Race::rein(int i, float& off) const {
    const Bot& b = bots[i];
    if (racer[i].human) return 0;
    const float second = CLASS_BASE[speedClass] * 1.12f * tempo;  // about how far a car gets in one
    if (b.mate >= 0 && clock > 6) {
        // Near its player, now ahead and now behind. What counts at the end is how everybody drives, so it lets go of them in
        // the last fifth of the race
        static constexpr float SEAT[3] = {.35f, -.15f, .1f}, MORE[3] = {.15f, .09f, .05f}, LESS[3] = {.17f, .13f, .09f};
        const Kart& p = physics::kart(b.mate);
        const float at = SEAT[b.seat] + .55f * sinf(clock * 2 * float(M_PI) / (19 + 5 * b.seat) + b.seat * 2.1f + odd);
        const float gone = p.progress / (LAPS * track.length), hold = 1 - smooth(clampf((gone - .8f) / .18f, 0, 1));
        off *= 1 - hold;
        return clampf((p.progress + at * second - physics::kart(i).progress) / second * .1f, -LESS[skill], MORE[skill]) * hold;
    }
    if (!packs) return 0;
    // Its place among its own: not too far in front of their middle, nor behind it
    const float mine = (pack[b.pack].at - physics::kart(i).progress) / second, off0 = mine > .7f ? mine - .7f : mine < -.7f ? mine + .7f : 0;
    float by = clampf(off0 * .09f, -.16f, .2f);
    // And the place of its pack: the gap opens over the first half minute, as they sort themselves out
    if (b.pack > 0) {
        off *= .25f;  // whoever is in front of them sets their speed, and not so much the player
        const float open = smooth(clampf((clock - 5) / 32, 0, 1)), late = (pack[b.pack - 1].at - pack[b.pack].at) / second - (pack[b.pack].gap + 2.1f) * open;
        by += clampf(late * .05f, -.18f, .14f);
    }
    return by;
}

void Race::read() {
    int me = -1;
    for (int i = 0; i < cars; i++) if (racer[i].human && !racer[i].done && (me < 0 || racer[i].place < racer[me].place)) me = i;
    if (me < 0 || clock < 12 || cars < 4) return;
    const int p = racer[me].place;
    float want = 0;
    if (p == 0) want = clampf((physics::kart(me).progress - physics::kart(order[1]).progress - 800) / 4000, 0, .6f);
    else if (p * 2 > cars) want = -.6f * float(p * 2 - cars) / cars;
    mood += (want - mood) * (TICK_DT * THINK / 25);
}

// A place in the first quarter is where a race is the most fun, so that is where this leads
float Race::learn() const {
    int me = -1;
    for (int i = 0; i < cars; i++) if (racer[i].human && (me < 0 || racer[i].place < racer[me].place)) me = i;
    if (me < 0 || trial || cars < 4) return level;
    const float at = 1 - float(racer[me].place) / (cars - 1);
    float by = (at - .8f) * .4f;
    if (racer[me].place == 0) by += clampf((racer[order[1]].time - racer[me].time - 1) * .04f, 0, .12f);
    return clampf(level + clampf(by, -.25f, .2f), -1, 1);
}

ItemKind Race::draw(int i, uint8_t& n) {
    const int p = racer[i].place;
    int bin = p == 0 ? 0 : p >= cars - std::max(1, cars / 8) && cars > 2 ? 4 : cars < 4 ? 2 : p * 4 <= cars ? 1 : p * 8 / cars <= 4 ? 2 : 3;
    // Whoever has dropped far back draws a little better than their place says, and a bot far ahead of the players a little worse
    if (fudge && cars > 4 && !trial) {
        const float off = racer[i].human ? clampf((physics::kart(order[0]).progress - physics::kart(i).progress) / 9000, 0, 1) : slack(i);
        if (off > .5f && bin < 4 && bin > 0) bin++; else if (off < -.5f && bin > 0) bin--;
    }
    int total = 0;
    for (const Odds& o : ODDS) total += o.at[bin];
    int x = int(rnd() % uint32_t(total));
    for (const Odds& o : ODDS) if ((x -= o.at[bin]) < 0) { n = o.count; return o.kind; }
    return IT_SURGE;
}

float Race::slack(int i) const {
    float best = -1e9f;
    for (int j = 0; j < cars; j++) if (racer[j].human && !racer[j].done) best = fmaxf(best, physics::kart(j).progress);
    if (!fudge || best < -1e8f) return 0;
    const float d = best - physics::kart(i).progress;
    return d > 1500 ? fminf((d - 1500) / 7000, 1) : d < 0 ? fmaxf(d / 3000, -1) : 0;
}

bool Race::hit(int i, int by, bool tumble, ItemKind with, RaceEvents& ev) {
    Kart& k = physics::kart(i);
    if (k.spin > 0 || k.safe > 0 || k.charge > 0 || k.ride > 0 || k.gone > 0) return false;
    if (racer[i].shield > 0) {
        racer[i].shield = 0;
        k.safe = 1;
        ev.add(FX_BLOCK, i, k.pos, with, by);
        return true;
    }
    physics::hurt(i, tumble, ev);
    if (by >= 0 && by < cars && by != i) {
        if (racer[i].human && bots[by].foe == i && bots[by].grudge > 0) honk(by, i, IT_SEEKER, ev);
        else if (racer[by].human) honk(i, by, IT_GLITCH, ev);
    }
    if (racer[i].human) {
        k.safe += .8f * (2 - skill);  // a longer breather for a player, unless it is on Hard
        calm[i] = fmaxf(1, 9 - 3 * skill - 3 * fit());
    } else if (by >= 0 && by != i && with != IT_CLOCK) { bots[i].foe = int8_t(by); bots[i].grudge = 25; }
    racer[i].draft = 0;
    ev.add(FX_HIT, i, k.pos, with, by);
    return true;
}

float Race::gap(const Shot& q, const Kart& k) const {
    if (q.way >= 0 && q.way == k.at.cut) return k.at.d - q.s;
    return distance(track, track.on(q.way, q.s).s, k.at.s);
}

void Race::settle(Shot& q) {
    if (q.way < 0) return;
    const Cut& c = track.cuts[q.way];
    if (q.s >= c.in * c.step() && q.s <= c.out * c.step()) return;
    const Sample k = track.on(q.way, q.s);
    const Track::Place at = track.locate(track.surface(k, q.lat), int((q.s < c.in * c.step() ? c.from : c.to) / track.length * track.n()));
    q.way = -1; q.s = at.s; q.lat = at.lat;
}

Shot& Race::shoot(ItemKind kind, int owner, float ahead, float vs, float vlat, int target) {
    Shot* o = &shots[0];
    for (Shot& q : shots) {
        if (!q.kind) { o = &q; break; }
        if (q.kind == IT_GLITCH && (o->kind != IT_GLITCH || q.age > o->age)) o = &q;  // the oldest glitch makes room
    }
    const Track::Place& at = physics::kart(owner).at;
    *o = Shot();
    o->kind = kind; o->owner = int8_t(owner); o->target = int8_t(target);
    o->way = at.cut; o->s = at.cut < 0 ? track.wrapS(at.s + ahead) : at.d + ahead;
    o->lat = at.lat; o->vs = vs; o->vlat = vlat;
    settle(*o);
    const Sample k = track.on(o->way, o->s);
    // Never beyond the wall, where nobody could reach it
    if (kind == IT_GLITCH) o->lat = clampf(o->lat, -k.half - k.outL + 60, k.half + k.outR - 60);
    o->n = track.normal(k, clampf(o->lat, -k.half, k.half));
    o->pos = track.surface(k, o->lat) + o->n * 45;
    return *o;
}

void Race::use(int i, int8_t aim, RaceEvents& ev) {
    Racer& r = racer[i];
    Kart& k = physics::kart(i);
    if (r.item == IT_NONE || k.gone > 0 || k.ride > 0 || k.spin > 0 || r.done) return;
    asked[i] = 0;
    const ItemKind it = r.item;
    const bool back = aim < 0;
    const float going = fmaxf(0, dot(k.vel, track.road(k.at).f));
    const float side = going > 100 ? dot(k.rot.f, track.road(k.at).r) : 0;
    ev.add(FX_USE, i, k.pos, it);
    switch (it) {
    // Whatever goes backwards leaves along the car's own line, so its slant across the road turns round too
    case IT_DISC: shoot(it, i, back ? -160 : 170, back ? -2600 : fmaxf(3300, going + 1300), side * (back ? -2600 : 3300)); break;
    case IT_SEEKER: if (back) shoot(it, i, -160, -2200, 0); else shoot(it, i, 170, fmaxf(3000, going + 900), 0, r.place > 0 ? order[r.place - 1] : -1); break;
    case IT_GLITCH: if (aim > 0) shoot(it, i, 170, going + 1500, side * 900).fly = 1; else shoot(it, i, -170, 0, 0); break;
    case IT_PURGE: shoot(it, i, 170, 4300, 0, order[0]); break;
    case IT_WALL: r.walling = 3.2f; break;
    case IT_SHIELD: r.shield = 12; break;
    case IT_SURGE: k.free = fmaxf(k.free, 1.5f); physics::push(i, k.rot.f * 260); break;
    case IT_EMP:
        for (int j = 0; j < cars; j++) {
            Kart& o = physics::kart(j);
            if (j == i || racer[j].done || o.charge > 0 || o.ride > 0 || o.gone > 0) continue;
            if (racer[j].shield > 0) { racer[j].shield = 0; ev.add(FX_BLOCK, j, o.pos, it, i); continue; }
            o.slow = 11 - 5.6f * racer[j].place / fmaxf(1, cars - 1.f);
            o.free = 0;
            racer[j].item = racer[j].spare = IT_NONE; racer[j].count = racer[j].spares = 0;
        }
        ev.add(FX_EMP, i, k.pos, it);
        break;
    case IT_CLOCK: k.charge = 7.5f; k.slow = k.virus = 0; break;
    case IT_UPLINK: k.ride = UPLINK_TIME; k.slow = k.virus = 0; break;
    default: break;
    }
    if (r.count > 1) r.count--;
    else { r.item = r.spare; r.count = r.spares; r.spare = IT_NONE; r.spares = 0; }
}

// Two things that pass each other by `move` in this tick, and are `d` apart at its end: how far apart they were at the nearest
static V3 nearest(V3 d, V3 move) { return d - move * clampf(dot(d, move) / fmaxf(1, dot(move, move)), 0, 1); }

void Race::moveShots(RaceEvents& ev) {
    for (Shot& q : shots) {
        if (!q.kind) continue;
        q.age += DT;
        const Sample k = track.on(q.way, q.s);
        if (q.kind == IT_GLITCH) {
            if (q.age > 60) { q.kind = IT_NONE; continue; }
            if (q.fly > 0) {  // thrown ahead: it comes down after a moment and stays there
                q.fly = fmaxf(0, q.fly - DT / .62f);
                q.s += q.vs * DT;
                q.lat = clampf(q.lat + q.vlat * DT, 90 - k.half, k.half - 90);
                if (q.fly <= 0) q.vs = q.vlat = 0;
            }
        } else if (q.kind == IT_SEEKER && q.vs < 0) {  // thrown behind: it only goes straight
            if (q.age > 5) { ev.add(FX_CUT, q.owner, q.pos, q.kind); q.kind = IT_NONE; continue; }
            q.s += q.vs * DT;
            q.lat = clampf(q.lat, 60 - k.half, k.half - 60);
        } else {
            const float room = fmaxf(120, k.half - 60);
            if (q.kind == IT_DISC) {
                q.lat += q.vlat * DT;
                const bool open = q.lat < 0 ? k.flags & TF_OPEN_L : k.flags & TF_OPEN_R;
                if (fabsf(q.lat) > room && q.lat * q.vlat > 0 && !open) {
                    q.vlat = -q.vlat;
                    q.lat = clampf(q.lat, -room, room);
                    ev.add(FX_BOUNCE, q.owner, q.pos, q.kind);
                    if (++q.bounces > 5) { ev.add(FX_CUT, q.owner, q.pos, q.kind); q.kind = IT_NONE; continue; }
                }
                if (q.age > 5 || fabsf(q.lat) > k.half + 500) { ev.add(FX_CUT, q.owner, q.pos, q.kind); q.kind = IT_NONE; continue; }
            } else {
                float to = k.line * .8f;
                if (q.target >= 0) {
                    if (q.kind == IT_PURGE) { q.target = int8_t(order[0]); if (racer[order[0]].done) q.target = -1; }
                    if (q.target >= 0) {
                        const Kart& o = physics::kart(q.target);
                        const float d = gap(q, o), near = q.kind == IT_PURGE ? 2600 : 1500;
                        // Whoever it is after hears of it long before it closes in
                        const float early = q.kind == IT_PURGE ? 9000 : 5500;
                        if (d > -300 && d < early) racer[q.target].warn = fmaxf(racer[q.target].warn, clampf(1 - .95f * d / early, .05f, 1));
                        // It follows them into another way
                        if (q.way < 0 && o.at.cut >= 0) {
                            const Cut& c = track.cuts[o.at.cut];
                            if (const float past = distance(track, c.from, q.s); past >= 0 && past < q.vs * DT * 2 + 200) { q.way = o.at.cut; q.s = c.in * c.step() + past; q.lat = c.side * -.3f * c.half; }
                        }
                        if (d > -300 && d < near && q.way == o.at.cut) {
                            to = o.at.lat;
                            const float speed = dot(o.vel, k.f), close = clampf(d / near, 0, 1);
                            q.vs = fmaxf(speed + 300, lerpf(speed + 500, q.kind == IT_PURGE ? 4300 : 3200, close));
                        }
                        if (q.kind == IT_PURGE && d > 0 && d < 260 && o.gone <= 0) {
                            ev.add(FX_BLAST, q.target, o.pos, q.kind, q.owner);
                            for (int j = 0; j < cars; j++) {
                                Kart& e = physics::kart(j);
                                if (j != q.owner && len(e.pos - o.pos) < 520) hit(j, q.owner, true, IT_PURGE, ev);
                            }
                            q.kind = IT_NONE;
                            continue;
                        }
                    }
                }
                const float by = clampf(to - q.lat, -1300 * DT, 1300 * DT);
                q.lat += by;
                q.drifts = by / DT;
                q.lat = clampf(q.lat, -room, room);
                if (q.age > (q.kind == IT_PURGE ? 40 : 14)) { ev.add(FX_CUT, q.owner, q.pos, q.kind); q.kind = IT_NONE; continue; }
            }
            // The speed is along the middle of the road. Off it, a bend makes the way longer or shorter
            q.s += q.vs * DT;
        }
        if (q.way < 0) q.s = track.wrapS(q.s); else settle(q);
        const Sample at = track.on(q.way, q.s);
        q.n = track.normal(at, clampf(q.lat, -at.half, at.half));
        const V3 from = q.pos;
        q.pos = track.surface(at, q.lat) + q.n * (q.kind == IT_PURGE ? 170 : q.kind == IT_GLITCH ? 38 + 760 * q.fly * (1 - q.fly) : 45);
        const V3 went = q.age > DT * 1.5f ? q.pos - from : V3();
        // A disc has no target, but it warns whoever is about to be hit, and so does anything that comes from ahead
        if ((q.kind == IT_DISC || q.vs < 0) && q.target < 0)
            for (int i = 0; i < cars; i++) {
                const Kart& c = physics::kart(i);
                if (i == q.owner || c.at.cut != q.way || c.gone > 0) continue;
                const float d = gap(q, c) * (q.vs < 0 ? -1 : 1), closing = fabsf(q.vs - dot(c.vel, at.f));
                if (d > 0 && d < closing * 1.7f && fabsf(c.at.lat - q.lat) < 260) racer[i].warn = fmaxf(racer[i].warn, 1 - .8f * d / (closing * 1.7f));
            }
        for (int i = 0; i < cars && q.kind; i++) {
            Kart& c = physics::kart(i);
            if (c.gone > 0 || c.ride > 0 || (i == q.owner && q.age < .5f) || q.kind == IT_PURGE) continue;
            const V3 d = nearest(c.pos - q.pos, c.vel * DT - went);
            if (dot(d, d) > (CAR + 30) * (CAR + 30) || fabsf(dot(d, q.n)) > 100) continue;
            if (c.safe > 0 && c.charge <= 0) continue;  // passes through someone who has only just been hit
            hit(i, q.owner, false, q.kind, ev);
            ev.add(FX_CUT, q.owner, q.pos, q.kind);
            q.kind = IT_NONE;
        }
        // Loose things destroy each other
        if (q.kind == IT_DISC || q.kind == IT_SEEKER)
            for (Shot& o : shots)
                if (&o != &q && o.kind && o.kind != IT_PURGE && len(nearest(o.pos - q.pos, V3() - went)) < 90) {
                    ev.add(FX_CUT, q.owner, q.pos, q.kind);
                    o.kind = q.kind = IT_NONE;
                    break;
                }
    }
}

constexpr float HEAD_ON = .62f;  // the sine of the angle, 38 degrees, from which a light wall spins a car out

void Race::layWalls() {
    if (ticks % LightWall::TICKS) return;
    for (int i = 0; i < cars; i++) {
        const Kart& k = physics::kart(i);
        LightWall& w = walls[i];
        LightWall::Post& o = w.post[w.head];
        w.head = (w.head + 1) % LightWall::N;
        const bool item = racer[i].walling > 0, on = lays(i);
        o.kind = on ? item ? 2 : 1 : 0;
        o.until = clock + (item ? 4.9f : .585f) / tempo;
        if (o.kind) w.lit = o.until;
        o.up = k.rot.u;
        o.r = k.rot.r;
        o.p = k.pos - k.rot.f * 70 - k.rot.u * 17;
        if (w.lit < clock) continue;
        w.lo = V3(1e9f, 1e9f, 1e9f); w.hi = V3(-1e9f, -1e9f, -1e9f);
        for (const LightWall::Post& q : w.post)
            if (q.kind && q.until >= clock) { w.lo = {fminf(w.lo.x, q.p.x), fminf(w.lo.y, q.p.y), fminf(w.lo.z, q.p.z)}; w.hi = {fmaxf(w.hi.x, q.p.x), fmaxf(w.hi.y, q.p.y), fmaxf(w.hi.z, q.p.z)}; }
    }
}
void Race::moveWalls(RaceEvents& ev) {
    layWalls();
    for (int i = 0; i < cars; i++) {
        Kart& k = physics::kart(i);
        if (k.gone > 0 || k.ride > 0 || k.spin > 0) continue;
        for (int j = 0; j < cars; j++) {
            const LightWall& w = walls[j];
            if (w.lit < clock || k.pos.x < w.lo.x - 420 || k.pos.x > w.hi.x + 420 || k.pos.y < w.lo.y - 420 || k.pos.y > w.hi.y + 420 || k.pos.z < w.lo.z - 420 || k.pos.z > w.hi.z + 420) continue;
            const int body = physics::kart(j).body;
            const float row = LightWall::row(body), top = LightWall::high(body) + 23;  // a car that flies higher clears it
            for (int n = 0; n + 1 < LightWall::N; n++) {
                if (i == j && n >= LightWall::N - 16) break;  // its own, fresh from the car
                const LightWall::Post &a = w.post[(w.head + n) % LightWall::N], &b = w.post[(w.head + n + 1) % LightWall::N];
                if (!a.kind || !b.kind || a.until < clock) continue;
                const V3 q = k.pos - a.p;
                if (fabsf(q.x) > 420 || fabsf(q.y) > 420 || fabsf(q.z) > 420) continue;
                const V3 d = b.p - a.p;
                const float l = len(d);
                if (l < 1 || l > 600) continue;
                const V3 f = d * (1 / l);
                const float along = dot(q, f), high = dot(q, a.up);
                if (along < -10 || along > l + 10 || high < -60 || high > top) continue;
                const V3 side = cross(a.up, f);
                const float off = dot(q, side);
                const float into = -dot(k.vel, side) * (off < 0 ? -1 : 1), speed = len(k.vel);
                if (into <= 0 || fabsf(off) > 44 + row + into * DT) continue;  // or it will be there by the next tick
                const float s = off < 0 ? -1 : 1;
                const bool square = into > speed * HEAD_ON && into > 350;
                if (into > 60 && racer[i].clash <= 0) {  // where the car meets it, sparks fly
                    const V3 ahead = f * (dot(k.vel, f) < 0 ? -30.f : 30.f);
                    ev.add(FX_CLASH, i, a.p + f * along + side * (s * row) + a.up * clampf(high, 12, 40) + ahead, square ? IT_WALL : IT_NONE, j);
                    if (!square) k.boost = fminf(MAX_BOOST, k.boost + 4 * EARNED);
                    racer[i].clash = .22f;
                }
                if (k.charge > 0) continue;  // nothing stops that one
                if (!square || !hit(i, j, false, IT_WALL, ev)) {
                    // Anything short of head-on glances off, turned a little and hardly slower
                    const float share = into / fmaxf(speed, 1);
                    const V3 to = k.vel + side * (s * (into * 1.25f + (into > 60 ? 110 : 40)));
                    physics::deflect(i, to * (speed * (1 - .25f * share * share) / fmaxf(len(to), 1)));
                }
                n = LightWall::N;
            }
        }
    }
}

float Race::Toss::late(float t) const {
    const float x = t - at, most = lag + .45f * AIR + REST;
    if (x < 0 || x > AIR + REST + BACK) return 0;
    if (x < AIR) return lag + .45f * x;
    if (x < AIR + REST) return lag + .45f * AIR + x - AIR;
    const float y = (x - AIR - REST) / BACK;  // off again slowly, then faster than the others, and level with where it belongs in the end
    return most * (y * y * (2 * y - 3) + 1) + BACK * y * (y - 1) * (y - 1);
}

Race::Danger Race::danger(const Hazard& z, float t, int part) const {
    Danger o{};
    o.s = z.s; o.lat = z.lat; o.h = 0;
    const float turns = (t + z.phase) * 2 * float(M_PI) / z.period, x = fmodf(t + z.phase + 100 * z.period, z.period) / z.period;
    switch (z.kind) {
    case HZ_TANKER: {  // all the way round, lap after lap
        const bool against = z.period < 0;
        const float way = against ? -1.f : 1.f;
        o.h = 1;
        o.s = track.wrapS(z.s + (t - late(z, t)) * tempo * z.period - part * z.apart() * way);
        const float weave = z.look == LK_SWARM ? 210 * sinf(t * 2.6f + part * .9f + z.s) : 0;
        auto rail = [&](float s, Sample& k) { k = track.at(s); const Track::Rail r = track.lane(against, s); return track.surface(k, r.lat + weave) + k.u * r.up; };
        Sample k;
        o.pos = rail(o.s, k);
        const Track::Rail lane = track.lane(against, o.s);
        o.lat = lane.lat + weave;
        o.air = lane.up;
        o.rot.u = track.normal(k, o.lat);
        Sample a, b;
        if (z.look != LK_RAMP) {
            o.rot.r = norm(cross(o.rot.u, rail(o.s + 120 * way, b) - rail(o.s - 120 * way, a)));
            o.rot.f = cross(o.rot.r, o.rot.u);
        } else {  // long and stiff: both of its ends touch the road, so that nothing catches on the foot of the ramp
            const V3 back = rail(o.s + Hazard::UP * way, a), front = rail(o.s + Hazard::END * way, b);
            o.rot.f = norm(front - back);
            o.rot.r = norm(cross(track.normal(a, o.lat) + track.normal(b, o.lat), o.rot.f));
            o.rot.u = cross(o.rot.f, o.rot.r);
            o.pos = back - o.rot.f * Hazard::UP;
        }
        if (const size_t n = &z - track.hazards.data(); n < toss.size()) {
            const Toss& q = toss[n];
            const float x = q.since(t, part);
            if (x >= 0 && x < Toss::AIR + Toss::REST) {
                const float a = x / Toss::AIR, y = x - Toss::AIR, still = y > 0 ? expf(-4.2f * y) * (1 - y / Toss::REST) : 0;
                const float up = y < 0 ? 4 * Toss::HIGH * a * (1 - a) : 46 * still * fabsf(sinf(y * 11)), mid = z.h * .5f;
                const float roll = (y < 0 ? 2 * float(M_PI) * a * a * (3 - 2 * a) : .17f * still * sinf(y * 34)) * q.turn;
                o.pos += o.rot.u * (up + mid);
                o.rot.r = turn(o.rot.r, o.rot.f, roll);
                o.rot.u = cross(o.rot.f, o.rot.r);
                o.pos = o.pos - o.rot.u * mid;
                o.air += up;
            }
        }
        return o;
    }
    case HZ_SWEEPER: case HZ_FIREWALL: o.lat += sinf(turns) * z.w; break;
    case HZ_SLIDER: o.lat += sinf(turns) * z.w; o.h = 1; break;
    case HZ_LIFT: case HZ_FLAP: {  // up in an instant, down in its own time. While it is down nothing of it is above the road
        o.h = x < .10f ? smooth(x / .10f) : x < .55f ? 1 : 1 - smooth((x - .55f) / .2f);
        const Sample k = track.on(z.way, z.s);
        const float at = z.kind == HZ_FLAP ? -z.len : 0, a = z.kind == HZ_FLAP ? (1 - o.h) * -.19f : 0;
        const V3 foot = track.surface(k, z.lat) + k.f * at - k.u * (z.kind == HZ_LIFT ? (1 - o.h) * Hazard::SINK : (1 - o.h) * 12);
        o.rot.r = k.r; o.rot.f = k.f * cosf(a) + k.u * sinf(a); o.rot.u = cross(o.rot.f, o.rot.r);
        o.pos = foot - o.rot.f * at;
        return o;
    }
    case HZ_TILT: {
        const Sample k = track.on(z.way, z.s);
        o.h = 1;
        o.rot.f = k.f; o.rot.r = turn(k.r, k.f, .21f * sinf(turns)); o.rot.u = cross(k.f, o.rot.r);
        o.pos = k.pos + k.r * o.lat;
        return o;
    }
    case HZ_HAMMER: {  // o.pos: the middle of the weight. Its arm goes up from there
        const Sample k = track.on(z.way, z.s);
        const float a = Hazard::LEAN * sinf(turns);  // it hangs from a trolley, so that it stays low over most of the road
        o.lat += sinf(a) * Hazard::SWING + sinf(turns) * Hazard::SLIDE;
        o.h = Hazard::PIVOT - cosf(a) * Hazard::SWING;
        o.rot.f = k.f; o.rot.u = k.u * cosf(a) - k.r * sinf(a); o.rot.r = cross(o.rot.u, k.f);
        o.pos = k.pos + k.r * o.lat + k.u * o.h;
        return o;
    }
    case HZ_DIE: {  // over one edge after another, with a short rest on every face
        const float side = 2 * z.len, far = floorf(2 * z.w / side), y = (x < .5f ? x * 2 : 2 - x * 2) * far, whole = floorf(fminf(y, far - .001f)), part = smooth(clampf((y - whole) * 1.35f, 0, 1)), a = part * float(M_PI) / 2;
        const Sample k = track.on(z.way, z.s);
        o.lat += (whole - far * .5f) * side + z.len + 1.41421f * z.len * sinf(a - float(M_PI) / 4);
        o.h = 1.41421f * z.len * cosf(a - float(M_PI) / 4);
        o.rot.f = k.f; o.rot.u = turn(k.u, k.f, -(whole + part) * float(M_PI) / 2); o.rot.r = cross(o.rot.u, k.f);
        o.pos = track.surface(k, o.lat) + k.u * o.h;
        return o;
    }
    case HZ_BALL: {
        const Sample k = track.on(z.way, z.s);
        o.lat += sinf(turns) * z.w;
        o.h = z.len + 460 * fabsf(sinf(turns * 2.5f));
        o.rot.f = turn(k.f, k.u, turns * 2); o.rot.u = k.u; o.rot.r = cross(k.u, o.rot.f);
        o.pos = track.surface(k, o.lat) + k.u * o.h;
        return o;
    }
    case HZ_PRESS: o.h = x < .5f ? 1 : x < .54f ? 1 - (x - .5f) / .04f : x < .72f ? 0 : smooth((x - .72f) / .28f); break;  // hangs, slams, stands and lifts
    case HZ_WORM: { const float a = turns - part * .40f; o.lat += sinf(a) * z.w; o.s = track.wrapS(z.s + sinf(a * 2) * z.len); break; }  // a figure of eight
    case HZ_CORRUPT: o.h = x < .08f ? x / .08f : x < .55f ? 1 : x < .6f ? (.6f - x) / .05f : 0; break;
    case HZ_POPUP: {
        const float y = fmodf(x + part / 3.f, 1);
        o.h = y < .05f ? y / .05f : y < .42f ? 1 : y < .52f ? (.52f - y) * 10 : y > .82f ? -(y - .82f) / .18f : 0;  // below nothing: about to come up
        o.lat = (part - 1) * 580.f;
        break;
    }
    default: break;
    }
    const Sample k = track.on(z.way, o.s);
    o.rot = {k.f, k.r, k.u};
    if (z.kind == HZ_RING) { o.rot.r = turn(k.r, k.f, turns); o.rot.u = cross(k.f, o.rot.r); o.pos = k.pos; return o; }
    if (z.kind == HZ_WIPER) { o.rot.r = turn(k.r, k.f, turns); o.rot.u = cross(k.f, o.rot.r); o.pos = track.surface(k, z.lat) + k.u * 10; return o; }
    if (z.kind == HZ_ROTOR) { o.rot.f = turn(k.f, k.u, turns); o.rot.r = cross(k.u, o.rot.f); }
    if (k.curls()) { o.rot.u = track.normal(k, o.lat); o.rot.f = norm(o.rot.f - o.rot.u * dot(o.rot.f, o.rot.u)); o.rot.r = cross(o.rot.u, o.rot.f); }
    o.pos = track.surface(k, o.lat);
    return o;
}

void Race::haul(bool again) {
    int n = 0;
    if (toss.size() != track.hazards.size()) toss.assign(track.hazards.size(), Toss());
    for (const Hazard& z : track.hazards) {
        if (!z.carries()) continue;
        const Danger d = again || traffic.empty() ? danger(z, clock - realDt) : traffic[first[&z - track.hazards.data()]];  // where the last tick left it
        V3 go = d.rot.f * fabsf(z.period), spin;
        if (platform(z.kind)) {  // how it moves in this tick
            const Danger e = danger(z, clock);
            go = (e.pos - d.pos) * TICK_HZ;
            spin = (cross(d.rot.f, e.rot.f) + cross(d.rot.r, e.rot.r) + cross(d.rot.u, e.rot.u)) * (.5f * TICK_HZ);
        }
        Toss& q = toss[&z - track.hazards.data()];
        if (z.kind == HZ_TANKER && clock - q.at < Toss::AIR + Toss::REST + Toss::BACK) {
            go = (danger(z, clock).pos - d.pos) * TICK_HZ;
            if (!guest && !q.solid && !q.flies(clock, 0)) {  // it does not come down on anybody: it waits until they have left
                q.solid = true;
                for (int i = 0; i < cars; i++) { const V3 p = physics::kart(i).pos - d.pos; q.solid &= fabsf(dot(p, d.rot.f)) > z.len + 90 || fabsf(dot(p, d.rot.r)) > z.w + 90 || fabsf(dot(p, d.rot.u)) > z.h + 60; }
            }
        }
        physics::carrier(n++, q.solid ? z.deck() : -1, d.pos, d.rot, go, spin);
    }
    if (again) return;  // the rest is only to be seen
    const bool all = traffic.empty();
    if (all) first.resize(track.hazards.size());
    size_t at = 0;
    for (size_t j = 0; j < track.hazards.size(); j++) {
        const Hazard& z = track.hazards[j];
        if (all) first[j] = int(traffic.size());
        if (!z.rides()) continue;
        for (int part = 0; part < z.parts(); part++, at++) {
            if (all) { traffic.push_back(danger(z, clock, part)); away.push_back(0); continue; }
            const bool look = (hauled + at) % THINK == 0;
            if (away[at] && !look) continue;
            traffic[at] = danger(z, clock, part);
            if (look && !z.carries()) {  // what cars can stand on never stops
                away[at] = 1;
                for (int i = 0; i < cars && away[at]; i++) away[at] = fabsf(distance(track, traffic[at].s, physics::kart(i).at.s)) > 6500;
            }
        }
    }
    hauled++;
    auto move = [&](std::vector<Cube>& all) {
        for (Cube& q : all) {
            if (q.on < 0) continue;
            const Hazard& z = track.hazards[q.on];
            const Danger& d = traffic[first[q.on]];
            q.pos = d.pos + d.rot.f * q.off.x + d.rot.r * q.off.y + d.rot.u * q.off.z;
            q.up = d.rot.u;
            q.s = track.wrapS(d.s + q.off.x * (z.period < 0 ? -1 : 1));
            q.lat = d.lat;
        }
    };
    move(track.cubes);
    move(track.data);
}

void Race::dangers(RaceEvents& ev) {
    for (size_t n = 0; n < track.hazards.size(); n++) {
        const Hazard& z = track.hazards[n];
        const int by = -2 - z.kind;
        if (z.kind == HZ_RING || there(z) < Hazard::THERE) continue;
        if (z.kind == HZ_TROJAN && lure[n % 64] > 0) { lure[n % 64] -= realDt; continue; }
        if (!z.rides()) {  // nobody anywhere near one that stays where it is
            const float far = 2500 + z.len + z.w + (z.kind == HZ_PRESS || z.kind == HZ_POPUP ? 4500 : 0);  // the noisy ones are heard from further away
            bool near = false;
            for (int i = 0; i < cars && !near; i++) near = fabsf(distance(track, z.s, physics::kart(i).at.s)) < far;
            if (!near) continue;
        }
        for (int part = 0; part < z.parts(); part++) {
            const bool moving = z.rides();
            const Danger d = moving ? traffic[first[n] + part] : danger(z, clock, part);
            if (z.kind == HZ_PRESS && d.h <= 0 && danger(z, clock - realDt).h > 0) ev.add(FX_SLAM, -1, d.pos);
            if (z.kind == HZ_POPUP && d.h > 0 && danger(z, clock - realDt, part).h <= 0) ev.add(FX_POPUP, -1, d.pos);
            const bool flies = moving && toss[n].flies(clock, part);
            if (moving && part == toss[n].part && toss[n].flies(clock - realDt, part) && !flies) ev.add(FX_SLAM, -1, d.pos);
            for (int i = 0; i < cars; i++) {
                Kart& k = physics::kart(i);
                const bool mighty = z.kind == HZ_TANKER && (k.charge > 0 || k.ride > 0);  // nothing stops this one: it is the traffic that flies
                if (k.gone > 0 || (k.ride > 0 && !mighty)) continue;
                if (z.kind == HZ_CORRUPT) {  // it lies along the road, bends and all
                    const float in = -track.ahead(k.at, z.way, z.s);
                    if (d.h < .9f || !k.onGround || in < 0 || in > z.len || fabsf(k.at.lat - z.lat) > z.w || k.safe > 0 || k.charge > 0 || racer[i].done) continue;
                    if (racer[i].shield > 0) { hit(i, by, false, IT_NONE, ev); continue; }
                    if (k.virus <= 0) ev.add(FX_VIRUS, i, k.pos, IT_NONE, by);
                    k.virus = 1.4f;
                    continue;
                }
                const V3 q = k.pos - d.pos;
                if (moving && dot(q, q) > 1150 * 1150) continue;
                const float along = dot(q, d.rot.f), across = dot(q, d.rot.r), up = dot(q, d.rot.u);
                if (z.kind == HZ_ROTOR) {
                    const float r = sqrtf(along * along + across * across);
                    if (up > z.h + 25 || up < -60 || r > z.w + 45 || (r > z.len + 60 && Hazard::arm(along, across) > Hazard::ARM + 42)) continue;
                    hit(i, by, false, IT_NONE, ev);
                    continue;
                }
                if (moving) {
                    // A car carrier is solid ground, see physics.cpp. Only its front hurts
                    const float wider = mighty ? 40 : 0, a = z.len + 60 + (mighty && z.carries() ? 90 : wider), b = (platform(z.kind) ? DECKS[z.deck()].w : z.w) + 42 + wider, ox = b - fabsf(across), oa = a - fabsf(along);
                    if (ox < 0 || oa < 0 || up > z.h + 20) continue;
                    if (flies || !toss[n].solid) continue;
                    if (mighty) {
                        if (up < -60 || (z.look == LK_STRIDER && fabsf(across) < LEGROOM - 42 && up < z.h * .6f)) continue;  // between its legs
                        if (z.carries() && along < DECKS[z.deck()].x[3] - 60 && (fabsf(across) < DECKS[z.deck()].w - 60 || up > DECKS[z.deck()].top(along) - 40 || along < DECKS[z.deck()].x[1])) continue;  // it may still drive up its ramp
                        Toss& q = toss[n];
                        const float lag = q.late(clock);
                        q = {clock, lag, int8_t(part), int8_t(across < 0 ? 1 : -1), !z.carries()};
                        if (z.carries()) for (int j = 0; j < cars; j++) {  // whoever stands on it goes up with it
                            const V3 p = physics::kart(j).pos - d.pos;
                            const float x = dot(p, d.rot.f), h = dot(p, d.rot.u);
                            if (j != i && fabsf(x) < z.len && fabsf(dot(p, d.rot.r)) < z.w + 20 && h > DECKS[3].top(x) - 20 && h < DECKS[3].top(x) + 90) physics::push(j, d.rot.u * 620);
                        }
                        ev.add(FX_TOSS, i, k.pos, IT_NONE, by);
                        break;
                    }
                    // One that has flown over something comes down again, and whoever is under it then is out of luck
                    if (z.look == LK_RAMP && z.kind == HZ_TANKER && up < 5 && up > -70 && ox > 110 && oa > 130 && k.onGround) { physics::lose(i, ev); continue; }
                    if (up < -60) continue;
                    if (z.carries() && (along < DECKS[z.deck()].x[3] - 60 || up > DECKS[z.deck()].z[2] - 40)) continue;
                    if (z.kind >= HZ_LIFT && dot(k.vel, d.rot.f) > -300) continue;  // one that comes up under a car only lifts it
                    if (z.kind == HZ_TANKER && z.look == LK_STRIDER && fabsf(across) < LEGROOM - 42 && up < z.h * .6f) continue;  // between its legs
                    const bool beside = ox < oa;
                    const V3 out = beside ? d.rot.r * (across < 0 ? -1.f : 1.f) : d.rot.f * (along < 0 ? -1.f : 1.f);
                    const float in = -dot(k.vel - (platform(z.kind) ? V3() : d.rot.f * fabsf(z.period)), out);  // how fast they meet
                    if (beside && in < 420) {  // a scrape along its side costs nothing but paint
                        if (in > 60 && racer[i].clash <= 0) { ev.add(FX_SCRAPE, i, k.pos - out * 40.f); racer[i].clash = .22f; }
                        if (in > -60) physics::deflect(i, k.vel + out * (in + 140));
                        continue;
                    }
                    hit(i, by, true, IT_NONE, ev);
                    if (in > -120) physics::push(i, out * (in + 200));
                    continue;
                }
                if (z.kind == HZ_HAMMER || z.kind == HZ_DIE || z.kind == HZ_BALL) {
                    const Sample at = track.on(z.way, z.s);
                    const float x = dot(q, at.f), y = dot(q, at.r), h = dot(q, at.u), r = z.kind == HZ_HAMMER ? z.w + 45 : z.kind == HZ_DIE ? z.len * 1.12f + 40 : z.len + 45;
                    if (fabsf(x) > z.len + 52 || y * y + h * h > r * r || (z.kind == HZ_BALL && x * x + y * y + h * h > r * r)) continue;
                    hit(i, by, true, IT_NONE, ev);
                    const V3 out = z.kind == HZ_DIE && fabsf(x) > z.len ? at.f * (x < 0 ? -1.f : 1.f) : at.r * (y < 0 ? -1.f : 1.f);
                    if (const float in = -dot(k.vel, out); in > -160) physics::push(i, out * (in + 260));
                    continue;
                }
                if (z.kind == HZ_WIPER) {
                    if (fabsf(along) > 78 || across * across + up * up > (z.w + 30) * (z.w + 30) || Hazard::arm(across, up) > Hazard::ARM + 38) continue;
                    hit(i, by, false, IT_NONE, ev);
                    continue;
                }
                if (z.kind == HZ_FIREWALL) {
                    if (k.at.cut < 0 && fabsf(along) < 70 && up < z.h && up > -60 && fabsf(k.at.lat - d.lat) > Hazard::GATE - 25 && fabsf(k.at.lat) < 1300) hit(i, by, false, IT_NONE, ev);
                    continue;
                }
                if (z.kind == HZ_SWEEPER || z.kind == HZ_WORM || z.kind == HZ_TROJAN) {
                    const float r = z.kind == HZ_SWEEPER ? z.len + 70 : 118;
                    if (up > (z.kind == HZ_WORM ? 150 : z.kind == HZ_TROJAN ? 190 : z.h * 2) || up < -60 || along * along + across * across > r * r) continue;
                    const bool struck = hit(i, by, false, IT_NONE, ev);
                    if (z.kind == HZ_TROJAN && (struck || k.charge > 0)) { ev.add(FX_TROJAN, i, d.pos + d.rot.u * 78, IT_NONE, by); lure[n % 64] = 4; break; }
                    continue;
                }
                const float a = z.len * .5f + 60, b = z.w + 35;
                if (fabsf(along) > a || fabsf(across) > b || up > z.h + 20 || up < -60) continue;
                if (z.kind == HZ_PRESS && d.h * 420 > up + 25) continue;
                if (z.kind == HZ_POPUP && z.h * d.h < up + 30) continue;
                hit(i, by, true, IT_NONE, ev);
                // It is solid: whatever is inside is pushed out by the nearest way
                const float ox = b - fabsf(across), oa = a - fabsf(along);
                const V3 out = ox < oa ? d.rot.r * (across < 0 ? -1.f : 1.f) : d.rot.f * (along < 0 ? -1.f : 1.f);
                const float in = -dot(k.vel, out);
                if (in > -120) physics::push(i, out * (in + 200));
            }
        }
    }
}

void Race::modules(RaceEvents& ev) {
    auto take = [&](int i, V3 at) {
        Kart& k = physics::kart(i);
        const V3 d = k.pos - at;
        if (dot(d, d) > 115 * 115 || k.gone > 0 || k.spin > 0 || racer[i].done) return false;
        if (k.data < FULL_DATA) k.data++;
        ev.add(FX_DATA, i, at);
        return true;
    };
    float x[MAX_CARS], y[MAX_CARS];
    for (int i = 0; i < cars; i++) x[i] = physics::kart(i).pos.x, y[i] = physics::kart(i).pos.y;
    for (size_t c = 0; c < track.data.size(); c++) {
        if (dataWait[c] > 0) { dataWait[c] = fmaxf(0, dataWait[c] - realDt); continue; }
        const V3 at = track.data[c].pos;
        for (int i = 0; i < cars; i++) if (fabsf(x[i] - at.x) < 116 && fabsf(y[i] - at.y) < 116 && take(i, track.data[c].pos)) { dataWait[c] = 5; break; }
    }
    for (Drop& d : drops) {
        if (d.age >= DROP_LIFE) continue;
        d.age += realDt;
        if (d.age < DROP_HOP) continue;
        for (int i = 0; i < cars; i++) if (take(i, d.to)) { d.age = 99; break; }
    }
    // What was knocked out of a car this tick lands in a ring around it
    for (int i = 0; i < cars; i++) {
        Kart& k = physics::kart(i);
        const int n = k.spill;
        k.spill = 0;
        for (int j = 0; j < n; j++) {
            const float a = 2 * float(M_PI) * (j + .5f) / n, r = 270 + 30 * (j & 1);
            const Sample q = track.road(k.at, cosf(a) * r + dot(k.vel, track.road(k.at).f) * .25f);
            const float lat = clampf(k.at.lat + sinf(a) * r, 90 - q.half, q.half - 90);
            const V3 u = track.normal(q, lat);
            Drop& d = drops[nextDrop++ % MAX_DROPS];
            d.from = k.pos; d.to = track.surface(q, lat) + u * 55; d.n = u; d.age = 0;
        }
    }
}

void Race::places() {
    // Whoever is done keeps their place
    int fixed = 0;
    int list[MAX_CARS], n = 0;
    for (int i = 0; i < cars; i++) if (racer[i].done) fixed++; else list[n++] = i;
    std::sort(list, list + n, [](int a, int b) { return physics::kart(a).progress > physics::kart(b).progress; });
    for (int j = 0; j < n; j++) { racer[list[j]].place = uint8_t(fixed + j); order[fixed + j] = list[j]; }
}

void Race::finish() {
    places();
    for (int p = 0; p < cars; p++) {
        Racer& r = racer[order[p]];
        if (r.done) continue;
        // About when it would have come in
        const float left = track.length * LAPS - physics::kart(order[p]).progress;
        r.time = clock + left / (CLASS_BASE[speedClass] * bots[order[p]].pace() * 1.04f * tempo);
        if (p) r.time = fmaxf(r.time, racer[order[p - 1]].time + .05f);
        r.done = true;
    }
}

void Race::ignite(int i, float held, RaceEvents& ev) {
    Kart& k = physics::kart(i);
    const float good = clampf((held - REV_SOME) / (REV_BEST - REV_SOME), 0, 1);
    k.perfect = good >= 1;
    k.free = k.start = k.perfect ? 2.8f : lerpf(.7f, 1.9f, good);
    if (k.perfect) k.boost = fmaxf(k.boost, 35);
    physics::push(i, k.rot.f * (k.perfect ? 420 : 260 * good));
    ev.add(FX_START, i, k.pos, k.perfect ? IT_SURGE : IT_NONE);
}

void Race::tick(KartInput* in, RaceEvents& ev) {
    ticks++;
    clock += realDt;
    phase.age += realDt;
    if (!running && clock >= 0) {
        running = true;
        physics::hold(false);
        for (int i = 0; i < cars; i++) {
            // The accelerator, held since the second light, is a rocket start. Later gives less of one, and earlier spins the wheels
            const float held = racer[i].human ? revs[i] : int(rnd() % 100) < 5 + skill * 15 + int(bots[i].grade) * 15 ? REV_BEST : 0;
            if (held > REV_MOST) { stall[i] = .9f; ev.add(FX_STALL, i, physics::kart(i).pos); }
            else if (held > REV_SOME) ignite(i, held, ev);
        }
    }
    if (ticks % THINK == 0) herd();
    if (ticks % (THINK * 8) == 0) company();
    for (int i = 0; i < cars; i++) {
        Racer& r = racer[i];
        Kart& k = physics::kart(i);
        if (!r.human || r.done) {
            if ((ticks + i) % THINK == 0) bots[i].think(*this, i);
            in[i] = KartInput();
            bots[i].act(*this, i, in[i]);
            if (bots[i].tries > 3) { bots[i].tries = 0; physics::lose(i, ev); }  // nothing helps: back to the middle of the road
            // They hang on to a player who gets away, the better ones harder, and ease off a little far ahead of one. Never
            // by enough to give the race away: least of all the aces, on Hard, or in the last lap
            static constexpr float EASE[3] = {1.5f, .8f, .15f};  // it is meant to be fun first: a player who falls back soon has company again
            const Bot& b = bots[i];
            float off = slack(i);
            const float held = rein(i, off);
            // Everybody has better and worse moments, so that places keep changing hands
            const float swing = .009f * sinf(clock * 2 * float(M_PI) / (34 + 2.5f * i) + i * 1.9f);
            k.pace = EVEN[skill] * (lerpf(b.pace(), .985f, packs ? .55f : 0) + swing) * (1 + held) * (1 + fit() * (fit() > 0 ? .028f : .055f)) + off * (off > 0 ? .014f + .008f * b.grade : (.145f - .012f * b.grade) * EASE[skill] * (r.lap >= LAPS ? .8f : 1));
            bots[i].held = held;
            bots[i].away -= realDt;
            honked[i] -= realDt;
            // It has come past its player, or they have come past it
            if (b.mate >= 0 && running) {
                const float lead = k.progress - physics::kart(b.mate).progress;
                if (lead > 190 && b.lead < 0) { bots[i].chase = 0; bots[i].lead = lead; if (lead < 700) honk(i, b.mate, IT_NONE, ev); }
                else if (lead < -190 && b.lead > 0) { bots[i].chase = 5; bots[i].lead = lead; }
                else if (b.lead == 0) bots[i].lead = lead;
                bots[i].chase = fmaxf(0, b.chase - realDt);
            } else bots[i].lead = bots[i].chase = 0;
            // And now and then a push down a straight
            nudge[i] -= realDt;
            if ((off > .5f || held > .08f) && nudge[i] <= 0 && running && k.onGround && !k.drift && k.free <= 0 && k.slow <= 0 && k.spin <= 0 && k.at.cut < 0 && fabsf(track.road(k.at, 600).bend) < 1 / 5000.f) {
                k.free = .7f;
                nudge[i] = (held > .08f ? 4 : 9) + float(rnd() % 400) * .01f;
            }
        }
        if (!running) {
            revs[i] = in[i].throttle > .3f ? revs[i] + realDt : 0;
        } else if (stall[i] > 0) {
            stall[i] -= realDt;
            in[i].throttle = 0;
            in[i].boost = false;
        }
        // A press waits a third of a second for whatever is in its way: a spin that is nearly over, or a box still opening.
        // The direction may come a little before the press or with it, and the first one counts
        if (in[i].item && !itemHeld[i]) { asked[i] = .35f; aimed[i] = in[i].aim; }
        if (running && asked[i] > 0) { asked[i] -= realDt; use(i, aimed[i], ev); }
        itemHeld[i] = in[i].item;
        r.warn = fmaxf(0, r.warn - realDt * 2);
        r.shield = fmaxf(0, r.shield - realDt);
        if (clock >= NO_WALLS) r.walling = fmaxf(0, r.walling - DT);
        r.clash = fmaxf(0, r.clash - realDt);
        if (r.roll > 0 && (r.roll -= realDt) <= 0) {
            r.roll = 0;
            uint8_t n = 1;
            const ItemKind got = draw(i, n);
            if (r.item == IT_NONE) { r.item = got; r.count = n; bots[i].itemWait = 1.2f + (rnd() % 100) * .035f; }
            else { r.spare = got; r.spares = n; }
            ev.add(FX_GOT, i, k.pos, got);
        }
    }
    haul();
    physics::now(clock, phase);
    physics::tick(in, ev);

    // Boxes
    for (float& w : cubeWait) w = fmaxf(0, w - realDt);
    const int cubes = int(std::min<size_t>(track.cubes.size(), 160));
    if (!trial)
        for (int c = 0; c < cubes; c++) {
            if (cubeWait[c] > 0) continue;
            for (int i = 0; i < cars; i++) {
                const Kart& k = physics::kart(i);
                if (k.gone > 0 || k.ride > 0) continue;
                const V3 d = k.pos - track.cubes[c].pos;
                if (dot(d, d) > 125 * 125) continue;
                cubeWait[c] = 1.6f;
                Racer& r = racer[i];
                if (r.spare == IT_NONE && r.roll <= 0 && !r.done) r.roll = 1.5f;
                ev.add(FX_BOX, i, track.cubes[c].pos);
                break;
            }
        }
    if (running) {
        moveShots(ev);
        moveWalls(ev);
        dangers(ev);
    }
    modules(ev);
    for (int i = 0; i < cars; i++) {
        Racer& r = racer[i];
        Kart& k = physics::kart(i);
        const Sample road = track.road(k.at);
        if (k.gone > 0) { r.walling = 0; r.shield = 0; }
        // An overclocked car, or a very much faster one behind a shield of its own light, knocks others aside
        if (k.charge > 0)
            for (int j = 0; j < cars; j++) if (j != i && len(physics::kart(j).pos - k.pos) < 170) hit(j, i, false, IT_CLOCK, ev);
        // Slipstream
        bool behind = false;
        if (running && k.onGround && !k.drift && k.spin <= 0 && dot(k.vel, road.f) > 900)
            for (int j = 0; j < cars && !behind; j++) {
                const Kart& o = physics::kart(j);
                if (j == i || o.gone > 0) continue;
                const V3 d = o.pos - k.pos;
                const float ahead = dot(d, k.rot.f);
                behind = ahead > 150 && ahead < 1700 && fabsf(dot(d, k.rot.r)) < 190 + ahead * .06f && fabsf(dot(d, k.rot.u)) < 280 && dot(o.vel, o.rot.f) > 750;  // it widens the further back you are
            }
        r.draft = behind || r.draft < 0 ? r.draft + DT : fmaxf(0, r.draft - DT * .6f);  // a moment beside it costs little
        if (r.draft > .7f) { r.draft = -2.6f; k.free = fmaxf(k.free, 1.35f); ev.add(FX_DRAFT, i, k.pos); }
        // Laps
        const int lap = clampf(floorf(k.progress / track.length) + 1, 0, LAPS + 1);
        if (!r.done && lap > r.lap) {
            if (r.lap > 0) {
                r.last = clock - r.lapStart;
                if (r.best <= 0 || r.last < r.best) r.best = r.last;
            }
            r.lapStart = r.lap ? clock : 0;
            r.lap = uint8_t(lap);
            if (lap > phase.lap + 1 && lap <= LAPS) { phase = {lap - 1, 0}; ev.add(FX_SHIFT, -1, k.pos); }  // the track changes for everybody
            if (lap > LAPS) {
                r.lap = LAPS;
                r.time = clock;
                // The first place that is left. Not the one it is in: somebody ahead of it who crosses the line on this
                // same tick, or is in the air behind it, isn't counted yet, and two would end up with one place
                int fixed = 0;
                for (int j = 0; j < cars; j++) fixed += racer[j].done;
                r.place = uint8_t(fixed);
                order[fixed] = i;
                r.done = true;
                places();
                r.item = r.spare = IT_NONE; r.count = r.spares = 0; r.roll = 0;
                ev.add(FX_FINISH, i, k.pos);
            } else if (lap > 1) ev.add(lap == LAPS ? FX_LAST : FX_LAP, i, k.pos);
        }
        r.back = running && k.gone <= 0 && k.spin <= 0 && dot(k.vel, road.f) < -150 ? r.back + realDt : 0;
        r.wrongWay = r.back > .8f;
    }
    if (ticks % 2 == 0) places();
    if (ticks % THINK == 0) read();
    for (int i = 0; i < cars; i++) calm[i] = fmaxf(0, calm[i] - realDt);
}

void Race::copy(Snapshot& s) const {
    for (int i = 0; i < cars; i++) s.kart[i] = physics::kart(i);
    for (int i = 0; i < MAX_SHOTS; i++) s.shot[i] = shots[i].pos;
    s.clock = clock;
    s.phase = phase;
}

// ---- Between devices ----------------------------------------------------------
void Race::drive(int i, bool human) {
    Racer& r = racer[i];
    if (r.human == human) return;
    r.human = human;
    Bot& b = bots[i];
    if (human) { if (packs) pack[b.pack].size--; return; }
    const uint32_t dice = b.rng;
    const Grade grade = b.grade;
    b = Bot();
    b.rng = dice;
    b.grade = grade;
    b.deal(int(dice % Bot::TEMPERS), skill);
    if (!packs) return;
    const float x = physics::kart(i).progress;
    for (int p = 1; p < packs; p++) if (fabsf(x - pack[p].at) < fabsf(x - pack[b.pack].at)) b.pack = uint8_t(p);
    pack[b.pack].size++;
}

void Race::fly(Shot& q) {
    const Sample k = track.on(q.way, q.s);
    const float room = fmaxf(120, k.half - 60);
    q.age += DT;
    if (q.kind != IT_GLITCH || q.fly > 0) {
        q.s += q.vs * DT;
        q.lat += (q.vlat + q.drifts) * DT;
        if (q.kind == IT_GLITCH) {
            q.fly = fmaxf(0, q.fly - DT / .62f);
            if (q.fly <= 0) q.vs = q.vlat = 0;
        } else if (q.kind == IT_DISC && q.lat * q.vlat > 0 && fabsf(q.lat) > room && !(k.flags & (q.lat < 0 ? TF_OPEN_L : TF_OPEN_R))) q.vlat = -q.vlat;
        if (q.kind != IT_DISC) q.lat = clampf(q.lat, -room, room);
    }
    if (q.way < 0) q.s = track.wrapS(q.s); else settle(q);
    const Sample at = track.on(q.way, q.s);
    q.n = track.normal(at, clampf(q.lat, -at.half, at.half));
    q.pos = track.surface(at, q.lat) + q.n * (q.kind == IT_PURGE ? 170 : q.kind == IT_GLITCH ? 38 + 760 * q.fly * (1 - q.fly) : 45);
}

void Race::follow(KartInput* in, RaceEvents& ev, bool again, bool still) {
    if (!still) { clock += realDt; phase.age += realDt; }
    running = clock >= 0;
    physics::hold(!running);
    for (int i = 0; i < cars; i++) if (stall[i] > 0) { in[i].throttle = 0; in[i].boost = false; }
    haul(again);
    physics::now(clock, phase);
    physics::tick(in, ev);
    if (again) return;
    ticks++;
    for (Shot& q : shots) if (q.kind) fly(q);
    if (running) layWalls();
    auto less = [](float& t, float by) { t = fmaxf(0, t - by); };
    for (int i = 0; i < cars; i++) {
        Racer& r = racer[i];
        physics::kart(i).spill = 0;
        revs[i] = !running && in[i].throttle > .3f ? revs[i] + realDt : 0;
        less(stall[i], realDt); less(r.roll, realDt); less(r.shield, realDt); less(r.warn, realDt * 2);
        if (clock >= NO_WALLS) less(r.walling, DT);
    }
    for (float& t : cubeWait) less(t, realDt);
    for (float& t : dataWait) less(t, realDt);
    for (float& t : lure) less(t, realDt);
    for (Drop& d : drops) if (d.age < DROP_LIFE) d.age += realDt;
}

void Race::wire(lan::Wire& w, int ahead) {
    // The order first, since everything else goes by it
    uint8_t place[MAX_CARS];
    uint32_t seen = 0;
    for (int i = 0; i < cars; i++) { place[i] = racer[i].place; w(place[i]); if (place[i] < cars) seen |= 1u << place[i]; }
    if (seen != (1u << cars) - 1) w.ok = false;
    if (!w.ok) return;
    for (int i = 0; i < cars; i++) {
        Racer& r = racer[i];
        r.place = place[i];
        order[place[i]] = i;
        uint8_t item = uint8_t(r.item | r.spare << 4), more = uint8_t(std::min<int>(r.count, 3) | std::min<int>(r.spares, 3) << 2 | r.done << 4 | r.wrongWay << 5 | r.lap << 6);
        w(item); w(more);
        w.part<uint8_t>(r.roll, 150); w.part<uint8_t>(r.shield, 20); w.part<uint8_t>(r.walling, 60); w.part<uint8_t>(r.warn, 200); w.part<uint8_t>(stall[i], 200); w.part<int8_t>(r.draft, 40);
        w(r.time); w(r.lapStart); w(r.best); w(r.last);
        if (!w.in) continue;
        r.item = ItemKind(std::min(item & 15, IT_COUNT - 1)); r.spare = ItemKind(std::min(item >> 4, IT_COUNT - 1));
        r.count = more & 3; r.spares = more >> 2 & 3; r.done = more >> 4 & 1; r.wrongWay = more >> 5 & 1; r.lap = more >> 6;
    }
    static_assert(LAPS <= 3 && IT_COUNT <= 16);
    for (int8_t& r : rival) { w(r); if (w.in && (r < -1 || r >= cars)) r = -1; }
    // What is not there just now: boxes, modules and trojans. The host says when they are back
    auto gone = [&](float* wait, int n, float most, float fades) {
        for (int i = 0; i < n; i += 8) {
            uint8_t b = 0;
            if (!w.in) for (int j = 0; j < 8 && i + j < n; j++) b |= uint8_t((wait[i + j] > 0) << j);
            w(b);
            if (w.in) for (int j = 0; j < 8 && i + j < n; j++) { float& t = wait[i + j]; t = b >> j & 1 ? t > 0 ? fmaxf(t, fades) : most : fminf(t, fades); }
        }
    };
    gone(cubeWait, int(std::min<size_t>(track.cubes.size(), 160)), 1.6f, .35f);
    gone(dataWait, int(std::min<size_t>(track.data.size(), Track::MAX_DATA)), 5, .3f);
    gone(lure, 64, 4, .1f);
    for (int i = 0; i < MAX_DROPS; i += 8) {
        uint8_t b = 0;
        if (!w.in) for (int j = 0; j < 8; j++) b |= uint8_t((drops[i + j].age < DROP_LIFE) << j);
        w(b);
        if (w.in) for (int j = 0; j < 8; j++) if (!(b >> j & 1) && drops[i + j].age > .6f) drops[i + j].age = 99;  // the newest may not have been heard of there
    }
    // Machines of the traffic that are in the air, or late because of it
    uint8_t n = 0;
    auto up = [&](const Toss& q) { return !q.solid || clock - q.at < Toss::AIR + Toss::REST + Toss::BACK + 1; };
    if (!w.in) for (const Toss& q : toss) n += up(q);
    w(n);
    if (w.in) { for (Toss& q : toss) q = Toss(); }
    for (int k = 0, j = 0; k < n; k++, j++) {
        if (!w.in) while (!up(toss[size_t(j)])) j++;
        uint8_t no = uint8_t(j), how = 0;
        w(no);
        if (no >= toss.size()) { w.ok = false; return; }
        Toss& q = toss[no];
        how = uint8_t(q.part | (q.turn > 0) << 4 | q.solid << 5);
        w(q.at); w.part<uint16_t>(q.lag, 2000); w(how);
        if (w.in) { q.part = how & 15; q.turn = how >> 4 & 1 ? 1 : -1; q.solid = how >> 5 & 1; }
    }
    // What is loose on the track
    uint32_t has = 0;
    if (!w.in) for (int i = 0; i < MAX_SHOTS; i++) has |= uint32_t(shots[i].kind != IT_NONE) << i;
    w(has);
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot& q = shots[i];
        if (!(has >> i & 1)) { q.kind = IT_NONE; continue; }
        uint8_t kind = q.kind;
        w(kind); w(q.owner); w(q.target); w(q.way); w(q.s);
        w.part<int16_t>(q.lat, 4); w.part<int16_t>(q.vs, 4); w.part<int16_t>(q.vlat, 4); w.part<int16_t>(q.drifts, 4); w.part<uint8_t>(q.fly, 255); w.part<uint8_t>(q.age, 4);
        if (!w.in) continue;
        if (!w.ok || kind < IT_DISC || kind >= IT_COUNT || q.owner < 0 || q.owner >= cars || q.target < -1 || q.target >= cars || q.way < -1 || q.way >= int(track.cuts.size())) { q = Shot(); w.ok = false; return; }
        q.kind = ItemKind(kind);
        q.s = q.way < 0 ? track.wrapS(q.s) : clampf(q.s, 0, track.cuts[size_t(q.way)].length);
        for (int k = 0; k < std::max(ahead, 1); k++) fly(q);
    }
}
