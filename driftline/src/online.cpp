#include "game.h"
#include <algorithm>
#include <cstdio>

using lan::Wire;
static_assert(lan::SEATS <= MAX_CARS && lan::LOCALS == MAX_PLAYERS);

// ---- What goes over the wire --------------------------------------------------
namespace {
constexpr float STEPS = 127;
enum Packet : uint8_t { K_CARS, K_REST, K_NEWS };
void tidy(KartInput& c) { for (float* v : {&c.throttle, &c.steer, &c.pitch}) *v = lrintf(clampf(*v, -1, 1) * STEPS) / STEPS; }  // as it comes out at the other end
void io(Wire& w, KartInput& c, bool* touched = nullptr) {
    for (float* v : {&c.throttle, &c.steer, &c.pitch}) { w.part<int8_t>(*v, STEPS); *v = clampf(*v, -1, 1); }
    uint8_t is = uint8_t(c.hop | c.boost << 1 | c.item << 2 | (touched && *touched) << 3 | (c.aim + 1) << 4);
    w(is);
    if (!w.in) return;
    c.hop = is & 1; c.boost = is >> 1 & 1; c.item = is >> 2 & 1; c.aim = int8_t(std::min(is >> 4, 2) - 1);
    if (touched) *touched = is >> 3 & 1;
}
void io(Wire& w, LineUp& l) {
    w(l.mode); w(l.cup); w(l.leg); w(l.track); w(l.cls); w(l.skill); w(l.mirror);
    bool ok = (l.mode == M_CUP || l.mode == M_SINGLE) && l.cup < NUM_CUPS && l.leg < 4 && l.track < NUM_TRACKS && l.cls < 3 && l.skill < 3;
    for (int i = 0; i < MAX_CARS; i++) {
        w(l.body[i]); w(l.colour[i]); w(l.bot[i]); w(l.who[i]); w(l.points[i]);
        ok &= l.body[i] < NUM_BODIES && l.colour[i] < NUM_COLOURS && l.bot[i] < NUM_NAMES && l.who[i] <= lan::SEATS;
    }
    if (!ok) { w.ok = false; l = LineUp(); }
}
void ioSpot(Wire& w, V3& v) { w.part<int16_t>(v.x, .25f); w.part<int16_t>(v.y, .25f); w.part<int16_t>(v.z, .25f); }
void ioWay(Wire& w, V3& v) { w.part<int8_t>(v.x, 127); w.part<int8_t>(v.y, 127); w.part<int8_t>(v.z, 127); if (w.in) v = norm(v); }

template <class F> void masks(KartEvents& e, F f) {
    int k = 0;
    for (uint16_t* b : {&e.hopped, &e.landed, &e.tricked, &e.tricks, &e.kicked, &e.dashed, &e.scraped, &e.spun, &e.fell, &e.back, &e.bumped, &e.drifted, &e.tierUp, &e.sonic, &e.charged, &e.coiled, &e.flung}) f(*b, k++);
}
bool nobody(FxKind k) { return k == FX_SLAM || k == FX_POPUP || k == FX_SHIFT || k == FX_BOUNCE || k == FX_CUT; }  // it may belong to no car
void io(Wire& w, News& n, int cars) {
    uint32_t has = 0;
    if (!w.in) masks(n.e, [&](uint16_t& b, int k) { has |= uint32_t(b != 0) << k; });
    w(has);
    masks(n.e, [&](uint16_t& b, int k) { if (has >> k & 1) w(b); });  // only what is there takes any room
    for (int i = 0; i < cars; i++) if (n.e.scraped >> i & 1) w.part<uint16_t>(n.e.hard[i], 4);
    uint8_t count = uint8_t(n.e.n), drops = uint8_t(n.drops);
    w(count); w(drops);
    if (count > 32 || drops > News::DROPS) { w.ok = false; return; }
    n.e.n = 0;
    for (int i = 0; i < count; i++) {
        Fx f = n.e.fx[i];
        uint8_t kind = f.kind, item = f.item;
        w(kind); w(f.car); w(f.by); w(item);
        ioSpot(w, f.at);
        f.kind = FxKind(kind); f.item = ItemKind(item);
        // Nothing in here may point outside
        if (w.in && (!w.ok || kind > FX_HONK || item >= IT_COUNT || f.car >= cars || f.car < -1 || f.by >= cars || f.by < -1 - NUM_HAZARDS || (f.car < 0 && !nobody(f.kind)) || ((kind == FX_CLASH || kind == FX_HONK) && f.by < 0))) continue;
        n.e.fx[n.e.n++] = f;
    }
    n.drops = 0;
    for (int i = 0; i < drops; i++) {
        auto& d = n.drop[i];
        w(d.no); ioSpot(w, d.from); ioSpot(w, d.to); ioWay(w, d.n);
        if (d.no < Race::MAX_DROPS) n.drop[n.drops++] = d;
    }
}
bool some(const News& n) { bool any = n.e.n || n.drops; masks(const_cast<News&>(n).e, [&](uint16_t& b, int) { any |= b != 0; }); return any; }
// Two ticks as one, when more has come in than there are ticks to show it
void merge(News& a, const News& b) {
    uint16_t of[32];
    masks(const_cast<News&>(b).e, [&](uint16_t& x, int k) { of[k] = x; });
    masks(a.e, [&](uint16_t& x, int k) { x |= of[k]; });
    for (int i = 0; i < MAX_CARS; i++) a.e.hard[i] = fmaxf(a.e.hard[i], b.e.hard[i]);
    for (int i = 0; i < b.e.n && a.e.n < 32; i++) a.e.fx[a.e.n++] = b.e.fx[i];
    for (int i = 0; i < b.drops && a.drops < News::DROPS; i++) a.drop[a.drops++] = b.drop[i];
}
void begin(Wire& w, uint8_t& kind, uint16_t& match, uint32_t& frame) { w(kind); w(match); w(frame); }

V3 turned(const Basis& m, V3 v) { return m.f * v.x + m.r * v.y + m.u * v.z; }
Basis turned(const Basis& m, const Basis& b) { return {turned(m, b.f), turned(m, b.r), turned(m, b.u)}; }
Basis between(const Basis& to, const Basis& from) {  // what turns `from` into `to`
    return {to.f * from.f.x + to.r * from.r.x + to.u * from.u.x, to.f * from.f.y + to.r * from.r.y + to.u * from.u.y, to.f * from.f.z + to.r * from.r.z + to.u * from.u.z};
}
}  // namespace

// ---- Coming together ------------------------------------------------------------
void Game::netOpen() {
    net.s.setup('D', Online::VERSION);
    net.s.me = this;
    net.s.packet = [](void* me, int m, Wire& w) { static_cast<Game*>(me)->netPacket(m, w); };
    if (!net.s.look()) snprintf(net.word, sizeof net.word, "This device has no network right now.");
}
void Game::netEnter() {  // into the lobby, with whoever pressed the button
    for (int p = 0; p < MAX_PLAYERS; p++) { players[p] = Player(); input.assign(p, Input::NOBODY); }
    input.playing = 0;
    net.seen = 0;
    net.word[0] = 0;
    open(SC_LOBBY);
    netAdd(input.last);
}
bool Game::netTaken(int colour, const Player* but) const {
    for (const Player& k : players) if (&k != but && k.in && k.colour == colour) return true;
    for (int i = 0; i < net.s.room.seats; i++) if (net.s.room.seat[i].machine != net.s.mine && net.s.room.seat[i].is.extra == colour) return true;
    return false;
}
void Game::netAdd(int32_t device) {
    const int p = joined();
    if (p == MAX_PLAYERS || net.s.room.seats >= lan::SEATS) return;
    players[p] = Player();
    players[p].in = true;
    players[p].body = uint8_t((cfg.i(S_BODY) + p) % NUM_BODIES);
    players[p].colour = uint8_t(cfg.i(S_COLOUR));
    for (int n = 0; n < NUM_COLOURS && netTaken(players[p].colour, &players[p]); n++) players[p].colour = uint8_t(apart(n));  // one that nobody has
    input.assign(p, device);
    netPicks();
}
void Game::netRemove(int p) {  // the others move up
    for (; p + 1 < MAX_PLAYERS; p++) { players[p] = players[p + 1]; input.assign(p, input.dev[p + 1]); }
    players[p] = Player();
    input.assign(p, Input::NOBODY);
    netPicks();
}
// Tells the host, or everyone, what was picked here
void Game::netPicks() {
    lan::Session& s = net.s;
    const int n = joined();
    bool same = n == s.locals;
    s.locals = n;
    for (int p = 0; p < n; p++) {
        const lan::Choice c = {players[p].body, 0, players[p].ready, players[p].colour};
        same &= !memcmp(&c, &s.local[p], sizeof c);
        s.local[p] = c;
    }
    if (same) return;
    if (s.role == lan::HOST) s.sync(); else s.changed();
}
void Game::netOff() {  // the race here is over, and the menu's track is behind the menu again
    net.on = net.guest = net.synced = net.waiting = net.podium = false;
    net.match = 0;
    net.pace = 1;
    race.guest = false;
    waiting = false;
    numPlayers = 1;
    input.playing = 0;
    mode = M_MENU;
    phase = P_LOADING;
    if (!busy) race.cars = 0;
    screen = SC_NONE;
    depth = 0;
}
void Game::netLobby() {
    netOff();
    for (Player& p : players) p.ready = false;
    open(SC_MAIN); open(SC_LAN); open(SC_LOBBY);
    netPicks();
}
void Game::netEnd() {  // the host ends the race, and everyone is back in the lobby
    lan::Room& r = net.s.room;
    r.match = 0;
    for (lan::Seat& s : r.seat) { s.car = -1; s.is.ready = 0; }
    net.s.changed();
    netLobby();
}
void Game::netLeave(const char* word) {
    const bool was = net.on;
    net.s.leave();
    snprintf(net.word, sizeof net.word, "%s", word ? word : "");
    netOff();
    open(SC_MAIN);
    if (word || !was) { open(SC_LAN); netOpen(); }
}

// ---- Starting ------------------------------------------------------------------------
// The bot nearest to the middle of the field makes way for somebody who comes later
int Game::netSpare() const {
    int best = -1;
    for (int i = 0; i < MAX_CARS; i++) if (!who[i] && !race.racer[i].done && (best < 0 || abs(race.racer[i].place - MAX_CARS / 2) < abs(race.racer[best].place - MAX_CARS / 2))) best = i;
    return best;
}
// Everyone at one screen gets a car, or none of them. True if somebody did
bool Game::netSeat(int m) {
    lan::Room& r = net.s.room;
    int seats = 0, bots = 0;
    for (int k = 0; k < r.seats; k++) seats += r.seat[k].machine == m;
    for (int i = 0; i < MAX_CARS; i++) bots += !who[i] && !race.racer[i].done;
    if (seats > bots) return false;
    for (int k = 0; k < r.seats; k++) {
        lan::Seat& s = r.seat[k];
        if (s.machine != m || s.car >= 0) continue;
        s.car = int8_t(netSpare());
        uint8_t no = 1;
        while (std::find(who, who + MAX_CARS, no) != who + MAX_CARS) no++;
        who[s.car] = no;
        net.idle[s.car] = 0;
    }
    net.remote[m] = Online::Remote();
    net.remote[m].newest = net.frame;
    net.remote[m].ack = net.logged;
    return true;
}
void Game::netStart(Mode m, int id) {
    lan::Room& r = net.s.room;
    netPicks();
    const bool next = net.on && m == M_CUP && mode == M_CUP && leg > 0;
    for (int i = 0; i < MAX_CARS; i++) race.racer[i].done = false;
    netReset();
    if (next) {  // the same field as before. Only those who came or went meanwhile are new
        for (int i = 0; i < MAX_CARS; i++) {
            bool there = false;
            for (int k = 0; k < r.seats; k++) there |= r.seat[k].car == i;
            if (!there) who[i] = 0;
        }
        for (int k = 0; k < r.seats; k++) if (r.seat[k].car < 0) netSeat(r.seat[k].machine);
        for (int i = 0; i < MAX_CARS; i++) naming(i);
    } else {
        for (uint8_t& w : who) w = 0;
        for (int i = 0; i < r.seats; i++) {
            lan::Seat& s = r.seat[i];
            s.car = int8_t(i);
            who[i] = uint8_t(i + 1);
            bodies[i] = s.is.body % NUM_BODIES;
            colours[i] = s.is.extra % NUM_COLOURS;
        }
    }
    for (lan::Seat& s : r.seat) s.is.ready = 0;
    static uint16_t count = 0;
    if (!++count) count = 1;
    r.match = net.match = count;
    net.on = true;
    net.guest = race.guest = false;
    netCars();
    start(m, id);
    LineUp& l = net.line;
    l = LineUp();
    l.mode = m; l.cup = uint8_t(cup); l.leg = uint8_t(leg); l.track = uint8_t(id); l.cls = uint8_t(cfg.i(S_CLASS)); l.skill = uint8_t(cfg.i(S_BOT_SKILL)); l.mirror = mirror;
    for (int i = 0; i < MAX_CARS; i++) { l.body[i] = bodies[i]; l.colour[i] = colours[i]; l.bot[i] = bot[i]; l.who[i] = who[i]; l.points[i] = uint16_t(points[i]); }
    netRules();
    netPicks();
}
void Game::netRules() {
    lan::Room& r = net.s.room;
    Wire w(r.rules, lan::RULES, false);
    io(w, net.line);
    r.rulesSize = uint8_t(w.size());
    net.s.changed();
}
void Game::netReset() {
    if (settingsDirty) { cfg.save(); settingsDirty = false; }
    net.frame = net.logged = net.got = net.sentAt = net.steady = net.restAt = net.told = 0;
    net.queue.clear();
    net.synced = net.fresh = net.podium = false;
    net.waiting = true;
    net.waited = 0;
    net.pace = 1;
    for (auto& m : net.remote) m = Online::Remote();
    for (auto& p : net.part) p.frame = 0;
    for (float& t : net.idle) t = 0;
    screen = SC_NONE;
    depth = 0;
}
void Game::netCars() {  // which of them are driven from here
    numPlayers = std::max(1, net.s.locals);
    for (int p = 0; p < numPlayers; p++) { players[p].car = std::max<int>(0, net.s.room.seat[std::max(0, net.s.seatOf(net.s.mine, p))].car); players[p].ready = players[p].away = false; }
}
// The race of the room starts on a guest
void Game::netBegin() {
    netReset();
    net.on = net.guest = race.guest = true;
    net.match = net.s.room.match;
    const LineUp& l = net.line;
    cup = l.cup;
    leg = l.leg;
    for (int i = 0; i < MAX_CARS; i++) { bodies[i] = l.body[i]; colours[i] = l.colour[i]; bot[i] = l.bot[i]; who[i] = l.who[i]; points[i] = l.points[i]; naming(i); }
    netCars();
    net.saved.resize(physics::momentSize() * Online::KEPT);
    start(Mode(l.mode), l.track);
    netPicks();
}
// Names, for the player who has just come or gone as well
void Game::netWho(const uint8_t* now) {
    for (int i = 0; i < MAX_CARS; i++) {
        if (now[i] == net.line.who[i]) continue;
        const int n = now[i] ? now[i] : net.line.who[i];
        for (int p = 0; p < numPlayers; p++) if (players[p].car != i) tell(players[p].car, PLAYER_COLOR[n - 1], "PLAYER %d %s", n, now[i] ? "JOINED" : "LEFT");
        who[i] = net.line.who[i] = now[i];
        naming(i);
    }
}
// Host, during a race: who left makes way for a bot, and who comes takes one's place
void Game::netSeats() {
    if (phase == P_LOADING || busy) return;
    lan::Room& r = net.s.room;
    for (int i = 0; i < MAX_CARS; i++) {
        bool there = false;
        for (int k = 0; k < r.seats; k++) there |= r.seat[k].car == i;
        if (!there) who[i] = 0;
    }
    if (phase != P_OVER) for (int k = 0; k < r.seats; k++) if (r.seat[k].car < 0 && !r.seat[k].local) netSeat(r.seat[k].machine);
    if (!memcmp(who, net.line.who, sizeof who)) return;
    for (int i = 0; i < MAX_CARS; i++) if (who[i] != net.line.who[i]) race.drive(i, who[i] != 0);
    uint8_t now[MAX_CARS];
    memcpy(now, who, sizeof now);
    netWho(now);
    netRules();
}

// ---- On every frame ------------------------------------------------------------------
void Game::netUpdate(int64_t now) {
    lan::Session& s = net.s;
    if (s.role == lan::OFF) return;
    s.update(now, net.on);
    if (screen == SC_CODE && s.role == lan::JOINING) { depth = std::max(0, depth - 1); screen = SC_LAN; netEnter(); }  // there is a way to the host
    if (s.role == lan::OFF) {
        static const char* const WHY[] = {"", "The host has closed the lobby.", "The connection was lost.", "That lobby is full.", "The other device needs the same version of Driftline.", "No answer. Is it still open there?"};
        audio::play(SFX_WARN);
        netLeave(WHY[s.why]);
        return;
    }
    if (s.role == lan::HOST && net.on) netSeats();
    if (s.role == lan::GUEST && s.room.serial != net.seen) {
        net.seen = s.room.serial;
        if (!s.room.match) { if (net.on) netLobby(); }
        else {
            bool seated = s.locals > 0;
            for (int p = 0; p < s.locals; p++) { const int i = s.seatOf(s.mine, p); seated &= i >= 0 && s.room.seat[i].car >= 0 && s.room.seat[i].car < MAX_CARS; }
            LineUp l;
            Wire w(s.room.rules, s.room.rulesSize, true);
            io(w, l);
            if (w.ok && seated && (!net.on || net.match != s.room.match)) { net.line = l; netBegin(); }
            else if (w.ok && net.on && net.match == s.room.match) netWho(l.who);
            else if (net.on && net.match != s.room.match) netLobby();  // on without us
        }
    }
    if (net.on && net.guest && net.fresh) netCorrect();
}

void Game::netPacket(int m, Wire& w) {
    if (!net.on) return;
    uint8_t kind;
    uint16_t match;
    uint32_t frame;
    begin(w, kind, match, frame);
    if (!w.ok || match != net.match || phase == P_LOADING || busy) return;
    if (!net.guest) {  // the buttons of a guest
        Online::Remote& r = net.remote[m];
        uint32_t ack;
        uint8_t n, seats;
        w(ack); w(n); w(seats);
        if (!w.ok) return;
        r.here = true;
        if (!n || n > Online::AGAIN || seats > lan::LOCALS || frame - net.frame + 1000 > 2000) return;
        if (int32_t(ack - r.ack) > 0 && int32_t(ack - net.logged) <= 0) r.ack = ack;
        for (int k = 0; k < n; k++) {
            Drive d[lan::LOCALS];
            for (int p = 0; p < seats; p++) io(w, d[p].c, &d[p].touched);
            const uint32_t f = frame - uint32_t(k);
            auto& slot = r.got[f % Online::KEPT];
            if (!w.ok || slot.f == f || int32_t(f - net.frame) > Online::KEPT / 2) continue;
            slot.f = f;
            for (int p = 0; p < lan::LOCALS; p++) slot.d[p] = d[p];
        }
        if (int32_t(frame - r.newest) > 0) r.newest = frame;
        return;
    }
    if (kind == K_CARS) {
        uint8_t no, parts;
        w(no); w(parts);
        if (!w.ok || !parts || parts > Online::PARTS || no >= parts || (net.synced && int32_t(frame - net.heard.frame) <= 0)) return;
        Online::Part& p = net.part[no];
        p.frame = frame;
        p.size = int(w.end - w.p);
        memcpy(p.b, w.p, size_t(p.size));
        for (int k = 0; k < parts; k++) if (net.part[k].frame != frame || !net.part[k].size) return;  // some are still on their way
        for (int k = parts; k < Online::PARTS; k++) net.part[k].size = 0;
        net.heard.frame = frame;
        net.fresh = true;
    } else if (kind == K_REST) {
        if (!net.synced || int32_t(frame - net.restAt) <= 0) return;
        net.restAt = frame;
        uint8_t state;
        w(state);
        race.wire(w, std::clamp(int32_t(net.frame - frame), 0, Online::FAR));
        if (!w.ok) return;
        if (state & 1 && phase != P_OVER) over();
        if (state & 2 && phase == P_OVER && !net.podium) { net.podium = true; screen = SC_NONE; open(SC_PODIUM); audio::play(SFX_WIN); }
    } else if (kind == K_NEWS) {
        uint8_t n;
        w(n);
        for (uint32_t k = frame; w.ok && k != frame + n; k++) {
            News one;
            io(w, one, race.cars);
            if (!w.ok) return;
            if (int32_t(k - net.got) <= 0) continue;
            net.got = k;
            if (net.synced) net.queue.push_back(one);
        }
    }
}

// How things stand, and what is new, to every guest
void Game::netSend() {
    if (!net.on || !net.s.active() || phase == P_LOADING || busy) return;
    if (net.guest) {
        if (net.synced ? net.frame == net.sentAt : ++net.told % 8 != 1) return;  // until it hears something: that it is here
        net.sentAt = net.frame;
        Wire w = net.s.body();
        uint8_t kind = 0, n = uint8_t(net.synced ? std::min<uint32_t>(net.frame, Online::AGAIN) : 0), seats = uint8_t(numPlayers);
        begin(w, kind, net.match, net.frame);
        w(net.got); w(n); w(seats);
        for (int k = 0; k < n; k++) for (int p = 0; p < seats; p++) { Drive& d = net.own[(net.frame - uint32_t(k)) % Online::KEPT][p]; io(w, d.c, &d.touched); }
        net.s.ship(w);
        return;
    }
    if (net.frame - net.sentAt < Online::EVERY) return;
    net.sentAt = net.frame;
    const bool rest = net.told++ % 2 == 0;
    // All the cars, in as few packets as they fit into
    uint8_t cars[Online::PARTS][lan::PACKET];
    int size[Online::PARTS] = {}, parts = 1;
    const int most = net.s.far.links() ? lan::FARTHEST : lan::PACKET;
    for (int i = 0; i < race.cars; i++) {
        uint8_t one[256], no = uint8_t(i);
        Wire w(one, sizeof one, false);
        w(no);
        io(w, in[i]);
        physics::wire(w, i);
        if (size[parts - 1] + w.size() > most - 60) { if (parts == Online::PARTS) break; parts++; }
        memcpy(cars[parts - 1] + size[parts - 1], one, size_t(w.size()));
        size[parts - 1] += w.size();
    }
    uint16_t bots = 0;
    for (int i = 0; i < race.cars; i++) bots |= uint16_t((!race.racer[i].human || race.racer[i].done) << i);
    for (int m = 1; m < lan::MACHINES; m++) {
        if (!net.s.here(m)) continue;
        Online::Remote& r = net.remote[m];
        uint8_t kind = K_CARS, count = uint8_t(parts);
        for (uint8_t k = 0; k < count; k++) {
            Wire w = net.s.body();
            begin(w, kind, net.match, net.frame);
            uint8_t lap = uint8_t(race.phase.lap);
            float age = race.phase.age, slack = r.slack;
            w(k); w(count); w(race.clock); w(lap); w.part<uint16_t>(age, 500); w(net.waiting); w(bots); w.part<int16_t>(slack, 32);
            w.bytes(cars[k], size[k]);
            net.s.ship(w, m);
        }
        if (rest) {
            kind = K_REST;
            Wire w = net.s.body();
            begin(w, kind, net.match, net.frame);
            uint8_t state = uint8_t((phase == P_OVER) | net.podium << 1);
            w(state);
            race.wire(w, 0);
            if (w.ok) net.s.ship(w, m);
        }
        // Everything that this guest has not confirmed yet, or as much of it as there is room for
        uint32_t first = uint32_t(std::max<int64_t>(r.ack, int64_t(net.logged) - Online::KEPT) + 1);
        if (int32_t(first - net.logged) > 0) continue;
        kind = K_NEWS;
        Wire w = net.s.body();
        begin(w, kind, net.match, first);
        uint8_t n = 0;
        uint8_t* const at = w.p;
        w(n);
        while (int32_t(first + n - net.logged) <= 0 && n < Online::KEPT) {
            uint8_t* const before = w.p;
            io(w, net.log[(first + n) % Online::KEPT], race.cars);
            if (!w.ok) { w.p = before; w.ok = true; break; }
            n++;
        }
        *at = n;
        net.s.ship(w, m);
    }
}

// ---- On every tick -------------------------------------------------------------------
// False while a guest has to wait, because it hears nothing
bool Game::netTick() {
    if (net.guest && (!net.synced || int32_t(net.frame - net.heard.frame) >= Online::FAR)) return false;
    net.frame++;
    if (net.guest) return true;
    const lan::Room& r = net.s.room;
    if (net.waiting) {  // the race starts when everybody has the track
        net.waiting = false;
        for (int i = 0; i < r.seats; i++) net.waiting |= r.seat[i].machine && r.seat[i].car >= 0 && !net.remote[r.seat[i].machine].here;
        if ((net.waited += realDt) > Online::WAIT) net.waiting = false;
    }
    for (int i = 0; i < r.seats; i++) {
        const lan::Seat& s = r.seat[i];
        if (!s.machine || s.car < 0) continue;
        Online::Remote& m = net.remote[s.machine];
        const auto& slot = m.got[net.frame % Online::KEPT];
        if (slot.f == net.frame) m.last[s.local] = slot.d[s.local]; else net.late++;  // one that is missing is taken to be like the one before
        if (!s.local) {
            const float early = float(int32_t(m.newest - net.frame));
            // What counts is the worst of late, since anything that comes after its tick is lost
            m.slack = fabsf(early - m.slack) > Online::FAR ? early : early < m.slack ? lerpf(m.slack, early, .5f) : lerpf(m.slack, early, .016f);
        }
        if (m.last[s.local].touched) net.idle[s.car] = 0; else if (race.running) net.idle[s.car] += realDt;
        const bool gone = !net.waiting && (net.idle[s.car] >= Online::IDLE || int32_t(net.frame - m.newest) > TICK_RATE);
        race.drive(s.car, !gone);
    }
    return true;
}
const Drive& Game::netDrive(int car) const {
    static const Drive none;
    const lan::Room& r = net.s.room;
    for (int i = 0; i < r.seats; i++) if (r.seat[i].car == car && r.seat[i].machine) return net.remote[r.seat[i].machine].last[r.seat[i].local];
    return none;
}
void Game::netLog() {  // host: what this tick brought
    News n;
    n.e = ev;
    for (int i = 0; i < Race::MAX_DROPS && n.drops < News::DROPS; i++) if (const Race::Drop& d = race.drops[i]; d.age == 0) n.drop[n.drops++] = {uint8_t(i), d.from, d.to, d.n};
    if (some(n)) net.log[++net.logged % Online::KEPT] = n;
}

// ---- A guest -------------------------------------------------------------------------
// What the players here press on this tick
void Game::netOwn() {
    for (int p = 0; p < numPlayers; p++) {
        Drive& d = net.own[net.frame % Online::KEPT][p];
        d = Drive();
        if (screen == SC_NONE && race.clock >= -3.6f) control(p, d.c);
        else if (screen == SC_NONE) d.c.item = players[p].pad->held(A_ITEM) || players[p].pad->held(A_GAS) || players[p].pad->held(A_BOOST);  // skips the flight
        tidy(d.c);
        d.touched = !players[p].pad->idle() || autopilot;
    }
}
void Game::netInputs(uint32_t f) {
    for (int i = 0; i < race.cars; i++) {
        const int p = driver(i);
        in[i] = p >= 0 && !(net.heard.bots >> i & 1) ? net.own[f % Online::KEPT][p].c : net.heard.in[i];
    }
}
void Game::netKeep(uint32_t f) {
    physics::save(net.saved.data() + physics::momentSize() * (f % Online::KEPT));
    net.savedAt[f % Online::KEPT] = f;
}
// One tick, ahead of the host
void Game::netPredict() {
    RaceEvents mine;
    netInputs(net.frame);
    race.follow(in, mine, false, net.waiting);
    netKeep(net.frame);
    race.copy(net.raw);
    cur = net.raw;
    constexpr float EASE = .17f;  // of what is left on each tick: most of it is gone after a sixth of a second
    for (int i = 0; i < race.cars; i++) {
        Online::Glide& g = net.glide[i];
        g.p = g.p * (1 - EASE);
        g.r = lerp(g.r, Basis(), EASE);
        cur.kart[i].pos += g.p;
        cur.kart[i].rot = turned(g.r, cur.kart[i].rot);
    }
    // What the host says has happened since
    News n;
    if (!net.queue.empty()) {
        const size_t take = net.queue.size() > 3 ? net.queue.size() : 1;
        n = net.queue[0];
        for (size_t i = 1; i < take; i++) merge(n, net.queue[i]);
        net.queue.erase(net.queue.begin(), net.queue.begin() + long(take));
    }
    ev = n.e;
    // What the cars here do is heard as they do it. Only what others do to them comes from the host
    uint16_t here = 0;
    for (int p = 0; p < numPlayers; p++) if (!(net.heard.bots >> players[p].car & 1)) { here |= uint16_t(1 << players[p].car); ev.hard[players[p].car] = mine.hard[players[p].car]; }
    uint16_t of[32];
    masks(mine, [&](uint16_t& b, int k) { of[k] = b; });
    masks(ev, [&](uint16_t& b, int k) { if (&b != &ev.spun && &b != &ev.fell && &b != &ev.back && &b != &ev.bumped) b = uint16_t((b & ~here) | (of[k] & here)); });
    for (int i = 0; i < n.drops; i++) race.drops[n.drop[i].no] = {n.drop[i].from, n.drop[i].to, n.drop[i].n, 0};
}
// Something new has come from the host: back to that tick, and forward again
void Game::netCorrect() {
    net.fresh = false;
    Standing& h = net.heard;
    const uint32_t T = h.frame;
    const bool first = !net.synced;
    if (first || int32_t(net.frame - T) < 0 || int32_t(net.frame - T) >= Online::KEPT) {
        if (!first) net.jumps++;
        net.frame = T + 4;
        net.steady = net.frame + TICK_RATE;
        for (uint32_t& f : net.savedAt) f = 0;
    } else if (int32_t(net.frame - net.steady) > 0) {
        // A tick early at the host is safe on most networks. Time runs a little faster or slower here until that is so
        const float off = h.slack - 1.2f;
        net.pace = fabsf(off) < .3f ? 1 : 1 + clampf(off * .01f, -.03f, .03f);
        if (fabsf(off) > Online::FAR * .8f) {
            net.frame -= uint32_t(std::min(int(off), int(net.frame - T)));
            net.steady = net.frame + TICK_RATE;
            net.pace = 1;
            net.jumps++;
        }
    }
    net.synced = true;
    const uint32_t P = net.frame;
    const Snapshot was = net.raw;
    if (net.savedAt[T % Online::KEPT] == T) physics::load(net.saved.data() + physics::momentSize() * (T % Online::KEPT));
    for (const Online::Part& p : net.part) {
        if (!p.size) continue;
        Wire w(const_cast<uint8_t*>(p.b), p.size, true);
        uint8_t lap;
        w(h.clock); w(lap); w.part<uint16_t>(h.phase.age, 500); w(h.waiting); w(h.bots); w.part<int16_t>(h.slack, 32);
        h.phase.lap = std::min<int>(lap, LAPS - 1);
        h.clock = clampf(h.clock, -20, 3600);
        while (w.ok && w.p < w.end) {
            uint8_t no;
            w(no);
            if (no >= race.cars) break;
            io(w, h.in[no]);
            physics::wire(w, no);
        }
    }
    netKeep(T);
    // The clock goes on evenly, unless the host has moved it
    const float since = h.waiting ? 0 : float(int32_t(P - T)) * realDt, now = race.clock;
    if (net.waiting != h.waiting) net.waiting = h.waiting;
    if (now < -4 && h.clock + since > -3.7f) for (int p = 0; p < numPlayers; p++) players[p].blocked = true;  // somebody has skipped the flight
    race.clock = h.clock;
    race.phase = h.phase;
    RaceEvents unused;
    for (uint32_t f = T + 1; int32_t(P - f) >= 0; f++) {
        netInputs(f);
        race.follow(in, unused, true, h.waiting);
        netKeep(f);
        net.again++;
    }
    if (!first && fabsf(race.clock - now) < .005f) race.clock = now;
    race.copy(net.raw);
    for (int i = 0; i < race.cars; i++) race.racer[i].human = who[i] != 0;
    for (int p = 0; p < numPlayers; p++) players[p].away = h.bots >> players[p].car & 1 && !race.racer[players[p].car].done && race.running;
    if (first) {
        for (Online::Glide& g : net.glide) g = Online::Glide();
        phase = race.clock >= 0 ? P_RACE : P_INTRO;
        prev = cur = net.raw;
        for (int p = 0; p < numPlayers; p++) players[p].fresh = true;
        return;
    }
    // Whatever that moved starts from where it was seen
    for (int i = 0; i < race.cars; i++) {
        const Kart &a = was.kart[i], &b = net.raw.kart[i];
        Online::Glide& g = net.glide[i];
        g.p += a.pos - b.pos;
        g.r = turned(g.r, between(a.rot, b.rot));
        if ((a.gone > 0) != (b.gone > 0) || len(g.p) > 400) g = Online::Glide();
        else if (g.r.f.x + g.r.r.y + g.r.u.z < 1) g.r = Basis();
        else g.r = lerp(g.r, g.r, 0);
    }
    net.off = len(was.kart[players[0].car].pos - net.raw.kart[players[0].car].pos);
}
